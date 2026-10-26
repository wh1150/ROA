#include "Items/Equipment/Abilities/TerGameplayAbility_PerfectGuardExplosion.h"

#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Items/TerItemActionTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/DataValidation.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Physics/TerPhysics.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Sound/SoundBase.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_PerfectGuardExplosion)

namespace TerEquipmentScriptTags
{
	UE_DEFINE_GAMEPLAY_TAG(PerfectGuardExplosion_Armed, "Ter.Item.Equipment.State.PerfectGuardExplosion.Armed");
	UE_DEFINE_GAMEPLAY_TAG(Attack_PerfectGuardExplosion, "Ter.Item.Equipment.Attack.PerfectGuardExplosion");
}

namespace TerGameplayAbility_PerfectGuardExplosionPrivate
{
	FFormatNamedArguments DescriptionArguments(const FTerPerfectGuardExplosionRow& Row)
	{
		FFormatNamedArguments Args;
		Args.Add(TEXT("Multiplier"), FText::AsNumber(Row.AttackPowerMultiplier));
		Args.Add(TEXT("FixedDamage"), FText::AsNumber(Row.FixedDamage));
		Args.Add(TEXT("Radius"), FText::AsNumber(Row.Radius));
		Args.Add(TEXT("Duration"), FText::AsNumber(Row.ArmedDuration));
		Args.Add(TEXT("PoiseDamage"), FText::AsNumber(Row.PoiseDamage));
		return Args;
	}

	FText FormatDescription(const FTerPerfectGuardExplosionRow& Row)
	{
		auto Args = DescriptionArguments(Row);
		TArray<FString> Names;
		FTextFormat(Row.Description).GetFormatArgumentNames(Names);
		for (const auto& Name : Names) if (!Args.Contains(Name)) Args.Add(Name, FText::GetEmpty());
		return FText::Format(Row.Description, Args);
	}
}

UTerGameplayAbility_PerfectGuardExplosion::UTerGameplayAbility_PerfectGuardExplosion()
{
	EventTags.AddTag(TerPlayerEventTags::Guard_Perfect);
	EventTags.AddTag(TerPlayerEventTags::Attack_Hit);
}

const FTerPerfectGuardExplosionRow* UTerGameplayAbility_PerfectGuardExplosion::ResolveRow(
	FName ItemRowName, FGameplayTag SetTag, FString& OutError) const
{
	if (!MagnitudeRow.DataTable || MagnitudeRow.DataTable->GetRowStruct() != FTerPerfectGuardExplosionRow::StaticStruct()
		|| MagnitudeRow.RowName.IsNone())
	{
		OutError = TEXT("Perfect guard explosion requires a selected FTerPerfectGuardExplosionRow.");
		return nullptr;
	}
	const auto* Row = MagnitudeRow.DataTable->FindRow<FTerPerfectGuardExplosionRow>(MagnitudeRow.RowName, TEXT("EquipmentScript"), false);
	if (!Row || (SetTag.IsValid()
		? (!ItemRowName.IsNone() || !Row->ItemRowName.IsNone() || Row->SetTag != SetTag)
		: (ItemRowName.IsNone() || Row->ItemRowName != ItemRowName || Row->SetTag.IsValid())))
	{
		OutError = TEXT("Script row must match exactly one source key: ItemRowName or SetTag.");
		return nullptr;
	}
	for (float Value : { Row->AttackPowerMultiplier, Row->FixedDamage, Row->Radius, Row->ArmedDuration, Row->PoiseDamage })
	{
		if (!FMath::IsFinite(Value) || Value < 0.0f)
		{
			OutError = TEXT("Explosion numeric values must be finite and nonnegative.");
			return nullptr;
		}
	}
	if (Row->Radius <= 0.0f || Row->ArmedDuration <= 0.0f || (Row->FixedDamage <= 0.0f && Row->AttackPowerMultiplier <= 0.0f))
	{
		OutError = TEXT("Explosion requires positive radius, armed duration and at least one Health damage input.");
		return nullptr;
	}
	return Row;
}

