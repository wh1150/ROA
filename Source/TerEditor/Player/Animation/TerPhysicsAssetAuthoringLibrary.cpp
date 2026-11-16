#include "TerPhysicsAssetAuthoringLibrary.h"

#include "AnimationRuntime.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/Skeleton.h"
#include "Editor/EditorPerformanceSettings.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/Package.h"

namespace
{
	bool RefPoseComponentTransform(const USkeletalMesh* Mesh, FName BoneName, FTransform& Out)
	{
		if (!Mesh)
		{
			return false;
		}
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		const int32 BoneIndex = Ref.FindBoneIndex(BoneName);
		if (BoneIndex == INDEX_NONE)
		{
			return false;
		}
		Out = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, BoneIndex);
		return true;
	}

	FName DominantBone(const FSkeletalMeshLODRenderData& LOD, const FSkinWeightVertexBuffer& Weights,
		const FReferenceSkeleton& Ref, int32 VertexIndex)
	{
		int32 Section = INDEX_NONE;
		int32 VertexInSection = INDEX_NONE;
		LOD.GetSectionFromVertexIndex(VertexIndex, Section, VertexInSection);
		if (!LOD.RenderSections.IsValidIndex(Section))
		{
			return NAME_None;
		}
		const TArray<FBoneIndexType>& BoneMap = LOD.RenderSections[Section].BoneMap;
		int32 Best = INDEX_NONE;
		uint32 BestWeight = 0;
		for (uint32 Influence = 0; Influence < Weights.GetMaxBoneInfluences(); ++Influence)
		{
			const uint32 Weight = Weights.GetBoneWeight(VertexIndex, Influence);
			if (Weight > BestWeight)
			{
				BestWeight = Weight;
				Best = Weights.GetBoneIndex(VertexIndex, Influence);
			}
		}
		if (!BoneMap.IsValidIndex(Best))
		{
			return NAME_None;
		}
		return Ref.GetBoneName(BoneMap[Best]);
	}

	struct FSkinnedSurface
	{
		TArray<FVector> Positions;
		TArray<FVector> Normals;
		TArray<int32> Source;
	};

	// LOD0 CPU skinning, world space. Stride picks every Nth vertex.
	bool SkinComponent(USkeletalMeshComponent* Component, int32 Stride, bool bNormals, FSkinnedSurface& Out)
	{
		if (!Component || !Component->GetSkeletalMeshAsset())
		{
			return false;
		}
		FSkeletalMeshRenderData* RenderData = Component->GetSkeletalMeshAsset()->GetResourceForRendering();
		if (!RenderData || RenderData->LODRenderData.Num() == 0)
		{
			return false;
		}
		FSkeletalMeshLODRenderData& LOD = RenderData->LODRenderData[0];
		FSkinWeightVertexBuffer* Weights = Component->GetSkinWeightBuffer(0);
		if (!Weights || LOD.StaticVertexBuffers.PositionVertexBuffer.GetNumVertices() == 0)
		{
			return false;
		}
		TArray<FMatrix44f> RefToLocals;
		Component->CacheRefToLocalMatrices(RefToLocals);
		const FTransform ToWorld = Component->GetComponentTransform();
		const int32 NumVerts = LOD.StaticVertexBuffers.PositionVertexBuffer.GetNumVertices();
		Stride = FMath::Max(1, Stride);
		for (int32 Index = 0; Index < NumVerts; Index += Stride)
		{
			const FVector3f Local = USkinnedMeshComponent::GetSkinnedVertexPosition(Component, Index, LOD, *Weights, RefToLocals);
			Out.Positions.Add(ToWorld.TransformPosition(FVector(Local)));
			Out.Source.Add(Index);
			if (bNormals)
			{
				FVector3f X, Y, Z;
				USkeletalMeshComponent::GetSkinnedTangentBasis(Component, Index, LOD, *Weights, RefToLocals, X, Y, Z);
				Out.Normals.Add(ToWorld.TransformVectorNoScale(FVector(Z)).GetSafeNormal());
			}
		}
		return Out.Positions.Num() > 0;
	}
}

