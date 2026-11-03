#include "Boss/TerBossArmorComponent.h"

#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Physics/TerPhysics.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "TerLogChannels.h"

#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
#include "DrawDebugHelpers.h"
#endif

#if WITH_EDITOR
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "UObject/UnrealType.h"
#endif

UBossArmorComponent::UBossArmorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
#endif
}

void UBossArmorComponent::BeginPlay()
{
	Super::BeginPlay();
	InitializeArmorEntries();
#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
	SetComponentTickEnabled(bShowArmorDebugText);
#endif
}

#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
void UBossArmorComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* Owner = GetOwner();
	if (!bShowArmorDebugText || !Owner)
	{
		return;
	}

	FString Text = Owner->GetName() + TEXT(" | Armor\n");
	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		const FBossArmorEntryState State = MakeEntryState(EntryIndex);
		Text += FString::Printf(TEXT("%s: %.6g / %.6g%s\n"),
			*ArmorEntries[EntryIndex].EntryId.ToString(), State.CurrentArmor, State.MaxArmor,
			State.bValid ? TEXT("") : TEXT(" [INVALID]"));
	}
	FVector Origin, Extent;
	Owner->GetActorBounds(true, Origin, Extent);
	DrawDebugString(GetWorld(), Origin + FVector(0.0, 0.0, Extent.Z + 30.0),
		Text, nullptr, FColor::Cyan, 0.0f, true);
}
#endif

#if WITH_EDITOR
void UBossArmorComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	const bool bDebugVisibilityChanged = PropertyChangedEvent.GetPropertyName()
		== GET_MEMBER_NAME_CHECKED(UBossArmorComponent, bShowArmorDebugText);
#if !UE_BUILD_SHIPPING && WITH_EDITORONLY_DATA
	if (bDebugVisibilityChanged && HasBegunPlay())
	{
		SetComponentTickEnabled(bShowArmorDebugText);
		// A PIE visibility toggle must not reconstruct the component and reset its armor.
		return;
	}
#endif
	Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif

void UBossArmorComponent::InitializeArmorEntries()
{
	RuntimeStates.SetNum(ArmorEntries.Num());
	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		InitializeEntryAtIndex(EntryIndex);
	}
	RebuildHurtBoxLookup();

	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		BroadcastEntryAtIndex(EntryIndex);
	}
}

void UBossArmorComponent::BroadcastEntryAtIndex(const int32 EntryIndex)
{
	UpdateEntryVisuals(EntryIndex);
	OnArmorEntryChanged.Broadcast(ArmorEntries[EntryIndex].EntryId,
		GetArmorAtIndex(EntryIndex), GetMaxArmorAtIndex(EntryIndex));
}

void UBossArmorComponent::UpdateEntryVisuals(const int32 EntryIndex)
{
	FArmorEntryRuntimeState& State = RuntimeStates[EntryIndex];
	if (!State.bValid)
	{
		return;
	}
	const bool bIntact = GetArmorAtIndex(EntryIndex) > 0.0f;
	if (bIntact)
	{
		for (const TWeakObjectPtr<AActor>& Debris : State.Debris)
		{
			if (AActor* Actor = Debris.Get()) Actor->Destroy();
		}
		State.Debris.Reset();
	}
	for (const TWeakObjectPtr<USkeletalMeshComponent>& Visual : State.VisualMeshes)
	{
		USkeletalMeshComponent* Mesh = Visual.Get();
		if (!Mesh) continue;
		if (!bIntact && State.bVisualsInitialized && Mesh->IsVisible())
		{
			FBox WorldBounds(ForceInit);
			for (const TWeakObjectPtr<UAIHurtboxComponent>& HurtBox : State.HurtBoxes)
			{
				if (const UAIHurtboxComponent* Box = HurtBox.Get()) WorldBounds += Box->Bounds.GetBox();
			}
			if (AActor* Debris = SpawnArmorDebris(Mesh, WorldBounds.IsValid ? WorldBounds : Mesh->Bounds.GetBox()))
			{
				State.Debris.Add(Debris);
			}
		}
		Mesh->SetVisibility(bIntact);
		Mesh->SetComponentTickEnabled(bIntact);
	}
	State.bVisualsInitialized = true;
}

