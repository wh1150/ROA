#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Camera/TerCameraComponent.h"
#include "TerStalkerGrabAbility.generated.h"

class UTerCameraMode;
class UTerGrabHoldComponent;
class ACharacter;
class UTerQTEGate;
class UTerQTEPromptWidget;
class UAnimMontage;

UENUM(BlueprintType)
enum class EStalkerGrabQTEResult : uint8 { None, Escaped, Failed };

/** Capture, lift, timed escape input and minigun punishment. */
UCLASS(Blueprintable)
class TERGAME_API UStalkerGrabAbility : public UStalkerAttackAbility
{
	GENERATED_BODY()

public:
	// 공격 중 이동(UStalkerAttackAbility)을 쓰지 않는다. Grab: 잡기 전 접근과 잡은 뒤 홀드 위치를 자체로 맞춘다.
	virtual bool AllowsAttackMove() const override { return false; }
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UFUNCTION(BlueprintCallable, Category="Stalker|Grab")
	void ReleaseCapturedPlayer();

	UFUNCTION(BlueprintPure, Category="Stalker|Grab")
	ACharacter* GetCapturedPlayer() const;

	UFUNCTION(BlueprintPure, Category="Stalker|Grab")
	bool IsGrabQTEActive() const;

	UPROPERTY(BlueprintReadOnly, Category="Stalker|Grab")
	EStalkerGrabQTEResult QTEResult = EStalkerGrabQTEResult::None;

	// Mash window (teammate feedback 2026-11-24): the gauge must be filled before this runs out, or the boss throws.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab", meta=(ClampMin="0.1", Units="s"))
	float QTETimeLimit = 5.0f;

	// Escape presses needed from an empty gauge (no decay).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab|Mash", meta=(ClampMin="1"))
	int32 MashPressesToEscape = 12;

	// Gauge lost per second (0..1) while not mashing.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab|Mash", meta=(ClampMin="0"))
	float MashDecayPerSecond = 0.15f;

	// The minigun spins this long after the lift before it opens fire; it then fires until the grab ends.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab|Mash", meta=(ClampMin="0", Units="s"))
	float GunSpinUpTime = 1.0f;

	// Bullet damage comes from the pattern's Damage (per bullet).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab|Mash", meta=(ClampMin="0.02", Units="s"))
	float GunFireInterval = 1.0f / 12.0f;

	// Pry sections (pincers closed -> nearly open) scrubbed by the gauge while the mash runs: boss and player.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab|Mash")
	FName PrySection = TEXT("GrabPry");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab|Mash")
	FName PlayerPrySection = TEXT("Pry");

	UFUNCTION(BlueprintPure, Category="Stalker|Grab|Mash")
	float GetEscapeGauge() const { return Gauge; }

	// Unused since the mash QTE (kept for old data).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab", meta=(ClampMin="0.1", Units="s"))
	float PunishFireDuration = 1.5f;

	// Montage sections played after the QTE; Boss.Event.Grab.Release inside each lets the player go.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab")
	FName EscapeSection = TEXT("GrabEscape");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab")
	FName ThrowSection = TEXT("GrabThrow");

	// Player montages: held (lift -> struggle loop), escape flip, thrown (the game's falldown).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab|Player")
	TObjectPtr<UAnimMontage> CaptiveMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab|Player")
	TObjectPtr<UAnimMontage> EscapeMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab|Player")
	TObjectPtr<UAnimMontage> ThrownMontage;

	// Escape: the player kicks off backward, away from the boss (cm/s: horizontal, up).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab")
	FVector2D EscapeLaunch = FVector2D(550.0f, 650.0f);

	// Throw: along the boss's facing (cm/s: horizontal, up).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab")
	FVector2D ThrowLaunch = FVector2D(1100.0f, 350.0f);

	UPROPERTY(EditDefaultsOnly, Category="Stalker|Grab")
	TSubclassOf<UTerQTEPromptWidget> QTEPromptWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab")
	FName GrabSocket = TEXT("claw_outer_l");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab")
	FVector HoldRelativeLocation = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab")
	FRotator HoldRelativeRotation = FRotator::ZeroRotator;

	// Emergency release if the montage or its QTE event is interrupted.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Grab", meta=(ClampMin="0.1", Units="s"))
	float MaxHoldDuration = 12.0f;

	UPROPERTY(EditDefaultsOnly, Category="Stalker|Grab")
	TSubclassOf<UTerCameraMode> GrabCameraModeClass;

	UFUNCTION(BlueprintImplementableEvent, Category="Stalker|Grab")
	void OnPlayerCaptured(ACharacter* Player);

protected:
	virtual bool ShouldProcessAttackTraceHit(const FHitResult& Hit, FName HitId) override;
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;
	// Locks the player in the claw and jumps the attack montage to GrabSuccess (the mash QTE follows from there).
	bool CapturePlayer(class ATerCharacter* Player);
	bool JumpToSection(FName Section) const;

private:
	enum class EGrabPresentationPhase : uint8
	{
		None,
		Capture,
		Mash,
		Escape,
		Throw
	};

	void SetGrabPresentationPhase(EGrabPresentationPhase Phase);
	void ClearGrabPresentation();

	EGrabPresentationPhase GrabPresentationPhase = EGrabPresentationPhase::None;
	TWeakObjectPtr<UTerCameraComponent> GrabCamera;
	FTerCameraRequestHandle GrabCameraRequest;
	FTerScreenEffectHandle GrabScreenEffectHandle;

	void HandlePlayerReleased();
	void HandleEscape();
	void HandleQTETimeout();
	void ClearQTEInput();
	void StartThrow();
	void ReleaseWithLaunch();
	UPROPERTY(Transient)
	TObjectPtr<UTerQTEGate> QTEGate;
	FTimerHandle QTEDeadline;
	FTimerHandle PunishEnd;
	bool bQTEStarted = false;
	UPROPERTY(Transient)
	TObjectPtr<UTerGrabHoldComponent> Hold;
	bool bEndingGrab = false;
	// Set while the player is let go on purpose (escape / throw): the montage finishes the ability.
	bool bReleasingOnCue = false;
	// The held player, kept past Release so its captive montage can be stopped whichever way the hold ends.
	TWeakObjectPtr<ACharacter> HeldPlayer;
	void StopCaptiveMontage();

	// Mash QTE
	void StartMash();
	void OnMashPressed();
	void TickMash();
	void StartGunFire();
	void EndMash();
	void PublishMashGauge(bool bVisible, float TimeLeft, bool bStarted = false, bool bPulse = false) const;
	void ScrubSection(UAnimInstance* Anim, UAnimMontage* Montage, FName Section, float Alpha) const;
	bool bMashActive = false;
	float Gauge = 0.0f;
	float ShownGauge = 0.0f;
	double MashStartTime = 0.0;
	float GunFireWindowSeconds = 0.0f;
	FTimerHandle MashTick;
	FTimerHandle GunSpinUp;
	// MachineGun.SpinUp while the gun readies on the captive (user 2026-12-07); cut when it fires or the grab ends.
	TWeakObjectPtr<class UAudioComponent> GunSpinUpSound;
	void StopGunSpinUpSound();
	UPROPERTY(Transient)
	TObjectPtr<class UInputComponent> MashInput;
	TWeakObjectPtr<class APlayerController> MashController;
	FGuid MashSessionId;
};
