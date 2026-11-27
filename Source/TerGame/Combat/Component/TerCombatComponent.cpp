#include "Combat/Component/TerCombatComponent.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatDefenseMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "TerLogChannels.h"
#include "TimerManager.h"

namespace TerCombatComponentPrivate
{
	struct FReactionRules
	{
		int32 Priority;
		int32 StageOrder;
		bool bAllowRestart;
	};

	// Fixed groups keep every authored stage below guard break and armor depletion.
	static FReactionRules GetReactionRules(const FTerCombatReactionResult& Result)
	{
		switch (Result.Reaction)
		{
		case ETerCombatReaction::Death: 
			return { 4, 0, false }; // EnterDeath uses a separate path.
		case ETerCombatReaction::ArmorDepleted:
			return { 3, 0, true };
		case ETerCombatReaction::GuardBroken: 
			return { 2, 0, true };
		case ETerCombatReaction::PoiseBroken:
		{
			const FTerCombatReactionStageDefinition* Definition = TerCombatReactionStages::FindDefinition(Result.ReactionStage);
			if (Definition && Definition->Order > 0)
			{
				return
				{
					1,
					Definition->Order,
					true
				};
			}

			return
			{
				-1,
				0,
				false
			};
		}
		case ETerCombatReaction::GuardHit:
		case ETerCombatReaction::PerfectGuard:
			return { 0, 0, false };
		default: 
			return { -1, 0, false };
		}
	}

	static int32 CompareReactionRules(const FReactionRules& A, const FReactionRules& B)
	{
		if (A.Priority != B.Priority)
			return A.Priority > B.Priority ? 1 : -1;
		
		return A.StageOrder == B.StageOrder ? 0 : (A.StageOrder > B.StageOrder ? 1 : -1);
	}
}

UTerCombatComponent::UTerCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerCombatComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent)
{
	if (AbilitySystemComponent.Get() == InAbilitySystemComponent)
	{
		return;
	}

	UninitializeFromAbilitySystem();
	AbilitySystemComponent = InAbilitySystemComponent;
	PoiseComponent = GetOwner() ? GetOwner()->FindComponentByClass<UTerPoiseComponent>() : nullptr;
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ClearOwnedStateTags();
	}
	if (AbilitySystemComponent.Get())
	{
		OnAbilitySystemInitialized.Broadcast();
	}
}

void UTerCombatComponent::UninitializeFromAbilitySystem()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HarmlessStaggerTimerHandle);
		if (UTerTimeControlSubsystem* TimeControl = World->GetSubsystem<UTerTimeControlSubsystem>())
		{
			TimeControl->CancelHitStop(GetOwner());
		}
	}
	StopReactionAnimation();
	StopHitRecoveryMontage();
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		if (GetOwner() && GetOwner()->HasAuthority() && AbilitySystem->GetAvatarActor() == GetOwner())
		{
			ClearOwnedStateTags();
		}
	}

	AbilitySystemComponent.Reset();
	PoiseComponent.Reset();
	StateWindows.Reset();
	ReactionMontageOverrides.Reset();
	ActiveReactionResult = FTerCombatReactionResult();
	ActiveGuardReaction = ETerCombatReaction::None;
	bDead = false;
}

void UTerCombatComponent::HandleAttackResolved(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution)
{
}