AActor* UBossArmorComponent::SpawnArmorDebris(USkeletalMeshComponent* SourceMesh, const FBox& WorldBounds)
{
	using namespace UE::Geometry;
	const FSkeletalMeshRenderData* RenderData = SourceMesh->GetSkeletalMeshRenderData();
	if (!RenderData || RenderData->LODRenderData.IsEmpty() || !GetWorld()) return nullptr;
	const FSkeletalMeshLODRenderData& LOD = RenderData->LODRenderData[0];
	const FSkinWeightVertexBuffer* Weights = SourceMesh->GetSkinWeightBuffer(0);
	const auto& Positions = LOD.StaticVertexBuffers.PositionVertexBuffer;
	const auto& Attributes = LOD.StaticVertexBuffers.StaticMeshVertexBuffer;
	if (!Weights || !Weights->GetNeedsCPUAccess() || !Positions.GetVertexData()
		|| !Attributes.GetTangentData() || !Attributes.GetTexCoordData())
	{
		UE_LOG(LogTer, Error, TEXT("Armor fragments need Allow CPU Access on '%s'."), *GetNameSafe(SourceMesh->GetSkeletalMeshAsset()));
		return nullptr;
	}

	const int32 VertexCount = Positions.GetNumVertices();
	struct FArmorTriangle
	{
		FIntVector Vertices;
		int32 MaterialIndex;
	};
	TArray<FArmorTriangle> Triangles;
	TMap<int32, TArray<int32>> BoneTriangles;
	TArray<TPair<int32, uint32>, TInlineAllocator<24>> BoneWeights;
	const FRawStaticIndexBuffer16or32Interface* Indices = LOD.MultiSizeIndexContainer.GetIndexBuffer();
	if (!Indices) return nullptr;
	TArray<FMatrix44f> RefToLocal;
	SourceMesh->GetCurrentRefToLocalMatrices(RefToLocal, 0);
	TArray<FVector3f> SkinnedPositions;
	USkinnedMeshComponent::ComputeSkinnedPositions(SourceMesh, SkinnedPositions, RefToLocal, LOD, *Weights);
	TArray<FVector3f> SkinnedNormals;
	SkinnedNormals.SetNumZeroed(VertexCount);
	const FSkinWeightDataVertexBuffer* WeightData = Weights->GetDataVertexBuffer();
	for (const FSkelMeshRenderSection& Section : LOD.RenderSections)
	{
		for (uint32 Vertex = Section.BaseVertexIndex; Vertex < Section.BaseVertexIndex + Section.NumVertices; ++Vertex)
		{
			uint32 WeightOffset, InfluenceCount;
			Weights->GetVertexInfluenceOffsetCount(Vertex, WeightOffset, InfluenceCount);
			for (uint32 Influence = 0; Influence < InfluenceCount; ++Influence)
			{
				const uint16 Weight = WeightData->GetBoneWeight(WeightOffset, InfluenceCount, Influence);
				if (Weight == 0) continue;
				const int32 Bone = Section.BoneMap[WeightData->GetBoneIndex(WeightOffset, InfluenceCount, Influence)];
				SkinnedNormals[Vertex] += FVector3f(RefToLocal[Bone].TransformVector(FVector3f(Attributes.VertexTangentZ(Vertex)))) * float(Weight);
			}
		}
		for (uint32 Triangle = 0; Triangle < Section.NumTriangles; ++Triangle)
		{
			const uint32 Start = Section.BaseIndex + Triangle * 3;
			const FIntVector V(Indices->Get(Start), Indices->Get(Start + 1), Indices->Get(Start + 2));
			// Keep each triangle intact and assign it to its strongest combined bone influence.
			// Disconnected details and material/UV seams on that bone share one rigid fragment.
			BoneWeights.Reset();
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				uint32 WeightOffset, InfluenceCount;
				Weights->GetVertexInfluenceOffsetCount(V[Corner], WeightOffset, InfluenceCount);
				for (uint32 Influence = 0; Influence < InfluenceCount; ++Influence)
				{
					const uint16 Weight = WeightData->GetBoneWeight(WeightOffset, InfluenceCount, Influence);
					if (Weight == 0) continue;
					const int32 Bone = Section.BoneMap[WeightData->GetBoneIndex(WeightOffset, InfluenceCount, Influence)];
					TPair<int32, uint32>* Total = BoneWeights.FindByPredicate([Bone](const auto& Pair) { return Pair.Key == Bone; });
					if (Total) Total->Value += Weight;
					else BoneWeights.Emplace(Bone, Weight);
				}
			}
			int32 DominantBone = INDEX_NONE;
			uint32 MaxWeight = 0;
			for (const auto& Pair : BoneWeights)
			{
				if (Pair.Value > MaxWeight || (Pair.Value == MaxWeight && Pair.Key < DominantBone))
				{
					DominantBone = Pair.Key;
					MaxWeight = Pair.Value;
				}
			}
			const int32 TriangleIndex = Triangles.Add({V, Section.MaterialIndex});
			BoneTriangles.FindOrAdd(DominantBone).Add(TriangleIndex);
		}
	}

	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Debris = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Debris) return nullptr;
	Debris->SetActorTickEnabled(false);
	Debris->SetLifeSpan(5.0f);
	USceneComponent* Root = NewObject<USceneComponent>(Debris);
	Debris->AddInstanceComponent(Root);
	Debris->SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	Root->RegisterComponent();
	const FTransform MeshTransform = SourceMesh->GetComponentTransform();
	const FMatrix NormalToWorld = MeshTransform.ToMatrixWithScale().InverseFast().GetTransposed();
	for (const auto& BoneGroup : BoneTriangles)
	{
		FBox Bounds(ForceInit);
		for (const int32 Triangle : BoneGroup.Value)
		{
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				Bounds += MeshTransform.TransformPosition(FVector(SkinnedPositions[Triangles[Triangle].Vertices[Corner]]));
			}
		}
		const FVector Center = Bounds.GetCenter();
		FDynamicMesh3 FragmentMesh;
		FragmentMesh.EnableAttributes();
		FDynamicMeshAttributeSet* FragmentAttributes = FragmentMesh.Attributes();
		FragmentAttributes->EnableMaterialID();
		FragmentAttributes->SetNumUVLayers(Attributes.GetNumTexCoords());
		FragmentAttributes->EnablePrimaryColors();
		TMap<int32, int32> VertexMap;
		auto AppendVertex = [&](const int32 Original)
		{
			const FVector Position = MeshTransform.TransformPosition(FVector(SkinnedPositions[Original])) - Center;
			const int32 Vertex = FragmentMesh.AppendVertex(FVector3d(Position));
			const FVector Normal = FVector(NormalToWorld.TransformVector(FVector(SkinnedNormals[Original]))).GetSafeNormal();
			FragmentAttributes->PrimaryNormals()->AppendElement(FVector3f(Normal));
			for (uint32 UV = 0; UV < Attributes.GetNumTexCoords(); ++UV)
			{
				FragmentAttributes->GetUVLayer(UV)->AppendElement(Attributes.GetVertexUV(Original, UV));
			}
			const auto& Colors = LOD.StaticVertexBuffers.ColorVertexBuffer;
			const FLinearColor Color = Colors.GetNumVertices() > 0 && Colors.GetVertexData()
				? Colors.VertexColor(Original).ReinterpretAsLinear() : FLinearColor::White;
			FragmentAttributes->PrimaryColors()->AppendElement(FVector4f(Color.R, Color.G, Color.B, Color.A));
			return Vertex;
		};
		for (const int32 Triangle : BoneGroup.Value)
		{
			FIndex3i FragmentVertices;
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const int32 Original = Triangles[Triangle].Vertices[Corner];
				int32* Existing = VertexMap.Find(Original);
				if (!Existing)
				{
					const int32 Vertex = AppendVertex(Original);
					VertexMap.Add(Original, Vertex);
					FragmentVertices[Corner] = Vertex;
				}
				else FragmentVertices[Corner] = *Existing;
			}
			int32 NewTriangle = FragmentMesh.AppendTriangle(FragmentVertices);
			if (NewTriangle < 0)
			{
				// Render meshes may have duplicate/non-manifold faces. Retain those faces
				// with distinct vertices rather than losing geometry during the explosion.
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					FragmentVertices[Corner] = AppendVertex(Triangles[Triangle].Vertices[Corner]);
				}
				NewTriangle = FragmentMesh.AppendTriangle(FragmentVertices);
			}
			FragmentAttributes->PrimaryNormals()->SetTriangle(NewTriangle, FragmentVertices);
			FragmentAttributes->PrimaryColors()->SetTriangle(NewTriangle, FragmentVertices);
			for (uint32 UV = 0; UV < Attributes.GetNumTexCoords(); ++UV)
			{
				FragmentAttributes->GetUVLayer(UV)->SetTriangle(NewTriangle, FragmentVertices);
			}
			FragmentAttributes->GetMaterialID()->SetValue(NewTriangle, Triangles[Triangle].MaterialIndex);
		}
		UDynamicMeshComponent* Fragment = NewObject<UDynamicMeshComponent>(Debris);
		Debris->AddInstanceComponent(Fragment);
		Fragment->SetupAttachment(Root);
		Fragment->SetMobility(EComponentMobility::Movable);
		Fragment->SetCanEverAffectNavigation(false);
		Fragment->SetGenerateOverlapEvents(false);
		Fragment->SetComponentTickEnabled(false);
		Fragment->SetCollisionObjectType(ECC_PhysicsBody);
		Fragment->SetCollisionResponseToAllChannels(ECR_Ignore);
		Fragment->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Fragment->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Fragment->SetCollisionResponseToChannel(TerObjectType::Obstacle, ECR_Block);
		// Independent pieces ignore one another, avoiding quadratic debris collision work.
		Fragment->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Fragment->bDeferCollisionUpdates = true;
		Fragment->SetTangentsType(EDynamicMeshComponentTangentsMode::AutoCalculated);
		Fragment->SetMesh(MoveTemp(FragmentMesh));
		for (int32 Index = 0; Index < SourceMesh->GetNumMaterials(); ++Index)
		{
			Fragment->SetMaterial(Index, SourceMesh->GetMaterial(Index));
		}
		FKAggregateGeom Collision;
		const FVector Size = Bounds.GetSize().ComponentMax(FVector(1.0f));
		Collision.BoxElems.Add(FKBoxElem(Size.X, Size.Y, Size.Z));
		Fragment->SetSimpleCollisionShapes(Collision, false);
		Fragment->RegisterComponent();
		Fragment->SetWorldLocation(Center);
		Fragment->UpdateCollision(false);
		Fragment->SetSimulatePhysics(true);
		FVector Outward = (Center - WorldBounds.GetCenter()).GetSafeNormal2D();
		if (Outward.IsNearlyZero())
		{
			Outward = (Center - GetOwner()->GetActorLocation()).GetSafeNormal2D();
		}
		if (Outward.IsNearlyZero()) Outward = GetOwner()->GetActorForwardVector().GetSafeNormal2D();
		const FVector LaunchDirection = (Outward + FMath::VRand() * 0.5f).GetSafeNormal2D();
		Fragment->SetPhysicsLinearVelocity(GetOwner()->GetVelocity()
			+ LaunchDirection * FMath::FRandRange(400.0f, 950.0f * 2.0f / 3.0f)
			+ FVector(0.0f, 0.0f, FMath::FRandRange(250.0f * 2.0f / 3.0f, 300.0f)));
		Fragment->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * FMath::FRandRange(360.0f, 720.0f));
	}
	return Debris;
}