UPhysicsAsset* UTerPhysicsAssetAuthoringLibrary::LoadOrCreatePhysicsAsset(const FString& PackagePath, const FString& Name, USkeletalMesh* Mesh)
{
	const FString PackageName = PackagePath / Name;
	UPhysicsAsset* Asset = LoadObject<UPhysicsAsset>(nullptr, *(PackageName + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Asset)
	{
		UPackage* Package = CreatePackage(*PackageName);
		Asset = NewObject<UPhysicsAsset>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Asset);
	}
	if (Mesh)
	{
		Asset->PreviewSkeletalMesh = Mesh;
		if (Mesh->GetPhysicsAsset() != Asset)
		{
			Mesh->Modify();
			Mesh->SetPhysicsAsset(Asset);
		}
	}
	Asset->MarkPackageDirty();
	return Asset;
}

void UTerPhysicsAssetAuthoringLibrary::ResetPhysicsAsset(UPhysicsAsset* PhysicsAsset)
{
	if (!PhysicsAsset)
	{
		return;
	}
	PhysicsAsset->Modify();
	PhysicsAsset->SkeletalBodySetups.Empty();
	PhysicsAsset->ConstraintSetup.Empty();
	PhysicsAsset->CollisionDisableTable.Empty();
	PhysicsAsset->UpdateBodySetupIndexMap();
	PhysicsAsset->UpdateBoundsBodiesArray();
}

FVector UTerPhysicsAssetAuthoringLibrary::GetRefPoseComponentLocation(USkeletalMesh* Mesh, FName BoneName, bool& bFound)
{
	FTransform Bone;
	bFound = RefPoseComponentTransform(Mesh, BoneName, Bone);
	return bFound ? Bone.GetLocation() : FVector::ZeroVector;
}

FName UTerPhysicsAssetAuthoringLibrary::GetSkeletonBoneParent(USkeleton* Skeleton, FName BoneName, bool& bFound)
{
	bFound = false;
	if (!Skeleton)
	{
		return NAME_None;
	}
	const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
	const int32 Index = Ref.FindBoneIndex(BoneName);
	if (Index == INDEX_NONE)
	{
		return NAME_None;
	}
	bFound = true;
	const int32 Parent = Ref.GetParentIndex(Index);
	return Parent == INDEX_NONE ? NAME_None : Ref.GetBoneName(Parent);
}

bool UTerPhysicsAssetAuthoringLibrary::SetBodyDamping(UPhysicsAsset* PhysicsAsset, FName BoneName, float LinearDamping, float AngularDamping)
{
	const int32 Index = PhysicsAsset ? PhysicsAsset->FindBodyIndex(BoneName) : INDEX_NONE;
	if (Index == INDEX_NONE || !PhysicsAsset->SkeletalBodySetups.IsValidIndex(Index))
	{
		return false;
	}
	USkeletalBodySetup* Body = PhysicsAsset->SkeletalBodySetups[Index];
	Body->Modify();
	Body->DefaultInstance.LinearDamping = LinearDamping;
	Body->DefaultInstance.AngularDamping = AngularDamping;
	return true;
}

bool UTerPhysicsAssetAuthoringLibrary::SetEditorThrottleWhenNotForeground(bool bThrottle)
{
	UEditorPerformanceSettings* Settings = GetMutableDefault<UEditorPerformanceSettings>();
	const bool bBefore = Settings->bThrottleCPUWhenNotForeground;
	Settings->bThrottleCPUWhenNotForeground = bThrottle;  // in memory only: SaveConfig is never called
	return bBefore;
}

