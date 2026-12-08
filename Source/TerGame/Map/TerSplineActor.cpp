// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerSplineActor.h"

#include "Algo/Reverse.h"
#include "CableComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ITransaction.h"
#include "Map/TerBrokenCableComponent.h"
#include "Map/TerPoleActor.h"
#include "Map/TerShantyHouse.h"
#include "Map/TerSlumUtilities.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"
#include "WorldPartition/HLOD/HLODActor.h"
#if WITH_EDITOR
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#endif

namespace TerSpline
{
	static const FName GeneratedTag(TEXT("TerSplineGenerated"));
	static const FName CableEndSocket(TEXT("CableEnd"));
	static constexpr float CableSparkInterval = 3.0f;
	static constexpr double CableSparkRange = 2800.0;
	static constexpr float CableGroundRetryInterval = 0.5f;
	static constexpr double CableClearanceSampleSpacing = 6.25;

	static bool IsUsableCable(const FTerCableVariant& V)
	{
		return V.Weight > 0.f && (V.Kind == ETerCableKind::CableComponent || V.Mesh != nullptr);
	}

	static bool IsBreakableCable(const FTerCableVariant& V)
	{
		return IsUsableCable(V) && V.bCanBreak;
	}

	static bool IsUsableNode(const FTerNodeVariant& V)
	{
		return V.Weight > 0.f && V.ActorClass != nullptr;
	}

	/** Sockets this far apart in height above their pole foot are on the same level (cross arm). */
	static constexpr double SocketLevelTolerance = 50.0;

	static bool HasDuplicateIndex(const TArray<int32>& Indices)
	{
		TSet<int32> Seen;
		for (const int32 I : Indices)
		{
			bool bAlready = false;
			Seen.Add(I, &bAlready);
			if (bAlready)
			{
				return true;
			}
		}
		return false;
	}

	/** A socket tagged FrontN or BackN reports FrontTagBase + N or BackTagBase + N instead of its SocketIndex. */
	static constexpr int32 FrontTagBase = 1 << 24;
	static constexpr int32 BackTagBase = 2 << 24;

	static int32 GetTaggedSocketIndex(const UTerCableSocketComponent& Socket)
	{
		for (const FName& Tag : Socket.ComponentTags)
		{
			const FString Text = Tag.ToString();
			for (const int32 Base : {FrontTagBase, BackTagBase})
			{
				const FString Prefix = Base == FrontTagBase ? TEXT("Front") : TEXT("Back");
				const FString Number = Text.RightChop(Prefix.Len());
				bool bDigits = Text.StartsWith(Prefix) && !Number.IsEmpty();
				for (const TCHAR C : Number)
				{
					bDigits &= FChar::IsDigit(C);
				}
				if (bDigits)
				{
					return Base + FCString::Atoi(*Number);
				}
			}
		}
		return Socket.SocketIndex;
	}

	/**
	 * Pairs the sockets of two poles whose socket indices do not tell them apart (a pole Blueprint with every socket
	 * left at 0). A socket only joins one at the same height above its pole foot, and on that level the one at the same
	 * place relative to the line (side and front/back), so a pole turned the other way does not cross its cables.
	 */
	static void PairSocketsByLevel(const TArray<FVector>& From, const FVector& OriginA, const TArray<FVector>& To,
		const FVector& OriginB, TArray<TPair<FVector, FVector>>& OutWires)
	{
		FVector Along = OriginB - OriginA;
		Along.Z = 0.0;
		Along = Along.GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
		const FVector Side(-Along.Y, Along.X, 0.0);
		auto Local = [&](const FVector& P, const FVector& Origin)
		{
			const FVector D = P - Origin;
			return FVector(D | Along, D | Side, D.Z);
		};
		struct FCandidate
		{
			int32 A;
			int32 B;
			double Cost;
		};
		TArray<FCandidate> Candidates;
		for (int32 a = 0; a < From.Num(); ++a)
		{
			const FVector LA = Local(From[a], OriginA);
			for (int32 b = 0; b < To.Num(); ++b)
			{
				const FVector LB = Local(To[b], OriginB);
				const double DZ = FMath::Abs(LA.Z - LB.Z);
				if (DZ <= SocketLevelTolerance)
				{
					Candidates.Add({a, b, FMath::Abs(LA.X - LB.X) + FMath::Abs(LA.Y - LB.Y) + DZ});
				}
			}
		}
		Candidates.Sort([](const FCandidate& L, const FCandidate& R) { return L.Cost < R.Cost; });
		TBitArray<> UsedA(false, From.Num());
		TBitArray<> UsedB(false, To.Num());
		TArray<TPair<int32, int32>> Pairs;
		for (const FCandidate& C : Candidates)
		{
			if (!UsedA[C.A] && !UsedB[C.B])
			{
				UsedA[C.A] = true;
				UsedB[C.B] = true;
				Pairs.Emplace(C.A, C.B);
			}
		}
		// a pole turned against the line skews that match: untangle it by the shorter pair (squared, so front/back on one
		// side, whose plain lengths tie, never swap into wires lying on top of each other)
		auto SameLevel = [&](int32 a, int32 b)
		{
			return FMath::Abs((From[a].Z - OriginA.Z) - (To[b].Z - OriginB.Z)) <= SocketLevelTolerance;
		};
		for (int32 Pass = 0; Pass < 8; ++Pass)
		{
			bool bSwapped = false;
			for (int32 i = 0; i < Pairs.Num(); ++i)
			{
				for (int32 j = i + 1; j < Pairs.Num(); ++j)
				{
					TPair<int32, int32>& P = Pairs[i];
					TPair<int32, int32>& Q = Pairs[j];
					if (!SameLevel(P.Key, Q.Value) || !SameLevel(Q.Key, P.Value))
					{
						continue;
					}
					const double Now = FVector::DistSquared(From[P.Key], To[P.Value]) + FVector::DistSquared(From[Q.Key], To[Q.Value]);
					const double Swapped = FVector::DistSquared(From[P.Key], To[Q.Value]) + FVector::DistSquared(From[Q.Key], To[P.Value]);
					if (Swapped < Now - 0.1)
					{
						Swap(P.Value, Q.Value);
						bSwapped = true;
					}
				}
			}
			if (!bSwapped)
			{
				break;
			}
		}
		for (const TPair<int32, int32>& P : Pairs)
		{
			OutWires.Emplace(From[P.Key], To[P.Value]);
		}
	}

	/** Weighted pick among the usable items; INDEX_NONE if there is none. */
	template <typename T>
	static int32 PickWeighted(const TArray<T>& Items, FRandomStream& Stream, bool (*Usable)(const T&))
	{
		float Total = 0.f;
		for (const T& It : Items)
		{
			Total += Usable(It) ? It.Weight : 0.f;
		}
		if (Total <= 0.f)
		{
			return INDEX_NONE;
		}
		float R = Stream.FRand() * Total;
		int32 Last = INDEX_NONE;
		for (int32 i = 0; i < Items.Num(); ++i)
		{
			if (!Usable(Items[i]))
			{
				continue;
			}
			Last = i;
			if (R < Items[i].Weight)
			{
				return i;
			}
			R -= Items[i].Weight;
		}
		return Last;
	}

	/** A drag is in progress (actor move, spline point drag, Details slider). The release edit reruns construction once more
	 *  with the button already released (Slate drops it before routing mouse-up), so deferred work still happens then. */
	static bool IsInteractiveEdit()
	{
#if WITH_EDITOR
		return FSlateApplication::IsInitialized() && FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
#else
		return false;
#endif
	}

	/** House service drops only connect to these lines (TerSlumUtilities::RefreshHousePowerDrop uses the same rule). */
	static bool IsPowerLine(const ATerSplineActor& A)
	{
		for (const UClass* Class = A.GetClass(); Class; Class = Class->GetSuperClass())
		{
			if (Class->GetName().StartsWith(TEXT("BP_PowerLine")))
			{
				return true;
			}
		}
		return false;
	}

	/**
	 * Generated meshes and pole actors are reused across rebuilds instead of being destroyed and created again
	 * (~190 spline meshes and 8 pole actors per power line made every edit and every drag frame slow).
	 * They are Instance components: a construction rerun keeps them (it only destroys script-created ones), they are
	 * saved with the actor like the script-created ones were, and each rebuild collects them again by tag, so a loaded
	 * or duplicated actor reuses what it already has. Components left over after a rebuild are destroyed.
	 */
	struct FBuildPool
	{
		TArray<USplineMeshComponent*> SplineMeshes;
		TArray<UStaticMeshComponent*> StaticMeshes;
		TArray<UChildActorComponent*> ChildActors;
		TArray<UNiagaraComponent*> CableSparks;
	};

	static TMap<const ATerSplineActor*, FBuildPool>& BuildPools()
	{
		static TMap<const ATerSplineActor*, FBuildPool> Pools;
		return Pools;
	}

