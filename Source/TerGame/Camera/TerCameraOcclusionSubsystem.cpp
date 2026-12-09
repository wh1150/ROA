#include "Camera/TerCameraOcclusionSubsystem.h"

#include "Algo/Sort.h"
#include "Camera/TerCameraOcclusionSettings.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/ArrayView.h"
#include "CoreGlobals.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Math/Box.h"
#include "Misc/ScopeExit.h"
#include "Stats/Stats.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCameraOcclusionSubsystem)

DECLARE_STATS_GROUP(TEXT("Ter Camera Occlusion"), STATGROUP_TerCameraOcclusion, STATCAT_Advanced);
DECLARE_DWORD_COUNTER_STAT(TEXT("Registered Candidates"), STAT_TerCameraOcclusionCandidates, STATGROUP_TerCameraOcclusion);
DECLARE_DWORD_COUNTER_STAT(TEXT("Tracked Hidden Meshes"), STAT_TerCameraOcclusionHidden, STATGROUP_TerCameraOcclusion);

namespace TerCameraOcclusionSubsystemPrivate
{
	bool IsPawnOrOwnedByPawn(const AActor* Actor)
	{
		for (const AActor* Owner = Actor; Owner; Owner = Owner->GetOwner())
		{
			if (Owner->IsA<APawn>())
			{
				return true;
			}
		}
		return false;
	}

	bool HasExcludeTag(const AActor& Owner, const UStaticMeshComponent& Mesh, FName ExcludeTag)
	{
		return !ExcludeTag.IsNone() && (Owner.ActorHasTag(ExcludeTag) || Mesh.ComponentHasTag(ExcludeTag));
	}

	bool IsEligible(const UStaticMeshComponent& Mesh, FName ExcludeTag)
	{
		const AActor* Owner = Mesh.GetOwner();
		if (!IsValid(Owner) || Owner->IsHidden() || !Mesh.IsRegistered() || !Mesh.IsVisible() || !Mesh.GetStaticMesh())
		{
			return false;
		}

		if (HasExcludeTag(*Owner, Mesh, ExcludeTag))
		{
			return false;
		}

		for (const AActor* Actor = Owner; Actor; Actor = Actor->GetAttachParentActor())
		{
			if (IsPawnOrOwnedByPawn(Actor))
			{
				return false;
			}
		}

		// Inspect component attachment as well as ownership: a mesh can attach independently of its actor root.
		const AActor* LastAttachmentOwner = Owner;
		for (const USceneComponent* Attached = Mesh.GetAttachParent(); Attached; Attached = Attached->GetAttachParent())
		{
			const AActor* AttachmentOwner = Attached->GetOwner();
			if (AttachmentOwner != LastAttachmentOwner && IsPawnOrOwnedByPawn(AttachmentOwner))
			{
				return false;
			}
			LastAttachmentOwner = AttachmentOwner;
		}

		return true;
	}

	bool IsSegmentWithinBoxDistance(const FVector& Start, const FVector& End, const FBox& Box, double RadiusSquared)
	{
		if (Box.ComputeSquaredDistanceToPoint(Start) <= RadiusSquared
			|| Box.ComputeSquaredDistanceToPoint(End) <= RadiusSquared)
		{
			return true;
		}

		// Distance squared is quadratic between crossings of the box's six face planes.
		const FVector Direction = End - Start;
		double Breakpoints[8] = {0.0, 1.0};
		int32 NumBreakpoints = 2;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (Direction[Axis] == 0.0)
			{
				continue;
			}

			const double MinPlaneTime = (Box.Min[Axis] - Start[Axis]) / Direction[Axis];
			const double MaxPlaneTime = (Box.Max[Axis] - Start[Axis]) / Direction[Axis];
			if (MinPlaneTime > 0.0 && MinPlaneTime < 1.0)
			{
				Breakpoints[NumBreakpoints] = MinPlaneTime;
				++NumBreakpoints;
			}
			if (MaxPlaneTime > 0.0 && MaxPlaneTime < 1.0)
			{
				Breakpoints[NumBreakpoints] = MaxPlaneTime;
				++NumBreakpoints;
			}
		}
		Algo::Sort(MakeArrayView(Breakpoints, NumBreakpoints));