int32 UTerPhysicsAssetAuthoringLibrary::AddCapsuleBody(UPhysicsAsset* PhysicsAsset, USkeletalMesh* Mesh, FName BoneName,
	FVector A, FVector B, float Radius, bool bKinematic, float LinearDamping, float AngularDamping)
{
	FTransform Bone;
	if (!PhysicsAsset || !RefPoseComponentTransform(Mesh, BoneName, Bone) || Radius <= 0.f)
	{
		return INDEX_NONE;
	}
	FPhysAssetCreateParams Params;
	Params.bDisableCollisionsByDefault = false;
	const bool bNewBody = PhysicsAsset->FindBodyIndex(BoneName) == INDEX_NONE;
	const int32 Index = FPhysicsAssetUtils::CreateNewBody(PhysicsAsset, BoneName, Params);
	if (!PhysicsAsset->SkeletalBodySetups.IsValidIndex(Index))
	{
		return INDEX_NONE;
	}
	USkeletalBodySetup* Body = PhysicsAsset->SkeletalBodySetups[Index];
	Body->Modify();
	if (bNewBody)
	{
		Body->AggGeom.EmptyElements();
	}
	// a body that already exists gets one more capsule (several capsules per bone, e.g. torso bands)

	const FVector LocalA = Bone.InverseTransformPosition(A);
	const FVector LocalB = Bone.InverseTransformPosition(B);
	const FVector Axis = LocalB - LocalA;
	FKSphylElem Capsule;
	Capsule.Center = (LocalA + LocalB) * 0.5;
	Capsule.Radius = Radius;
	Capsule.Length = Axis.Size();
	Capsule.Rotation = Capsule.Length > KINDA_SMALL_NUMBER
		? FQuat::FindBetweenNormals(FVector::UpVector, Axis / Capsule.Length).Rotator()
		: FRotator::ZeroRotator;
	Body->AggGeom.SphylElems.Add(Capsule);

	// RBAN treats PhysType_Default as kinematic unless the RigidBody node sets bUseDefaultAsSimulated: be explicit
	Body->PhysicsType = bKinematic ? PhysType_Kinematic : PhysType_Simulated;
	Body->CollisionReponse = EBodyCollisionResponse::BodyCollision_Enabled; // (sic) engine field name
	Body->DefaultInstance.LinearDamping = LinearDamping;
	Body->DefaultInstance.AngularDamping = AngularDamping;
	Body->InvalidatePhysicsData();
	Body->CreatePhysicsMeshes();
	return Index;
}

int32 UTerPhysicsAssetAuthoringLibrary::AddConvexBody(UPhysicsAsset* PhysicsAsset, USkeletalMesh* Mesh, FName BoneName,
	const TArray<FVector>& Points, bool bKinematic)
{
	FTransform Bone;
	if (!PhysicsAsset || !RefPoseComponentTransform(Mesh, BoneName, Bone) || Points.Num() < 4)
	{
		return INDEX_NONE;
	}
	FPhysAssetCreateParams Params;
	Params.bDisableCollisionsByDefault = false;
	const bool bNewBody = PhysicsAsset->FindBodyIndex(BoneName) == INDEX_NONE;
	const int32 Index = FPhysicsAssetUtils::CreateNewBody(PhysicsAsset, BoneName, Params);
	if (!PhysicsAsset->SkeletalBodySetups.IsValidIndex(Index))
	{
		return INDEX_NONE;
	}
	USkeletalBodySetup* Body = PhysicsAsset->SkeletalBodySetups[Index];
	Body->Modify();
	if (bNewBody)
	{
		Body->AggGeom.EmptyElements();
	}
	FKConvexElem Hull;
	Hull.VertexData.Reserve(Points.Num());
	for (const FVector& P : Points)
	{
		Hull.VertexData.Add(Bone.InverseTransformPosition(P));
	}
	Hull.UpdateElemBox();
	Body->AggGeom.ConvexElems.Add(Hull);
	Body->PhysicsType = bKinematic ? PhysType_Kinematic : PhysType_Simulated;
	Body->CollisionReponse = EBodyCollisionResponse::BodyCollision_Enabled; // (sic) engine field name
	Body->InvalidatePhysicsData();
	Body->CreatePhysicsMeshes();
	return Index;
}