	template <typename T>
	static T* TakeFromPool(const ATerSplineActor* Owner, TArray<T*> FBuildPool::* List)
	{
		FBuildPool* Pool = BuildPools().Find(Owner);
		while (Pool && (Pool->*List).Num() > 0)
		{
			T* C = (Pool->*List).Pop(EAllowShrinking::No);
			if (IsValid(C))
			{
				return C;
			}
		}
		return nullptr;
	}

	/** A registered Static component in a world that has begun play refuses a new mesh (SetStaticMesh only warns and keeps the old one). */
	static bool CanChangeMesh(const UStaticMeshComponent* C)
	{
		const UWorld* World = C->GetWorld();
		// Same test as the engine's protected USceneComponent::AreDynamicDataChangesAllowed.
		return !World || !World->HasBegunPlay() || C->IsOwnerRunningUserConstructionScript()
			|| !C->IsRegistered() || C->Mobility != EComponentMobility::Static;
	}

	/** A component made for this actor's build: Instance-created so construction reruns keep it, tagged so the next build finds it. */
	template <typename T>
	static T* NewGenerated(ATerSplineActor* Owner, USceneComponent* Parent)
	{
		T* C = NewObject<T>(Owner, NAME_None, RF_Transactional);
		C->CreationMethod = EComponentCreationMethod::Instance;
		C->ComponentTags.Add(GeneratedTag);
		C->SetMobility(Parent->Mobility);
		C->SetupAttachment(Parent);
		Owner->AddInstanceComponent(C);
		return C;
	}

	static void ApplyMaterial(UMeshComponent* C, UMaterialInterface* Material)
	{
		if (!Material)
		{
			if (C->OverrideMaterials.Num() > 0)
			{
				C->EmptyOverrideMaterials();
			}
			return;
		}
		for (int32 m = 0; m < C->GetNumMaterials(); ++m)
		{
			if (C->GetMaterial(m) != Material)
			{
				C->SetMaterial(m, Material);
			}
		}
	}

	/** Settled broken-cable shapes, so a rebuild with unchanged inputs does not rerun the rope simulation. */
	static TMap<uint32, TArray<FVector>>& BrokenLineCache()
	{
		static TMap<uint32, TArray<FVector>> Cache;
		return Cache;
	}

	static bool UsesActors(const ATerSplineActor& A)
	{
		if (A.DefaultNode.ActorClass || A.NodeVariants.Num() > 0)
		{
			return true;
		}
		for (const TPair<int32, FTerSplineNodeStyle>& O : A.NodeOverrides)
		{
			if (O.Value.ActorClass)
			{
				return true;
			}
		}
		return false;
	}

	static bool ShouldIgnoreForGroundTrace(const ATerSplineActor* Self, const AActor* HitActor)
	{
		if (!HitActor)
		{
			return false;
		}
		if (HitActor == Self || HitActor->GetAttachParentActor() == Self || HitActor->GetParentActor() == Self)
		{
			return true;
		}
		return HitActor->IsA<ATerPoleActor>() || HitActor->IsA<ATerSplineActor>() || HitActor->IsA<AWorldPartitionHLOD>();
	}

	static bool TraceGroundImpact(const ATerSplineActor* Self, const UWorld* World, const FVector& Start, const FVector& End,
		FCollisionQueryParams Params, FVector& OutImpactPoint, ECollisionChannel Channel = ECC_WorldStatic,
		const FCollisionResponseParams& Responses = FCollisionResponseParams::DefaultResponseParam)
	{
		if (!World)
		{
			return false;
		}
		TArray<FHitResult> Hits;
		for (int32 Attempt = 0; Attempt < 16; ++Attempt)
		{
			Hits.Reset();
			World->LineTraceMultiByChannel(Hits, Start, End, Channel, Params, Responses);
			bool bIgnoredBlocker = false;
			for (const FHitResult& Hit : Hits)
			{
				if (!Hit.bBlockingHit)
				{
					continue;
				}
				AActor* HitActor = Hit.GetActor();
				const UPrimitiveComponent* HitComponent = Hit.GetComponent();
				if (ShouldIgnoreForGroundTrace(Self, HitActor)
					|| (Channel != ECC_WorldStatic && HitComponent && HitComponent->GetCollisionObjectType() != ECC_WorldStatic))
				{
					if (HitActor)
					{
						Params.AddIgnoredActor(HitActor);
						bIgnoredBlocker = true;
					}
					continue;
				}
				OutImpactPoint = Hit.ImpactPoint;
				return true;
			}
			if (!bIgnoredBlocker)
			{
				break;
			}
		}
		return false;
	}

	static bool TraceBrokenCableGround(const ATerSplineActor* Self, const UWorld* World, const FVector& Probe,
		const FCollisionQueryParams& Params, FVector& OutImpactPoint, ECollisionChannel Channel = ECC_WorldStatic,
		const FCollisionResponseParams& Responses = FCollisionResponseParams::DefaultResponseParam)
	{
		return TraceGroundImpact(Self, World, Probe + FVector(0, 0, 2000), Probe - FVector(0, 0, 30000),
			Params, OutImpactPoint, Channel, Responses);
	}

#if WITH_EDITOR
	/** A pole Blueprint was compiled (sockets moved ...): rebuild the spline actors that place actors at their points. */
	static void RebuildAfterCompile()
	{
		if (!GEditor || GEditor->IsPlaySessionInProgress())
		{
			return;  // a compile while PIE loads (or runs) leaves the editor world as it is
		}
		for (TObjectIterator<ATerSplineActor> It; It; ++It)
		{
			ATerSplineActor* A = *It;
			UWorld* World = IsValid(A) && !A->IsTemplate() ? A->GetWorld() : nullptr;
			if (World && World->WorldType == EWorldType::Editor && UsesActors(*A))
			{
				A->RerunConstructionScripts();
			}
		}
	}

	/** Compiles also happen inside PostLoad (async loading), where rerunning construction (destroying child actors)
	 *  asserts: the rebuild runs on the next editor tick, once per batch of compiles. */
	static void OnBlueprintCompiled()
	{
		static bool bQueued = false;
		if (!GEditor || bQueued)
		{
			return;
		}
		bQueued = true;
		GEditor->GetTimerManager()->SetTimerForNextTick([]()
		{
			bQueued = false;
			RebuildAfterCompile();
		});
	}
#endif
}

ATerSplineActor::ATerSplineActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	Spline->SetMobility(EComponentMobility::Static);
	// Edited points reach OnConstruction instead of being restored over its result.
	Spline->bInputSplinePointsToConstructionScript = true;
	SetRootComponent(Spline);
}

bool UTerBrokenCableComponent::IsWaitingForGround() const
{
	return GetWorld() && GetWorld()->IsGameWorld() && !bGroundReady;
}

void UTerBrokenCableComponent::BeginPlay()
{
	Super::BeginPlay();
	if (IsWaitingForGround())
	{
		SetComponentTickEnabled(false);
		GetWorld()->GetTimerManager().SetTimer(GroundReadyTimer, this, &ThisClass::StartWhenGroundIsReady,
			TerSpline::CableGroundRetryInterval, true, 0.01f);
	}
}

void UTerBrokenCableComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorld()->GetTimerManager().ClearTimer(GroundReadyTimer);
	bGroundReady = false;
	Super::EndPlay(EndPlayReason);
}

void UTerBrokenCableComponent::StartWhenGroundIsReady()
{
	const ATerSplineActor* SplineOwner = Cast<ATerSplineActor>(GetOwner());
	UWorld* World = GetWorld();
	if (!SplineOwner || !World || !IsRegistered())
	{
		return;
	}
	const FTransform& Transform = GetComponentTransform();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(TerBrokenCableSupport), false, SplineOwner);
	const FCollisionResponseParams Responses(GetCollisionResponseToChannels());
	for (const FVector& Local : {FVector::ZeroVector, GroundProbeEnd * 0.5, GroundProbeEnd, EndLocation})
	{
		FVector Impact;
		if (!TerSpline::TraceBrokenCableGround(SplineOwner, World, Transform.TransformPosition(Local),
			Params, Impact, GetCollisionObjectType(), Responses))
		{
			return;
		}
	}
	World->GetTimerManager().ClearTimer(GroundReadyTimer);
	bGroundReady = true;
	// Registering the cable initializes both position and velocity of every particle at the current anchor.
	// The timer runs outside the component tick, so registration never interrupts the solver.
	ReregisterComponent();
	SetComponentTickEnabled(true);
}

void UTerBrokenCableComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	if (IsWaitingForGround())
	{
		return;
	}
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	for (USceneComponent* Child : GetAttachChildren())
	{
		if (Child && Child->IsActive())
		{
			Child->UpdateComponentToWorld();
		}
	}
}

void ATerSplineActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITOR
	static FDelegateHandle CompiledHandle;
	if (GEditor && !CompiledHandle.IsValid())
	{
		CompiledHandle = GEditor->OnBlueprintCompiled().AddStatic(&TerSpline::OnBlueprintCompiled);
	}
#endif
	Rebuild();
	// Lines sharing our poles and house service drops follow on release, not on every drag frame.
	if (!TerSpline::IsInteractiveEdit())
	{
		RebuildDependents();
	}
}

void ATerSplineActor::BeginPlay()
{
	Super::BeginPlay();
	UpdateBrokenLineGroundTimer();
	UpdateBrokenCableSparkTimer();
}

void ATerSplineActor::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(BrokenLineGroundTimer);
	GetWorldTimerManager().ClearTimer(BrokenCableSparkTimer);
	Super::EndPlay(Reason);
}

int32 ATerSplineActor::NumSegments() const
{
	const int32 N = Spline->GetNumberOfSplinePoints();
	return Spline->IsClosedLoop() ? N : FMath::Max(0, N - 1);
}

float ATerSplineActor::DistanceAtPoint(int32 PointIndex) const
{
	const int32 N = Spline->GetNumberOfSplinePoints();
	if (PointIndex >= N)
	{
		return Spline->GetSplineLength();  // closing segment of a loop
	}
	return Spline->GetDistanceAlongSplineAtSplinePoint(PointIndex);
}

FTerSplineNodeStyle ATerSplineActor::GetNodeStyle(int32 PointIndex) const
{
	if (const FTerSplineNodeStyle* Found = NodeOverrides.Find(PointIndex))
	{
		return *Found;
	}
	return DefaultNode;
}

FTerSplineSegmentStyle ATerSplineActor::GetSegmentStyle(int32 SegmentIndex) const
{
	if (const FTerSplineSegmentStyle* Found = SegmentOverrides.Find(SegmentIndex))
	{
		return *Found;
	}
	return DefaultSegment;
}

FTransform ATerSplineActor::GetNodeTransform(int32 PointIndex) const
{
	const FTerSplineNodeStyle Style = GetNodeStyle(PointIndex);
	const FVector Location = Spline->GetLocationAtSplinePoint(PointIndex, ESplineCoordinateSpace::Local);
	FQuat Base = FQuat::Identity;
	if (Style.bAlignToSpline && Spline->GetNumberOfSplinePoints() > 1)
	{
		FVector Dir = Spline->GetDirectionAtSplinePoint(PointIndex, ESplineCoordinateSpace::Local);
		Dir.Z = 0.0;
		if (Dir.Normalize())
		{
			Base = FRotator(0.0, Dir.Rotation().Yaw, 0.0).Quaternion();
		}
	}
	const FQuat Rot = Base * Style.Rotation.Quaternion();
	return FTransform(Rot, Location + Base.RotateVector(Style.Offset), Style.Scale);
}

TArray<FVector> ATerSplineActor::GetNodeAttachPoints(int32 PointIndex) const
{
	TArray<int32> Indices;
	TArray<FVector> Points;
	GetNodeSockets(PointIndex, Indices, Points);
	return Points;
}

void ATerSplineActor::GetNodeSockets(int32 PointIndex, TArray<int32>& OutIndices, TArray<FVector>& OutPoints, FVector* OutOrigin) const
{
	OutIndices.Reset();
	OutPoints.Reset();
	int32 SourcePoint = 0;
	if (const ATerSplineActor* Source = GetSocketSource(PointIndex, SourcePoint))
	{
		static int32 Depth = 0;  // two lines pointing at each other must not recurse forever
		if (Depth < 4)
		{
			++Depth;
			Source->GetNodeSockets(SourcePoint, OutIndices, OutPoints, OutOrigin);
			--Depth;
			const FTransform& From = Source->GetActorTransform();
			const FTransform& Mine = GetActorTransform();
			for (FVector& P : OutPoints)
			{
				P = Mine.InverseTransformPosition(From.TransformPosition(P));
			}
			if (OutOrigin)
			{
				*OutOrigin = Mine.InverseTransformPosition(From.TransformPosition(*OutOrigin));
			}
			return;
		}
	}
	const UChildActorComponent* Comp = NodeActors.IsValidIndex(PointIndex) ? NodeActors[PointIndex].Get() : nullptr;
	if (const AActor* Child = IsValid(Comp) ? Comp->GetChildActor() : nullptr)
	{
		TArray<UTerCableSocketComponent*> Sockets;
		if (const ATerPoleActor* Pole = Cast<ATerPoleActor>(Child))
		{
			Sockets = Pole->GetCableSockets();
		}
		else
		{
			Child->GetComponents(Sockets);
		}
		const FTransform& Mine = GetActorTransform();
		if (OutOrigin)
		{
			*OutOrigin = Mine.InverseTransformPosition(Child->GetActorLocation());
		}
		for (const UTerCableSocketComponent* S : Sockets)
		{
			OutIndices.Add(TerSpline::GetTaggedSocketIndex(*S));
			OutPoints.Add(Mine.InverseTransformPosition(S->GetComponentLocation()));
		}
		if (OutPoints.Num() == 0)
		{
			OutIndices.Add(0);
			OutPoints.Add(Mine.InverseTransformPosition(Child->GetActorLocation()));
		}
		return;
	}
	const FTerSplineNodeStyle Style = GetNodeStyle(PointIndex);
	const FTransform T = GetNodeTransform(PointIndex);
	if (OutOrigin)
	{
		*OutOrigin = T.GetLocation();
	}
	if (Style.AttachPoints.Num() == 0)
	{
		OutIndices.Add(0);
		OutPoints.Add(T.GetLocation());
	}
	for (int32 k = 0; k < Style.AttachPoints.Num(); ++k)
	{
		OutIndices.Add(k);
		OutPoints.Add(T.TransformPosition(Style.AttachPoints[k]));
	}
}

FRandomStream ATerSplineActor::PointStream(int32 PointIndex, int32 Salt) const
{
	uint32 Seed = GetTypeHash(RandomSeed);
#if WITH_EDITOR
	if (bSeedPerActor && GetActorGuid().IsValid())
	{
		Seed = HashCombine(Seed, GetTypeHash(GetActorGuid()));
	}
#endif
	return FRandomStream(int32(HashCombine(HashCombine(Seed, GetTypeHash(PointIndex)), GetTypeHash(Salt))));
}

TSubclassOf<AActor> ATerSplineActor::ResolveNodeClass(int32 PointIndex) const
{
	if (const FTerSplineNodeStyle* Found = NodeOverrides.Find(PointIndex))
	{
		return Found->ActorClass;
	}
	FRandomStream Stream = PointStream(PointIndex, 1);
	const int32 Pick = TerSpline::PickWeighted(NodeVariants, Stream, &TerSpline::IsUsableNode);
	return Pick != INDEX_NONE ? NodeVariants[Pick].ActorClass : DefaultNode.ActorClass;
}

bool ATerSplineActor::HasNodeActor(int32 PointIndex) const
{
	const UChildActorComponent* Comp = NodeActors.IsValidIndex(PointIndex) ? NodeActors[PointIndex].Get() : nullptr;
	return IsValid(Comp) && Comp->GetChildActor() != nullptr;
}

const ATerSplineActor* ATerSplineActor::GetSocketSource(int32 PointIndex, int32& OutSourcePoint) const
{
	const FTerSplineNodeStyle* Found = NodeOverrides.Find(PointIndex);
	const ATerSplineActor* Source = Found ? Found->SocketSource.Get() : nullptr;
	if (!IsValid(Source) || Source == this || !Source->HasNodeActor(Found->SocketSourcePoint))
	{
		return nullptr;
	}
	OutSourcePoint = Found->SocketSourcePoint;
	return Source;
}

bool ATerSplineActor::HasSocketNode(int32 PointIndex) const
{
	int32 SourcePoint = 0;
	return HasNodeActor(PointIndex) || GetSocketSource(PointIndex, SourcePoint) != nullptr;
}