		for (int32 Index = 1; Index < NumBreakpoints; ++Index)
		{
			const double Begin = Breakpoints[Index - 1];
			const double Finish = Breakpoints[Index];
			const double Middle = (Begin + Finish) * 0.5;
			const FVector Sample = Start + Direction * Middle;
			const FVector Outside = Sample - Box.GetClosestPointTo(Sample);
			FVector OutsideDirection = Direction;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				if (Outside[Axis] == 0.0)
				{
					OutsideDirection[Axis] = 0.0;
				}
			}

			double ClosestTime = Middle;
			const double SpeedSquared = OutsideDirection.SizeSquared();
			if (SpeedSquared > 0.0)
			{
				const double Offset = FVector::DotProduct(Outside, OutsideDirection) / SpeedSquared;
				ClosestTime = FMath::Clamp(Middle - Offset, Begin, Finish);
			}
			if (Box.ComputeSquaredDistanceToPoint(Start + Direction * ClosestTime) <= RadiusSquared)
			{
				return true;
			}
		}

		return false;
	}

	bool IsWithinRadius(const UStaticMeshComponent& Mesh, const FVector& Start, const FVector& End,
		const FBox& SegmentBounds, double RadiusSquared)
	{
		if (Mesh.Bounds.GetBox().ComputeSquaredDistanceToBox(SegmentBounds) > RadiusSquared)
		{
			return false;
		}

		// Virtual CalcBounds includes the whole instance set for ISM/HISM.
		const FBoxSphereBounds LocalBounds = Mesh.CalcBounds(FTransform::Identity);
		const FTransform& Transform = Mesh.GetComponentTransform();
		const FVector Scale = Transform.GetScale3D();
		const FBox ScaledBounds = FBox::BuildAABB(LocalBounds.Origin * Scale, LocalBounds.BoxExtent * Scale.GetAbs());

		// Undo only translation and rotation to keep the query in world centimeters.
		const FQuat Rotation = Transform.GetRotation();
		const FVector Origin = Transform.GetLocation();
		const FVector LocalStart = Rotation.UnrotateVector(Start - Origin);
		const FVector LocalEnd = Rotation.UnrotateVector(End - Origin);
		if (ScaledBounds.IsInsideOrOn(LocalStart) && ScaledBounds.IsInsideOrOn(LocalEnd))
		{
			return false;
		}

		return IsSegmentWithinBoxDistance(LocalStart, LocalEnd, ScaledBounds, RadiusSquared);
	}
}

bool UTerCameraOcclusionSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

void UTerCameraOcclusionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::HandleLevelAdded);
	FWorldDelegates::PreLevelRemovedFromWorld.AddUObject(this, &ThisClass::HandleLevelRemoving);
	FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &ThisClass::HandleWorldTearDown);
}

void UTerCameraOcclusionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.IsNetMode(NM_DedicatedServer))
	{
		return;
	}

	for (ULevel* Level : InWorld.GetLevels())
	{
		if (Level && Level->bIsVisible)
		{
			RegisterLevel(*Level);
		}
	}
}

void UTerCameraOcclusionSubsystem::Deinitialize()
{
	FWorldDelegates::LevelAddedToWorld.RemoveAll(this);
	FWorldDelegates::PreLevelRemovedFromWorld.RemoveAll(this);
	FWorldDelegates::OnWorldBeginTearDown.RemoveAll(this);
	ClearLevels();

	Super::Deinitialize();
}

void UTerCameraOcclusionSubsystem::HandleLevelAdded(ULevel* Level, UWorld* World)
{
	if (Level && World == GetWorld() && HasCalledBeginPlay()
		&& !World->bIsTearingDown && !World->IsNetMode(NM_DedicatedServer))
	{
		RegisterLevel(*Level);
	}
}