int32 UTerPhysicsAssetAuthoringLibrary::AddConstraint(UPhysicsAsset* PhysicsAsset, USkeletalMesh* Mesh, FName ChildBone, FName ParentBone,
	float Swing1, float Swing2, float Twist, float DriveStiffness, float DriveDamping)
{
	FTransform Child, Parent;
	if (!PhysicsAsset || !RefPoseComponentTransform(Mesh, ChildBone, Child) || !RefPoseComponentTransform(Mesh, ParentBone, Parent))
	{
		return INDEX_NONE;
	}
	const int32 Index = FPhysicsAssetUtils::CreateNewConstraint(PhysicsAsset, ChildBone);
	if (!PhysicsAsset->ConstraintSetup.IsValidIndex(Index))
	{
		return INDEX_NONE;
	}
	UPhysicsConstraintTemplate* Template = PhysicsAsset->ConstraintSetup[Index];
	Template->Modify();
	FConstraintInstance& Instance = Template->DefaultInstance;
	Instance.JointName = ChildBone;
	Instance.ConstraintBone1 = ChildBone;
	Instance.ConstraintBone2 = ParentBone;
	Instance.SetRefFrame(EConstraintFrame::Frame1, FTransform::Identity);
	Instance.SetRefFrame(EConstraintFrame::Frame2, Child.GetRelativeTransform(Parent));
	Instance.SetLinearXMotion(LCM_Locked);
	Instance.SetLinearYMotion(LCM_Locked);
	Instance.SetLinearZMotion(LCM_Locked);
	Instance.SetAngularSwing1Limit(ACM_Limited, Swing1);
	Instance.SetAngularSwing2Limit(ACM_Limited, Swing2);
	Instance.SetAngularTwistLimit(ACM_Limited, Twist);
	Instance.SetDisableCollision(true);
	if (DriveStiffness > 0.f)
	{
		Instance.SetAngularDriveMode(EAngularDriveMode::SLERP);
		Instance.SetOrientationDriveSLERP(true);
		Instance.SetAngularDriveParams(DriveStiffness, DriveDamping, 0.f);
	}
	Template->UpdateProfileInstance();
	return Index;
}

void UTerPhysicsAssetAuthoringLibrary::SetAllCollisions(UPhysicsAsset* PhysicsAsset, bool bEnable)
{
	if (!PhysicsAsset)
	{
		return;
	}
	const int32 Num = PhysicsAsset->SkeletalBodySetups.Num();
	for (int32 I = 0; I < Num; ++I)
	{
		for (int32 J = I + 1; J < Num; ++J)
		{
			bEnable ? PhysicsAsset->EnableCollision(I, J) : PhysicsAsset->DisableCollision(I, J);
		}
	}
}

bool UTerPhysicsAssetAuthoringLibrary::SetCollisionBetween(UPhysicsAsset* PhysicsAsset, FName BoneA, FName BoneB, bool bEnable)
{
	if (!PhysicsAsset)
	{
		return false;
	}
	const int32 A = PhysicsAsset->FindBodyIndex(BoneA);
	const int32 B = PhysicsAsset->FindBodyIndex(BoneB);
	if (A == INDEX_NONE || B == INDEX_NONE)
	{
		return false;
	}
	bEnable ? PhysicsAsset->EnableCollision(A, B) : PhysicsAsset->DisableCollision(A, B);
	return true;
}

