// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/TerPlayerCheatExtension.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Currency/TerCurrencyComponent.h"
#include "Skill/TerSkillComponent.h"
#include "Skill/TerSkillTags.h"
#include "World/Progress/TerWorldProgressSubsystem.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPlayerCheatExtension)

void UTerPlayerCheatExtension::TerSkillLearn(const int32 SkillIndex)
{
#if !UE_BUILD_SHIPPING
	APlayerController* Controller = GetPlayerController();
	if (!Controller) return;
	if (SkillIndex < 1 || SkillIndex > 3)
	{
		Controller->ClientMessage(TEXT("TerSkillLearn <1|2|3>: 1 dash +1, 2 max shield +40, 3 unlock Burst 1."));
		return;
	}
	const auto* PlayerState = Controller->GetPlayerState<ATerPlayerState>();
	auto* Skills = PlayerState ? PlayerState->GetSkillComponent() : nullptr;
	if (!Skills)
	{
		Controller->ClientMessage(TEXT("TerSkillLearn: skill component unavailable."));
		return;
	}
	const FGameplayTag SkillTags[] = {TerSkillTags::Dash_ChargeUp1, TerSkillTags::Shield_CapacityUp1, TerSkillTags::Burst_Unlock1};
	bool bSaveRequested = false;
	FString Error;
	const bool bLearned = Skills->LearnSkill(SkillTags[SkillIndex - 1], bSaveRequested, Error);
	Controller->ClientMessage(FString::Printf(TEXT("TerSkillLearn: skill %d %s. Auto save request: %s. %s"),
		SkillIndex, bLearned ? TEXT("learned") : TEXT("not learned"), bSaveRequested ? TEXT("accepted") : TEXT("not accepted"), *Error));
#endif
}

void UTerPlayerCheatExtension::TerSkillLearnAll()
{
#if !UE_BUILD_SHIPPING
	APlayerController* Controller = GetPlayerController();
	if (!Controller) return;
	const auto* PlayerState = Controller->GetPlayerState<ATerPlayerState>();
	auto* Skills = PlayerState ? PlayerState->GetSkillComponent() : nullptr;
	if (!Skills)
	{
		Controller->ClientMessage(TEXT("TerSkillLearnAll: skill component unavailable."));
		return;
	}
	int32 LearnedCount = 0;
	bool bSaveRequested = false;
	FString Error;
	const bool bAllLearned = Skills->LearnAllSkills(LearnedCount, bSaveRequested, Error);
	Controller->ClientMessage(FString::Printf(
		TEXT("TerSkillLearnAll: %s; %d newly learned, %d total. N.U.X unchanged. Auto save request: %s. %s"),
		bAllLearned ? TEXT("all skills learned") : TEXT("incomplete"), LearnedCount, Skills->GetLearnedSkills().Num(),
		bSaveRequested ? TEXT("accepted") : TEXT("not requested or not accepted"), *Error));
#endif
}

void UTerPlayerCheatExtension::TerAddNux(const int32 Amount)
{
#if !UE_BUILD_SHIPPING
	APlayerController* Controller = GetPlayerController();
	UTerCurrencyComponent* Currency = Controller ? UTerCurrencyComponent::GetCurrency(Controller) : nullptr;
	if (!Currency)
	{
		if (Controller) Controller->ClientMessage(TEXT("TerAddNux: currency component unavailable."));
		return;
	}
	const bool bChanged = Amount >= 0 ? (Currency->AddNux(Amount), true) : Currency->TrySpendNux(-Amount);
	Controller->ClientMessage(FString::Printf(TEXT("TerAddNux: %s. N.U.X = %d"),
		bChanged ? TEXT("applied") : TEXT("not enough to spend"), Currency->GetNux()));
#endif
}

void UTerPlayerCheatExtension::TerSkillReset()
{
#if !UE_BUILD_SHIPPING
	APlayerController* Controller = GetPlayerController();
	if (!Controller) return;
	const auto* PlayerState = Controller->GetPlayerState<ATerPlayerState>();
	auto* Skills = PlayerState ? PlayerState->GetSkillComponent() : nullptr;
	if (!Skills)
	{
		Controller->ClientMessage(TEXT("TerSkillReset: skill component unavailable."));
		return;
	}
	bool bSaveRequested = false;
	FString Error;
	const bool bReset = Skills->ResetSkills(bSaveRequested, Error);
	Controller->ClientMessage(FString::Printf(TEXT("TerSkillReset: %s. Auto save request: %s. %s"),
		bReset ? TEXT("skills reset") : TEXT("failed"), bSaveRequested ? TEXT("accepted") : TEXT("not accepted"), *Error));
#endif
}