void UTerCameraOcclusionSubsystem::RegisterLevel(ULevel& Level)
{
	using namespace TerCameraOcclusionSubsystemPrivate;

	const TWeakObjectPtr<ULevel> LevelKey(&Level);
	if (LevelCandidates.Contains(LevelKey))
	{
		return;
	}

	const FName ExcludeTag = GetDefault<UTerCameraOcclusionSettings>()->ExcludeTag;
	TArray<TWeakObjectPtr<UStaticMeshComponent>>& Candidates = LevelCandidates.Add(LevelKey);
	for (AActor* Actor : Level.Actors)
	{
		if (!IsValid(Actor) || Actor->IsA<APawn>())
		{
			continue;
		}

		const TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (IsValid(Mesh) && !HasExcludeTag(*Actor, *Mesh, ExcludeTag))
			{
				Candidates.Add(Mesh);
			}
		}
	}

	CandidateCount += Candidates.Num();
}

void UTerCameraOcclusionSubsystem::HandleLevelRemoving(ULevel* Level, UWorld* World)
{
	if (World != GetWorld())
	{
		return;
	}

	// LoadMap signals removal of the entire world with a null level.
	if (!Level)
	{
		ClearLevels();
		return;
	}

	const TWeakObjectPtr<ULevel> LevelKey(Level);
	const TArray<TWeakObjectPtr<UStaticMeshComponent>>* Candidates = LevelCandidates.Find(LevelKey);
	if (!Candidates)
	{
		return;
	}

	for (const TWeakObjectPtr<UStaticMeshComponent>& Mesh : *Candidates)
	{
		if (const FHiddenMesh* Saved = HiddenMeshes.Find(Mesh))
		{
			RestoreMesh(Mesh, *Saved);
			HiddenMeshes.Remove(Mesh);
		}
	}

	CandidateCount -= Candidates->Num();
	LevelCandidates.Remove(LevelKey);
	StopWatchingIfRestored();
}

void UTerCameraOcclusionSubsystem::HandleWorldTearDown(UWorld* World)
{
	if (World == GetWorld())
	{
		ClearLevels();
	}
}

void UTerCameraOcclusionSubsystem::ClearLevels()
{
	RestoreAll();
	LevelCandidates.Reset();
	CandidateCount = 0;
}

void UTerCameraOcclusionSubsystem::HandleWorldTickEnd(UWorld* World, ELevelTick, float)
{
	if (World == GetWorld() && LastUpdateFrame != GFrameCounter)
	{
		RestoreAll();
	}
}

void UTerCameraOcclusionSubsystem::StopWatchingIfRestored()
{
	if (HiddenMeshes.IsEmpty() && WorldTickEndHandle.IsValid())
	{
		FWorldDelegates::OnWorldTickEnd.Remove(WorldTickEndHandle);
		WorldTickEndHandle.Reset();
	}
}

void UTerCameraOcclusionSubsystem::RestoreAll()
{
	if (HiddenMeshes.IsEmpty())
	{
		return;
	}

	for (const TPair<TWeakObjectPtr<UStaticMeshComponent>, FHiddenMesh>& Entry : HiddenMeshes)
	{
		RestoreMesh(Entry.Key, Entry.Value);
	}

	HiddenMeshes.Reset();
	StopWatchingIfRestored();
}

void UTerCameraOcclusionSubsystem::RestoreMesh(const TWeakObjectPtr<UStaticMeshComponent>& Mesh, const FHiddenMesh& Saved)
{
	UStaticMeshComponent* Component = Mesh.Get();
	if (!Component || Component->bRenderInMainPass)
	{
		return;
	}

	if (Saved.bRenderInMainPass)
	{
		Component->SetRenderInMainPass(true);
	}
	if (Component->bRenderInDepthPass != Saved.bRenderInDepthPass)
	{
		Component->SetRenderInDepthPass(Saved.bRenderInDepthPass);
	}
}

