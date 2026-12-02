// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Player/TerPlayerAttackMessage.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TransformMotion/Effect/TerPresentationTransitionEffect.h"
#include "TransformMotion/TerPresentationMotionTypes.h"
#include "TransformMotion/TerTransformTransitionTypes.h"
#include "TerWeaponPresentationComponent.generated.h"

class UAnimNotifyState;
class UMeshComponent;
class UNiagaraSystem;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UTerAttackMotionData;
class UTerFloatingMotionComponent;
class UTerPresentationTransitionEffect_Dissolve;
class UTerSmearEffectPreset;
class UTerTransformFollowComponent;
class UTerTransformTransitionComponent;
class UTerTransformTransitionStrategy;
struct FAnimNotifyEvent;
struct FAnimNotifyEventReference;

struct FTerWeaponSmearNotifyRequest
{
	TWeakObjectPtr<USkeletalMeshComponent> MeshComponent;
	TWeakObjectPtr<ATerPresentationActor> PresentationActor;
	const FAnimNotifyEvent* NotifyEvent = nullptr;
	int32 MontageInstanceId = INDEX_NONE;
	int32 RequestId = INDEX_NONE;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FTerWeaponPresentationStateChanged,
	FTerEquipmentSlot,
	EquipmentSlot,
	ETerWeaponPresentationState,
	PresentationState);

/** A ghost copy left at the weapon's old place, with the effect units that make it disappear. */
USTRUCT()
struct FTerPresentationGhostRun
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<ATerPresentationActor> Ghost;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerPresentationTransitionEffect>> Effects;

	/** The ghost hangs on the Stowed anchor, so Follow and Floating must keep running until it is gone. */
	bool bOnStowedAnchor = false;
	uint64 RunSerial = 0;
};

/** One template's runtime copies, including checked-out instances and its bounded idle list. */
USTRUCT()
struct FTerPresentationEffectPool
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UTerPresentationTransitionEffect> Template;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerPresentationTransitionEffect>> Instances;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerPresentationTransitionEffect>> IdleEffects;
};

USTRUCT()
struct FTerPresentationIdleGhost
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<ATerPresentationActor> Ghost;

	bool bActorTickEnabled = false;
	TArray<TWeakObjectPtr<UActorComponent>> TickingComponents;
};

USTRUCT()
struct FTerPresentedMeshEntry
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<ATerPresentationActor> PresentationActor;

	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> MeshComponent;

	UPROPERTY(Transient)
	TObjectPtr<UTerTransformFollowComponent> FollowComponent;

	UPROPERTY(Transient)
	TObjectPtr<UTerFloatingMotionComponent> FloatingMotionComponent;

	UPROPERTY(Transient)
	TObjectPtr<UTerTransformTransitionComponent> TransitionComponent;

	FName StowedTargetSocketName;
	FTransform StowedTargetTransform;
	FTerTransformFollowSettings FollowSettings;
	FTerFloatingMotionSettings FloatingMotionSettings;
	FName ActionSocketName;
	FTransform ActionRelativeTransform;
	FTransform ActiveActionRelativeTransform = FTransform::Identity;
	ETerWeaponPresentationState PresentationState = ETerWeaponPresentationState::Stowed;

	/** Effect unit templates from the weapon's presentation data. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerPresentationTransitionEffect>> TransitionEffects;

	/** Running copies acting on the real weapon. A new transition supersedes them. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerPresentationTransitionEffect>> ActiveRealEffects;

	/** Ghosts still disappearing. They outlive newer transitions and end on their own. */
	UPROPERTY(Transient)
	TArray<FTerPresentationGhostRun> GhostRuns;

	UPROPERTY(Transient)
	TArray<FTerPresentationIdleGhost> IdleGhosts;

	UPROPERTY(Transient)
	TArray<FTerPresentationEffectPool> EffectPools;

	bool bRemoving = false;
	uint64 EntrySerial = 0;
	uint64 OperationSerial = 0;

	/** World time of the last Action→Stowed that a quick draw may still take back; negative when there is none. */
	double StowedFromTime = -1.0;
	/** Hand pose the weapon left on that stow. */
	FTransform StowedFromTransform;
	/** Ghost that stow left in the hand. */
	TWeakObjectPtr<ATerPresentationActor> StowedFromGhost;
	/** Stowed anchor is a tail sheath (UTerTailSheathComponent): Floating sits on it directly, no follow lag or float. */
	bool bSheathed = false;
	/** The tail sheath dissolve (SetSheathVisibility) last wrote this weapon's dissolve parameter. */
	bool bSheathDissolveApplied = false;
	bool bStowedHidden = false;
};

