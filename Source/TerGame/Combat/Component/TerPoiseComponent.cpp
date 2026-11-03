#include "Combat/Component/TerPoiseComponent.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Combat/GAS/TerGE_PoiseDamage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Debug/DebugDrawService.h"
#include "DrawDebugHelpers.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

#if WITH_EDITOR
#include "UObject/UnrealType.h"
#endif

UTerPoiseComponent::UTerPoiseComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerPoiseComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent)
{
	if (AbilitySystemComponent.Get() == InAbilitySystemComponent)
	{
		return;
	}

	UninitializeFromAbilitySystem();
	AbilitySystemComponent = InAbilitySystemComponent;
	RefreshDebugPoiseDisplay();
}

void UTerPoiseComponent::UninitializeFromAbilitySystem()
{
	OnAbilitySystemUninitializing(AbilitySystemComponent.Get());
	StopDebugPoiseDisplay();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
		World->GetTimerManager().ClearTimer(ReactionImmunityTimerHandle);
	}

	AbilitySystemComponent.Reset();
	ClearAttackHyperArmor();
	bReactionImmune = false;
}

FTerPoiseDamageResult UTerPoiseComponent::ApplyPoiseDamage(
	const FGameplayEffectSpecHandle& PoiseDamageSpec,
	const bool bHasArmor,
	const float DamageMultiplier)
{
	FTerPoiseDamageResult Result;
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	const AActor* Owner = GetOwner();
	if (!AbilitySystem || !Owner || !Owner->HasAuthority() || bReactionImmune || !PoiseDamageSpec.IsValid())
	{
		return Result;
	}

	const FGameplayEffectSpec* IncomingSpec = PoiseDamageSpec.Data.Get();
	if (!IncomingSpec || !IncomingSpec->Def || !IncomingSpec->Def->IsA<UTerGE_PoiseDamage>())
	{
		return Result;
	}

	const float RequestedDamage = IncomingSpec->GetSetByCallerMagnitude(
		TerCombatGameplayTags::Data_PoiseDamage, false, 0.0f);
	if (!FMath::IsFinite(RequestedDamage) || RequestedDamage <= 0.0f)
	{
		return Result;
	}

	const float PoiseBefore = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetPoiseAttribute());
	if (PoiseBefore <= 0.0f)
	{
		return Result;
	}

	const float SafeDamageMultiplier = FMath::IsFinite(DamageMultiplier)
		? FMath::Clamp(DamageMultiplier, 0.0f, 1.0f)
		: 1.0f;
	const float MitigatedDamage = RequestedDamage
		* GetEffectiveHyperArmorMultiplier(bHasArmor)
		* SafeDamageMultiplier;
	if (MitigatedDamage <= 0.0f)
	{
		return Result;
	}

	FGameplayEffectSpec AppliedSpec(*IncomingSpec);
	AppliedSpec.SetSetByCallerMagnitude(TerCombatGameplayTags::Data_PoiseDamage, -MitigatedDamage);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(AppliedSpec);

	const float PoiseAfter = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetPoiseAttribute());
	Result.AppliedDamage = FMath::Max(0.0f, PoiseBefore - PoiseAfter);
	if (Result.AppliedDamage <= 0.0f)
	{
		return Result;
	}

	Result.bBroken = PoiseAfter <= 0.0f;
	if (Result.bBroken)
	{
		Result.BreakOverflow = FMath::Max(0.0f, MitigatedDamage - PoiseBefore);
		OnPoiseBroken(AbilitySystem);
		RestorePoiseByRatio(BreakRecoveryRatio);
		UWorld* World = GetWorld();
		bReactionImmune = World && ReactionImmunityDuration > 0.0f;
		if (bReactionImmune)
		{
			World->GetTimerManager().SetTimer(
				ReactionImmunityTimerHandle,
				this,
				&ThisClass::EndReactionImmunity,
				ReactionImmunityDuration,
				false);
		}
	}
	ScheduleFullRecovery();

	return Result;
}

FTerHyperArmorHandle UTerPoiseComponent::AddAttackHyperArmor(const float Multiplier)
{
	FTerHyperArmorHandle Handle;
	Handle.Id = FGuid::NewGuid();
	AttackHyperArmorModifiers.Add(
		Handle.Id,
		FMath::IsFinite(Multiplier) ? FMath::Clamp(Multiplier, 0.0f, 1.0f) : 1.0f);
	return Handle;
}

bool UTerPoiseComponent::UpdateAttackHyperArmor(const FTerHyperArmorHandle Handle, const float Multiplier)
{
	float* ExistingMultiplier = AttackHyperArmorModifiers.Find(Handle.Id);
	if (!ExistingMultiplier)
	{
		return false;
	}
	*ExistingMultiplier = FMath::IsFinite(Multiplier) ? FMath::Clamp(Multiplier, 0.0f, 1.0f) : 1.0f;
	return true;
}

void UTerPoiseComponent::RemoveAttackHyperArmor(const FTerHyperArmorHandle Handle)
{
	AttackHyperArmorModifiers.Remove(Handle.Id);
}

void UTerPoiseComponent::ClearAttackHyperArmor()
{
	AttackHyperArmorModifiers.Reset();
	CompatibilityHyperArmorHandle = FTerHyperArmorHandle();
}

void UTerPoiseComponent::SetAttackHyperArmorMultiplier(const float InMultiplier)
{
	if (!CompatibilityHyperArmorHandle.IsValid())
	{
		CompatibilityHyperArmorHandle = AddAttackHyperArmor(InMultiplier);
		return;
	}
	UpdateAttackHyperArmor(CompatibilityHyperArmorHandle, InMultiplier);
}

