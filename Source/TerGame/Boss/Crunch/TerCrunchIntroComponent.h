#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerCrunchIntroComponent.generated.h"

class ALevelSequenceActor;
class APlayerCameraManager;
class UAnimMontage;
class UMaterialInterface;
class APostProcessVolume;
class USkeletalMeshComponent;
class ULevelSequence;
class UTerDialogueScriptDataAsset;
enum class ETerDialoguePlaybackState : uint8;
struct FStreamableHandle;
struct FTerBossEncounterMessage;

UCLASS()
class UTerCrunchIntroComponent : public UActorComponent, public ITerDialogueActionReceiver
{
	GENERATED_BODY()

public:
	UTerCrunchIntroComponent();
	bool TryStart(AActor* Target);
	void CancelIntro();

protected:
	void BeginPlay() override;
	void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;

	// --- 조우 시 실행할 CinematicOnly 다이얼로그.
	UPROPERTY(EditDefaultsOnly, Category="Crunch Intro")
	TSoftObjectPtr<UTerDialogueScriptDataAsset> IntroDialogue;

	// --- Camera Cuts와 인트로 연출을 담은 시퀀스. Boss 바인딩 태그로 현재 보스를 지정한다.
	UPROPERTY(EditDefaultsOnly, Category="Crunch Intro")
	TSoftObjectPtr<ULevelSequence> IntroSequence;

	// --- 시퀀스와 함께 재생하는 몽타주.
	UPROPERTY(EditDefaultsOnly, Category="Crunch Intro")
	TSoftObjectPtr<UAnimMontage> IntroMontage;

	// --- Crunch 메시를 제외하고 주변을 탈색하는 포스트 프로세스 머티리얼.
	UPROPERTY(EditDefaultsOnly, Category="Crunch Intro")
	TSoftObjectPtr<UMaterialInterface> DesaturationMaterial;

	// --- 플레이어 카메라 복귀 후 검정 화면을 걷는 시간(초). 페이드 아웃은 시퀀서에서 편집한다.
	UPROPERTY(EditDefaultsOnly, Category="Crunch Intro", meta=(ClampMin="0.01", Units="s"))
	float ReturnFadeDuration = 0.2f;

private:
	void HandleEncounter(FGameplayTag Channel, const FTerBossEncounterMessage& Message);
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	void PlayLoadedSequence(FGuid RequestId);
	UFUNCTION()
	void HandleDialogueFinished(ETerDialoguePlaybackState State, FText Error);
	UFUNCTION()
	void HandleSequenceFinished();
	void RestoreGameplayCamera();
	void FinishReturn();
	void ApplyDesaturation();
	void ClearScene();
	void FinishAction(bool bSucceeded, FText Error);
	void ResetSequence();

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	UPROPERTY(Transient)
	TObjectPtr<APostProcessVolume> Desaturation;

	TWeakObjectPtr<AActor> PendingTarget;
	TWeakObjectPtr<APlayerCameraManager> CameraManager;
	TWeakObjectPtr<USkeletalMeshComponent> MaskedMesh;
	FTimerHandle ReturnTimer;
	int32 PreviousStencil = 0;
	int32 IntroStencil = 0;
	bool bPreviousCustomDepth = false;
	bool bOwnsFade = false;
	bool bOwnsMontage = false;
	TSharedPtr<FStreamableHandle> SequenceLoad;
	FGameplayMessageListenerHandle EncounterListener;
	FGameplayMessageListenerHandle ActionListener;
	FGuid SessionId;
	FGuid ActionRequestId;
	bool bIntroRequested = false;
};