void UTerCombatComponent::HandleDamageResolved(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || !GetOwner() || !GetOwner()->HasAuthority() || bDead)
	{
		return;
	}

	if (Resolution.DefenseResult != ETerDamageDefenseResult::None)
	{
		BroadcastDefenseMessage(EffectContext, CombatHitData, Resolution.DefenseResult);
	}

	if (Resolution.bKilled)
	{
		EnterDeath(CombatHitData.GetAttackDirection());
	}
	else
	{
		const FTerCombatReactionResult Result = ResolveHitReaction(CombatHitData, Resolution);
		const ETerCombatReaction Reaction = Result.Reaction;

		if (Reaction != ETerCombatReaction::None)
		{
			const FTerCombatReactionMontages* OneShotMontages = Reaction == ETerCombatReaction::ArmorDepleted && Resolution.bHasArmorDepletedReactionMontages ? &Resolution.ArmorDepletedReactionMontages : nullptr;
			BeginReaction(Result, CombatHitData.GetAttackDirection(), OneShotMontages);
		}
		else if (Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard)
		{
			// 퍼펙트 가드 전용 공격을 막아 내면 가장 큰 가드 모션(밀려나기)으로 받는다.
			BeginGuardReaction(ETerCombatReaction::PerfectGuard, CombatHitData.GetAttackDirection(), Resolution.IncomingPoiseDamage,
				TerCombatReactionStages::NormalizeAttackStage(CombatHitData.GetReactionStage()), CombatHitData.IsPerfectGuardOnly());
		}
		else if (Resolution.DefenseResult == ETerDamageDefenseResult::Guarded)
		{
			BeginGuardReaction(ETerCombatReaction::GuardHit, CombatHitData.GetAttackDirection(), Resolution.IncomingPoiseDamage,
				TerCombatReactionStages::NormalizeAttackStage(CombatHitData.GetReactionStage()));
		}
	}

	if (Resolution.DefenseResult == ETerDamageDefenseResult::None
		&& CombatHitData.ShouldHitStop()
		&& (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f))
	{
		if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
		{
			const UAbilitySystemComponent* SourceAbilitySystem = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
			AActor* Attacker = SourceAbilitySystem
				? SourceAbilitySystem->GetAvatarActor()
				: EffectContext.GetOriginalInstigator();
			TimeControl->RequestHitStop(Attacker, GetOwner(), HitStopDuration, Resolution.PoiseDamage);
		}
	}
}

void UTerCombatComponent::SetReactionMontageOverride(const ETerCombatReaction Reaction, UAnimMontage* Montage)
{
	if (Montage)
	{
		ReactionMontageOverrides.Add(Reaction, Montage);
	}
	else
	{
		ReactionMontageOverrides.Remove(Reaction);
	}
}

void UTerCombatComponent::ClearReactionMontageOverrides()
{
	ReactionMontageOverrides.Reset();
}

bool UTerCombatComponent::IsHarmlessStaggerActive() const
{
	return GetWorld() && GetWorld()->GetTimerManager().IsTimerActive(HarmlessStaggerTimerHandle);
}

bool UTerCombatComponent::PlayHarmlessStagger(const FVector& AttackDirection, float Duration)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetWorld() || IsDead() || IsReacting() || Duration <= 0.0f)
	{
		return false;
	}
	// Companion의 강제 리액션 발생 일단 주석 처리 (신다인)
	//BeginReaction({ ETerCombatReaction::PoiseBroken, TerCombatGameplayTags::Reaction_Light }, AttackDirection);
	if (ActiveReactionResult.Reaction != ETerCombatReaction::PoiseBroken
		|| ActiveReactionResult.ReactionStage != TerCombatGameplayTags::Reaction_Light) return false;
	const uint64 AnimationSerial = ReactionAnimationSerial;
	GetWorld()->GetTimerManager().SetTimer(HarmlessStaggerTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this, AnimationSerial]()
		{
			if (AnimationSerial == ReactionAnimationSerial) FinishReaction();
		}), Duration, false);
	return true;
}

FGuid UTerCombatComponent::AddStateWindow(const FGameplayTag StateTag)
{
	if (!StateTag.IsValid() || !AbilitySystemComponent.IsValid() || bDead)
	{
		return FGuid();
	}

	const FGuid Handle = FGuid::NewGuid();
	StateWindows.Add(Handle, StateTag);
	RefreshStateWindowTag(StateTag);
	return Handle;
}

void UTerCombatComponent::RemoveStateWindow(const FGuid& Handle)
{
	FGameplayTag StateTag;
	if (StateWindows.RemoveAndCopyValue(Handle, StateTag))
	{
		RefreshStateWindowTag(StateTag);
	}
}

void UTerCombatComponent::ClearStateWindows(const FGameplayTag StateTag)
{
	TArray<FGameplayTag> ClearedTags;
	for (auto It = StateWindows.CreateIterator(); It; ++It)
	{
		if (!StateTag.IsValid() || It.Value() == StateTag)
		{
			ClearedTags.AddUnique(It.Value());
			It.RemoveCurrent();
		}
	}
	for (const FGameplayTag& ClearedTag : ClearedTags)
	{
		RefreshStateWindowTag(ClearedTag);
	}
}