void UBossArmorComponent::InitializeEntryAtIndex(const int32 EntryIndex)
{
	if (!ArmorEntries.IsValidIndex(EntryIndex) || !RuntimeStates.IsValidIndex(EntryIndex))
	{
		return;
	}

	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	FArmorEntryRuntimeState& State = RuntimeStates[EntryIndex];
	State.HurtBoxes.Reset();
	State.VisualMeshes.Reset();
	State.bReferencesResolved = true;
	State.CurrentArmor = GetMaxArmorAtIndex(EntryIndex);

	TArray<UAIHurtboxComponent*> OwnedHurtBoxes;
	if (AActor* Owner = GetOwner())
	{
		Owner->GetComponents(OwnedHurtBoxes);
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(Owner);
		static const FName ArmorVisualTag(TEXT("ArmorVisual"));
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			if (Mesh->ComponentHasTag(ArmorVisualTag) && Mesh->ComponentHasTag(Definition.EntryId))
			{
				State.VisualMeshes.Add(Mesh);
			}
		}
	}

	for (const FName HurtBoxName : Definition.HurtBoxes)
	{
		UAIHurtboxComponent* HurtBox = nullptr;
		if (!HurtBoxName.IsNone())
		{
			if (UAIHurtboxComponent* const* FoundHurtBox = OwnedHurtBoxes.FindByPredicate([HurtBoxName](const UAIHurtboxComponent* Candidate)
			{
				return Candidate && Candidate->GetFName() == HurtBoxName;
			}))
			{
				HurtBox = *FoundHurtBox;
			}
		}

		if (!HurtBox)
		{
			State.bReferencesResolved = false;
			UE_LOG(LogTer, Error, TEXT("Armor entry '%s' on '%s' cannot resolve HurtBox name '%s'."),
				*Definition.EntryId.ToString(), *GetNameSafe(GetOwner()), *HurtBoxName.ToString());
			continue;
		}

		if (State.HurtBoxes.Contains(HurtBox))
		{
			State.bReferencesResolved = false;
			UE_LOG(LogTer, Error, TEXT("Armor entry '%s' on '%s' lists HurtBox '%s' more than once."),
				*Definition.EntryId.ToString(), *GetNameSafe(GetOwner()), *GetNameSafe(HurtBox));
			continue;
		}
		State.HurtBoxes.Add(HurtBox);
	}
}