void ATerSplineActor::RebuildDependents()
{
#if WITH_EDITOR
	static bool bRunning = false;  // one level deep: a dependent's own rebuild does not fan out again
	UWorld* World = GetWorld();
	if (bRunning || !World || World->WorldType != EWorldType::Editor || IsTemplate() || !TerSpline::UsesActors(*this))
	{
		return;
	}
	TGuardValue<bool> Guard(bRunning, true);
	for (TObjectIterator<ATerSplineActor> It; It; ++It)
	{
		ATerSplineActor* A = *It;
		if (A == this || !IsValid(A) || A->IsTemplate() || A->GetWorld() != World)
		{
			continue;
		}
		for (const TPair<int32, FTerSplineNodeStyle>& O : A->NodeOverrides)
		{
			if (O.Value.SocketSource.Get() == this)
			{
				A->RerunConstructionScripts();
				break;
			}
		}
	}
	// Only power lines feed house service drops.
	if (!TerSpline::IsPowerLine(*this))
	{
		return;
	}
	// A house can only change its drop if it is wired to this line now, has no drop, or this line's sockets are closer
	// than its current drop end. Every other house keeps its drop, so it is not refreshed (that was every house per edit).
	FBox SocketBounds(ForceInit);
	const FTransform& Mine = GetActorTransform();
	for (int32 Node = 0; Node < Spline->GetNumberOfSplinePoints(); ++Node)
	{
		TArray<int32> Indices;
		TArray<FVector> Points;
		GetNodeSockets(Node, Indices, Points);
		for (const FVector& Local : Points)
		{
			SocketBounds += Mine.TransformPosition(Local);
		}
	}
	static const FName DropTag(TEXT("ShantyPowerDrop"));
	static const FName DropWireTag(TEXT("ShantyDropWire"));
	const FName MyTag = GetFName();
	// User edits (moving a line, changing a property, undo) rerun construction inside a transaction. Load, deferred
	// construction and Blueprint reinstancing do not: lines rebuild one by one then, so their cables are not edits.
	const bool bUserEdit = GUndo != nullptr || GIsTransacting;
	for (TActorIterator<ATerShantyHouse> It(World); It; ++It)
	{
		ATerShantyHouse* House = *It;
		const USceneComponent* Anchor = IsValid(House) ? Cast<USceneComponent>(House->FindComponentByTag(USceneComponent::StaticClass(), DropWireTag)) : nullptr;
		if (!Anchor)
		{
			continue;
		}
		const FVector Start = Anchor->GetComponentLocation();
		bool bRefresh = false;
		double DropLengthSquared = -1;
		TInlineComponentArray<USplineMeshComponent*> Meshes(House);
		for (const USplineMeshComponent* C : Meshes)
		{
			if (!C->ComponentHasTag(DropTag))
			{
				continue;
			}
			if (C->ComponentHasTag(MyTag))
			{
				bRefresh = true;
				break;
			}
			const FVector End = House->GetActorTransform().TransformPosition(C->GetEndPosition());
			DropLengthSquared = FMath::Max(DropLengthSquared, FVector::DistSquared(Start, End));
		}
		if (!bRefresh)
		{
			bRefresh = DropLengthSquared < 0 || (SocketBounds.IsValid && SocketBounds.ComputeSquaredDistanceToPoint(Start) < DropLengthSquared + 1.0);
		}
		if (bRefresh)
		{
			TerSlumUtilities::RefreshHousePowerDrop(House, bUserEdit);
		}
	}
#endif
}

bool ATerSplineActor::IsNodeFallen(int32 PointIndex) const
{
	int32 SourcePoint = 0;
	if (const ATerSplineActor* Source = GetSocketSource(PointIndex, SourcePoint))
	{
		return Source->IsNodeFallen(SourcePoint);
	}
	const UChildActorComponent* Comp = NodeActors.IsValidIndex(PointIndex) ? NodeActors[PointIndex].Get() : nullptr;
	const ATerPoleActor* Pole = IsValid(Comp) ? Cast<ATerPoleActor>(Comp->GetChildActor()) : nullptr;
	return Pole && Pole->bFallen;
}

void ATerSplineActor::Reroll()
{
	Modify();
	RandomSeed = FMath::Rand();
#if WITH_EDITOR
	RerunConstructionScripts();
#endif
}

void ATerSplineActor::ApplyPointTypes()
{
	if (!bStraightSegments)
	{
		return;
	}
	for (int32 i = 0; i < Spline->GetNumberOfSplinePoints(); ++i)
	{
		Spline->SetSplinePointType(i, ESplinePointType::Linear, false);
	}
	Spline->UpdateSpline();
}

void ATerSplineActor::SnapPointsToGround()
{
	UWorld* World = GetWorld();
	if (!World || !Spline)
	{
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerSplineSnap), true, this);
	TArray<AActor*> ChildActors;
	GetAllChildActors(ChildActors, true);
	Params.AddIgnoredActors(ChildActors);

	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors, false, true);
	Params.AddIgnoredActors(AttachedActors);

	for (const TObjectPtr<UChildActorComponent>& C : NodeActors)
	{
		if (IsValid(C) && C->GetChildActor())
		{
			Params.AddIgnoredActor(C->GetChildActor());
		}
	}

	for (const TPair<int32, FTerSplineNodeStyle>& Pair : NodeOverrides)
	{
		if (ATerSplineActor* Source = Pair.Value.SocketSource.Get())
		{
			Params.AddIgnoredActor(Source);
			TArray<AActor*> SourceChildren;
			Source->GetAllChildActors(SourceChildren, true);
			Params.AddIgnoredActors(SourceChildren);

			TArray<AActor*> SourceAttached;
			Source->GetAttachedActors(SourceAttached, false, true);
			Params.AddIgnoredActors(SourceAttached);
		}
	}

	for (int32 i = 0; i < Spline->GetNumberOfSplinePoints(); ++i)
	{
		const FVector P = Spline->GetLocationAtSplinePoint(i, ESplineCoordinateSpace::World);
		FVector ImpactPoint;
		if (TerSpline::TraceGroundImpact(this, World, P + FVector(0, 0, 5000), P - FVector(0, 0, 50000), Params, ImpactPoint))
		{
			Spline->SetLocationAtSplinePoint(i, ImpactPoint + FVector(0, 0, GroundOffset), ESplineCoordinateSpace::World, false);
		}
	}
	Spline->UpdateSpline();
}

void ATerSplineActor::SnapPointsToGroundNow()
{
	Modify();
	if (Spline)
	{
		Spline->Modify();
	}
	if (!bSnapPointsToGround)
	{
		SnapPointsToGround();
	}
#if WITH_EDITOR
	RerunConstructionScripts();
#endif
}

void ATerSplineActor::Rebuild()
{
	// Collect the generated components of the previous build for reuse. Script-created leftovers (cables, and
	// components saved by older versions) are destroyed: those are rebuilt from scratch.
	TerSpline::FBuildPool& Pool = TerSpline::BuildPools().Add(this);
	Pool = TerSpline::FBuildPool();
	PendingBrokenLineGroundProbes.Reset();
	BrokenCableSparkComponents.Reset();
	TArray<UActorComponent*> Old;
	GetComponents(Old);
	for (UActorComponent* C : Old)
	{
		if (!C || !C->ComponentHasTag(TerSpline::GeneratedTag))
		{
			continue;
		}
		const bool bReusable = C->CreationMethod == EComponentCreationMethod::Instance;
		if (USplineMeshComponent* SM = Cast<USplineMeshComponent>(C); SM && bReusable)
		{
			Pool.SplineMeshes.Add(SM);
		}
		else if (C->GetClass() == UStaticMeshComponent::StaticClass() && bReusable)
		{
			Pool.StaticMeshes.Add(CastChecked<UStaticMeshComponent>(C));
		}
		else if (UChildActorComponent* CA = Cast<UChildActorComponent>(C); CA && bReusable)
		{
			Pool.ChildActors.Add(CA);
		}
		else if (UNiagaraComponent* Spark = Cast<UNiagaraComponent>(C); Spark && bReusable)
		{
			Pool.CableSparks.Add(Spark);
		}
		else
		{
			C->DestroyComponent();
		}
	}
	// Reuse in creation order, so an unchanged rebuild hands every component the same piece as last time.
	Algo::Reverse(Pool.SplineMeshes);
	Algo::Reverse(Pool.StaticMeshes);
	Algo::Reverse(Pool.ChildActors);
	Algo::Reverse(Pool.CableSparks);
	if (bSnapPointsToGround)
	{
		SnapPointsToGround();
	}
	ApplyPointTypes();
	BuildFromSpline();
	// Whatever this build did not use is gone from the result.
	if (TerSpline::FBuildPool* Left = TerSpline::BuildPools().Find(this))
	{
		for (UActorComponent* C : Left->SplineMeshes) { if (IsValid(C)) { RemoveInstanceComponent(C); C->DestroyComponent(); } }
		for (UActorComponent* C : Left->StaticMeshes) { if (IsValid(C)) { RemoveInstanceComponent(C); C->DestroyComponent(); } }
		for (UActorComponent* C : Left->ChildActors) { if (IsValid(C)) { RemoveInstanceComponent(C); C->DestroyComponent(); } }
		for (UActorComponent* C : Left->CableSparks) { if (IsValid(C)) { RemoveInstanceComponent(C); C->DestroyComponent(); } }
	}
	TerSpline::BuildPools().Remove(this);
	if (HasActorBegunPlay())
	{
		UpdateBrokenLineGroundTimer();
		UpdateBrokenCableSparkTimer();
	}
}