void UTerCombatComponent::StopGuardReaction()
{
	if (ActiveGuardReaction == ETerCombatReaction::None)
	{
		return;
	}

	StopReactionAnimation();
	FinishGuardReaction();
}

void UTerCombatComponent::EnterGuardReactionCanMove()
{
	if (ActiveGuardReaction == ETerCombatReaction::None || !ActiveReactionMontage)
	{
		return;
	}

	// The montage keeps playing; it no longer owns the reaction, so its end must not finish anything.
	CanMoveAnimInstance = ReactionAnimInstance;
	CanMoveMontage = ActiveReactionMontage;
	++ReactionAnimationSerial;
	ReactionAnimInstance.Reset();
	ActiveReactionMontage = nullptr;
	ReactionMontageInstanceId = INDEX_NONE;
	FinishGuardReaction();
}

bool UTerCombatComponent::StopCanMoveReactionMontage()
{
	UAnimInstance* AnimInstance = CanMoveAnimInstance.Get();
	UAnimMontage* Montage = CanMoveMontage.Get();
	if (!AnimInstance || !Montage)
	{
		return false;
	}
	CanMoveAnimInstance.Reset();
	CanMoveMontage.Reset();
	if (!AnimInstance->Montage_IsActive(Montage))
	{
		return false;
	}
	AnimInstance->Montage_StopWithBlendOut(Montage->GetBlendOutArgs(), Montage);
	return true;
}

UAnimMontage* UTerCombatComponent::GetActiveCanMoveReactionMontage() const
{
	const UAnimInstance* AnimInstance = CanMoveAnimInstance.Get();
	UAnimMontage* Montage = CanMoveMontage.Get();
	return AnimInstance && Montage && AnimInstance->Montage_IsActive(Montage) ? Montage : nullptr;
}

void UTerCombatComponent::EndHitReaction(int32 MontageInstanceId)
{
	if (bDead || ActiveReactionResult.Reaction != ETerCombatReaction::PoiseBroken ||
		(ActiveReactionResult.ReactionStage != TerCombatGameplayTags::Reaction_Medium &&
			ActiveReactionResult.ReactionStage != TerCombatGameplayTags::Reaction_Large &&
			ActiveReactionResult.ReactionStage != TerCombatGameplayTags::Reaction_Falldown) ||
		MontageInstanceId == INDEX_NONE || MontageInstanceId != ReactionMontageInstanceId)
	{
		return;
	}
	UAnimInstance* AnimInstance = ReactionAnimInstance.Get();
	FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(MontageInstanceId) : nullptr;
	if (!Instance || !Instance->IsActive() || Instance->Montage != ActiveReactionMontage)
	{
		return;
	}
	HitRecoveryAnimInstance = AnimInstance;
	HitRecoveryMontageInstanceId = MontageInstanceId;
	// Old notify/end callbacks must no longer own the reaction state.
	++ReactionAnimationSerial;
	ReactionAnimInstance.Reset();
	ActiveReactionMontage = nullptr;
	ReactionMontageInstanceId = INDEX_NONE;
	FinishReaction();
}

void UTerCombatComponent::StopHitRecoveryMontage()
{
	UAnimInstance* AnimInstance = HitRecoveryAnimInstance.Get();
	const int32 InstanceId = HitRecoveryMontageInstanceId;
	HitRecoveryAnimInstance.Reset();
	HitRecoveryMontageInstanceId = INDEX_NONE;
	FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(InstanceId) : nullptr;
	if (Instance && Instance->Montage)
	{
		// Keep the visual blend, but do not carry the old knockback into the next action.
		Instance->PushDisableRootMotion();
		FMontageBlendSettings BlendOutSettings;
		BlendOutSettings.Blend = Instance->Montage->GetBlendOutArgs();
		BlendOutSettings.BlendMode = Instance->Montage->BlendModeOut;
		BlendOutSettings.BlendProfile = Instance->Montage->BlendProfileOut;
		Instance->Stop(BlendOutSettings);
	}
}

