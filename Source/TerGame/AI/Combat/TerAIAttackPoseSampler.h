#pragma once

#include "CoreMinimal.h"
#include "BoneContainer.h"
#include "BoneIndices.h"

class UAnimSequenceBase;
class USceneComponent;
class USkeletalMeshComponent;
struct FAnimNotifyEventReference;

// Samples all attack sockets from one source pose, without AnimBP blending or IK.
struct TERGAME_API FTerAIAttackPoseSampler
{
	bool Initialize(USkeletalMeshComponent* InAnimationMesh, USceneComponent* TraceMesh,
		const UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference,
		TConstArrayView<FName> SocketNames);
	void Reset();
	bool IsInitialized() const { return !SocketBindings.IsEmpty(); }
	bool MatchesNotify(const FAnimNotifyEventReference& EventReference) const;
	bool GetAnimationTime(const FAnimNotifyEventReference& EventReference, float& OutAnimationTime) const;
	bool Evaluate(float AnimationTime, const FTransform& MeshTransform);
	const FTransform& GetSocketTransform(int32 Index) const { return SocketTransforms[Index]; }
	USkeletalMeshComponent* GetAnimationMesh() const { return AnimationMesh.Get(); }
	float GetStartTime() const { return StartTime; }
	float GetEndTime() const { return EndTime; }

private:
	struct FSocketBinding
	{
		FCompactPoseBoneIndex BoneIndex = FCompactPoseBoneIndex(INDEX_NONE);
		FTransform LocalTransform = FTransform::Identity;
	};

	TWeakObjectPtr<USkeletalMeshComponent> AnimationMesh;
	TWeakObjectPtr<const UAnimSequenceBase> SourceAnimation;
	FBoneContainer PoseBones;
	TArray<FSocketBinding, TInlineAllocator<4>> SocketBindings;
	TArray<FTransform, TInlineAllocator<4>> SocketTransforms;
	float StartTime = 0.0f;
	float EndTime = 0.0f;
	int32 NotifyInstanceId = INDEX_NONE;
	int32 MontageInstanceId = INDEX_NONE;
};