bool UTerGameplayAbility_PerfectGuardExplosion::ValidateEquipmentData(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const
{
	return ResolveRow(ItemRowName, SetTag, OutError) != nullptr;
}

void UTerGameplayAbility_PerfectGuardExplosion::GetEquipmentInfoRows(FName ItemRowName, FGameplayTag SetTag, TArray<FTerItemInfoRow>& OutRows) const
{
	FString Error;
	if (const auto* Row = ResolveRow(ItemRowName, SetTag, Error))
	{
		auto& Info = OutRows.AddDefaulted_GetRef();
		Info.KeyTag = TerEquipmentScriptTags::Attack_PerfectGuardExplosion;
		Info.bUseDescription = true;
		Info.Description = Row->Description.IsEmpty()
			? NSLOCTEXT("TerEquipmentScript", "PerfectGuardExplosion", "퍼펙트 가드 후 다음 적중 폭발")
			: TerGameplayAbility_PerfectGuardExplosionPrivate::FormatDescription(*Row);
	}
}

void UTerGameplayAbility_PerfectGuardExplosion::GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const
{
	if (!ExplosionVFX.IsNull()) OutPaths.AddUnique(ExplosionVFX.ToSoftObjectPath());
	if (!ExplosionSound.IsNull()) OutPaths.AddUnique(ExplosionSound.ToSoftObjectPath());
}

#if WITH_EDITOR
EDataValidationResult UTerGameplayAbility_PerfectGuardExplosion::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	FString Error;
	const auto* Authored = MagnitudeRow.DataTable && MagnitudeRow.DataTable->GetRowStruct() == FTerPerfectGuardExplosionRow::StaticStruct()
		? MagnitudeRow.DataTable->FindRow<FTerPerfectGuardExplosionRow>(MagnitudeRow.RowName, TEXT("EquipmentScriptValidation"), false) : nullptr;
	const auto* Row = Authored ? ResolveRow(Authored->ItemRowName, Authored->SetTag, Error) : nullptr;
	if (!Row)
	{
		Context.AddError(FText::FromString(Error.IsEmpty() ? TEXT("Missing explosion row.") : Error));
		return EDataValidationResult::Invalid;
	}
	const auto Args = TerGameplayAbility_PerfectGuardExplosionPrivate::DescriptionArguments(*Row);
	TArray<FString> Names;
	FTextFormat(Row->Description).GetFormatArgumentNames(Names);
	for (const auto& Name : Names)
	{
		if (!Args.Contains(Name)) Context.AddWarning(FText::FromString(FString::Printf(
			TEXT("Script description argument '%s' is unknown; displayed as empty."), *Name)));
	}
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif

bool UTerGameplayAbility_PerfectGuardExplosion::StartScript(FName ItemRowName, FGameplayTag SetTag)
{
	FString Error;
	const auto* Row = ResolveRow(ItemRowName, SetTag, Error);
	if (!Row) return false;
	Values = *Row;
	return true;
}

void UTerGameplayAbility_PerfectGuardExplosion::StopScript()
{
	Disarm();
	Values = FTerPerfectGuardExplosionRow();
}

void UTerGameplayAbility_PerfectGuardExplosion::Arm()
{
	UWorld* World = GetWorld();
	if (!World || !IsScriptRunning()) return;
	const uint32 Generation = GetScriptGeneration();
	bArmed = true;
	ArmedUntil = World->GetTimeSeconds() + Values.ArmedDuration;
	if (!bOwnsArmedTag)
	{
		bOwnsArmedTag = true;
		GetScriptASC()->AddLooseGameplayTag(TerEquipmentScriptTags::PerfectGuardExplosion_Armed);
	}
	// Loose-tag delegates may synchronously unequip this source.
	if (!IsScriptRunning() || Generation != GetScriptGeneration()) return;
	World->GetTimerManager().SetTimer(ArmedTimer, this, &ThisClass::Disarm, Values.ArmedDuration, false);
}

void UTerGameplayAbility_PerfectGuardExplosion::Disarm()
{
	bArmed = false;
	ArmedUntil = 0.0;
	if (auto* World = GetWorld()) World->GetTimerManager().ClearTimer(ArmedTimer);
	if (bOwnsArmedTag)
	{
		bOwnsArmedTag = false;
		if (auto* ASC = GetScriptASC()) ASC->RemoveLooseGameplayTag(TerEquipmentScriptTags::PerfectGuardExplosion_Armed);
	}
}

void UTerGameplayAbility_PerfectGuardExplosion::HandleScriptEvent(FGameplayTag EventTag, const FGameplayEventData& Payload)
{
	if (Payload.InstigatorTags.HasTag(TerEquipmentScriptTags::Attack_PerfectGuardExplosion)) return;
	// Guard notifications swap the attacker/defender tags. The original hit identity remains in context.
	const auto* Context = FTerGameplayEffectContext::Extract(Payload.ContextHandle);
	const auto* HitData = Context ? Context->GetCombatHitData() : nullptr;
	if (HitData && HitData->GetHitId() == TerEquipmentScriptTags::Attack_PerfectGuardExplosion.GetTag().GetTagName()) return;
	if (Payload.Instigator.Get() != GetScriptAvatar()) return;
	if (EventTag.MatchesTag(TerPlayerEventTags::Guard_Perfect))
	{
		Arm();
		return;
	}
	if (!EventTag.MatchesTag(TerPlayerEventTags::Attack_Hit) || !bArmed) return;
	// Perfect-guard poise counters also report Attack.Hit, but cannot consume the next attack.
	if (Payload.InstigatorTags.HasTag(TerCombatGameplayTags::Attack_PerfectGuardCounter)
		|| (HitData && HitData->GetHitId() == TerCombatGameplayTags::Attack_PerfectGuardCounter.GetTag().GetTagName())) return;
	if (!GetWorld() || GetWorld()->GetTimeSeconds() >= ArmedUntil)
	{
		Disarm();
		return;
	}
	FVector Location = FVector::ZeroVector;
	bool bHasLocation = false;
	for (int32 Index = 0; Index < Payload.TargetData.Num(); ++Index)
	{
		const auto* Data = Payload.TargetData.Get(Index);
		if (const FHitResult* Hit = Data ? Data->GetHitResult() : nullptr)
		{
			Location = Hit->ImpactPoint;
			bHasLocation = !Location.ContainsNaN();
			if (bHasLocation) break;
		}
	}
	if (!bHasLocation && IsValid(Payload.Target.Get()))
	{
		Location = Payload.Target->GetActorLocation();
		bHasLocation = !Location.ContainsNaN();
	}
	// Consume before tag notifications and damage can reenter this or another passive.
	const uint32 Generation = GetScriptGeneration();
	Disarm();
	if (bHasLocation && IsScriptRunning() && Generation == GetScriptGeneration()) Explode(Location);
}

void UTerGameplayAbility_PerfectGuardExplosion::Explode(const FVector& Location)
{
	UWorld* World = GetWorld();
	AActor* Avatar = GetScriptAvatar();
	if (!World || !Avatar) return;
	const uint32 Generation = GetScriptGeneration();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TerEquipmentExplosion), false, Avatar);
	TArray<AActor*> Attached;
	Avatar->GetAttachedActors(Attached, true, true);
	Query.AddIgnoredActors(Attached);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity,
		FCollisionObjectQueryParams(TerObjectType::Enemy), FCollisionShape::MakeSphere(Values.Radius), Query);
	TMap<TWeakObjectPtr<AActor>, int32> TargetIndices;
	TArray<FOverlapResult> TargetOverlaps;
	for (const auto& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target) || Target == Avatar || !Cast<ITerDamageable>(Target)) continue;
		if (const int32* Index = TargetIndices.Find(Target))
		{
			const auto* HurtBox = Cast<UAIHurtboxComponent>(Overlap.GetComponent());
			const auto* SelectedHurtBox = Cast<UAIHurtboxComponent>(TargetOverlaps[*Index].GetComponent());
			if (HurtBox && (!SelectedHurtBox ||
				FVector::DistSquared(HurtBox->GetComponentLocation(), Location) <
				FVector::DistSquared(SelectedHurtBox->GetComponentLocation(), Location)))
			{
				TargetOverlaps[*Index] = Overlap;
			}
		}
		else
		{
			TargetIndices.Add(Target, TargetOverlaps.Add(Overlap));
		}
	}
	for (const auto& Overlap : TargetOverlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!IsValid(Target)) continue;
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = GetScriptASC();
		Params.Target = Target;
		Params.HitId = TerEquipmentScriptTags::Attack_PerfectGuardExplosion.GetTag().GetTagName();
		Params.HitResult = FHitResult(Target, Overlap.GetComponent(), Target->GetActorLocation(), FVector::UpVector);
		Params.AttackDirection = (Target->GetActorLocation() - Location).GetSafeNormal();
		Params.FixedDamage = Values.FixedDamage;
		Params.AttackPowerMultiplier = Values.AttackPowerMultiplier;
		Params.PoiseDamage = Values.PoiseDamage;
		Params.bCanBeGuarded = bCanBeGuarded;
		Params.ReactionStage = ReactionStage;
		FTerCombatHitDispatcher::Dispatch(Params);
		// A hit may kill the player, remove equipment, or replace the avatar.
		if (!IsScriptRunning() || Generation != GetScriptGeneration()) return;
	}
	if (World->GetNetMode() != NM_DedicatedServer)
	{
		if (auto* VFX = ExplosionVFX.Get()) UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, VFX, Location);
		if (auto* Sound = ExplosionSound.Get()) UGameplayStatics::PlaySoundAtLocation(World, Sound, Location);
	}
}
