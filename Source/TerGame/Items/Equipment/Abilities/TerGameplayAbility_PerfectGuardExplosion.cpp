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
#include "Items/Equipment/TerEquipmentValidation.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/DataValidation.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Physics/TerPhysics.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Sound/SoundBase.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_PerfectGuardExplosion)

namespace TerEquipmentScriptTags
{
	UE_DEFINE_GAMEPLAY_TAG(PerfectGuardExplosion_Armed, "Ter.Item.Equipment.State.PerfectGuardExplosion.Armed");
	UE_DEFINE_GAMEPLAY_TAG(Attack_PerfectGuardExplosion, "Ter.Item.Equipment.Attack.PerfectGuardExplosion");
}

namespace TerGameplayAbility_PerfectGuardExplosionPrivate
{
	/** User parameter name without the "User." namespace, as UNiagaraComponent::SetVariable* expects. */
	const FName ExplosionVFXScaleParameter(TEXT("Scale"));

	FFormatNamedArguments DescriptionArguments(const FTerPerfectGuardExplosionRow& Row)
	{
		FFormatNamedArguments Args;
		Args.Add(TEXT("Multiplier"), FText::AsNumber(Row.AttackPowerMultiplier));
		Args.Add(TEXT("FixedDamage"), FText::AsNumber(Row.FixedDamage));
		Args.Add(TEXT("Radius"), FText::AsNumber(Row.Radius));
		Args.Add(TEXT("Duration"), FText::AsNumber(Row.ArmedDuration));
		Args.Add(TEXT("Count"), FText::AsNumber(Row.ExplosionCount));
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
	const FTerPerfectGuardExplosionRow* CollectRowErrors(const UTerGameplayAbility_PerfectGuardExplosion& Ability,
		FName ItemRowName, FGameplayTag SetTag, bool bCheckSource, TArray<FString>& Errors)
	{
		using namespace TerEquipmentValidation;
		const auto& Handle = Ability.MagnitudeRow;
		const FString Location = Path(&Ability, TEXT("PerfectGuardExplosion.MagnitudeRow"), Handle.DataTable, Handle.RowName);
		const auto* Row = CollectRow<FTerPerfectGuardExplosionRow>(Handle, Location, Errors);
		if (bCheckSource && ItemRowName.IsNone() && !SetTag.IsValid()) Errors.Add(Message(Location, TEXT("source에 ItemRowName과 SetTag가 모두 없음")));
		if (bCheckSource && !ItemRowName.IsNone() && SetTag.IsValid()) Errors.Add(Message(Location, TEXT("source에 ItemRowName과 SetTag가 모두 지정됨")));
		if (!Row) return nullptr;
		if (Row->ItemRowName.IsNone() && !Row->SetTag.IsValid()) Errors.Add(Message(Location, TEXT("row에 ItemRowName과 SetTag가 모두 없음")));
		if (!Row->ItemRowName.IsNone() && Row->SetTag.IsValid()) Errors.Add(Message(Location, TEXT("row에 ItemRowName과 SetTag가 모두 지정됨")));
		if (bCheckSource)
		{
			if (Row->ItemRowName != ItemRowName) Errors.Add(Message(Location + TEXT(".ItemRowName"), TEXT("source의 ItemRowName과 다름"), Row->ItemRowName.ToString(), ItemRowName.ToString()));
			if (Row->SetTag != SetTag) Errors.Add(Message(Location + TEXT(".SetTag"), TEXT("source의 SetTag와 다름"), Row->SetTag.ToString(), SetTag.ToString()));
		}
		for (const auto& Pair : { TPair<const TCHAR*, float>(TEXT("AttackPowerMultiplier"), Row->AttackPowerMultiplier),
			TPair<const TCHAR*, float>(TEXT("FixedDamage"), Row->FixedDamage), TPair<const TCHAR*, float>(TEXT("Radius"), Row->Radius),
			TPair<const TCHAR*, float>(TEXT("ArmedDuration"), Row->ArmedDuration), TPair<const TCHAR*, float>(TEXT("PoiseDamage"), Row->PoiseDamage) })
		{
			if (!FMath::IsFinite(Pair.Value)) Errors.Add(Message(Location + TEXT(".") + Pair.Key, TEXT("유한한 값이 필요함"), LexToString(Pair.Value), TEXT("finite")));
			if (Pair.Value < 0.0f) Errors.Add(Message(Location + TEXT(".") + Pair.Key, TEXT("음수는 사용할 수 없음"), LexToString(Pair.Value), TEXT(">= 0")));
		}
		if (Row->Radius <= 0.0f) Errors.Add(Message(Location + TEXT(".Radius"), TEXT("양의 반경이 필요함"), LexToString(Row->Radius), TEXT("> 0")));
		if (Row->ArmedDuration <= 0.0f) Errors.Add(Message(Location + TEXT(".ArmedDuration"), TEXT("양의 대기 기간이 필요함"), LexToString(Row->ArmedDuration), TEXT("> 0")));
		if (Row->ExplosionCount < 1)
		{
			Errors.Add(Message(Location + TEXT(".ExplosionCount"), TEXT("폭발 횟수는 1 이상이어야 함"), LexToString(Row->ExplosionCount), TEXT(">= 1")));
		}
		if (Row->FixedDamage <= 0.0f && Row->AttackPowerMultiplier <= 0.0f) Errors.Add(Message(Location + TEXT(".FixedDamage"), TEXT("FixedDamage 또는 AttackPowerMultiplier 중 하나는 양수여야 함")));
		return Row;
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
	TArray<FString> Errors;
	const auto* Row = TerEquipmentValidation::CollectRow<FTerPerfectGuardExplosionRow>(MagnitudeRow,
		TerEquipmentValidation::Path(this, TEXT("PerfectGuardExplosion.MagnitudeRow"), MagnitudeRow.DataTable, MagnitudeRow.RowName), Errors);
	if (!Errors.IsEmpty()) { OutError = Errors[0]; return nullptr; }
	return Row;
}

bool UTerGameplayAbility_PerfectGuardExplosion::ValidateEquipmentData(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const
{
	TArray<FString> Errors;
	TerGameplayAbility_PerfectGuardExplosionPrivate::CollectRowErrors(*this, ItemRowName, SetTag, true, Errors);
	OutError = FString::Join(Errors, TEXT("\n"));
	return Errors.IsEmpty();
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
			? FText::Format(NSLOCTEXT("TerEquipmentScript", "PerfectGuardExplosion", "퍼펙트 가드 후 적중 시 폭발 (최대 {0}회)"), FText::AsNumber(Row->ExplosionCount))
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
	TArray<FString> Errors;
	const auto* Row = TerGameplayAbility_PerfectGuardExplosionPrivate::CollectRowErrors(*this, NAME_None, FGameplayTag(), false, Errors);
	Result = CombineDataValidationResults(Result, TerEquipmentValidation::Report(Context, Errors));
	if (!Row) return EDataValidationResult::Invalid;
	const auto Args = TerGameplayAbility_PerfectGuardExplosionPrivate::DescriptionArguments(*Row);
	TArray<FString> Names;
	FTextFormat(Row->Description).GetFormatArgumentNames(Names);
	for (const auto& Name : Names)
	{
		if (!Args.Contains(Name)) Context.AddWarning(FText::FromString(FString::Printf(
			TEXT("%s: 알 수 없는 인자 %s를 빈 값으로 표시함"), *TerEquipmentValidation::Path(this, TEXT("PerfectGuardExplosion.MagnitudeRow.Description"), MagnitudeRow.DataTable, MagnitudeRow.RowName), *Name)));
	}
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif

bool UTerGameplayAbility_PerfectGuardExplosion::StartScript(FName ItemRowName, FGameplayTag SetTag)
{
	FString Error;
	const auto* Row = ResolveRow(ItemRowName, SetTag, Error);
	if (!Row)
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *Error);
		return false;
	}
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
	// A new perfect guard refills the charges and restarts the window; it never stacks.
	RemainingExplosions = Values.ExplosionCount;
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
	RemainingExplosions = 0;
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
	if (!EventTag.MatchesTag(TerPlayerEventTags::Attack_Hit) || RemainingExplosions <= 0) return;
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
	--RemainingExplosions;
	if (RemainingExplosions <= 0)
	{
		Disarm();
	}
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

	FCollisionObjectQueryParams DamageTypes(TerObjectType::Enemy);
	DamageTypes.AddObjectTypesToQuery(TerObjectType::Breakable);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity,
		DamageTypes, FCollisionShape::MakeSphere(Values.Radius), Query);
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
		if (UNiagaraSystem* VFX = ExplosionVFX.Get())
		{
			UNiagaraComponent* VFXComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
				World,
				VFX,
				Location,
				FRotator::ZeroRotator);

			if (VFXComponent)
			{
				VFXComponent->SetVariableFloat(
					TerGameplayAbility_PerfectGuardExplosionPrivate::ExplosionVFXScaleParameter,
					ExplosionVFXScale);
			}
		}

		if (auto* Sound = ExplosionSound.Get()) UGameplayStatics::PlaySoundAtLocation(World, Sound, Location);
	}
}