void ATerSplineActor::BuildFromSpline_Implementation()
{
	BuildNodes();
	// Segments without an override share DefaultSegment: a run of them is filled as one stretch, so Deform pieces and
	// Repeat copies keep an even length across the points. Sag lines always go point to point.
	const int32 S = NumSegments();
	int32 First = 0;
	while (First < S)
	{
		int32 Last = First + 1;
		if (!SegmentOverrides.Contains(First) && DefaultSegment.Mode != ETerSplineSegmentMode::Sag)
		{
			// a Linear point is a corner: pieces must not bend round it
			while (Last < S && !SegmentOverrides.Contains(Last) && Spline->GetSplinePointType(Last) != ESplinePointType::Linear)
			{
				++Last;
			}
		}
		BuildSegment(First, Last);
		First = Last;
	}
}

void ATerSplineActor::BuildNodes()
{
	const int32 N = Spline->GetNumberOfSplinePoints();
	NodeActors.Reset();
	NodeActors.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		const FTerSplineNodeStyle Style = GetNodeStyle(i);
		if (const TSubclassOf<AActor> Class = ResolveNodeClass(i))
		{
			FTransform T = GetNodeTransform(i);
			const ATerPoleActor* PoleCDO = Cast<ATerPoleActor>(Class->GetDefaultObject());
			FRandomStream Stream = PointStream(i, 2);
			if (TiltChance > 0.f && !(PoleCDO && PoleCDO->bFallen) && Stream.FRand() < TiltChance)
			{
				// lean about a random horizontal axis through the foot
				const float Angle = FMath::DegreesToRadians(Stream.FRandRange(0.3f, 1.f) * MaxTiltDegrees);
				const float Heading = Stream.FRand() * 2.f * PI;
				const FQuat Tilt(FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.f), Angle);
				T.SetRotation(Tilt * T.GetRotation());
			}
			// Reuse a pole from the last build: same class only moves (no respawn), another class respawns in place.
			UChildActorComponent* C = TerSpline::TakeFromPool(this, &TerSpline::FBuildPool::ChildActors);
			if (!C)
			{
				C = TerSpline::NewGenerated<UChildActorComponent>(this, Spline);
				C->SetRelativeTransform(T);
				C->SetChildActorClass(Class);
				C->RegisterComponent();
			}
			else
			{
				if (C->GetAttachParent() != Spline)
				{
					C->AttachToComponent(Spline, FAttachmentTransformRules::KeepRelativeTransform);
				}
				if (!C->GetRelativeTransform().Equals(T, 0.01))
				{
					C->SetRelativeTransform(T);
				}
				if (C->GetChildActorClass() != Class || !C->GetChildActor())
				{
					C->SetChildActorClass(Class);
					if (!C->GetChildActor())
					{
						C->CreateChildActor();
					}
				}
			}
			NodeActors[i] = C;
			continue;
		}
		if (Style.Mesh)
		{
			AddGeneratedMesh(Style.Mesh, GetNodeTransform(i), Style.Collision);
		}
	}
}

void ATerSplineActor::BuildSegment(int32 SegmentIndex, int32 EndPoint)
{
	const FTerSplineSegmentStyle Style = GetSegmentStyle(SegmentIndex);
	if (Style.Mode == ETerSplineSegmentMode::None || !Style.Mesh)
	{
		return;
	}
	const int32 N = Spline->GetNumberOfSplinePoints();
	const float D0 = DistanceAtPoint(SegmentIndex);
	const float D1 = DistanceAtPoint(EndPoint);
	const float L = D1 - D0;
	if (L <= 1.f)
	{
		return;
	}
	switch (Style.Mode)
	{
	case ETerSplineSegmentMode::Deform:
	{
		const int32 Pieces = FMath::Max(1, FMath::RoundToInt(L / Style.TargetPieceLength));
		const float Step = L / Pieces;
		const FVector Up(0, 0, Style.ZOffset);
		for (int32 k = 0; k < Pieces; ++k)
		{
			const float A = D0 + k * Step;
			const float B = D0 + (k + 1) * Step;
			const FVector PA = Spline->GetLocationAtDistanceAlongSpline(A, ESplineCoordinateSpace::Local) + Up;
			const FVector PB = Spline->GetLocationAtDistanceAlongSpline(B, ESplineCoordinateSpace::Local) + Up;
			// read the directions just inside the piece: at a Linear corner the point's own direction belongs to the next segment
			const float Eps = FMath::Min(1.f, Step * 0.01f);
			const FVector TA = Spline->GetDirectionAtDistanceAlongSpline(A + Eps, ESplineCoordinateSpace::Local) * Step;
			const FVector TB = Spline->GetDirectionAtDistanceAlongSpline(B - Eps, ESplineCoordinateSpace::Local) * Step;
			AddGeneratedSplineMesh(Style.Mesh, PA, TA, PB, TB, Style.CrossScale, Style.ForwardAxis, Style.Collision, Style.Material);
		}
		break;
	}
	case ETerSplineSegmentMode::Sag:
	{
		const int32 Next = (SegmentIndex + 1) % N;
		TArray<int32> IA, IB;
		TArray<FVector> From, To;
		FVector OriginA = FVector::ZeroVector;
		FVector OriginB = FVector::ZeroVector;
		GetNodeSockets(SegmentIndex, IA, From, &OriginA);
		GetNodeSockets(Next, IB, To, &OriginB);
		// between two actor nodes socket k joins socket k; otherwise (mesh nodes) the attach points pair in order as before
		TArray<TPair<FVector, FVector>> Wires;
		const bool bActors = HasSocketNode(SegmentIndex) && HasSocketNode(Next);
		// tagged sockets: FrontN of this pole joins BackN of the next
		for (int32 a = 0; bActors && a < IA.Num(); ++a)
		{
			if (IA[a] >= TerSpline::FrontTagBase && IA[a] < TerSpline::BackTagBase)
			{
				const int32 b = IB.Find(IA[a] - TerSpline::FrontTagBase + TerSpline::BackTagBase);
				if (b != INDEX_NONE)
				{
					Wires.Emplace(From[a], To[b]);
				}
			}
		}
		const bool bTagged = Wires.Num() > 0;
		// sockets left unnumbered (shared indices) pair by height instead: same level, same place on it
		const bool bByLevel = bActors && !bTagged && (TerSpline::HasDuplicateIndex(IA) || TerSpline::HasDuplicateIndex(IB));
		if (bByLevel)
		{
			TerSpline::PairSocketsByLevel(From, OriginA, To, OriginB, Wires);
		}
		for (int32 a = 0; bActors && !bTagged && !bByLevel && a < IA.Num(); ++a)
		{
			const int32 b = IB.Find(IA[a]);
			if (b != INDEX_NONE)
			{
				Wires.Emplace(From[a], To[b]);
			}
		}
		if (Wires.Num() == 0 && From.Num() > 0 && To.Num() > 0)
		{
			for (int32 k = 0; k < FMath::Max(From.Num(), To.Num()); ++k)
			{
				Wires.Emplace(From[FMath::Min(k, From.Num() - 1)], To[FMath::Min(k, To.Num() - 1)]);
			}
		}
		const bool bRandom = !SegmentOverrides.Contains(SegmentIndex) && CableVariants.ContainsByPredicate(&TerSpline::IsUsableCable);
		const bool bFallenA = IsNodeFallen(SegmentIndex);
		const bool bFallenB = IsNodeFallen(Next);
		for (int32 k = 0; k < Wires.Num(); ++k)
		{
			const FVector A = Wires[k].Key;
			const FVector B = Wires[k].Value;
			if (!bRandom)
			{
				AddSagLine(A, B, Style);
				continue;
			}
			FRandomStream Pick = PointStream(SegmentIndex, 100 + (bRandomCablePerWire ? k : 0));
			const int32 CableIndex = TerSpline::PickWeighted(CableVariants, Pick, &TerSpline::IsUsableCable);
			FTerCableVariant Cable = CableVariants[CableIndex];
			if (bUseSegmentSag)
			{
				Cable.SagRatioMin = Cable.SagRatioMax = Style.SagRatio;
				Cable.MinSag = Style.MinSag;
			}
			FRandomStream Wire = PointStream(SegmentIndex, 1000 + k);
			if (bFallenA && bFallenB)
			{
				continue;
			}
			const bool bBreak = bFallenA || bFallenB || Wire.FRand() < BrokenCableChance;
			// a snapped cable needs a variant that can break
			const int32 BreakPick = !bBreak ? INDEX_NONE : Cable.bCanBreak ? CableIndex : TerSpline::PickWeighted(CableVariants, Wire, &TerSpline::IsBreakableCable);
			if (!bBreak || BreakPick == INDEX_NONE)
			{
				AddCable(A, B, Cable, Wire);
				continue;
			}
			FTerCableVariant Broken = CableVariants[BreakPick];
			if (bUseSegmentSag)
			{
				Broken.SagRatioMin = Broken.SagRatioMax = Style.SagRatio;
				Broken.MinSag = Style.MinSag;
			}
			if (bFallenA || bFallenB)
			{
				AddBrokenLine(bFallenA ? B : A, bFallenA ? A : B, Broken, Wire);
			}
			else
			{
				AddBrokenLine(A, B, Broken, Wire);
				if (Wire.FRand() < BrokenBothSidesChance)
				{
					AddBrokenLine(B, A, Broken, Wire);
				}
			}
		}
		break;
	}
	case ETerSplineSegmentMode::Repeat:
	{
		const int32 Count = FMath::Max(1, FMath::RoundToInt(L / Style.Spacing));
		const float Step = L / Count;
		for (int32 k = 0; k < Count; ++k)
		{
			const float D = D0 + (k + 0.5f) * Step;
			FVector Dir = Spline->GetDirectionAtDistanceAlongSpline(D, ESplineCoordinateSpace::Local);
			Dir.Z = 0.0;
			const FRotator R = Dir.Normalize() ? FRotator(0.0, Dir.Rotation().Yaw, 0.0) : FRotator::ZeroRotator;
			const FVector P = Spline->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::Local) + FVector(0, 0, Style.ZOffset);
			AddGeneratedMesh(Style.Mesh, FTransform(R, P), Style.Collision, Style.Material);
		}
		break;
	}
	default:
		break;
	}
}