FString UTerPhysicsAssetAuthoringLibrary::SetSolverSettings(UPhysicsAsset* PhysicsAsset, int32 PositionIterations, int32 VelocityIterations,
	int32 ProjectionIterations, float CullDistance, float MaxDepenetrationVelocity, float FixedTimeStep)
{
	if (!PhysicsAsset)
	{
		return TEXT("no physics asset");
	}
	PhysicsAsset->Modify();
	PhysicsAsset->SolverType = EPhysicsAssetSolverType::RBAN;
	FPhysicsAssetSolverSettings& S = PhysicsAsset->SolverSettings;
	S.PositionIterations = PositionIterations;
	S.VelocityIterations = VelocityIterations;
	S.ProjectionIterations = ProjectionIterations;
	S.CullDistance = CullDistance;
	S.MaxDepenetrationVelocity = MaxDepenetrationVelocity;
	S.FixedTimeStep = FixedTimeStep;
	return FString::Printf(TEXT("SolverType=RBAN PositionIterations=%d VelocityIterations=%d ProjectionIterations=%d CullDistance=%.2f MaxDepenetrationVelocity=%.1f FixedTimeStep=%.5f LinearJointSolver=%d"),
		S.PositionIterations, S.VelocityIterations, S.ProjectionIterations, S.CullDistance, S.MaxDepenetrationVelocity, S.FixedTimeStep, S.bUseLinearJointSolver ? 1 : 0);
}

int32 UTerPhysicsAssetAuthoringLibrary::FinalizePhysicsAsset(UPhysicsAsset* PhysicsAsset)
{
	if (!PhysicsAsset)
	{
		return 0;
	}
	PhysicsAsset->UpdateBodySetupIndexMap();
	PhysicsAsset->UpdateBoundsBodiesArray();
	PhysicsAsset->MarkPackageDirty();
	PhysicsAsset->PostEditChange();
	return PhysicsAsset->SkeletalBodySetups.Num();
}

FString UTerPhysicsAssetAuthoringLibrary::DescribePhysicsAsset(UPhysicsAsset* PhysicsAsset)
{
	if (!PhysicsAsset)
	{
		return TEXT("no physics asset");
	}
	FString Out;
	for (const USkeletalBodySetup* Body : PhysicsAsset->SkeletalBodySetups)
	{
		if (!Body)
		{
			continue;
		}
		Out += FString::Printf(TEXT("%s %s"), *Body->BoneName.ToString(), Body->PhysicsType == PhysType_Kinematic ? TEXT("kin") : TEXT("sim"));
		for (const FKSphylElem& Capsule : Body->AggGeom.SphylElems)
		{
			Out += FString::Printf(TEXT(" r=%.1f len=%.1f"), Capsule.Radius, Capsule.Length);
		}
		for (const FKConvexElem& Hull : Body->AggGeom.ConvexElems)
		{
			Out += FString::Printf(TEXT(" hull=%d"), Hull.VertexData.Num());
		}
		Out += TEXT("; ");
	}
	Out += TEXT("| constraints: ");
	for (const UPhysicsConstraintTemplate* Template : PhysicsAsset->ConstraintSetup)
	{
		Out += FString::Printf(TEXT("%s->%s "), *Template->DefaultInstance.ConstraintBone1.ToString(), *Template->DefaultInstance.ConstraintBone2.ToString());
	}
	const int32 Num = PhysicsAsset->SkeletalBodySetups.Num();
	int32 Enabled = 0;
	for (int32 I = 0; I < Num; ++I)
	{
		for (int32 J = I + 1; J < Num; ++J)
		{
			Enabled += PhysicsAsset->IsCollisionEnabled(I, J) ? 1 : 0;
		}
	}
	Out += FString::Printf(TEXT("| colliding pairs %d of %d"), Enabled, Num * (Num - 1) / 2);
	return Out;
}