TArray<FName> UBossArmorComponent::GetHurtBoxNameOptions() const
{
	TArray<FName> Options;
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return Options;
	}

	TArray<UAIHurtboxComponent*> HurtBoxes;
	Owner->GetComponents(HurtBoxes);
	for (const UAIHurtboxComponent* HurtBox : HurtBoxes)
	{
		if (HurtBox)
		{
			Options.AddUnique(HurtBox->GetFName());
		}
	}

#if WITH_EDITOR
	for (UClass* Class = Owner->GetClass(); Class; Class = Class->GetSuperClass())
	{
		const UBlueprintGeneratedClass* BlueprintClass = Cast<UBlueprintGeneratedClass>(Class);
		USimpleConstructionScript* ConstructionScript = BlueprintClass ? BlueprintClass->SimpleConstructionScript : nullptr;
		if (!ConstructionScript)
		{
			continue;
		}

		for (const USCS_Node* Node : ConstructionScript->GetAllNodes())
		{
			if (Node && Node->ComponentClass && Node->ComponentClass->IsChildOf(UAIHurtboxComponent::StaticClass()))
			{
				Options.AddUnique(Node->GetVariableName());
			}
		}
	}
#endif

	Options.Sort([](const FName Left, const FName Right)
	{
		return Left.LexicalLess(Right);
	});
	return Options;
}

