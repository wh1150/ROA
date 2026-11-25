#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/TerPlayerState.h"
#include "Skill/TerSkillComponent.h"
#include "Skill/TerSkillDefinition.h"
#include "Skill/TerSkillSet.h"
#include "Skill/TerSkillGameplayEffects.h"
#include "Skill/TerSkillTags.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSkillSaveLoadTest, "Ter.Skills.SaveLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSkillSaveLoadTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Transient world"), World)) return false;
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	auto* PlayerState = World->SpawnActor<ATerPlayerState>();
	if (!TestNotNull(TEXT("PlayerState"), PlayerState)) return false;
	auto* Skills = PlayerState->GetSkillComponent();
	auto* ASC = PlayerState->GetAbilitySystemComponent();
	if (!TestNotNull(TEXT("Skills"), Skills) || !TestNotNull(TEXT("ASC"), ASC)) return false;
	ASC->InitAbilityActorInfo(PlayerState, nullptr);
	ASC->AddAttributeSetSubobject(PlayerState->GetPlayerAttributes());
	// Temporarily give one GE two inputs; restore the shared CDO before leaving this synchronous test.
	auto* MultiInputEffect = GetMutableDefault<UTerGameplayEffect_SkillMaxShield>();
	const TArray<FGameplayModifierInfo> OriginalModifiers = MultiInputEffect->Modifiers;
	const TArray<FGameplayTag> OriginalOrder = MultiInputEffect->ParameterOrder;
	ON_SCOPE_EXIT
	{
		MultiInputEffect->Modifiers = OriginalModifiers;
		MultiInputEffect->ParameterOrder = OriginalOrder;
	};
	FGameplayModifierInfo& DashModifier = MultiInputEffect->Modifiers.AddDefaulted_GetRef();
	DashModifier.Attribute = UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute();
	DashModifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat DashMagnitude;
	DashMagnitude.DataTag = TerSkillTags::StrongAttack_Unlock;
	DashModifier.ModifierMagnitude = DashMagnitude;
	FString Error;
	TestFalse(TEXT("ParameterOrder missing an input rejected"), MultiInputEffect->ValidateParameterOrder(Error));
	MultiInputEffect->ParameterOrder.Add(TerSkillTags::StrongAttack_Unlock);
	auto* SkillSet = NewObject<UTerSkillSet>(Skills);
	Skills->SkillSet = SkillSet;
	const auto AddDefinition = [Skills, SkillSet](FGameplayTag Tag, TSubclassOf<UGameplayEffect> EffectClass, float Value)
	{
		auto* Definition = NewObject<UTerSkillDefinition>(Skills);
		Definition->SkillTag = Tag;
		Definition->EffectClass = EffectClass;
		if (EffectClass == UTerGameplayEffect_SkillDashCharge::StaticClass() || EffectClass == UTerGameplayEffect_SkillMaxShield::StaticClass())
		{
			Definition->ParameterValues.Add(Value);
		}
		SkillSet->Skills.Add(Definition);
		return Definition;
	};
	auto* DashDefinition = AddDefinition(TerSkillTags::Dash_ChargeUp1, UTerGameplayEffect_SkillDashCharge::StaticClass(), 1.0f);
	auto* ShieldDefinition = AddDefinition(TerSkillTags::Shield_CapacityUp1, UTerGameplayEffect_SkillMaxShield::StaticClass(), 40.0f);
	ShieldDefinition->ParameterValues.Add(2.0f);
	AddDefinition(TerSkillTags::Burst_Unlock1, UTerGameplayEffect_SkillUnlock::StaticClass(), 0.0f);
	// A second test definition shares the dash GE with a different skill ID and value.
	AddDefinition(TerSkillTags::StrongAttack_Unlock, UTerGameplayEffect_SkillDashCharge::StaticClass(), 2.0f);
	ShieldDefinition->Description = FText::FromString(TEXT("Shield +{0}, dash +{1}%"));
	TestEqual(TEXT("Description uses ordered values and preserves literal units"), ShieldDefinition->GetFormattedDescription().ToString(),
		FString(TEXT("Shield +")) + FText::AsNumber(40.0f).ToString() + TEXT(", dash +") + FText::AsNumber(2.0f).ToString() + TEXT("%"));
	const float BaseDash = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute());
	const float BaseShield = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const FString AllSkills = TEXT("{\"learnedSkills\":[\"Ter.Skill.Dash.ChargeUp1\",\"Ter.Skill.Shield.CapacityUp1\",\"Ter.Skill.Burst.Unlock1\",\"Ter.Skill.StrongAttack.Unlock\"]}");
	TestTrue(TEXT("Two-input shield definition valid"), ShieldDefinition->ValidateDefinition(Error));
	const FText OriginalDescription = ShieldDefinition->Description;
	ShieldDefinition->Description = FText::FromString(TEXT("Out of range {2}"));
	TestFalse(TEXT("Out-of-range description index rejected"), ShieldDefinition->ValidateDefinition(Error));
	ShieldDefinition->Description = FText::FromString(TEXT("Named argument {Value}"));
	TestFalse(TEXT("Named description argument rejected"), ShieldDefinition->ValidateDefinition(Error));
	ShieldDefinition->Description = OriginalDescription;
	ShieldDefinition->ParameterValues = {40.0f};
	TestFalse(TEXT("Too few values rejected"), ShieldDefinition->ValidateDefinition(Error));
	ShieldDefinition->ParameterValues = {40.0f, 2.0f, 1.0f};
	TestFalse(TEXT("Too many values rejected"), ShieldDefinition->ValidateDefinition(Error));
	ShieldDefinition->ParameterValues = {40.0f, 2.0f};
	TArray<FGameplayTag> Order;
	TestTrue(TEXT("Parameter order read"), UTerSkillGameplayEffect::GetParameterOrder(ShieldDefinition->EffectClass, Order, Error));
	TestEqual(TEXT("Both GE inputs ordered"), Order.Num(), 2);
	TestTrue(TEXT("Value is first"), Order.IsValidIndex(0) && Order[0] == TerSkillTags::Data_Value);

	if (!TestTrue(TEXT("Prepare skills"), Skills->PrepareSaveData(AllSkills, false, Error)) ||
		!TestTrue(TEXT("Validate skills"), Skills->ValidatePreparedSaveData(Error))) return false;
	TestFalse(TEXT("Prepare does not mutate learned state"), Skills->HasSkill(TerSkillTags::Burst_Unlock1));
	Skills->ApplyPreparedSaveData();
	Skills->DiscardPreparedSaveData();
	TestEqual(TEXT("Both parameters and shared GE values applied"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()), BaseDash + 5.0f);
	TestEqual(TEXT("Loaded shield bonus"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()), BaseShield + 40.0f);
	TestTrue(TEXT("Burst unlock applied"), ASC->HasMatchingGameplayTag(TerSkillTags::Burst_Unlock1));
	FString Snapshot;
	if (!TestTrue(TEXT("Capture learned skills"), Skills->CaptureSaveData(Snapshot, Error))) return false;
	if (!TestTrue(TEXT("Prepare round trip"), Skills->PrepareSaveData(Snapshot, false, Error)) ||
		!TestTrue(TEXT("Validate round trip"), Skills->ValidatePreparedSaveData(Error))) return false;
	Skills->ApplyPreparedSaveData();
	Skills->DiscardPreparedSaveData();
	TestEqual(TEXT("Repeated load does not double dash bonus"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()), BaseDash + 5.0f);
	TestEqual(TEXT("Repeated load does not double shield bonus"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()), BaseShield + 40.0f);
	TestFalse(TEXT("Unknown skill rejected"), Skills->PrepareSaveData(TEXT("{\"learnedSkills\":[\"Ter.Skill.Unknown\"]}"), false, Error));
	TestFalse(TEXT("Duplicate skill rejected"), Skills->PrepareSaveData(TEXT("{\"learnedSkills\":[\"Ter.Skill.Burst.Unlock1\",\"Ter.Skill.Burst.Unlock1\"]}"), false, Error));
	SkillSet->Skills.Add(DashDefinition);
	TestFalse(TEXT("Duplicate definition IDs rejected"), Skills->PrepareSaveData(Snapshot, false, Error));
	SkillSet->Skills.Pop();
	Skills->DiscardPreparedSaveData();
	TestTrue(TEXT("Rejected data preserves learned state"), Skills->HasSkill(TerSkillTags::Burst_Unlock1));
	bool bSaveRequested = true;
	TestFalse(TEXT("Reset rejected outside a ready save runtime"), Skills->ResetSkills(bSaveRequested, Error));
	TestFalse(TEXT("Rejected reset does not request a save"), bSaveRequested);
	TestTrue(TEXT("Rejected reset preserves skills"), Skills->HasSkill(TerSkillTags::Burst_Unlock1));

	auto* OtherEffect = NewObject<UGameplayEffect>(GetTransientPackage());
	OtherEffect->DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo& Modifier = OtherEffect->Modifiers.AddDefaulted_GetRef();
	Modifier.Attribute = UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FScalableFloat(7.0f);
	const auto OtherHandle = ASC->ApplyGameplayEffectToSelf(OtherEffect, 1.0f, ASC->MakeEffectContext());
	if (!TestTrue(TEXT("Unrelated effect applied"), OtherHandle.IsValid())) return false;
	if (!TestTrue(TEXT("Missing section prepares empty defaults"), Skills->PrepareSaveData(TEXT(""), true, Error)) ||
		!TestTrue(TEXT("Validate defaults"), Skills->ValidatePreparedSaveData(Error))) return false;
	Skills->ApplyPreparedSaveData();
	Skills->DiscardPreparedSaveData();
	TestTrue(TEXT("Missing section clears learned skills"), Skills->GetLearnedSkills().IsEmpty());
	TestFalse(TEXT("Missing section removes Burst unlock"), ASC->HasMatchingGameplayTag(TerSkillTags::Burst_Unlock1));
	TestEqual(TEXT("Dash bonus removed"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()), BaseDash);
	TestEqual(TEXT("Unrelated shield effect preserved"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()), BaseShield + 7.0f);
	SkillSet->DefaultSkills.AddTag(TerSkillTags::Dash_ChargeUp1);
	if (!TestTrue(TEXT("Missing section with a default skill prepares"), Skills->PrepareSaveData(TEXT(""), true, Error)) ||
		!TestTrue(TEXT("Validate default skill"), Skills->ValidatePreparedSaveData(Error))) return false;
	Skills->ApplyPreparedSaveData();
	Skills->DiscardPreparedSaveData();
	TestTrue(TEXT("Default skill learned without a saved entry"), Skills->HasSkill(TerSkillTags::Dash_ChargeUp1));
	TestEqual(TEXT("Default skill effect applied"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()), BaseDash + 1.0f);
	ASC->RemoveActiveGameplayEffect(OtherHandle);
	return true;
}

#endif