void ATerSplineActor::AddSagLine(FVector A, FVector B, const FTerSplineSegmentStyle& Style)
{
	if (!Style.Mesh)
	{
		return;
	}
	const FVector AB = B - A;
	const float Span = AB.Size();
	if (Span <= 1.f)
	{
		return;
	}
	// Parabola p(t) = A + AB t - 4 d t (1 - t) Z; its piecewise Hermite form is exact at the piece ends.
	const float Drop = FMath::Max(Style.MinSag, Style.SagRatio * Span);
	const int32 Pieces = FMath::Max(1, FMath::RoundToInt(Span / Style.TargetPieceLength));
	auto P = [&](float t) { return A + AB * t - FVector(0, 0, 4.f * Drop * t * (1.f - t)); };
	auto D = [&](float t) { return AB - FVector(0, 0, 4.f * Drop * (1.f - 2.f * t)); };
	for (int32 k = 0; k < Pieces; ++k)
	{
		const float t0 = float(k) / Pieces;
		const float t1 = float(k + 1) / Pieces;
		const float h = t1 - t0;
		AddGeneratedSplineMesh(Style.Mesh, P(t0), D(t0) * h, P(t1), D(t1) * h, Style.CrossScale, Style.ForwardAxis, Style.Collision, Style.Material);
	}
}

void ATerSplineActor::AddCable(FVector A, FVector B, const FTerCableVariant& Cable, FRandomStream& Stream)
{
	const float Ratio = Stream.FRandRange(Cable.SagRatioMin, FMath::Max(Cable.SagRatioMin, Cable.SagRatioMax));
	if (Cable.Kind == ETerCableKind::SplineMesh)
	{
		FTerSplineSegmentStyle Style;
		Style.Mode = ETerSplineSegmentMode::Sag;
		Style.Mesh = Cable.Mesh;
		Style.Material = Cable.Material;
		Style.CrossScale = Cable.CrossScale;
		Style.ForwardAxis = Cable.ForwardAxis;
		Style.TargetPieceLength = Cable.TargetPieceLength;
		Style.SagRatio = Ratio;
		Style.MinSag = Cable.MinSag;
		Style.Collision = ECollisionEnabled::NoCollision;
		AddSagLine(A, B, Style);
		return;
	}
	const float Span = (B - A).Size();
	if (Span <= 1.f)
	{
		return;
	}
	const float Drop = FMath::Max(Cable.MinSag, Ratio * Span);
	UCableComponent* C = NewObject<UCableComponent>(this, NAME_None, RF_Transactional);
	C->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	BlueprintCreatedComponents.AddUnique(C);  // saved with the actor: cooked levels do not rerun construction
	C->ComponentTags.Add(TerSpline::GeneratedTag);
	C->SetupAttachment(Spline);
	C->SetRelativeLocation(A);
	C->bAttachEnd = true;
	C->EndLocation = B - A;
	C->CableLength = Span * (1.f + 8.f / 3.f * FMath::Square(Drop / Span));  // arc length of a parabola with that drop
	C->NumSegments = FMath::Clamp(FMath::RoundToInt(Span / 50.f), 4, 40);
	C->CableWidth = Cable.CableWidth;
	C->bEnableCollision = false;
	if (Cable.Material)
	{
		C->SetMaterial(0, Cable.Material);
	}
	C->RegisterComponent();
}