TArray<FName> UBossArmorComponent::GetHUDLeaderSocketNameOptions() const
{
	TArray<FName> Options;
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* MainMesh = Character ? Character->GetMesh() : nullptr;
	if (!MainMesh)
	{
		return Options;
	}

	for (const FName Name : MainMesh->GetAllSocketNames())
	{
		Options.AddUnique(Name);
	}
	Options.Sort([](const FName Left, const FName Right)
	{
		return Left.LexicalLess(Right);
	});
	return Options;
}

void UBossArmorComponent::RebuildHurtBoxLookup()
{
	HurtBoxToEntryIndex.Reset();
	TMap<FName, int32> EntryIds;
	TMap<TWeakObjectPtr<UAIHurtboxComponent>, int32> HurtBoxOwners;

	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
		FArmorEntryRuntimeState& State = RuntimeStates[EntryIndex];
		State.bValid = State.bReferencesResolved && !Definition.EntryId.IsNone();
		if (Definition.EntryId.IsNone())
		{
			UE_LOG(LogTer, Error, TEXT("Armor entry %d on '%s' has no EntryId."), EntryIndex, *GetNameSafe(GetOwner()));
		}
		else if (const int32* ExistingIndex = EntryIds.Find(Definition.EntryId))
		{
			State.bValid = false;
			RuntimeStates[*ExistingIndex].bValid = false;
			UE_LOG(LogTer, Error, TEXT("Armor EntryId '%s' is duplicated on '%s'."),
				*Definition.EntryId.ToString(), *GetNameSafe(GetOwner()));
		}
		else
		{
			EntryIds.Add(Definition.EntryId, EntryIndex);
		}
	}

	for (int32 EntryIndex = 0; EntryIndex < RuntimeStates.Num(); ++EntryIndex)
	{
		for (const TWeakObjectPtr<UAIHurtboxComponent>& HurtBox : RuntimeStates[EntryIndex].HurtBoxes)
		{
			if (const int32* ExistingIndex = HurtBoxOwners.Find(HurtBox))
			{
				RuntimeStates[EntryIndex].bValid = false;
				RuntimeStates[*ExistingIndex].bValid = false;
				UE_LOG(LogTer, Error, TEXT("HurtBox '%s' is assigned to armor entries '%s' and '%s' on '%s'."),
					*GetNameSafe(HurtBox.Get()), *ArmorEntries[*ExistingIndex].EntryId.ToString(),
					*ArmorEntries[EntryIndex].EntryId.ToString(), *GetNameSafe(GetOwner()));
			}
			else
			{
				HurtBoxOwners.Add(HurtBox, EntryIndex);
			}
		}
	}

	for (int32 EntryIndex = 0; EntryIndex < RuntimeStates.Num(); ++EntryIndex)
	{
		if (!RuntimeStates[EntryIndex].bValid)
		{
			continue;
		}
		for (const TWeakObjectPtr<UAIHurtboxComponent>& HurtBox : RuntimeStates[EntryIndex].HurtBoxes)
		{
			HurtBoxToEntryIndex.Add(HurtBox, EntryIndex);
		}
	}
}