void UTerPlayerCheatExtension::AttackSpeed(const float Multiplier)
{
#if !UE_BUILD_SHIPPING
	APlayerController* Controller = GetPlayerController();
	if (!Controller)
	{
		return;
	}
	if (!FMath::IsFinite(Multiplier) || Multiplier <= 0.0f)
	{
		Controller->ClientMessage(TEXT("AttackSpeed: enter a positive multiplier. Example: AttackSpeed 3"));
		return;
	}
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Controller->GetPawn());
	if (!AbilitySystem || !AbilitySystem->IsOwnerActorAuthoritative() ||
		!AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetAttackSpeedMultiplierAttribute()))
	{
		Controller->ClientMessage(TEXT("AttackSpeed: requires an authoritative player with initialized attributes."));
		return;
	}
	const FGameplayAttribute Attribute = UTerPlayerAttributeSet::GetAttackSpeedMultiplierAttribute();
	AbilitySystem->SetNumericAttributeBase(Attribute, Multiplier);
	Controller->ClientMessage(FString::Printf(
		TEXT("AttackSpeed base=%g, current=%g (applies on the next Ter Attack Speed notify)."),
		AbilitySystem->GetNumericAttributeBase(Attribute), AbilitySystem->GetNumericAttribute(Attribute)));
#endif
}

void UTerPlayerCheatExtension::TerPlayerCheatMode(const int32 Mode)
{
#if !UE_BUILD_SHIPPING
	if (UTerPlayerCombatComponent* Combat = GetPlayerCombat())
	{
		if (Combat->SetCheatMode(Mode))
		{
			UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: mode=%d (0 normal, 1 Health protected, 2 invincible + super armor). Resets on pawn/ASC teardown."), Mode);
		}
		else
		{
			UE_LOG(LogTer, Warning, TEXT("PLAYER CHEAT: mode must be 0, 1 or 2; an initialized AbilitySystem is required."));
		}
	}
#endif
}

void UTerPlayerCheatExtension::TerPlayerHeal()
{
#if !UE_BUILD_SHIPPING
	UTerPlayerCombatComponent* Combat = GetPlayerCombat();
	UAbilitySystemComponent* AbilitySystem = Combat
		? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Combat->GetOwner()) : nullptr;
	if (!AbilitySystem || Combat->IsDead()
		|| !AbilitySystem->HasAttributeSetForAttribute(UTerCharacterAttributeSet::GetHealthAttribute())
		|| AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()) <= 0.0f)
	{
		UE_LOG(LogTer, Warning, TEXT("PLAYER CHEAT: heal requires a living player and initialized Health attributes; it does not revive."));
		return;
	}
	AbilitySystem->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(),
		AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute()));
	UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: Health=%g/%g."),
		AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()),
		AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute()));
#endif
}

void UTerPlayerCheatExtension::TerPlayerInfiniteShield(const int32 Enabled)
{
#if !UE_BUILD_SHIPPING
	if (Enabled != 0 && Enabled != 1)
	{
		UE_LOG(LogTer, Warning, TEXT("PLAYER CHEAT: TerPlayerInfiniteShield requires 0 or 1."));
		return;
	}
	if (UTerPlayerCombatComponent* Combat = GetPlayerCombat())
	{
		if (Combat->SetInfiniteShield(Enabled != 0))
		{
			UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: infinite shield %s; Health damage is unchanged. Resets on pawn/ASC teardown."),
				Enabled ? TEXT("ON") : TEXT("OFF"));
		}
		else
		{
			UE_LOG(LogTer, Warning, TEXT("PLAYER CHEAT: infinite shield requires a living player with initialized shield attributes and positive capacity."));
		}
	}
#endif
}

void UTerPlayerCheatExtension::TerPlayerDie()
{
#if !UE_BUILD_SHIPPING
	UTerPlayerCombatComponent* Combat = GetPlayerCombat();
	UAbilitySystemComponent* ASC = Combat ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Combat->GetOwner()) : nullptr;
	const ATerPlayerController* Controller = Cast<ATerPlayerController>(GetPlayerController());
	if (!Combat || !ASC || Combat->IsDead() || (Controller && Controller->IsTransitionInputBlocked()))
	{
		return;
	}
	ASC->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), 0.0f);
	FTerCombatHitData Hit;
	Hit.SetHitStop(false);
	FTerDamageResolution Resolution;
	Resolution.bKilled = true;
	// Exercise the existing death entry without changing death detection or adding a revive shortcut.
	Combat->HandleDamageResolved(FTerGameplayEffectContext(), Hit, Resolution);
	UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: death requested; automatic respawn follows when enabled. TerRespawn skips the delay."));
