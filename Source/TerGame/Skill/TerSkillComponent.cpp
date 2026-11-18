#include "Skill/TerSkillComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Currency/TerCurrencyComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"
#include "Skill/TerSkillDefinition.h"
#include "Skill/TerSkillGameplayEffects.h"
#include "Skill/TerSkillSet.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSkillComponent)

const UTerSkillDefinition* UTerSkillComponent::GetSkillDefinition(const FGameplayTag SkillTag) const
{
	return SkillSet ? SkillSet->FindDefinition(SkillTag) : nullptr;
}

UAbilitySystemComponent* UTerSkillComponent::GetAbilitySystem() const
{
	const auto* PlayerState = Cast<ATerPlayerState>(GetOwner());
	return PlayerState ? PlayerState->GetAbilitySystemComponent() : nullptr;
}

UTerSaveGameSubsystem* UTerSkillComponent::GetSaveSubsystem() const
{
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
}

void UTerSkillComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		if (UTerSaveGameSubsystem* Saves = GetSaveSubsystem())
		{
			Saves->RegisterSaveSectionParticipant(this);
		}
		// New game: nothing is loaded into this component, so default skills are granted here.
		// A later save load replaces this state and keeps the defaults (see PrepareSaveData).
		GrantDefaultSkills();
	}
}

void UTerSkillComponent::GetDefaultSkills(FGameplayTagContainer& OutTags) const
{
	OutTags.Reset();
	if (!SkillSet) return;
	// --- 정의가 없는 기본 습득 태그는 지급할 수 없으므로 건너뛴다(스킬 세트 검증이 오류로 알린다).
	for (const FGameplayTag& Tag : SkillSet->DefaultSkills)
	{
		if (SkillSet->FindDefinition(Tag))
		{
			OutTags.AddTag(Tag);
		}
	}
}

void UTerSkillComponent::GrantDefaultSkills()
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem || !GetOwner()->HasAuthority()) return;
	FGameplayTagContainer Defaults;
	GetDefaultSkills(Defaults);
	TGuardValue<bool> Guard(bChangingSkills, true);
	bool bGranted = false;
	for (const FGameplayTag Tag : Defaults)
	{
		if (HasSkill(Tag)) continue;
		FGameplayEffectSpecHandle Spec;
		FString Error;
		if (!BuildSkillSpec(Tag, Spec, Error))
		{
			UE_LOG(LogTer, Warning, TEXT("Default skill '%s' was not granted: %s"), *Tag.ToString(), *Error);
			continue;
		}
		const FActiveGameplayEffectHandle Handle = AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		if (!Handle.IsValid())
		{
			UE_LOG(LogTer, Warning, TEXT("Default skill '%s' effect was rejected."), *Tag.ToString());
			continue;
		}
		AppliedEffects.Add(Tag, Handle);
		LearnedSkills.AddTag(Tag);
		bGranted = true;
	}
	if (bGranted)
	{
		OnSkillsChanged.Broadcast();
	}
}

void UTerSkillComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UTerSaveGameSubsystem* Saves = GetSaveSubsystem())
	{
		Saves->UnregisterSaveSectionParticipant(this);
	}
	if (UAbilitySystemComponent* AbilitySystem = GetAbilitySystem(); AbilitySystem && GetOwner()->HasAuthority())
	{
		TGuardValue<bool> Guard(bChangingSkills, true);
		for (const auto& Pair : AppliedEffects) AbilitySystem->RemoveActiveGameplayEffect(Pair.Value);
	}
	AppliedEffects.Reset();
	LearnedSkills.Reset();
	DiscardPreparedSaveData();
	Super::EndPlay(EndPlayReason);
}

bool UTerSkillComponent::CanChangeSkills(FString& OutError) const
{
	OutError.Reset();
	const UAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	const UTerSaveGameSubsystem* Saves = GetSaveSubsystem();
	if (bChangingSkills || !GetOwner() || !GetOwner()->HasAuthority() || !AbilitySystem ||
		!AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()) ||
		!AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()) ||
		!Saves || !Saves->IsSaveSectionParticipantRegistered(this) || !Saves->IsRuntimeReady() || Saves->IsRuntimeLoadPending())
	{
		OutError = TEXT("Skills require authority, initialized attributes, and a ready save runtime with no load in progress.");
		return false;
	}
	return true;
}