bool UTerCombatComponent::CanCancelReactionWithDash() const
{
	const FTerCombatReactionStageDefinition* Definition = TerCombatReactionStages::FindDefinition(GetActiveReactionStage());
	return GetActiveReaction() == ETerCombatReaction::PoiseBroken && Definition && Definition->bCanCancelWithDash;
}

bool UTerCombatComponent::DoesReactionBlockJump() const
{
	const FTerCombatReactionStageDefinition* Definition = TerCombatReactionStages::FindDefinition(GetActiveReactionStage());
	return GetActiveReaction() == ETerCombatReaction::PoiseBroken && Definition && Definition->bBlocksJump;
}

bool UTerCombatComponent::IsStaggerReaction(const ETerCombatReaction Reaction)
{
	return Reaction == ETerCombatReaction::GuardBroken
		|| Reaction == ETerCombatReaction::PoiseBroken
		|| Reaction == ETerCombatReaction::ArmorDepleted;
}

void UTerCombatComponent::FinishReaction()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(HarmlessStaggerTimerHandle);
	if (bDead || ActiveReactionResult.Reaction == ETerCombatReaction::None)
	{
		return;
	}

	const FTerCombatReactionResult FinishedReaction = ActiveReactionResult;
	StopReactionAnimation();
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
	}
	ActiveReactionResult = FTerCombatReactionResult();
	OnReactionFinished.Broadcast(FinishedReaction);
}

void UTerCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

FTerCombatReactionResult UTerCombatComponent::ResolveHitReaction(const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) const
{
	// Unguarded reactions use the base stage; variants only matter to the guard path.
	const FGameplayTag Stage = TerCombatReactionStages::GetBaseStage(
		TerCombatReactionStages::NormalizeAttackStage(CombatHitData.GetReactionStage()));
	const FTerCombatReactionResult Candidates[] =
	{
		Resolution.DefenseResult == ETerDamageDefenseResult::GuardBroken ? ETerCombatReaction::GuardBroken : ETerCombatReaction::None,
		Resolution.bShouldReactToArmorDepletion ? ETerCombatReaction::ArmorDepleted : ETerCombatReaction::None,
		Resolution.bPoiseBroken && Stage != TerCombatGameplayTags::Reaction_None
			? FTerCombatReactionResult(ETerCombatReaction::PoiseBroken, Stage) : FTerCombatReactionResult()
	};
	FTerCombatReactionResult Selected;
	for (const FTerCombatReactionResult& Candidate : Candidates)
	{
		if (TerCombatComponentPrivate::CompareReactionRules(TerCombatComponentPrivate::GetReactionRules(Candidate),
			TerCombatComponentPrivate::GetReactionRules(Selected)) > 0)
		{
			Selected = Candidate;
		}
	}
	return Selected;
}

UAnimMontage* UTerCombatComponent::ResolveStageReactionMontage(
	const TMap<FGameplayTag, FTerCombatReactionMontages>& StageMontages,
	FGameplayTag ReactionStage, const FVector& AttackDirection) const
{
	while (ReactionStage.IsValid() && ReactionStage != TerCombatGameplayTags::Reaction_None)
	{
		if (const FTerCombatReactionMontages* Montages = StageMontages.Find(ReactionStage))
		{
			if (UAnimMontage* Montage = Montages->Resolve(GetOwner(), AttackDirection)) return Montage;
		}
		ReactionStage = TerCombatReactionStages::GetLowerStage(ReactionStage);
	}
	return nullptr;
}

UAnimMontage* UTerCombatComponent::ResolveReactionMontage(const FTerCombatReactionResult& Result, const FVector& AttackDirection) const
{
	if (Result.Reaction == ETerCombatReaction::PoiseBroken)
	{
		return ResolveStageReactionMontage(ReactionStageMontages, Result.ReactionStage, AttackDirection);
	}
	const TObjectPtr<UAnimMontage>* OverrideMontage = ReactionMontageOverrides.Find(Result.Reaction);
	const FTerCombatReactionMontages* Montages = ReactionMontages.Find(Result.Reaction);
	return OverrideMontage ? OverrideMontage->Get() : Montages ? Montages->Resolve(GetOwner(), AttackDirection) : nullptr;
}