FBossArmorHitResult UBossArmorComponent::ResolveArmorHit(
	const UActorComponent* HitComponent,
	const float RawDamage,
	TSet<FName>* AppliedEntries,
	const bool bIncludeGlobalArmor)
{
	if (RuntimeStates.Num() != ArmorEntries.Num())
	{
		InitializeArmorEntries();
	}

	FBossArmorHitResult Result;
	Result.Damage = FMath::IsFinite(RawDamage) ? FMath::Max(0.0f, RawDamage) : 0.0f;
	TArray<int32> AppliedEntryIndices;
	int32 PartEntryIndex = INDEX_NONE;
	if (const UAIHurtboxComponent* HurtBox = Cast<UAIHurtboxComponent>(HitComponent))
	{
		const TWeakObjectPtr<UAIHurtboxComponent> HurtBoxKey(const_cast<UAIHurtboxComponent*>(HurtBox));
		if (const int32* FoundIndex = HurtBoxToEntryIndex.Find(HurtBoxKey))
		{
			PartEntryIndex = *FoundIndex;
			AppliedEntryIndices.Add(PartEntryIndex);
		}
	}

	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num(); ++EntryIndex)
	{
		if (bIncludeGlobalArmor && RuntimeStates[EntryIndex].bValid && ArmorEntries[EntryIndex].HurtBoxes.IsEmpty())
		{
			AppliedEntryIndices.Add(EntryIndex);
		}
	}

	for (const int32 EntryIndex : AppliedEntryIndices)
	{
		Result.bHadApplicableArmor |= GetArmorAtIndex(EntryIndex) > 0;
		Result.Damage *= GetDamageMultiplierAtIndex(EntryIndex);
	}

	const float ArmorDamage = FMath::IsFinite(RawDamage) ? FMath::Max(0.0f, RawDamage) : 0.0f;
	TArray<int32> ChangedEntryIndices;
	TArray<int32> DepletedEntryIndices;
	for (const int32 EntryIndex : AppliedEntryIndices)
	{
		const float PreviousArmor = GetArmorAtIndex(EntryIndex);
		if (AppliedEntries)
		{
			const FName EntryId = ArmorEntries[EntryIndex].EntryId;
			if (AppliedEntries->Contains(EntryId))
			{
				continue;
			}
			AppliedEntries->Add(EntryId);
		}
		const bool bHadArmor = PreviousArmor > 0.0f;
		BreakArmorAtIndex(EntryIndex, ArmorDamage);
		if (GetArmorAtIndex(EntryIndex) != PreviousArmor)
		{
			ChangedEntryIndices.Add(EntryIndex);
		}
		if (bHadArmor && GetArmorAtIndex(EntryIndex) == 0)
		{
			DepletedEntryIndices.Add(EntryIndex);
		}
	}

	Result.bAnyEntryDepleted = !DepletedEntryIndices.IsEmpty();
	if (DepletedEntryIndices.Contains(PartEntryIndex))
	{
		Result.bShouldReactToDepletion = true;
		Result.DepletedEntryId = ArmorEntries[PartEntryIndex].EntryId;
		Result.DepletionReactionMontages = ArmorEntries[PartEntryIndex].DepletionReactionMontages;
		Result.bHasDepletionReactionMontages = Result.DepletionReactionMontages.HasAnyMontage();
	}
	else
	{
		for (const int32 EntryIndex : DepletedEntryIndices)
		{
			const FTerCombatReactionMontages& Montages = ArmorEntries[EntryIndex].DepletionReactionMontages;
			if (Montages.HasAnyMontage())
			{
				Result.bShouldReactToDepletion = true;
				Result.bHasDepletionReactionMontages = true;
				Result.DepletedEntryId = ArmorEntries[EntryIndex].EntryId;
				Result.DepletionReactionMontages = Montages;
				break;
			}
		}
	}
	for (const int32 EntryIndex : ChangedEntryIndices)
	{
		BroadcastEntryAtIndex(EntryIndex);
	}
	return Result;
}