bool UTerSkillComponent::BuildSkillSpec(const FGameplayTag SkillTag, FGameplayEffectSpecHandle& OutSpec, FString& OutError) const
{
	OutSpec = FGameplayEffectSpecHandle();
	const UTerSkillDefinition* Definition = GetSkillDefinition(SkillTag);
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem || !Definition)
	{
		OutError = FString::Printf(TEXT("Skill '%s' requires an AbilitySystem and exactly one registered definition."), *SkillTag.ToString());
		return false;
	}
	if (!Definition->ValidateDefinition(OutError)) return false;
	FGameplayEffectContextHandle Context = AbilitySystem->MakeEffectContext();
	Context.AddSourceObject(this);
	OutSpec = AbilitySystem->MakeOutgoingSpec(Definition->EffectClass, 1.0f, Context);
	if (!OutSpec.IsValid())
	{
		OutError = FString::Printf(TEXT("Could not build effect for skill '%s'."), *SkillTag.ToString());
		return false;
	}
	// ValidateDefinition guarantees one value per entry of the effect's ParameterOrder.
	TArray<FGameplayTag> ParameterOrder;
	if (!UTerSkillGameplayEffect::GetParameterOrder(Definition->EffectClass, ParameterOrder, OutError)) return false;
	for (int32 Index = 0; Index < ParameterOrder.Num(); ++Index)
	{
		OutSpec.Data->SetSetByCallerMagnitude(ParameterOrder[Index], Definition->ParameterValues[Index]);
	}
	OutSpec.Data->DynamicGrantedTags.AddTag(SkillTag);
	return true;
}

bool UTerSkillComponent::LearnSkill(const FGameplayTag SkillTag, bool& bOutSaveRequested, FString& OutError)
{
	bOutSaveRequested = false;
	if (!CanChangeSkills(OutError)) return false;
	if (HasSkill(SkillTag))
	{
		OutError = TEXT("Skill is already learned.");
		return false;
	}
	if (GetAbilitySystem()->HasMatchingGameplayTag(SkillTag))
	{
		OutError = TEXT("Skill tag is already provided outside this component.");
		return false;
	}
	FGameplayEffectSpecHandle Spec;
	if (!BuildSkillSpec(SkillTag, Spec, OutError)) return false;
	// N.U.X is checked first and spent only after the effect applies, so a rejected effect costs nothing.
	const int32 Price = GetSkillDefinition(SkillTag)->Price;
	UTerCurrencyComponent* Currency = GetOwner()->FindComponentByClass<UTerCurrencyComponent>();
	if (Price > 0 && (!Currency || !Currency->CanAffordNux(Price)))
	{
		OutError = FString::Printf(TEXT("Not enough N.U.X: %d required, %d owned."), Price, Currency ? Currency->GetNux() : 0);
		return false;
	}
	TGuardValue<bool> Guard(bChangingSkills, true);
	const FActiveGameplayEffectHandle Handle = GetAbilitySystem()->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	if (!Handle.IsValid())
	{
		OutError = TEXT("Skill effect application was rejected.");
		return false;
	}
	if (Price > 0)
	{
		Currency->TrySpendNux(Price);
	}
	if (const auto* SkillEffect = Cast<UTerSkillGameplayEffect>(GetSkillDefinition(SkillTag)->EffectClass.GetDefaultObject()))
	{
		SkillEffect->OnSkillLearned(*GetAbilitySystem());
	}
	AppliedEffects.Add(SkillTag, Handle);
	LearnedSkills.AddTag(SkillTag);
	OnSkillsChanged.Broadcast();
	bOutSaveRequested = GetSaveSubsystem()->RequestAutoSave();
	if (!bOutSaveRequested) OutError = TEXT("Skill learned, but the automatic save request failed.");
	return true;
}

#if !UE_BUILD_SHIPPING
bool UTerSkillComponent::LearnAllSkills(int32& OutLearnedCount, bool& bOutSaveRequested, FString& OutError)
{
	OutLearnedCount = 0;
	bOutSaveRequested = false;
	if (!CanChangeSkills(OutError)) return false;
	if (!SkillSet)
	{
		OutError = TEXT("No skill set is assigned.");
		return false;
	}
	TGuardValue<bool> Guard(bChangingSkills, true);
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	for (const UTerSkillDefinition* Definition : SkillSet->Skills)
	{
		if (!Definition)
		{
			OutError += TEXT("Empty skill definition. ");
			continue;
		}
		const FGameplayTag Tag = Definition->SkillTag;
		if (HasSkill(Tag)) continue;
		FGameplayEffectSpecHandle Spec;
		FString Error;
		if (AbilitySystem->HasMatchingGameplayTag(Tag))
		{
			Error = TEXT("Skill tag is already provided outside this component.");
		}
		else if (BuildSkillSpec(Tag, Spec, Error))
		{
			const FActiveGameplayEffectHandle Handle = AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
			if (Handle.IsValid())
			{
				if (const auto* SkillEffect = Cast<UTerSkillGameplayEffect>(Definition->EffectClass.GetDefaultObject()))
				{
					SkillEffect->OnSkillLearned(*AbilitySystem);
				}
				AppliedEffects.Add(Tag, Handle);
				LearnedSkills.AddTag(Tag);
				++OutLearnedCount;
				continue;
			}
			Error = TEXT("Skill effect application was rejected.");
		}
		OutError += FString::Printf(TEXT("%s: %s "), *Tag.ToString(), *Error);
	}
	const bool bAllLearned = OutError.IsEmpty();
	if (OutLearnedCount > 0)
	{
		OnSkillsChanged.Broadcast();
		bOutSaveRequested = GetSaveSubsystem()->RequestAutoSave();
		if (!bOutSaveRequested) OutError += TEXT("Automatic save request failed.");
	}
	return bAllLearned;
}
#endif