#endif
}

void UTerPlayerCheatExtension::TerRespawn()
{
#if !UE_BUILD_SHIPPING
	ATerPlayerController* Controller = Cast<ATerPlayerController>(GetPlayerController());
	const bool bAccepted = Controller && Controller->RequestRespawn();
	UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: respawn %s (requires death, an active gameplay runtime and no other transition)."),
		bAccepted ? TEXT("accepted") : TEXT("rejected"));
#endif
}

void UTerPlayerCheatExtension::TerRespawnStatus()
{
#if !UE_BUILD_SHIPPING
	const ATerPlayerController* Controller = Cast<ATerPlayerController>(GetPlayerController());
	const UTerWorldProgressSubsystem* Progress = Controller && Controller->GetWorld()
		? Controller->GetWorld()->GetSubsystem<UTerWorldProgressSubsystem>() : nullptr;
	if (Controller && Progress)
	{
		const FTerWorldProgressRestPoint Rest = Progress->GetLastRestPoint();
		UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: transition=%s, inputBlocked=%d, pawn=%s, lastRest=%s:%s, currentMap=%s."),
			*UEnum::GetValueAsString(Controller->GetPlayerTransitionState()), Controller->IsTransitionInputBlocked(),
			*GetNameSafe(Controller->GetPawn()), *Rest.MapPackage, *Rest.Id.ToString(), *Progress->GetCurrentMapPackage());
	}
#endif
}

void UTerPlayerCheatExtension::TerPlayerHitSmall(const float DirectionDegrees)
{
	RequestCombatHit(TerCombatGameplayTags::Reaction_Light, DirectionDegrees);
}

void UTerPlayerCheatExtension::TerPlayerHitMiddle(const float DirectionDegrees)
{
	RequestCombatHit(TerCombatGameplayTags::Reaction_Medium, DirectionDegrees);
}

void UTerPlayerCheatExtension::TerPlayerHitLarge(const float DirectionDegrees)
{
	RequestCombatHit(TerCombatGameplayTags::Reaction_Large, DirectionDegrees);
}

void UTerPlayerCheatExtension::TerPlayerHitFalldown(const float DirectionDegrees)
{
	RequestCombatHit(TerCombatGameplayTags::Reaction_Falldown, DirectionDegrees);
}

UTerPlayerCombatComponent* UTerPlayerCheatExtension::GetPlayerCombat() const
{
	const APlayerController* Controller = GetPlayerController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	UTerPlayerCombatComponent* Combat = Pawn ? Pawn->FindComponentByClass<UTerPlayerCombatComponent>() : nullptr;
	if (!Pawn || !Pawn->HasAuthority() || !Combat)
	{
		UE_LOG(LogTer, Warning, TEXT("PLAYER CHEAT: current pawn requires authority and PlayerCombat. Run on standalone or the server player."));
		return nullptr;
	}
	return Combat;
}

void UTerPlayerCheatExtension::RequestCombatHit(const FGameplayTag ReactionStage, const float DirectionDegrees)
{
#if !UE_BUILD_SHIPPING
	UTerPlayerCombatComponent* Combat = GetPlayerCombat();
	if (!Combat || !FMath::IsFinite(DirectionDegrees))
	{
		return;
	}
	AActor* Target = Combat->GetOwner();
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!AbilitySystem || Combat->IsDead())
	{
		return;
	}

	// Combat montage selection uses the attack's travel direction, opposite the attacker's side.
	const FVector Direction = -Target->GetActorForwardVector().RotateAngleAxis(
		FMath::Fmod(DirectionDegrees, 360.0f), FVector::UpVector);
	FTerCombatHitDispatchParams Hit;
	Hit.SourceAbilitySystem = AbilitySystem;
	Hit.Target = Target;
	Hit.SourceObject = this;
	Hit.HitId = TEXT("TerPlayerHit");
	Hit.AttackDirection = Direction;
	Hit.ReactionStage = ReactionStage;
	Hit.FixedDamage = 1.0f;
	Hit.PoiseDamage = 100.0f;
	Hit.HitResult = FHitResult(Target, nullptr,
		Target->GetActorLocation() - Direction * Target->GetSimpleCollisionRadius(), -Direction);
	Hit.HitResult.bBlockingHit = true;

	const bool bResolved = FTerCombatHitDispatcher::Dispatch(Hit);
	UE_LOG(LogTer, Log, TEXT("PLAYER CHEAT: hit [%s] damage=1, Poise damage=100 %s (normal defense and Poise rules apply)."),
		*ReactionStage.ToString(), bResolved ? TEXT("resolved") : TEXT("rejected"));
#endif
}
