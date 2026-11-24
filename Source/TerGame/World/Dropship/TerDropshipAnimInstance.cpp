#include "World/Dropship/TerDropshipAnimInstance.h"

#include "Animation/AnimNodeBase.h"

namespace TerDropshipAnimPrivate
{
	struct FDrivenBone
	{
		FName Name;
		FVector Axis; // component space of the imported reference pose
	};

	// Axes come from the Blender rig converted to Unreal space (Y flipped).
	const FDrivenBone BigFans[] = {
		{FName(TEXT("def_turbinemain_L")), FVector(0, -1, 0)},
		{FName(TEXT("def_turbine1_L")), FVector(0, -1, 0)},
		{FName(TEXT("def_turbine2_L")), FVector(0, -1, 0)},
		{FName(TEXT("def_turbinemain_R")), FVector(0, 1, 0)},
		{FName(TEXT("def_turbine1_R")), FVector(0, 1, 0)},
		{FName(TEXT("def_turbine2_R")), FVector(0, 1, 0)},
	};
	const FDrivenBone SmallFans[] = {
		{FName(TEXT("def_Turbineavantbas_L")), FVector(0.59, -0.02, -0.81)},
		{FName(TEXT("def_turbinearrierebas_L")), FVector(0.57, 0.0, -0.82)},
		{FName(TEXT("def_turbinecentrebas_L")), FVector(0.0, 0.3, 0.96)},
		{FName(TEXT("def_Turbineavantbas_R")), FVector(-0.59, -0.02, -0.81)},
		{FName(TEXT("def_turbinearrierebas_R")), FVector(-0.59, -0.02, -0.81)},
		{FName(TEXT("def_turbinecentrebas_R")), FVector(0.0, 0.3, 0.96)},
	};

	/** Rotates a bone about a component-space axis through its own pivot. */
	void RotateBone(FPoseContext& Output, const FDrivenBone& Bone, float AngleRadians)
	{
		if (FMath::IsNearlyZero(AngleRadians))
		{
			return;
		}
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		const FReferenceSkeleton& RefSkeleton = Bones.GetReferenceSkeleton();
		const int32 MeshIndex = RefSkeleton.FindBoneIndex(Bone.Name);
		if (MeshIndex == INDEX_NONE)
		{
			return;
		}
		const FCompactPoseBoneIndex CompactIndex = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (!CompactIndex.IsValid())
		{
			return;
		}
		// Reference component-space rotation: root * ... * bone.
		FQuat ComponentRotation = FQuat::Identity;
		const TArray<FTransform>& RefPose = RefSkeleton.GetRefBonePose();
		for (int32 Index = MeshIndex; Index != INDEX_NONE; Index = RefSkeleton.GetParentIndex(Index))
		{
			ComponentRotation = RefPose[Index].GetRotation() * ComponentRotation;
		}
		const FVector LocalAxis = ComponentRotation.Inverse().RotateVector(Bone.Axis).GetSafeNormal();
		FTransform& Local = Output.Pose[CompactIndex];
		Local.SetRotation((Local.GetRotation() * FQuat(LocalAxis, AngleRadians)).GetNormalized());
	}
}

void FTerDropshipAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (const UTerDropshipAnimInstance* Instance = Cast<UTerDropshipAnimInstance>(InAnimInstance))
	{
		const float Turn = UE_TWO_PI * Instance->FanTurnsPerSecond * DeltaSeconds;
		BigFanAngle = FMath::Fmod(BigFanAngle + Turn, UE_TWO_PI);
		SmallFanAngle = FMath::Fmod(SmallFanAngle + 2.0f * Turn, UE_TWO_PI);
	}
}

bool FTerDropshipAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	using namespace TerDropshipAnimPrivate;
	Output.ResetToRefPose();
	for (const FDrivenBone& Bone : BigFans)
	{
		RotateBone(Output, Bone, -BigFanAngle);
	}
	for (const FDrivenBone& Bone : SmallFans)
	{
		RotateBone(Output, Bone, -SmallFanAngle);
	}
	return true;
}

FAnimInstanceProxy* UTerDropshipAnimInstance::CreateAnimInstanceProxy()
{
	return new FTerDropshipAnimInstanceProxy(this);
}

void UTerDropshipAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}
