#pragma once

#include "Camera/Mode/TerCameraMode.h"
#include "GameplayTagContainer.h"
#include "TerCameraMode_Sequence.generated.h"

class ACharacter;
class ACineCameraActor;
class ALevelSequenceActor;
class UDefaultLevelSequenceInstanceData;
class ULevelSequence;
class ULevelSequencePlayer;
class UTerSequenceCameraData;

/**
 * Adapts authored Level Sequences to the Ter camera stack.
 * Sequencer owns camera/animation evaluation; this mode owns request selection and lifecycle only.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_Sequence : public UTerCameraMode
{
	GENERATED_BODY()

public:
	virtual void OnActivation() override;
	virtual void ResetAfterTeleport() override;
	virtual void ApplySpatialTransition(const FTransform& Transform) override;
	virtual void OnDeactivation() override;
	virtual bool HasProfile(FGameplayTag ProfileTag) const override;

protected:
	virtual void UpdateView(float DeltaTime) override;

	/** Hard-referenced catalog selected by the mode Blueprint. */
	UPROPERTY(EditDefaultsOnly, Category="Sequence Camera")
	TObjectPtr<UTerSequenceCameraData> SequenceData;

	// --- 시퀀스 중심 위치 추적 -----------------------------
	/** 대상의 이동량을 촬영 위치에 반영한다. 진입 시 회전 기준과 시퀀스 키는 유지한다. */
	UPROPERTY(EditDefaultsOnly, Category="Sequence Camera", meta=(DisplayName="Follow Target Location", ToolTip="시퀀스 진입 이후 대상의 월드 이동량(cm)을 카메라에 반영합니다. 회전은 추적하지 않습니다. 기본값: 비활성."))
	bool bFollowTargetLocation = false;

private:
	enum class EPlaybackPhase : uint8
	{
		None,
		Entry,
		Transition,
		Idle,
		Exit
	};

	struct FRequestContext
	{
		int32 Id = INDEX_NONE;
		FGameplayTag ProfileTag;
		TWeakObjectPtr<AActor> TargetActor;
		bool bTargetWasProvided = false;
	};

	void StartSession();
	void ChangeProfile(const FGameplayTag& PreviousProfileTag);
	void BeginClose();
	void StartIdle();
	void AdvanceFinishedSequence();

	bool PlaySequence(ULevelSequence* Sequence, EPlaybackPhase NewPhase, bool bLoop,
		bool bBindCharacter, bool bReverse = false);
	bool EnsurePlaybackObjects(ULevelSequence* InitialSequence);
	void StopPlayback();
	void DestroyPlaybackObjects();

	void CaptureInitialViewAndControlRotation();
	void CaptureTransformOrigin();
	ACharacter* ResolveSequenceCharacter() const;
	void UpdateTargetLocationOffset();
	void ReadSequenceCameraView(float DeltaTime);
	void BeginInternalBlend(float Duration);

	FRequestContext RequestContext;
	bool bRequestContextInitialized = false;
	bool bSessionActive = false;
	bool bClosing = false;

	FGameplayTag ActiveProfileTag;
	FTransform TransformOrigin = FTransform::Identity;
	FVector TargetLocationOffset = FVector::ZeroVector;
	FRotator CapturedControlRotation = FRotator::ZeroRotator;
	EPlaybackPhase PlaybackPhase = EPlaybackPhase::None;
	bool bUseSequenceCameraView = false;

	FTerCameraModeView InternalBlendFromView;
	float InternalBlendElapsed = 0.0f;
	float InternalBlendDuration = 0.0f;
	bool bInternalBlendActive = false;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> SequencePlayer;

	UPROPERTY(Transient)
	TObjectPtr<ACineCameraActor> SequenceCameraActor;

	UPROPERTY(Transient)
	TObjectPtr<UDefaultLevelSequenceInstanceData> SequenceInstanceData;
};
