#pragma once

#include "Components/ActorComponent.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerCrunchIntroComponent.generated.h"

class ALevelSequenceActor;
class APlayerCameraManager;
class APostProcessVolume;
class UAnimMontage;
class ULevelSequence;
class UMaterialInterface;
class USkeletalMeshComponent;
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

	// --- 로컬 플레이어와의 첫 교전을 보류하고 인트로를 요청한다. 보류 중이면 true를 반환한다.
	bool TryStart(AActor* Target);

	// --- 전투 재개 없이 대기 대상과 진행 중인 연출을 정리한다.
	void CancelIntro();

protected:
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

	// --- 시네마틱 동안 월드 FXAA를 적용하고 종료·취소 시 이전 AA 방식으로 복구한다.
	UPROPERTY(EditDefaultsOnly, Category="Crunch Intro|Rendering")
	bool bEnableCinematicFXAA = true;

	void BeginPlay() override;
	void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request) override;

private:
	// --- 메시지 요청과 다이얼로그 완료를 연결한다.
	void HandleEncounter(FGameplayTag Channel, const FTerBossEncounterMessage& Message);
	void HandleAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request);
	UFUNCTION()
	void HandleDialogueFinished(ETerDialoguePlaybackState State, FText Error);
	void FinishAction(bool bSucceeded, FText Error);

	// --- 시퀀스 재생과 플레이어 카메라 복귀를 순서대로 처리한다.
	void PlayLoadedSequence(FGuid RequestId);
	UFUNCTION()
	void HandleSequenceFinished();
	void RestoreGameplayCamera();
	void FinishReturn();
	void ResetSequence();

	// --- 연출에서 변경한 월드·렌더 상태의 적용과 복구를 담당한다.
	void ApplyDesaturation();
	void ClearScene();
	void ApplyCinematicAA();
	void RestoreAntiAliasing();

	// --- 연출 수명 동안만 보유하는 런타임 자원.
	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	UPROPERTY(Transient)
	TObjectPtr<APostProcessVolume> Desaturation;

	TWeakObjectPtr<AActor> PendingTarget;
	TWeakObjectPtr<APlayerCameraManager> CameraManager;
	TWeakObjectPtr<USkeletalMeshComponent> MaskedMesh;
	FTimerHandle ReturnTimer;
	TSharedPtr<FStreamableHandle> SequenceLoad;
	FGameplayMessageListenerHandle EncounterListener;
	FGameplayMessageListenerHandle ActionListener;
	FGuid SessionId;
	FGuid ActionRequestId;

	// --- 복구할 이전 상태. AA 값이 존재할 때만 이 컴포넌트가 복구 책임을 가진다.
	TOptional<int32> PreviousAntiAliasingMethod;
	int32 PreviousStencil = 0;
	int32 IntroStencil = 0;
	bool bPreviousCustomDepth = false;
	bool bOwnsFade = false;
	bool bOwnsMontage = false;
	bool bIntroRequested = false;
};