bool UBossArmorComponent::InitArmorEntry(const FName EntryId)
{
	const int32 EntryIndex = FindEntryIndex(EntryId);
	if (!ArmorEntries.IsValidIndex(EntryIndex))
	{
		return false;
	}
	if (RuntimeStates.Num() != ArmorEntries.Num())
	{
		InitializeArmorEntries();
		return RuntimeStates.IsValidIndex(EntryIndex) && RuntimeStates[EntryIndex].bValid;
	}
	InitializeEntryAtIndex(EntryIndex);
	RebuildHurtBoxLookup();
	BroadcastEntryAtIndex(EntryIndex);
	return RuntimeStates[EntryIndex].bValid;
}

bool UBossArmorComponent::RestoreArmorEntry(const FName EntryId)
{
	return RestoreEntryAtIndex(FindEntryIndex(EntryId));
}

void UBossArmorComponent::RestoreArmor()
{
	InitializeArmorEntries();
}

bool UBossArmorComponent::RestoreEntryAtIndex(const int32 EntryIndex)
{
	if (!ArmorEntries.IsValidIndex(EntryIndex) || !RuntimeStates.IsValidIndex(EntryIndex))
	{
		return false;
	}
	RuntimeStates[EntryIndex].CurrentArmor = GetMaxArmorAtIndex(EntryIndex);
	BroadcastEntryAtIndex(EntryIndex);
	return RuntimeStates[EntryIndex].bValid;
}

bool UBossArmorComponent::GetArmorEntryState(const FName EntryId, FBossArmorEntryState& OutState) const
{
	const int32 EntryIndex = FindEntryIndex(EntryId);
	if (!RuntimeStates.IsValidIndex(EntryIndex))
	{
		return false;
	}
	OutState = MakeEntryState(EntryIndex);
	return true;
}