bool UTerCombatComponent::BeginReaction(const FTerCombatReactionResult& InResult, const FVector& AttackDirection, const FTerCombatReactionMontages* OneShotMontages, bool bRestartSameReaction)
{
	const ETerCombatReaction Reaction = InResult.Reaction;
	FTerCombatReactionResult Result(Reaction,
		TerCombatReactionStages::GetBaseStage(TerCombatReactionStages::NormalizeAttackStage(InResult.ReactionStage)));
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || Reaction == ETerCombatReaction::None || Reaction == ETerCombatReaction::Death
		|| (Reaction == ETerCombatReaction::PoiseBroken && Result.ReactionStage == TerCombatGameplayTags::Reaction_None))
	{
		return false;
	}

	if (Reaction == ETerCombatReaction::PoiseBroken && ActiveReactionResult.Reaction == ETerCombatReaction::PoiseBroken)
	{
		const TerCombatComponentPrivate::FReactionRules RequestedRules = TerCombatComponentPrivate::GetReactionRules(Result);
		const TerCombatComponentPrivate::FReactionRules CurrentRules = TerCombatComponentPrivate::GetReactionRules(ActiveReactionResult);
		if (TerCombatComponentPrivate::CompareReactionRules(RequestedRules, CurrentRules) < 0)
		{
			// Keep the stronger stage, but resolve its montage using this hit's direction.
			Result = ActiveReactionResult;
			OneShotMontages = nullptr;
		}
	}

	const TerCombatComponentPrivate::FReactionRules IncomingRules = TerCombatComponentPrivate::GetReactionRules(Result);
	const TerCombatComponentPrivate::FReactionRules ActiveRules = TerCombatComponentPrivate::GetReactionRules(
		IsHarmlessStaggerActive() ? FTerCombatReactionResult(ETerCombatReaction::GuardHit) : ActiveReactionResult);
	const int32 Comparison = TerCombatComponentPrivate::CompareReactionRules(IncomingRules, ActiveRules);
	const bool bCanRestart = Comparison == 0 && (IncomingRules.bAllowRestart || bRestartSameReaction) && Result == ActiveReactionResult;
	if (ActiveReactionResult.Reaction != ETerCombatReaction::None && Comparison <= 0 && !bCanRestart)
	{
		return false;
	}
	if (ActiveReactionResult.Reaction != ETerCombatReaction::None)
	{
		FinishReaction();
		// A synchronous finish subscriber may have started another reaction or detached the ASC.
		if (bDead || ActiveReactionResult.Reaction != ETerCombatReaction::None || AbilitySystemComponent.Get() != AbilitySystem)
		{
			return false;
		}
	}

	ClearGuardReaction();
	ClearStateWindows();
	StopHitRecoveryMontage();
	ActiveReactionResult = Result;
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 1);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, IsStaggered() ? 1 : 0);
	const uint64 BeforeCancelSerial = ReactionAnimationSerial;
	FGameplayTagContainer PreservedAbilities(TerCombatGameplayTags::Ability_EquipmentPassive);
	AppendReactionPreservedAbilityTags(Result, PreservedAbilities);
	AbilitySystem->CancelAbilities(nullptr, &PreservedAbilities);
	if (bDead || ActiveReactionResult != Result || ReactionAnimationSerial != BeforeCancelSerial
		|| AbilitySystemComponent.Get() != AbilitySystem)
	{
		return false;
	}
	if (UTerPoiseComponent* Poise = PoiseComponent.Get())
	{
		Poise->ClearAttackHyperArmor();
	}
	const bool bPlaying = PlayReactionAnimation(Result, AttackDirection, OneShotMontages);
	const uint64 StartedAnimationSerial = ReactionAnimationSerial;
	OnReactionRequested.Broadcast(Result, AttackDirection);
	// Without a montage nothing ends the reaction, which would leave State_Reacting on the owner.
	if (!bPlaying && bFinishReactionWithoutMontage && ActiveReactionResult == Result && ReactionAnimationSerial == StartedAnimationSerial)
	{
		UE_LOG(LogTer, Warning, TEXT("'%s' has no playable montage for reaction %s; finishing it immediately."),
			*GetNameSafe(GetOwner()), *UEnum::GetValueAsString(Reaction));
		FinishReaction();
	}
	return true;
}