void UTerPoiseComponent::ResetAttackHyperArmorMultiplier()
{
	RemoveAttackHyperArmor(CompatibilityHyperArmorHandle);
	CompatibilityHyperArmorHandle = FTerHyperArmorHandle();
}

float UTerPoiseComponent::GetEffectiveHyperArmorMultiplier(const bool bHasArmor) const
{
	const float ArmorMultiplier = bHasArmor
		? FMath::Clamp(ArmorHyperArmorMultiplier, 0.0f, 1.0f)
		: 1.0f;
	float EffectiveMultiplier = ArmorMultiplier;
	for (const TPair<FGuid, float>& Modifier : AttackHyperArmorModifiers)
	{
		EffectiveMultiplier = FMath::Min(EffectiveMultiplier, Modifier.Value);
	}
	return EffectiveMultiplier;
}

bool UTerPoiseComponent::IsReactionImmune() const
{
	return bReactionImmune;
}

void UTerPoiseComponent::SetDrawDebugPoise(const bool bEnabled)
{
	bDrawDebugPoise = bEnabled;
	RefreshDebugPoiseDisplay();
}

#if WITH_EDITOR
void UTerPoiseComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UTerPoiseComponent, bDrawDebugPoise))
	{
		RefreshDebugPoiseDisplay();
	}
}
#endif

void UTerPoiseComponent::RefreshDebugPoiseDisplay()
{
	StopDebugPoiseDisplay();

#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	if (!bDrawDebugPoise || !GetInitializedAbilitySystem() || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	DebugPoiseDrawHandle = UDebugDrawService::Register(
		TEXT("Game"), FDebugDrawDelegate::CreateUObject(this, &ThisClass::DrawDebugPoise));
#endif
}

void UTerPoiseComponent::StopDebugPoiseDisplay()
{
	if (DebugPoiseDrawHandle.IsValid())
	{
		UDebugDrawService::Unregister(DebugPoiseDrawHandle);
		DebugPoiseDrawHandle.Reset();
	}
}

void UTerPoiseComponent::DrawDebugPoise(UCanvas* Canvas, APlayerController* PlayerController)
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	const UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!bDrawDebugPoise || !World || !Owner || !AbilitySystem || !Canvas || !GEngine)
	{
		return;
	}

	if (!PlayerController || PlayerController->GetWorld() != World || !PlayerController->IsLocalController())
	{
		return;
	}

	const FVector Center = Owner->GetActorLocation()
		+ FVector(0.0f, 0.0f, Owner->GetSimpleCollisionHalfHeight() + 25.0f);
	const FVector ScreenPosition = Canvas->Project(Center);
	if (ScreenPosition.Z <= 0.0f || ScreenPosition.X < 0.0f || ScreenPosition.X > Canvas->ClipX
		|| ScreenPosition.Y < 0.0f || ScreenPosition.Y > Canvas->ClipY)
	{
		return;
	}

	const FVector2D Start(ScreenPosition.X - 50.0f, ScreenPosition.Y);
	const FVector2D End(ScreenPosition.X + 50.0f, ScreenPosition.Y);
	const float Poise = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetPoiseAttribute());
	const float MaxPoise = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxPoiseAttribute());
	const float Ratio = MaxPoise > 0.0f ? FMath::Clamp(Poise / MaxPoise, 0.0f, 1.0f) : 0.0f;
	const FLinearColor GaugeColor = bReactionImmune ? FLinearColor::Yellow : FLinearColor(FColor::Cyan);

	Canvas->K2_DrawLine(Start, End, 8.0f, FLinearColor(FColor(48, 48, 48)));
	if (Ratio > 0.0f)
	{
		Canvas->K2_DrawLine(Start, FMath::Lerp(Start, End, Ratio), 4.0f, GaugeColor);
	}
	Canvas->K2_DrawText(GEngine->GetSmallFont(), FString::Printf(TEXT("Poise %.1f / %.1f"), Poise, MaxPoise),
		FVector2D(ScreenPosition.X, ScreenPosition.Y - 20.0f), FVector2D::UnitVector, GaugeColor,
		0.0f, FLinearColor::Black, FVector2D::UnitVector, true);
#endif
}

void UTerPoiseComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

void UTerPoiseComponent::OnPoiseBroken(UAbilitySystemComponent*)
{
}

void UTerPoiseComponent::OnAbilitySystemUninitializing(UAbilitySystemComponent*)
{
}

void UTerPoiseComponent::ScheduleFullRecovery()
{
	if (RecoveryDelay <= 0.0f)
	{
		RestorePoiseToMaximum();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			RecoveryTimerHandle,
			this,
			&ThisClass::RestorePoiseToMaximum,
			RecoveryDelay,
			false);
	}
}

void UTerPoiseComponent::RestorePoiseToMaximum()
{
	RestorePoiseByRatio(1.0f);
}

void UTerPoiseComponent::RestorePoiseByRatio(const float Ratio)
{
	if (UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem())
	{
		const float MaxPoise = AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxPoiseAttribute());
		AbilitySystem->SetNumericAttributeBase(
			UTerCharacterAttributeSet::GetPoiseAttribute(),
			MaxPoise * FMath::Clamp(Ratio, 0.0f, 1.0f));
	}
}

void UTerPoiseComponent::EndReactionImmunity()
{
	bReactionImmune = false;
}

UAbilitySystemComponent* UTerPoiseComponent::GetInitializedAbilitySystem() const
{
	return AbilitySystemComponent.Get();
}