TArray<FBossArmorEntryState> UBossArmorComponent::GetArmorEntryStates() const
{
	TArray<FBossArmorEntryState> States;
	States.Reserve(FMath::Min(ArmorEntries.Num(), RuntimeStates.Num()));
	for (int32 EntryIndex = 0; EntryIndex < ArmorEntries.Num() && RuntimeStates.IsValidIndex(EntryIndex); ++EntryIndex)
	{
		States.Add(MakeEntryState(EntryIndex));
	}
	return States;
}

bool UBossArmorComponent::GetArmorEntryRuntimeView(
	const FName EntryId,
	FBossArmorEntryRuntimeView& OutView) const
{
	OutView = FBossArmorEntryRuntimeView();
	const int32 EntryIndex = FindEntryIndex(EntryId);
	if (!ArmorEntries.IsValidIndex(EntryIndex)
		|| !RuntimeStates.IsValidIndex(EntryIndex)
		|| !RuntimeStates[EntryIndex].bValid)
	{
		return false;
	}

	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	OutView.bGlobal = Definition.HurtBoxes.IsEmpty();
	OutView.HUDLeaderSocketName = Definition.HUDLeaderSocketName;
	OutView.HurtBoxes = MakeArrayView(RuntimeStates[EntryIndex].HurtBoxes);
	return true;
}

int32 UBossArmorComponent::FindEntryIndex(const FName EntryId) const
{
	return ArmorEntries.IndexOfByPredicate([EntryId](const FBossArmorEntryDefinition& Definition)
	{
		return Definition.EntryId == EntryId;
	});
}

float UBossArmorComponent::GetArmorAtIndex(const int32 EntryIndex) const
{
	return RuntimeStates.IsValidIndex(EntryIndex) ? RuntimeStates[EntryIndex].CurrentArmor : 0.0f;
}

float UBossArmorComponent::GetMaxArmorAtIndex(const int32 EntryIndex) const
{
	if (!ArmorEntries.IsValidIndex(EntryIndex))
	{
		return 0.0f;
	}
	const float MaxArmor = ArmorEntries[EntryIndex].MaxArmor;
	return FMath::IsFinite(MaxArmor) ? FMath::Max(0.0f, MaxArmor) : 0.0f;
}

void UBossArmorComponent::BreakArmorAtIndex(const int32 EntryIndex, const float Damage)
{
	float& Armor = RuntimeStates[EntryIndex].CurrentArmor;
	Armor = FMath::Max(0.0f, Armor - Damage);
}

float UBossArmorComponent::GetDamageMultiplierAtIndex(const int32 EntryIndex) const
{
	if (!ArmorEntries.IsValidIndex(EntryIndex))
	{
		return 1.0f;
	}
	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	const float Current = GetArmorAtIndex(EntryIndex);
	if (Current <= 0)
	{
		return FMath::IsFinite(Definition.DestroyedDamageMultiplier)
			? FMath::Max(0.0f, Definition.DestroyedDamageMultiplier)
			: 1.0f;
	}
	const float Max = GetMaxArmorAtIndex(EntryIndex);
	const float Reduction = FMath::Clamp(Definition.MaxDamageReduction, 0.0f, 1.0f)
		* (Max > 0.0f ? FMath::Clamp(Current / Max, 0.0f, 1.0f) : 0.0f);
	return 1.0f - Reduction;
}

FBossArmorEntryState UBossArmorComponent::MakeEntryState(const int32 EntryIndex) const
{
	FBossArmorEntryState State;
	if (!ArmorEntries.IsValidIndex(EntryIndex) || !RuntimeStates.IsValidIndex(EntryIndex))
	{
		return State;
	}
	const FBossArmorEntryDefinition& Definition = ArmorEntries[EntryIndex];
	State.EntryId = Definition.EntryId;
	State.DisplayName = Definition.DisplayName;
	State.bGlobal = Definition.HurtBoxes.IsEmpty();
	State.bValid = RuntimeStates[EntryIndex].bValid;
	State.CurrentArmor = GetArmorAtIndex(EntryIndex);
	State.MaxArmor = GetMaxArmorAtIndex(EntryIndex);
	return State;
}