void ATerSplineActor::AddBrokenLine(FVector Anchor, FVector Toward, const FTerCableVariant& Cable, FRandomStream& Stream)
{
	const FVector Span = Toward - Anchor;
	const float SpanLength = Span.Size();
	if (SpanLength < 10.f)
	{
		return;
	}
	// What is left on the socket: the arc of the hanging span up to the break.
	const float T = Stream.FRandRange(BrokenAt.X, FMath::Max(BrokenAt.X, BrokenAt.Y));
	const float Sag = FMath::Max(Cable.MinSag, 0.5f * (Cable.SagRatioMin + Cable.SagRatioMax) * SpanLength);
	const float RopeLength = SpanLength * T * (1.f + 8.f / 3.f * FMath::Square(Sag / SpanLength));

	if (Cable.Kind == ETerCableKind::CableComponent)
	{
		// free end: the engine's rope solver drops it and lets it rest on the ground
		UTerBrokenCableComponent* C = NewObject<UTerBrokenCableComponent>(this, NAME_None, RF_Transactional);
		C->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		BlueprintCreatedComponents.AddUnique(C);  // saved with the actor: cooked levels do not rerun construction
		C->ComponentTags.Add(TerSpline::GeneratedTag);
		C->SetupAttachment(Spline);
		C->SetRelativeLocation(Anchor);
		C->bAttachEnd = false;
		C->CableLength = RopeLength;
		C->NumSegments = FMath::Clamp(FMath::RoundToInt(RopeLength / 50.f), 4, 40);
		C->CableWidth = Cable.CableWidth;
		C->bEnableCollision = true;
		C->GroundProbeEnd = Span * T;
		if (Cable.Material)
		{
			C->SetMaterial(0, Cable.Material);
		}
		C->RegisterComponent();
		AddBrokenCableSpark(C, FTransform::Identity, TerSpline::CableEndSocket);
		return;
	}
	if (!Cable.Mesh)
	{
		return;
	}

	// Rope simulation (Verlet): particles start where the span hung, the socket end is pinned, the rest falls under
	// gravity, keeps its length and rests on the ground. The settled shape is laid as static spline meshes.
	const int32 N = FMath::Clamp(FMath::RoundToInt(RopeLength / 40.f) + 1, 8, 64);
	const float Seg = RopeLength / (N - 1);
	TArray<FVector> P, Prev;
	TArray<float> Ground;
	P.SetNum(N);
	Prev.SetNum(N);
	Ground.Init(-UE_BIG_NUMBER, N);
	const FVector Side = FVector::CrossProduct(Span.GetSafeNormal(), FVector::UpVector).GetSafeNormal();
	const float Nudge = Stream.FRandRange(-1.f, 1.f);
	for (int32 i = 0; i < N; ++i)
	{
		const float u = T * i / (N - 1);
		P[i] = Anchor + Span * u - FVector(0, 0, 4.f * Sag * u * (1.f - u));
		// a little sideways start velocity, so it does not land on a perfect line
		Prev[i] = P[i] - Side * (Nudge * 1.5f * i / N);
	}
	const TArray<FVector> InitialShape = P;

	UWorld* World = GetWorld();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerSplineRope), true, this);
	for (const TObjectPtr<UChildActorComponent>& C : NodeActors)
	{
		if (IsValid(C) && C->GetChildActor())
		{
			Params.AddIgnoredActor(C->GetChildActor());
		}
	}
	const FTransform& Mine = GetActorTransform();
	const bool bInteractive = TerSpline::IsInteractiveEdit();
	bool bGroundReady = !bInteractive;
	auto GroundAt = [&](const FVector& Local) -> float
	{
		FVector ImpactPoint;
		const FVector W = Mine.TransformPosition(Local);
		if (TerSpline::TraceBrokenCableGround(this, World, W, Params, ImpactPoint))
		{
			return Mine.InverseTransformPosition(ImpactPoint).Z;
		}
		PendingBrokenLineGroundProbes.AddUnique(Local);
		bGroundReady = false;
		return -UE_BIG_NUMBER;
	};
	if (!bInteractive)
	{
		for (const int32 Index : {0, N / 2, N - 1})
		{
			GroundAt(P[Index]);
		}
	}

	// half the mesh's thickness keeps it above the ground
	const FVector Ext = Cable.Mesh->GetBounds().BoxExtent;
	const float Thick = Cable.ForwardAxis == ESplineMeshAxis::X ? FMath::Max(Ext.Y, Ext.Z) : Cable.ForwardAxis == ESplineMeshAxis::Y ? FMath::Max(Ext.X, Ext.Z) : FMath::Max(Ext.X, Ext.Y);
	const float Radius = FMath::Max(0.5f, Thick * Cable.CrossScale.X) + 0.5f;
	const float Gravity = 6.f;      // cm per step^2: only the settled shape matters, not the timing
	const float Damping = 0.97f;
	// Same inputs (line placement, socket, picks, mesh) settle to the same shape: reuse it instead of simulating again.
	// While dragging, an unsimulated hanging arc stands in; the release rebuild simulates and caches.
	uint32 CacheKey = HashCombine(GetTypeHash(this), GetTypeHash(Mine.GetLocation().GridSnap(1.0)));
	CacheKey = HashCombine(CacheKey, GetTypeHash((Mine.GetRotation().Euler() * 10.0).GridSnap(1.0)));
	CacheKey = HashCombine(CacheKey, GetTypeHash(Anchor.GridSnap(1.0)));
	CacheKey = HashCombine(CacheKey, GetTypeHash(Toward.GridSnap(1.0)));
	CacheKey = HashCombine(CacheKey, GetTypeHash(FMath::RoundToInt(RopeLength)));
	CacheKey = HashCombine(CacheKey, GetTypeHash(FMath::RoundToInt(Nudge * 1000.f)));
	CacheKey = HashCombine(CacheKey, GetTypeHash(Cable.Mesh.Get()));
	CacheKey = HashCombine(CacheKey, GetTypeHash(FMath::RoundToInt(Radius * 10.f)));
	TMap<uint32, TArray<FVector>>& Cache = TerSpline::BrokenLineCache();
	const TArray<FVector>* Cached = Cache.Find(CacheKey);
	const bool bValidCache = Cached && Cached->Num() == N;
	const bool bSimulate = bGroundReady && !bValidCache;
	if (bGroundReady && bValidCache)
	{
		P = *Cached;
	}
	for (int32 Step = 0; bSimulate && bGroundReady && Step < 260; ++Step)
	{
		if (Step % 20 == 0)
		{
			for (int32 i = 1; i < N; ++i)
			{
				Ground[i] = GroundAt(P[i]);
			}
			if (!bGroundReady)
			{
				break;
			}
		}
		for (int32 i = 1; i < N; ++i)
		{
			const FVector V = (P[i] - Prev[i]) * Damping;
			Prev[i] = P[i];
			P[i] += V + FVector(0, 0, -Gravity);
		}
		for (int32 Iter = 0; Iter < 8; ++Iter)
		{
			P[0] = Anchor;
			for (int32 i = 0; i + 1 < N; ++i)
			{
				const FVector D = P[i + 1] - P[i];
				const float Len = D.Size();
				if (Len < KINDA_SMALL_NUMBER)
				{
					continue;
				}
				const FVector Fix = D * ((Len - Seg) / Len);
				if (i == 0)
				{
					P[1] -= Fix;
				}
				else
				{
					P[i] += Fix * 0.5f;
					P[i + 1] -= Fix * 0.5f;
				}
			}
			// a little bending stiffness: no folds sharper than ~70 degrees
			for (int32 i = 1; i + 2 < N; ++i)
			{
				const FVector D = P[i + 2] - P[i];
				const float Len = D.Size();
				const float MinLen = Seg * 1.15f;
				if (Len < MinLen && Len > KINDA_SMALL_NUMBER)
				{
					const FVector Fix = D * ((Len - MinLen) / Len * 0.25f);
					P[i] += Fix;
					P[i + 2] -= Fix;
				}
			}
			for (int32 i = 1; i < N; ++i)
			{
				P[i].Z = FMath::Max(P[i].Z, Ground[i] + Radius);
			}
		}
		// friction: what touches the ground stops sliding
		for (int32 i = 1; i < N; ++i)
		{
			if (P[i].Z <= Ground[i] + Radius + 0.5f)
			{
				Prev[i].X = FMath::Lerp(Prev[i].X, P[i].X, 0.7f);
				Prev[i].Y = FMath::Lerp(Prev[i].Y, P[i].Y, 0.7f);
			}
		}
	}

	// Lay it: every Stride-th particle, Catmull-Rom tangents so a few pieces still follow the curve.
	// pieces of at most 1.5 m: one long piece cannot follow the bend where the rope meets the ground
	const int32 Stride = FMath::Clamp(FMath::RoundToInt(FMath::Min(Cable.TargetPieceLength, 150.f) / Seg), 1, N - 1);
	auto Tangent = [&](int32 i) { return (P[FMath::Min(i + 1, N - 1)] - P[FMath::Max(i - 1, 0)]) / float(FMath::Min(i + 1, N - 1) - FMath::Max(i - 1, 0)); };
	struct FCablePiece
	{
		FVector Start;
		FVector StartTangent;
		FVector End;
		FVector EndTangent;
	};
	TArray<FCablePiece, TInlineAllocator<32>> Pieces;
	if (bGroundReady)
	{
		for (int32 Index = 1; Index < N && bGroundReady; ++Index)
		{
			P[Index].Z = FMath::Max(P[Index].Z, GroundAt(P[Index]) + Radius);
		}
	}
	auto AddGroundFittedPiece = [&](auto&& FitPiece, FCablePiece Piece, int32 Depth) -> void
	{
		const double Length = FMath::Max3(FVector::Distance(Piece.Start, Piece.End), Piece.StartTangent.Size(), Piece.EndTangent.Size());
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Length / TerSpline::CableClearanceSampleSpacing), 2, 64);
		double Lift = 0.0;
		for (int32 Step = 1; Step < Steps && bGroundReady; ++Step)
		{
			const double Alpha = double(Step) / Steps;
			const FVector Sample = FMath::CubicInterp(Piece.Start, Piece.StartTangent, Piece.End, Piece.EndTangent, Alpha);
			const double Deficit = GroundAt(Sample) + Radius - Sample.Z;
			if (Deficit > 0.1)
			{
				Lift = FMath::Max(Lift, (Deficit + 0.35) / (4.0 * Alpha * (1.0 - Alpha)));
			}
		}
		if (!bGroundReady)
		{
			return;
		}
		if (Lift > FMath::Clamp(Length * 0.1, 4.0, 25.0) && Depth < 3 && Length > 12.5)
		{
			FVector Midpoint = FMath::CubicInterp(Piece.Start, Piece.StartTangent, Piece.End, Piece.EndTangent, 0.5);
			const FVector MidTangent = FMath::CubicInterpDerivative(Piece.Start, Piece.StartTangent, Piece.End, Piece.EndTangent, 0.5) * 0.5;
			Midpoint.Z = FMath::Max(Midpoint.Z, GroundAt(Midpoint) + Radius);
			if (bGroundReady)
			{
				FitPiece(FitPiece, {Piece.Start, Piece.StartTangent * 0.5, Midpoint, MidTangent}, Depth + 1);
				FitPiece(FitPiece, {Midpoint, MidTangent, Piece.End, Piece.EndTangent * 0.5}, Depth + 1);
			}
			return;
		}
		// These Hermite tangent changes add 4 * Lift * Alpha * (1 - Alpha) in Z, preserving both endpoints and XY.
		Piece.StartTangent.Z += 4.0 * Lift;
		Piece.EndTangent.Z -= 4.0 * Lift;
		Pieces.Add(Piece);
	};
	for (int32 A = 0; A < N - 1 && bGroundReady; A += Stride)
	{
		const int32 B = FMath::Min(A + Stride, N - 1);
		AddGroundFittedPiece(AddGroundFittedPiece, {P[A], Tangent(A) * (B - A), P[B], Tangent(B) * (B - A)}, 0);
	}
	if (bGroundReady && bSimulate)
	{
		if (Cache.Num() > 512)
		{
			Cache.Reset();  // bounded: stale entries from old placements are not worth tracking one by one
		}
		Cache.Add(CacheKey, P);
	}
	if (!bGroundReady)
	{
		if (!bInteractive)
		{
			Cache.Remove(CacheKey);
		}
		P = InitialShape;
		Pieces.Reset();
		for (int32 A = 0; A < N - 1; A += Stride)
		{
			const int32 B = FMath::Min(A + Stride, N - 1);
			Pieces.Add({P[A], Tangent(A) * (B - A), P[B], Tangent(B) * (B - A)});
		}
	}
	for (const FCablePiece& Piece : Pieces)
	{
		AddGeneratedSplineMesh(Cable.Mesh, Piece.Start, Piece.StartTangent, Piece.End, Piece.EndTangent,
			Cable.CrossScale, Cable.ForwardAxis, ECollisionEnabled::NoCollision, Cable.Material);
	}
}