bool UTerSkillComponent::ResetSkills(bool& bOutSaveRequested, FString& OutError)
{
	bOutSaveRequested = false;
	if (!CanChangeSkills(OutError)) return false;
	TGuardValue<bool> Guard(bChangingSkills, true);
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	for (const auto& Pair : AppliedEffects) AbilitySystem->RemoveActiveGameplayEffect(Pair.Value);
	AppliedEffects.Reset();
	LearnedSkills.Reset();
	GrantDefaultSkills();
	OnSkillsChanged.Broadcast();
	bOutSaveRequested = GetSaveSubsystem()->RequestAutoSave();
	if (!bOutSaveRequested) OutError = TEXT("Skills reset, but the automatic save request failed.");
	return true;
}

FName UTerSkillComponent::GetSaveCategory() const { return FName(TEXT("Player")); }
FName UTerSkillComponent::GetSaveSectionName() const { return FName(TEXT("Skills")); }

bool UTerSkillComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerSkillSaveData Data;
	for (const FGameplayTag Tag : LearnedSkills) Data.LearnedSkills.Add(Tag.ToString());
	Data.LearnedSkills.Sort();
	return FTerSaveSectionSerialization::StructToJson(FTerSkillSaveData::StaticStruct(), &Data, OutDataJson, OutError);
}

bool UTerSkillComponent::CollectSaveAssets(const FString& DataJson, const bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	// Definitions use hard class references on this component; no runtime asset loads are needed.
	return true;
}

bool UTerSkillComponent::PrepareSaveData(const FString& DataJson, const bool bResetToDefault, FString& OutError)
{
	OutError.Reset();
	DiscardPreparedSaveData();
	FTerSkillSaveData Data;
	if (!bResetToDefault && !FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerSkillSaveData::StaticStruct(), &Data, OutError)) return false;
	for (const FString& Name : Data.LearnedSkills)
	{
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Name), false);
		if (!Tag.IsValid() || PreparedEffects.Contains(Tag))
		{
			OutError = FString::Printf(TEXT("Saved skill '%s' is unknown or duplicated."), *Name);
			return false;
		}
		FGameplayEffectSpecHandle Spec;
		if (!BuildSkillSpec(Tag, Spec, OutError)) return false;
		PreparedEffects.Add(Tag, Spec);
	}
	// Default skills are always learned, even in saves made before they became defaults.
	FGameplayTagContainer Defaults;
	GetDefaultSkills(Defaults);
	for (const FGameplayTag Tag : Defaults)
	{
		if (PreparedEffects.Contains(Tag)) continue;
		FGameplayEffectSpecHandle Spec;
		if (!BuildSkillSpec(Tag, Spec, OutError)) return false;
		PreparedEffects.Add(Tag, Spec);
	}
	bHasPreparedSaveData = true;
	return true;
}

bool UTerSkillComponent::ValidatePreparedSaveData(FString& OutError) const
{
	OutError.Reset();
	const UAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!bHasPreparedSaveData || bChangingSkills || !GetOwner() || !GetOwner()->HasAuthority() || !AbilitySystem ||
		!AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()) ||
		!AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()))
	{
		OutError = TEXT("Skill load requires prepared data and an authoritative initialized AbilitySystem.");
		return false;
	}
	for (const auto& Pair : PreparedEffects)
	{
		const auto* Handle = AppliedEffects.Find(Pair.Key);
		if (AbilitySystem->HasMatchingGameplayTag(Pair.Key) && (!Handle || !AbilitySystem->GetActiveGameplayEffect(*Handle)))
		{
			OutError = FString::Printf(TEXT("Skill tag '%s' is provided by an effect outside the skill component."), *Pair.Key.ToString());
			return false;
		}
	}
	return true;
}

void UTerSkillComponent::ApplyPreparedSaveData()
{
	check(bHasPreparedSaveData);
	TGuardValue<bool> Guard(bChangingSkills, true);
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	check(AbilitySystem);
	for (auto It = AppliedEffects.CreateIterator(); It; ++It)
	{
		if (!PreparedEffects.Contains(It.Key()))
		{
			AbilitySystem->RemoveActiveGameplayEffect(It.Value());
			It.RemoveCurrent();
		}
	}
	LearnedSkills.Reset();
	for (const auto& Pair : PreparedEffects)
	{
		const auto* Existing = AppliedEffects.Find(Pair.Key);
		if (!Existing || !AbilitySystem->GetActiveGameplayEffect(*Existing))
		{
			const FActiveGameplayEffectHandle Handle = AbilitySystem->ApplyGameplayEffectSpecToSelf(*Pair.Value.Data.Get());
			checkf(Handle.IsValid(), TEXT("Validated skill '%s' failed to apply."), *Pair.Key.ToString());
			AppliedEffects.Add(Pair.Key, Handle);
		}
		LearnedSkills.AddTag(Pair.Key);
	}
	OnSkillsChanged.Broadcast();
}

void UTerSkillComponent::DiscardPreparedSaveData()
{
	PreparedEffects.Reset();
	bHasPreparedSaveData = false;
}