void UTerCombatComponent::AppendReactionPreservedAbilityTags(const FTerCombatReactionResult& Result, FGameplayTagContainer& PreservedAbilities) const {}

void UTerCombatComponent::EnterDeath(const FVector& AttackDirection)
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(HarmlessStaggerTimerHandle);
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead)
	{
		return;
	}

	if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
	{
		TimeControl->CancelHitStop(GetOwner());
	}

	ClearGuardReaction();
	ClearStateWindows();
	StopHitRecoveryMontage();
	bDead = true;
	ActiveReactionResult = FTerCombatReactionResult(ETerCombatReaction::Death);
	StopReactionAnimation();
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 1);
	AbilitySystem->CancelAbilities();
	if (UTerPoiseComponent* Poise = PoiseComponent.Get())
	{
		Poise->ClearAttackHyperArmor();
	}
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->GetCharacterMovement()->DisableMovement();
	}
	// 시체는 남기되 이동 차단과 공격 판정 대상에서 제외한다.
	GetOwner()->SetActorEnableCollision(false);
	PlayReactionAnimation(ETerCombatReaction::Death, AttackDirection);
	OnReactionRequested.Broadcast(ETerCombatReaction::Death, AttackDirection);
}

bool UTerCombatComponent::PlayReactionAnimation(const FTerCombatReactionResult& Result, const FVector& AttackDirection, const FTerCombatReactionMontages* OneShotMontages)
{
	StopHitRecoveryMontage();
	const ETerCombatReaction Reaction = Result.Reaction;
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* AnimInstance = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = OneShotMontages ? OneShotMontages->Resolve(Character, AttackDirection) : nullptr;
	if (!Montage)
	{
		Montage = ResolveReactionMontage(Result, AttackDirection);
	}
	if (!AnimInstance || !Montage)
	{
		return false;
	}

	StopReactionAnimation();
	// A new reaction owns the slot now; a stale CanMove montage must not be stopped by movement input.
	CanMoveAnimInstance.Reset();
	CanMoveMontage.Reset();
	if (AnimInstance->Montage_Play(Montage) <= 0.0f)
	{
		return false;
	}
	if (Reaction == ETerCombatReaction::Death)
	{
		// 사망 자세를 유지하도록 이 재생 인스턴스만 마지막 프레임에서 멈춘다.
		if (FAnimMontageInstance* MontageInstance = AnimInstance->GetActiveInstanceForMontage(Montage))
		{
			MontageInstance->bEnableAutoBlendOut = false;
		}
	}

	ReactionAnimInstance = AnimInstance;
	ActiveReactionMontage = Montage;
	const FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(Montage);
	ReactionMontageInstanceId = Instance ? Instance->GetInstanceID() : INDEX_NONE;
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::HandleReactionMontageEnded, ReactionAnimationSerial);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, Montage);
	return true;
}

void UTerCombatComponent::StopReactionAnimation()
{
	++ReactionAnimationSerial;
	UAnimInstance* AnimInstance = ReactionAnimInstance.Get();
	UAnimMontage* Montage = ActiveReactionMontage;
	ReactionAnimInstance.Reset();
	ActiveReactionMontage = nullptr;
	ReactionMontageInstanceId = INDEX_NONE;
	if (AnimInstance && Montage && AnimInstance->Montage_IsActive(Montage))
	{
		AnimInstance->Montage_Stop(0.1f, Montage);
	}
}

void UTerCombatComponent::HandleReactionMontageEnded(UAnimMontage* Montage, const bool bInterrupted, const uint64 AnimationSerial)
{
	if (AnimationSerial != ReactionAnimationSerial || Montage != ActiveReactionMontage)
	{
		return;
	}
	ReactionAnimInstance.Reset();
	ActiveReactionMontage = nullptr;
	ReactionMontageInstanceId = INDEX_NONE;
	if (ActiveGuardReaction != ETerCombatReaction::None)
	{
		FinishGuardReaction();
	}
	else if (!bDead)
	{
		FinishReaction();
	}
}

void UTerCombatComponent::SetGuardReactionPlayRate(const float PlayRate)
{
	UAnimInstance* AnimInstance = ReactionAnimInstance.Get();
	if (AnimInstance && ActiveReactionMontage && ActiveGuardReaction != ETerCombatReaction::None)
	{
		AnimInstance->Montage_SetPlayRate(ActiveReactionMontage, PlayRate);
	}
}