void ATerSplineActor::AddBrokenCableSpark(USceneComponent* Parent, const FTransform& RelativeTransform, FName SocketName)
{
	if (!BrokenCableSparks)
	{
		return;
	}
	UNiagaraComponent* Spark = TerSpline::TakeFromPool(this, &TerSpline::FBuildPool::CableSparks);
	const bool bNew = !Spark;
	if (bNew)
	{
		Spark = TerSpline::NewGenerated<UNiagaraComponent>(this, Parent);
		Spark->SetupAttachment(Parent, SocketName);
		Spark->SetAutoActivate(false);
		Spark->SetAutoDestroy(false);
	}
	else if (Spark->GetAttachParent() != Parent || Spark->GetAttachSocketName() != SocketName)
	{
		Spark->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform, SocketName);
	}
	Spark->SetRelativeTransform(RelativeTransform);
	if (Spark->GetAsset() != BrokenCableSparks)
	{
		Spark->SetAsset(BrokenCableSparks);
	}
	if (bNew)
	{
		Spark->RegisterComponent();
		if (GetWorld() && !GetWorld()->IsGameWorld())
		{
			Spark->Activate(true);
		}
	}
	BrokenCableSparkComponents.Add(Spark);
}

void ATerSplineActor::UpdateBrokenLineGroundTimer()
{
	FTimerManager& Timers = GetWorldTimerManager();
	if (PendingBrokenLineGroundProbes.IsEmpty())
	{
		Timers.ClearTimer(BrokenLineGroundTimer);
	}
	else if (!Timers.IsTimerActive(BrokenLineGroundTimer))
	{
		Timers.SetTimer(BrokenLineGroundTimer, this, &ThisClass::RetryBrokenLinesWhenGroundIsReady,
			TerSpline::CableGroundRetryInterval, true);
	}
}

void ATerSplineActor::RetryBrokenLinesWhenGroundIsReady()
{
	const FTransform& Transform = GetActorTransform();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(TerSplineRope), true, this);
	for (const FVector& Local : PendingBrokenLineGroundProbes)
	{
		FVector Impact;
		if (!TerSpline::TraceBrokenCableGround(this, GetWorld(), Transform.TransformPosition(Local), Params, Impact))
		{
			return;
		}
	}
	Rebuild();
}

void ATerSplineActor::UpdateBrokenCableSparkTimer()
{
	// Older maps can still contain saved effects at fixed spline endpoints until they are rebuilt.
	BrokenCableSparkComponents.RemoveAll([](const UNiagaraComponent* Spark)
	{
		return !IsValid(Spark) || !Cast<UTerBrokenCableComponent>(Spark->GetAttachParent());
	});
	FTimerManager& Timers = GetWorldTimerManager();
	if (BrokenCableSparkComponents.IsEmpty() || GetNetMode() == NM_DedicatedServer)
	{
		Timers.ClearTimer(BrokenCableSparkTimer);
	}
	else if (!Timers.IsTimerActive(BrokenCableSparkTimer))
	{
		const FRandomStream Stagger(GetUniqueID());
		Timers.SetTimer(BrokenCableSparkTimer, this, &ThisClass::PlayNearbyBrokenCableSparks,
			TerSpline::CableSparkInterval, true, Stagger.FRandRange(0.15f, TerSpline::CableSparkInterval));
	}
}

void ATerSplineActor::PlayNearbyBrokenCableSparks()
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller)
	{
		return;
	}
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	for (UNiagaraComponent* Spark : BrokenCableSparkComponents)
	{
		if (IsValid(Spark) && !Spark->IsActive())
		{
			const UTerBrokenCableComponent* Cable = Cast<UTerBrokenCableComponent>(Spark->GetAttachParent());
			if (!Cable || Cable->IsWaitingForGround())
			{
				continue;
			}
			Spark->UpdateComponentToWorld();
			if (FVector::DistSquared(ViewLocation, Spark->GetComponentLocation()) <= FMath::Square(TerSpline::CableSparkRange))
			{
				Spark->Activate(true);
			}
		}
	}
}

UStaticMeshComponent* ATerSplineActor::AddGeneratedMesh(UStaticMesh* Mesh, const FTransform& RelativeTransform, ECollisionEnabled::Type Collision, UMaterialInterface* Material)
{
	if (!Mesh)
	{
		return nullptr;
	}
	// Reused components keep whatever already matches; only what differs is set (each setter dirties render or physics state).
	UStaticMeshComponent* C = TerSpline::TakeFromPool(this, &TerSpline::FBuildPool::StaticMeshes);
	if (C && C->GetStaticMesh() != Mesh && !TerSpline::CanChangeMesh(C))
	{
		// A cell streamed in during play rebuilds after BeginPlay; a piece whose mesh differs is replaced, not reused.
		RemoveInstanceComponent(C);
		C->DestroyComponent();
		C = nullptr;
	}
	const bool bNew = !C;
	if (bNew)
	{
		C = TerSpline::NewGenerated<UStaticMeshComponent>(this, Spline);
	}
	else if (C->GetAttachParent() != Spline)
	{
		C->AttachToComponent(Spline, FAttachmentTransformRules::KeepRelativeTransform);
	}
	if (C->GetStaticMesh() != Mesh)
	{
		C->SetStaticMesh(Mesh);
	}
	if (!C->GetRelativeTransform().Equals(RelativeTransform, 0.01))
	{
		C->SetRelativeTransform(RelativeTransform);
	}
	if (C->GetCollisionEnabled() != Collision)
	{
		C->SetCollisionEnabled(Collision);
	}
	TerSpline::ApplyMaterial(C, Material);
	// Blueprint builds may hide what they add (BP_Fence_Spline's collision boxes); a reused component starts visible again.
	if (!C->IsVisible())
	{
		C->SetVisibility(true);
	}
	if (bNew)
	{
		C->RegisterComponent();
	}
	return C;
}

USplineMeshComponent* ATerSplineActor::AddGeneratedSplineMesh(UStaticMesh* Mesh, FVector StartPos, FVector StartTangent, FVector EndPos, FVector EndTangent,
	FVector2D Scale, ESplineMeshAxis::Type Axis, ECollisionEnabled::Type Collision, UMaterialInterface* Material)
{
	if (!Mesh)
	{
		return nullptr;
	}
	USplineMeshComponent* C = TerSpline::TakeFromPool(this, &TerSpline::FBuildPool::SplineMeshes);
	if (C && C->GetStaticMesh() != Mesh && !TerSpline::CanChangeMesh(C))
	{
		RemoveInstanceComponent(C);
		C->DestroyComponent();
		C = nullptr;
	}
	const bool bNew = !C;
	if (bNew)
	{
		C = TerSpline::NewGenerated<USplineMeshComponent>(this, Spline);
	}
	else if (C->GetAttachParent() != Spline)
	{
		C->AttachToComponent(Spline, FAttachmentTransformRules::KeepRelativeTransform);
	}
	bool bShapeChanged = bNew;
	if (C->GetStaticMesh() != Mesh)
	{
		C->SetStaticMesh(Mesh);
		bShapeChanged = true;
	}
	if (C->GetForwardAxis() != Axis)
	{
		C->SetForwardAxis(Axis, false);
		bShapeChanged = true;
	}
	constexpr double Tolerance = 0.01;
	if (bNew || !C->GetStartPosition().Equals(StartPos, Tolerance) || !C->GetEndPosition().Equals(EndPos, Tolerance)
		|| !C->GetStartTangent().Equals(StartTangent, Tolerance) || !C->GetEndTangent().Equals(EndTangent, Tolerance))
	{
		C->SetStartAndEnd(StartPos, StartTangent, EndPos, EndTangent, false);
		bShapeChanged = true;
	}
	if (bNew || !C->GetStartScale().Equals(Scale, 0.0001) || !C->GetEndScale().Equals(Scale, 0.0001))
	{
		C->SetStartScale(Scale, false);
		C->SetEndScale(Scale, false);
		bShapeChanged = true;
	}
	if (C->GetCollisionEnabled() != Collision)
	{
		C->SetCollisionEnabled(Collision);
	}
	if (Collision == ECollisionEnabled::NoCollision)
	{
		// otherwise every spline mesh duplicates and cooks the mesh's collision (~8 ms for a cable) on each rebuild,
		// i.e. on every Details edit of the actor
		C->SetbNeverNeedsCookedCollisionData(true);
		C->SetCanEverAffectNavigation(false);
	}
	TerSpline::ApplyMaterial(C, Material);
	if (!C->IsVisible())
	{
		C->SetVisibility(true);
	}
	if (bNew)
	{
		C->RegisterComponent();
	}
	else if (bShapeChanged)
	{
		C->UpdateMesh();
	}
	return C;
}
