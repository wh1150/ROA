#include "AbilitySystem/TerTimedGameplayEffect.h"

#include "AbilitySystemComponent.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/World.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTimedGameplayEffect)

namespace TerTimeTags
{
	UE_DEFINE_GAMEPLAY_TAG(Data_Duration, "Ter.Time.Data.Duration");
}

namespace TerTimedGameplayEffectPrivate
{
	UTerTimeControlSubsystem* GetTimeControl(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		return World ? World->GetSubsystem<UTerTimeControlSubsystem>() : nullptr;
	}
}

bool UTerTimedDurationGameplayEffectComponent::OnActiveGameplayEffectAdded(
	FActiveGameplayEffectsContainer& ActiveGEContainer, FActiveGameplayEffect& ActiveGE) const
{
	const auto* Effect = Cast<UTerTimedGameplayEffect>(ActiveGE.Spec.Def.Get());
	UAbilitySystemComponent* AbilitySystem = ActiveGEContainer.Owner;
	// Removal replicates; only the authority owns expiry.
	if (!Effect || !AbilitySystem || !ActiveGEContainer.IsNetAuthority()) return true;
	const float Seconds = Effect->GetDurationSeconds(ActiveGE.Spec);
	if (Seconds <= 0.0f) return true;
	if (auto* Time = TerTimedGameplayEffectPrivate::GetTimeControl(AbilitySystem))
	{
		Time->StartEffectTimer(*AbilitySystem, ActiveGE, Effect->Duration.Basis, Seconds);
	}
	return true;
}

UTerTimedGameplayEffect::UTerTimedGameplayEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	GEComponents.Add(CreateDefaultSubobject<UTerTimedDurationGameplayEffectComponent>(TEXT("TerTimedDuration")));
}

float UTerTimedGameplayEffect::GetDurationSeconds(const FGameplayEffectSpec& Spec) const
{
	const float Seconds = Spec.GetSetByCallerMagnitude(TerTimeTags::Data_Duration, false, Duration.Seconds);
	return FMath::IsFinite(Seconds) ? Seconds : 0.0f;
}

bool UTerTimedGameplayEffect::RestartDuration(const UObject* WorldContext, FActiveGameplayEffectHandle Handle, float Seconds)
{
	auto* Time = TerTimedGameplayEffectPrivate::GetTimeControl(WorldContext);
	return Time && Time->RestartEffectTimer(Handle, Seconds);
}

float UTerTimedGameplayEffect::GetTimeRemaining(const UObject* WorldContext, FActiveGameplayEffectHandle Handle)
{
	auto* Time = TerTimedGameplayEffectPrivate::GetTimeControl(WorldContext);
	return Time ? Time->GetEffectTimeRemaining(Handle) : -1.0f;
}

#if WITH_EDITOR
EDataValidationResult UTerTimedGameplayEffect::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = EDataValidationResult::Valid;
	auto Error = [&](const TCHAR* Text)
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("%s: %s"), *GetPathName(), Text)));
		Result = EDataValidationResult::Invalid;
	};
	// A GAS duration would expire on the world timer as well as the Ter clock.
	if (DurationPolicy != EGameplayEffectDurationType::Infinite) Error(TEXT("DurationPolicy는 Infinite여야 함; 지속시간은 Duration(시간 기준 포함)에서 정함"));
	if (!FMath::IsFinite(Duration.Seconds) || Duration.Seconds < 0.0f) Error(TEXT("Duration.Seconds는 0 이상의 유한한 값이어야 함"));
	if (Period.GetValueAtLevel(1.0f) != 0.0f) Error(TEXT("주기 효과(Period)는 아직 Ter 시간 기준을 지원하지 않음"));
	if (!GEComponents.ContainsByPredicate([](const UGameplayEffectComponent* Component)
		{ return Component && Component->IsA<UTerTimedDurationGameplayEffectComponent>(); }))
	{
		Error(TEXT("TerTimedDuration 컴포넌트가 제거됨"));
	}
	// Engine contract: Super runs after own checks so EditorStatusText includes them.
	return CombineDataValidationResults(Result, Super::IsDataValid(Context));
}
#endif