int32 UTerPhysicsAssetAuthoringLibrary::MeasureSurfacePenetration(USkeletalMeshComponent* Hair, USkeletalMeshComponent* Body, int32 HairStride,
	float MaxDist, int32 K, TArray<FName>& OutBones, TArray<float>& OutDepths, TArray<FVector>& OutPositions)
{
	OutBones.Reset();
	OutDepths.Reset();
	OutPositions.Reset();
	FSkinnedSurface HairPts, BodyPts;
	if (!SkinComponent(Hair, HairStride, false, HairPts))
	{
		UE_LOG(LogTemp, Error, TEXT("MeasureSurfacePenetration: no CPU skin data on %s"), *GetNameSafe(Hair));
		return -1;
	}
	FBox Bounds(HairPts.Positions);
	Bounds = Bounds.ExpandBy(MaxDist + 1.f);
	FSkinnedSurface All;
	if (!SkinComponent(Body, 1, false, All))
	{
		UE_LOG(LogTemp, Error, TEXT("MeasureSurfacePenetration: no CPU skin data on %s"), *GetNameSafe(Body));
		return -1;
	}
	// normals only for the body vertices near the hair
	FSkeletalMeshLODRenderData& BodyLOD = Body->GetSkeletalMeshAsset()->GetResourceForRendering()->LODRenderData[0];
	FSkinWeightVertexBuffer& BodyWeights = *Body->GetSkinWeightBuffer(0);
	TArray<FMatrix44f> BodyRefToLocals;
	Body->CacheRefToLocalMatrices(BodyRefToLocals);
	const FTransform BodyToWorld = Body->GetComponentTransform();
	const float Cell = FMath::Max(MaxDist, 0.5f);
	TMap<FIntVector, TArray<int32>> Grid;
	for (int32 I = 0; I < All.Positions.Num(); ++I)
	{
		if (!Bounds.IsInside(All.Positions[I]))
		{
			continue;
		}
		FVector3f X, Y, Z;
		USkeletalMeshComponent::GetSkinnedTangentBasis(Body, All.Source[I], BodyLOD, BodyWeights, BodyRefToLocals, X, Y, Z);
		BodyPts.Positions.Add(All.Positions[I]);
		BodyPts.Normals.Add(BodyToWorld.TransformVectorNoScale(FVector(Z)).GetSafeNormal());
		const FVector& P = All.Positions[I];
		Grid.FindOrAdd(FIntVector(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell), FMath::FloorToInt(P.Z / Cell)))
			.Add(BodyPts.Positions.Num() - 1);
	}

	FSkeletalMeshLODRenderData& HairLOD = Hair->GetSkeletalMeshAsset()->GetResourceForRendering()->LODRenderData[0];
	const FSkinWeightVertexBuffer& HairWeights = *Hair->GetSkinWeightBuffer(0);
	const FReferenceSkeleton& HairRef = Hair->GetSkeletalMeshAsset()->GetRefSkeleton();
	K = FMath::Max(1, K);
	TArray<TPair<float, int32>> Near;
	for (int32 H = 0; H < HairPts.Positions.Num(); ++H)
	{
		const FVector& P = HairPts.Positions[H];
		const FIntVector C(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell), FMath::FloorToInt(P.Z / Cell));
		Near.Reset();
		for (int32 DX = -1; DX <= 1; ++DX)
		for (int32 DY = -1; DY <= 1; ++DY)
		for (int32 DZ = -1; DZ <= 1; ++DZ)
		{
			if (const TArray<int32>* Bucket = Grid.Find(C + FIntVector(DX, DY, DZ)))
			{
				for (int32 B : *Bucket)
				{
					const float D2 = FVector::DistSquared(P, BodyPts.Positions[B]);
					if (D2 <= MaxDist * MaxDist)
					{
						Near.Emplace(D2, B);
					}
				}
			}
		}
		float Depth = 0.f;
		if (Near.Num())
		{
			Near.Sort([](const TPair<float, int32>& L, const TPair<float, int32>& R) { return L.Key < R.Key; });
			for (int32 N = 0; N < FMath::Min(K, Near.Num()); ++N)
			{
				const int32 B = Near[N].Value;
				Depth = FMath::Max(Depth, float(-FVector::DotProduct(P - BodyPts.Positions[B], BodyPts.Normals[B])));
			}
		}
		OutBones.Add(DominantBone(HairLOD, HairWeights, HairRef, HairPts.Source[H]));
		OutDepths.Add(Depth);
		OutPositions.Add(P);
	}
	return OutDepths.Num();
}