/** Character-owned runtime presentation for equipped weapons. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWeaponPresentationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerWeaponPresentationComponent();

	/** TransitionEffects are templates played when the weapon moves between Stowed and Action; ghost units need a presentation actor. */
	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation", meta=(AutoCreateRefTerm="TransitionEffects"))
	bool SetEquipmentVisual(
		FTerEquipmentSlot EquipmentSlot,
		TSubclassOf<ATerPresentationActor> PresentationActorClass,
		FName StowedTargetSocketName,
		const FTransform& StowedTargetTransform,
		const FTerTransformFollowSettings& FollowSettings,
		const FTerFloatingMotionSettings& FloatingMotionSettings,
		const FTransform& ActionRelativeTransform,
		const TArray<UTerPresentationTransitionEffect*>& TransitionEffects);

	/** Without a presentation actor there is no ghost, so only effect units on the real weapon play. */
	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation", meta=(AutoCreateRefTerm="TransitionEffects"))
	bool SetEquipmentSkeletalVisual(
		FTerEquipmentSlot EquipmentSlot,
		USkeletalMesh* PresentationMesh,
		FName StowedTargetSocketName,
		const FTransform& StowedTargetTransform,
		const FTerTransformFollowSettings& FollowSettings,
		const FTerFloatingMotionSettings& FloatingMotionSettings,
		const FTransform& ActionRelativeTransform,
		const TArray<UTerPresentationTransitionEffect*>& TransitionEffects);

	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation")
	bool ClearEquipmentVisual(FTerEquipmentSlot EquipmentSlot);

	/**
	 * Re-resolves every entry's stowed anchor after a tail sheath appeared or went away. Only the stowed parent moves
	 * (Floating onto the sheath anchor, or back onto Follow), so running effects and the quick-draw take-back survive.
	 */
	void RefreshStowedTargets();

	/**
	 * Tail sheath dissolve (UTerTailSheathComponent): how visible the weapons seated on the sheath are (0 = gone, 1 = as is).
	 * Combined with the weapon's own draw/stow dissolve (min) and written with that weapon's own Dissolve effect unit (parameter,
	 * values, direction). A weapon that leaves the sheath (drawn, returned to floating) gets its own value back. Safe to call
	 * every tick; call it after this component's tick so it is the frame's last write.
	 */
	void SetSheathVisibility(float Visibility);

	/** Dissolve unit the sheath reuses: the Real Dissolve unit of a weapon seated on the sheath (else of any weapon), or null. */
	const UTerPresentationTransitionEffect_Dissolve* FindSheathDissolveTemplate() const;

	/** Shortest and longest Real Dissolve Duration among the weapons seated on the sheath (s). False when there is none. */
	bool GetSheathDissolveTimes(float& OutShortest, float& OutLongest) const;

	/** True while a weapon whose stowed target is this socket name is drawn (Action state). The wings open per weapon. */
	bool IsStowedTargetDrawn(FName StowedTargetSocketName) const;

	/** WingMount uses a wing seat first, then a tail sheath seat. Hidden and Floating bypass both. */
	static USceneComponent* FindStowAnchor(const AActor* Owner, FName StowedTargetSocketName);

	/** Only one weapon may be in Action state. Transitioning one stows the previous Action weapon. */
	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation")
	bool SetWeaponPresentationState(FTerEquipmentSlot EquipmentSlot, ETerWeaponPresentationState PresentationState,
		const UTerAttackMotionData* AttackMotion = nullptr, FName ActionSocketOverride = NAME_None);

	/** Explicit action data; stows any other Action weapon. Use an empty ActionTag for non-attack actions. */
	bool SetWeaponPresentationStateWithAction(
		FTerEquipmentSlot EquipmentSlot,
		ETerWeaponPresentationState PresentationState,
		FName MotionActionSocketName,
		const FTransform& MotionActionRelativeTransform,
		const FGameplayTag& ActionTag);

	UFUNCTION(BlueprintPure, Category="Ter|WeaponPresentation")
	UMeshComponent* GetPresentedMesh(FTerEquipmentSlot EquipmentSlot) const;

	UFUNCTION(BlueprintPure, Category="Ter|WeaponPresentation")
	ATerPresentationActor* GetPresentedActor(FTerEquipmentSlot EquipmentSlot) const;

	ATerPresentationActor* GetActionPresentedActor() const { return GetPresentedActor(ActionEquipmentSlot); }
	USceneComponent* GetStowedAnchorForActor(const ATerPresentationActor* Actor) const;
	const UTerPresentationTransitionEffect_Dissolve* GetDissolveForActor(const ATerPresentationActor* Actor, bool bDisappearing = false) const;

	/**
	 * 손으로 이동이 끝난 실제 Action 무기만 반환합니다. 잔상은 소켓 목록 대신 이 메시의 월드 Transform을 저장합니다.
	 * 기본적으로 Stowed/부유/이동 중인 무기와 전환 Ghost는 제외합니다.
	 * bIncludeTransitioning은 지정 포즈 잔상용으로, 손으로 전환 중인 실제 Action 무기도 포함합니다.
	 */
	void GetHandPresentedMeshes(TArray<TObjectPtr<UMeshComponent>>& OutMeshes, bool bIncludeTransitioning = false) const;

	/** Identifies real equipped meshes, so an explicit component selection cannot bypass the hand-only rule. */
	bool IsPresentedMesh(const UMeshComponent* Mesh) const;

	/** Intended hand offset, independent of the weapon's visual transition. */
	bool GetActionAttachmentTransform(const USceneComponent* Attachment, FTransform& OutTransform) const;

	/** Returns true when the action weapon handles the smear. Null EffectPreset uses the weapon's AttackSmearEffectPreset. */
	bool StartNotifySmear(USkeletalMeshComponent* MeshComponent, const FAnimNotifyEventReference& EventReference,
		UTerSmearEffectPreset* EffectPreset = nullptr);
	/** Returns true when a weapon smear started by StartNotifySmear was ended. */
	bool EndNotifySmear(USkeletalMeshComponent* MeshComponent, const FAnimNotifyEventReference& EventReference);

	void StartNotifyTrail(USkeletalMeshComponent* MeshComponent, const FAnimNotifyEventReference& EventReference,
		UNiagaraSystem* OverrideSystem);
	void UpdateNotifyTrail(USkeletalMeshComponent* MeshComponent, const UAnimNotifyState* NotifyState,
		const FAnimNotifyEventReference& EventReference, float DeltaSeconds);
	void EndNotifyTrail(USkeletalMeshComponent* MeshComponent, const UAnimNotifyState* NotifyState,
		const FAnimNotifyEventReference& EventReference);

	UPROPERTY(BlueprintAssignable, Category="Ter|WeaponPresentation")
	FTerWeaponPresentationStateChanged OnWeaponPresentationStateChanged;

	/**
	 * Moves an Action weapon to a new hand socket or offset, for example between combo steps. Transition effects do not
	 * play there: units that change the weapon's look keep running, and a unit that was moving it is replaced by this move.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Weapon Presentation|Transition")
	FTerTransformTransitionSettings TransitionSettings;

	/** Path of the move to a new hand socket. When unset, the weapon snaps to the new socket. */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadWrite, Category="Weapon Presentation|Transition")
	TObjectPtr<UTerTransformTransitionStrategy> TransitionStrategy;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|WeaponPresentation", meta=(DisplayName="On Weapon Presentation State Changed"))
	void ReceiveWeaponPresentationStateChanged(FTerEquipmentSlot EquipmentSlot, ETerWeaponPresentationState PresentationState);
	virtual void ReceiveWeaponPresentationStateChanged_Implementation(
		FTerEquipmentSlot EquipmentSlot,
		ETerWeaponPresentationState PresentationState);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
	void ClearPresentedMeshes();
	/** An animation notify asked to stow early: the Action weapon starts leaving now instead of when the action ends. */
	void HandleWeaponStowMessage(FGameplayTag Channel, const FTerPlayerWeaponStowMessage& Message);

	bool InitializePresentedMesh(
		FTerEquipmentSlot EquipmentSlot,
		UMeshComponent* MeshComponent,
		FName StowedTargetSocketName,
		const FTransform& StowedTargetTransform,
		const FTerTransformFollowSettings& FollowSettings,
		const FTerFloatingMotionSettings& FloatingMotionSettings,
		const FTransform& ActionRelativeTransform,
		const TArray<UTerPresentationTransitionEffect*>& TransitionEffects,
		ATerPresentationActor* PresentationActor = nullptr);
	bool AttachPresentedMesh(
		FTerPresentedMeshEntry& Entry,
		ETerWeaponPresentationState PresentationState,
		bool bSnapToTarget = false,
		const FGameplayTag& ActionTag = FGameplayTag(),
		uint64* OutOperationSerial = nullptr);
	void SyncAttackTraceWeaponMesh() const;
	void RemovePresentedMesh(FTerEquipmentSlot EquipmentSlot);

	/**
	 * Starts the weapon's effect units for a change of place. A ghost appears at GhostTransform, attached to GhostAnchor
	 * when given. Returns true when a unit places the real weapon itself.
	 */
	bool StartTransitionEffects(
		FTerPresentedMeshEntry& Entry,
		const FTerPresentationTransitionContext& BaseContext,
		const FTransform& GhostTransform,
		USceneComponent* GhostAnchor,
		FName GhostAnchorSocketName,
		float RealVisibility);
	ATerPresentationActor* SpawnGhost(
		FTerPresentedMeshEntry& Entry,
		const FTransform& GhostTransform,
		USceneComponent* AnchorComponent,
		FName AnchorSocketName) const;
	void ReturnGhost(UMeshComponent* EntryMesh, ATerPresentationActor* Ghost);
	UTerPresentationTransitionEffect* AcquireEffect(FTerPresentedMeshEntry& Entry,
		const UTerPresentationTransitionEffect* Template);
	void StopAndReturnEffect(UTerPresentationTransitionEffect* Effect, ETerPresentationEffectStopReason Reason);
	void ReturnEffect(UTerPresentationTransitionEffect* Effect);
	void ClearPools(FTerPresentedMeshEntry& Entry);
	FTerPresentedMeshEntry* FindEntry(uint64 EntrySerial);
	float GetRealVisibility(const FTerPresentedMeshEntry& Entry) const;
	/** bCarryingOnly stops only the units that place the weapon; the others keep running. */
	void StopRealEffects(FTerPresentedMeshEntry& Entry, ETerPresentationEffectStopReason Reason, bool bCarryingOnly = false);
	void StopGhostRuns(FTerPresentedMeshEntry& Entry, ETerPresentationEffectStopReason Reason);
	/**
	 * An attack handing over to a guard (or a guard to an attack) stows the weapon and draws it again at once. A draw
	 * within StowTakeBackSeconds takes the stow back: its ghost and effects end and the weapon returns to the hand pose
	 * it left, so the draw becomes a hand socket change. Returns true when it did.
	 */
	bool TakeBackRecentStow(FTerPresentedMeshEntry& Entry);
	void TickTransitionEffects(FTerEquipmentSlot EquipmentSlot, float DeltaTime);
	/** The Stowed weapon caught up with a jump: replays the transition effects from where it was. */
	void HandleFollowTeleported(const FTransform& FromTransform, const FTransform& ToTransform, FTerEquipmentSlot EquipmentSlot);
	/**
	 * Follow and Floating run while the weapon is Stowed or a ghost still hangs on the Stowed anchor. Avoidance runs only
	 * while the Stowed weapon actually sits on the anchor, not while a unit still carries it there.
	 */
	void RefreshStowedAnchorMotion(FTerPresentedMeshEntry& Entry) const;
	void RefreshStowedVisibility(FTerPresentedMeshEntry& Entry) const;
	/** Seats Floating on a tail sheath anchor (no follow, no float). */
	void SeatOnSheath(FTerPresentedMeshEntry& Entry, USceneComponent* SheathAnchor) const;
	/** The weapon actually rests on the sheath anchor (stowed, transition attached to Floating, Floating on the sheath). */
	bool IsSeatedOnSheath(const FTerPresentedMeshEntry& Entry) const;
	void ApplySheathDissolve(FTerPresentedMeshEntry& Entry, float Visibility) const;
	float SheathVisibility = 1.0f;
	/** Floating back under Follow at the item's stowed target. False when the follow target cannot be resolved. */
	bool ReturnToFloatingAnchor(FTerPresentedMeshEntry& Entry, bool bSnap) const;
	void UpdateTransitionEffectTick();

	UPROPERTY(Transient)
	TMap<FTerEquipmentSlot, FTerPresentedMeshEntry> PresentedMeshes;

	TArray<FTerWeaponSmearNotifyRequest> SmearNotifyRequests;

	FTerEquipmentSlot ActionEquipmentSlot = FTerEquipmentSlot();
	FGameplayMessageListenerHandle WeaponStowListener;
	uint64 NextRunSerial = 0;
	int32 EffectCallbackDepth = 0;
	bool bClearingPresentedMeshes = false;

	static constexpr int32 MaxIdleGhosts = 2;
	static constexpr int32 MaxIdleEffectsPerTemplate = 2;

	/** A draw this soon after a stow keeps the weapon in the hand. */
	static constexpr double StowTakeBackSeconds = 0.1;
};