void UTerCameraOcclusionSubsystem::Update(const FVector& CameraLocation, const FVector& PivotLocation,
	bool bActive, float /*DeltaTime*/)
{
	using namespace TerCameraOcclusionSubsystemPrivate;

	ON_SCOPE_EXIT
	{
		SET_DWORD_STAT(STAT_TerCameraOcclusionCandidates, CandidateCount);
		SET_DWORD_STAT(STAT_TerCameraOcclusionHidden, HiddenMeshes.Num());
	};

	const UWorld* World = GetWorld();
	if (!bActive || World->bIsTearingDown)
	{
		RestoreAll();
		return;
	}

	LastUpdateFrame = GFrameCounter;
	const UTerCameraOcclusionSettings& Settings = *GetDefault<UTerCameraOcclusionSettings>();
	const double DetectRadius = FMath::Max(0.0f, Settings.DetectRadius);
	const double RestoreRadius = DetectRadius + FMath::Max(0.0f, Settings.RestoreHysteresis);
	const double PivotMargin = FMath::Max(0.0f, Settings.PivotEndMargin);
	const FVector CameraToPivot = PivotLocation - CameraLocation;
	const double DistanceToPivot = CameraToPivot.Size();
	const bool bHasSegment = DistanceToPivot > FMath::Max(PivotMargin, UE_DOUBLE_SMALL_NUMBER);
	FVector SegmentEnd = CameraLocation;
	if (bHasSegment)
	{
		SegmentEnd = PivotLocation - CameraToPivot * (PivotMargin / DistanceToPivot);
	}
	const FBox SegmentBounds(CameraLocation.ComponentMin(SegmentEnd), CameraLocation.ComponentMax(SegmentEnd));

	// Use elapsed real time so camera effects keep their timing during gameplay time dilation.
	const double Now = World->GetRealTimeSeconds();
	const double RestoreRadiusSquared = FMath::Square(RestoreRadius);
	for (auto It = HiddenMeshes.CreateIterator(); It; ++It)
	{
		const UStaticMeshComponent* Mesh = It.Key().Get();
		const bool bEligible = Mesh && IsEligible(*Mesh, Settings.ExcludeTag);
		const bool bTimeElapsed = Now >= It.Value().RestoreAfter;
		if (bEligible && (!bTimeElapsed || (bHasSegment
			&& IsWithinRadius(*Mesh, CameraLocation, SegmentEnd, SegmentBounds, RestoreRadiusSquared))))
		{
			continue;
		}

		RestoreMesh(It.Key(), It.Value());
		It.RemoveCurrent();
	}

	if (!bHasSegment)
	{
		StopWatchingIfRestored();
		return;
	}

	const double DetectRadiusSquared = FMath::Square(DetectRadius);
	const double RestoreAfter = Now + FMath::Max(0.0f, Settings.MinHiddenTime);
	for (auto& Level : LevelCandidates)
	{
		TArray<TWeakObjectPtr<UStaticMeshComponent>>& Candidates = Level.Value;
		for (int32 Index = Candidates.Num() - 1; Index >= 0; --Index)
		{
			const TWeakObjectPtr<UStaticMeshComponent>& WeakMesh = Candidates[Index];
			UStaticMeshComponent* Mesh = WeakMesh.Get();
			if (!Mesh)
			{
				Candidates.RemoveAtSwap(Index, EAllowShrinking::No);
				--CandidateCount;
				continue;
			}

			if (!Mesh->bRenderInMainPass || !Mesh->IsRegistered()
				|| !IsWithinRadius(*Mesh, CameraLocation, SegmentEnd, SegmentBounds, DetectRadiusSquared)
				|| HiddenMeshes.Contains(WeakMesh) || !IsEligible(*Mesh, Settings.ExcludeTag))
			{
				continue;
			}

			FHiddenMesh& Saved = HiddenMeshes.Add(WeakMesh);
			Saved.RestoreAfter = RestoreAfter;
			Saved.bRenderInMainPass = Mesh->bRenderInMainPass;
			Saved.bRenderInDepthPass = Mesh->bRenderInDepthPass;
			Mesh->SetRenderInMainPass(false);
			if (Saved.bRenderInDepthPass)
			{
				Mesh->SetRenderInDepthPass(false);
			}
		}
	}

	if (!HiddenMeshes.IsEmpty() && !WorldTickEndHandle.IsValid())
	{
		WorldTickEndHandle = FWorldDelegates::OnWorldTickEnd.AddUObject(this, &ThisClass::HandleWorldTickEnd);
	}
	StopWatchingIfRestored();
}