void UTerCombatComponent::BeginGuardReaction(const ETerCombatReaction Reaction, const FVector& AttackDirection,
	const float IncomingPoiseDamage, const FGameplayTag ReactionStage, const bool bHeavyPerfectGuard)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || ActiveReactionResult.Reaction != ETerCombatReaction::None)
	{
		return;
	}

	// Guard stun rule: during a heavy guard, only another GuardKnockback restarts the reaction. Weaker guarded
	// hits are absorbed: listeners still get the request (effects, sound) but the montage, pushback and state stay.
	const bool bForcedKnockback = ReactionStage == TerCombatGameplayTags::Reaction_Falldown_GuardKnockback_Forced;
	const bool bHeavyGuard = (Reaction == ETerCombatReaction::GuardHit
			|| (Reaction == ETerCombatReaction::PerfectGuard && (bHeavyPerfectGuard || bForcedKnockback))) && HeavyGuardHitMontage
		&& ReactionStage.MatchesTag(TerCombatGameplayTags::Reaction_Falldown_GuardKnockback);
	if (!bHeavyGuard && ActiveGuardReaction != ETerCombatReaction::None
		&& AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_HeavyGuard))
	{
		TGuardValue<bool> Absorbing(bAbsorbingGuardReaction, true);
		OnReactionRequested.Broadcast(Reaction, AttackDirection);
		return;
	}

	ClearGuardReaction();
	ActiveGuardReaction = Reaction;
	GuardImpactPoiseDamage = IncomingPoiseDamage;
	GuardImpactReactionStage = ReactionStage;
	if (Reaction == ETerCombatReaction::GuardHit || bHeavyGuard)
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardStun, 1);
	}
	FTerCombatReactionMontages HeavyGuardMontages;
	HeavyGuardMontages.Fallback = bHeavyGuard ? HeavyGuardHitMontage.Get() : nullptr;
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_HeavyGuard, bHeavyGuard ? 1 : 0);
	const bool bPlaying = PlayReactionAnimation(Reaction, AttackDirection, bHeavyGuard ? &HeavyGuardMontages : nullptr);
	OnReactionRequested.Broadcast(Reaction, AttackDirection);
	if (!bPlaying && ActiveGuardReaction == Reaction)
	{
		FinishGuardReaction();
	}
}

void UTerCombatComponent::FinishGuardReaction()
{
	const ETerCombatReaction FinishedReaction = ActiveGuardReaction;
	if (FinishedReaction == ETerCombatReaction::None)
	{
		return;
	}

	ClearGuardReaction();
	OnReactionFinished.Broadcast(FinishedReaction);
}

void UTerCombatComponent::ClearGuardReaction()
{
	if (ActiveGuardReaction == ETerCombatReaction::None)
	{
		return;
	}

	ActiveGuardReaction = ETerCombatReaction::None;
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardStun, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_HeavyGuard, 0);
	}
}

void UTerCombatComponent::BroadcastDefenseMessage(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const ETerDamageDefenseResult DefenseResult)
{
	if (!GetWorld() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	FTerCombatDefenseMessage Message;
	Message.Defender = GetOwner();
	Message.Attacker = EffectContext.GetEffectCauser()
		? EffectContext.GetEffectCauser()
		: EffectContext.GetOriginalInstigator();
	Message.DefenseResult = DefenseResult;
	Message.AttackDirection = CombatHitData.GetAttackDirection();
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Message_Defense, Message);
}

void UTerCombatComponent::RefreshStateWindowTag(const FGameplayTag& StateTag)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem)
	{
		return;
	}

	int32 OpenWindowCount = 0;
	for (const TPair<FGuid, FGameplayTag>& Window : StateWindows)
	{
		if (Window.Value == StateTag)
		{
			++OpenWindowCount;
		}
	}
	AbilitySystem->SetLooseGameplayTagCount(StateTag, OpenWindowCount);
}

void UTerCombatComponent::ClearOwnedStateTags()
{
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardStun, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_HeavyGuard, 0);
	}
}
