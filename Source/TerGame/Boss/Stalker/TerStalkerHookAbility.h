#pragma once

#include "Boss/Stalker/TerStalkerGrabAbility.h"
#include "TerStalkerHookAbility.generated.h"

class AStalkerHookActor;
class ATerCharacter;
class APlayerController;
class UInputComponent;
class UAudioComponent;

UENUM(BlueprintType)
enum class EStalkerHookResult : uint8 { None, Missed, Deflected, Hooked, BrokeFree, Dragged };

// 사슬 갈고리 (user 2026-12-02, 그린): 아래 포트 두 곳에서 갈고리를 쏜다(Boss.Event.Hook.Fire).
// - 쳐냄(패리): 갈고리가 튕겨 나가고 몽타주가 DeflectSection(가장 긴 후딜)으로 간다.
// - 피함/빗나감: 두 갈고리가 다 바닥에 떨어지면 RetractSection(보통 후딜).
// - 맞음: 조작을 막고 보스 집게 쪽으로 끊어 당긴다(ReelSection 반복). 짧은 연타 QTE를 채우면 사슬이 끊겨
//   풀려난다(SnapSection, 보상 없음). 못 채우고 집게까지 끌려오면 기존 그랩(GrabSuccess~)으로 이어진다.
// AttackMontage는 갈고리 구간 뒤에 그랩 몽타주 구간(GrabSuccess/GrabHold/GrabEscape/GrabThrow/GrabPry)을 붙인다.
UCLASS(Blueprintable)
class TERGAME_API UStalkerHookAbility : public UStalkerGrabAbility
{
	GENERATED_BODY()

public:
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(BlueprintReadOnly, Category="Stalker|Hook")
	EStalkerHookResult HookResult = EStalkerHookResult::None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook")
	TSubclassOf<AStalkerHookActor> HookClass;

	// One hook per port. The first aims at the target, the others beside it (the dodge side).
	// The lower face ports have no bones: each port is a bone plus an offset in that bone's space (pre mesh scale).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook")
	TArray<FName> HookSockets = {TEXT("head"), TEXT("head")};

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook")
	TArray<FVector> HookSocketOffsets = {FVector(-7.5f, -65.7f, 2.0f), FVector(7.5f, -65.7f, 2.0f)};

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook", meta=(ClampMin="1", Units="cm/s"))
	float HookSpeed = 2600.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook", meta=(ClampMin="1", Units="cm"))
	float HookMaxRange = 2400.0f;

	// Aim lead on the target's velocity.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook", meta=(ClampMin="0", Units="s"))
	float AimLeadTime = 0.2f;

	// The second hook aims this far beside the target, on the side it is moving to (random when standing).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook", meta=(ClampMin="0", Units="cm"))
	float SideAimOffset = 350.0f;

	// Hooks aim at this height above the target's feet.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook", meta=(Units="cm"))
	float AimHeight = 90.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook")
	FName ReelSection = TEXT("HookReel");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook")
	FName SnapSection = TEXT("HookSnap");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook")
	FName DeflectSection = TEXT("HookDeflect");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook")
	FName RetractSection = TEXT("HookRetract");

	// ---- Pull ----
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook|Pull", meta=(ClampMin="1", Units="cm/s"))
	float PullSpeed = 750.0f;

	// Ease-in of the pull speed right after the hook bites (the drag itself is smooth, user 2026-12-02).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook|Pull", meta=(ClampMin="0", Units="s"))
	float PullRampTime = 0.25f;

	// The hook snaps onto this bone of the hooked player's mesh (the chest).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook|Pull")
	FName LatchBone = TEXT("spine_05");

	// The player is pulled straight in along the boss's centre line (not toward the claw, which sits off to one side)
	// and captured when this close (2D) to the claw's point on that line.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook|Pull", meta=(ClampMin="1", Units="cm"))
	float ArriveDistance = 260.0f;

	// Safety: captured anyway after this long (e.g. the drag is blocked by a wall).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook|Pull", meta=(ClampMin="0.5", Units="s"))
	float MaxPullTime = 4.0f;

	// Short mash while dragged: fill it to break free. The drag always lasts at least this long plus a beat.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook|Pull", meta=(ClampMin="0.1", Units="s"))
	float PullQTETime = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook|Pull", meta=(ClampMin="1"))
	int32 PullPressesToBreak = 6;

	// Player montage while dragged (optional).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stalker|Hook|Pull")
	TObjectPtr<UAnimMontage> DraggedMontage;

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	AActor* GetTarget() const;
	void FireHooks();
	bool HandleHookContact(AStalkerHookActor* Hook, AActor* Actor, const FHitResult& Hit);
	void HandleHookSpent(AStalkerHookActor* Hook);
	void RetractHooks(const AStalkerHookActor* Except);
	void ClearHooks();

	void StartPull(ATerCharacter* Player);
	void TickPull();
	void EndPull();
	void OnPullMashPressed();
	void BreakFree();
	void PublishPullGauge(bool bVisible, bool bStarted = false, bool bPulse = false) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AStalkerHookActor>> Hooks;
	TWeakObjectPtr<AStalkerHookActor> LatchedHook;

	TWeakObjectPtr<ATerCharacter> PulledPlayer;
	TWeakObjectPtr<APlayerController> PullController;
	UPROPERTY(Transient)
	TObjectPtr<UInputComponent> PullInput;
	FGuid PullSessionId;
	FTimerHandle PullTick;
	// Chain winch loop (Hook.Reel) for exactly as long as the drag lasts; faded out in EndPull.
	TWeakObjectPtr<UAudioComponent> ReelSound;
	double PullStartTime = 0.0;
	double LastPullTime = 0.0;
	FVector GetPullTarget() const;
	float PullSpeedThisTime = 0.0f;
	float PullGauge = 0.0f;
	bool bPulling = false;
	bool bPullQTEOpen = false;
	bool bPullLocked = false;
};
