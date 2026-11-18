#include "VFX/TerAnimNode_MalfunctionTwitch.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

void FTerAnimNode_MalfunctionTwitch::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
}

void FTerAnimNode_MalfunctionTwitch::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
}

void FTerAnimNode_MalfunctionTwitch::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Source.Update(Context);
}

void FTerAnimNode_MalfunctionTwitch::PreUpdate(const UAnimInstance* InAnimInstance)
{
	if (!bLookedUpComponent)
	{
		bLookedUpComponent = true;
		const AActor* Owner = InAnimInstance ? InAnimInstance->GetOwningActor() : nullptr;
		VFXComponent = Owner ? Owner->FindComponentByClass<UTerArmorVFXComponent>() : nullptr;
	}
	Active.Reset();
	const UTerArmorVFXComponent* Component = VFXComponent.Get();
	const UWorld* World = InAnimInstance ? InAnimInstance->GetWorld() : nullptr;
	// A montage that starts mid-twitch takes over at once instead of shaking under the attack.
	if (Component && World && !InAnimInstance->IsAnyMontagePlaying())
	{
		Now = World->GetTimeSeconds();
		Component->GetActiveTwitches(Now, Active);
	}
}

void FTerAnimNode_MalfunctionTwitch::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	if (Active.IsEmpty())
	{
		return;
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	for (const FTerMalfunctionTwitch& Twitch : Active)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(Twitch.Bone);
		if (MeshIndex == INDEX_NONE)
		{
			continue;
		}
		const FCompactPoseBoneIndex Index = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
		if (Index == INDEX_NONE)
		{
			continue;
		}
		const float Elapsed = static_cast<float>(Now - Twitch.Start);
		const float Envelope = FMath::Sin(UE_PI * FMath::Clamp(Elapsed / Twitch.Duration, 0.0f, 1.0f));
		const float Phase = Elapsed * Twitch.Frequency + Twitch.Seed;
		const float Scale = Twitch.Angle * Envelope;
		const FRotator Delta(FMath::PerlinNoise1D(Phase) * Scale, FMath::PerlinNoise1D(Phase + 31.7f) * Scale,
			FMath::PerlinNoise1D(Phase + 67.3f) * Scale);
		FTransform& Local = Output.Pose[Index];
		Local.SetRotation((Local.GetRotation() * Delta.Quaternion()).GetNormalized());
	}
}

void FTerAnimNode_MalfunctionTwitch::GatherDebugData(FNodeDebugData& DebugData)
{
	DebugData.AddDebugItem(FString::Printf(TEXT("%s (Active: %d)"), *DebugData.GetNodeName(this), Active.Num()));
	Source.GatherDebugData(DebugData);
}
