#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimMontage.h"
#include "Items/TerItemTags.h"
#include "Misc/AutomationTest.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Combat/Data/TerAttackChargeData.h"
#include "Player/Combat/Data/TerAttackFollowUpData.h"
#include "Player/Combat/Data/TerChargeMotionData.h"
#include "Player/Combat/Data/TerAttackMotionPreset.h"
#include "Player/Combat/Data/TerPlayerSpec.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerAttackMotionPresetIsolationTest,
	"Ter.Combat.AttackMotionPresetIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerAttackMotionPresetIsolationTest::RunTest(const FString& Parameters)
{
	UTerAttackMotionData* OriginalMotion = NewObject<UTerAttackMotionData>();
	OriginalMotion->AttackTag = TerItemTags::Equipment_GreatSword_Burst2;
	OriginalMotion->Name = FText::FromString(TEXT("Original"));
	OriginalMotion->Description = FText::FromString(TEXT("Description"));
	OriginalMotion->DamageSettings.DamageMultiplier = 2.0f;
	OriginalMotion->DamageSettings.PoiseDamageMultiplier = 10.0f;
	OriginalMotion->Montage = NewObject<UAnimMontage>();
	OriginalMotion->BurstType = ETerBurstType::FollowUp;
	UTerAttackMotionData* FollowUpMotion = NewObject<UTerAttackMotionData>();
	FollowUpMotion->Montage = NewObject<UAnimMontage>();
	UTerAttackMotionData* SecondFollowUpMotion = NewObject<UTerAttackMotionData>();
	SecondFollowUpMotion->Montage = NewObject<UAnimMontage>();
	OriginalMotion->FollowUpData = NewObject<UTerAttackFollowUpData>();
	OriginalMotion->FollowUpData->FollowUpList = {FollowUpMotion, SecondFollowUpMotion};

	UTerAttackMotionPreset* DefaultPreset = NewObject<UTerAttackMotionPreset>();
	const FGameplayTag AttackTags[] = {
		TerItemTags::Equipment_Katana_Attack1, TerItemTags::Equipment_Katana_Attack2,
		TerItemTags::Equipment_Katana_Attack3, TerItemTags::Equipment_Katana_Attack4,
		TerItemTags::Equipment_GreatSword_Burst1, TerItemTags::Equipment_GreatSword_Burst2,
		TerItemTags::Equipment_GreatSword_Burst3, TerItemTags::Equipment_GreatSword_Burst4,
		TerItemTags::Equipment_GreatSword_Attack1
	};
	for (const FGameplayTag AttackTag : AttackTags)
	{
		TestNull(TEXT("New preset slots start empty"), DefaultPreset->GetAttackData(AttackTag));
		TestEqual(TEXT("New preset uses normal playback speed"), DefaultPreset->GetAttackPlayRate(AttackTag), 1.0f);
	}

	DefaultPreset->WeakAttack1.MotionData = OriginalMotion;
	DefaultPreset->WeakAttack2.MotionData = OriginalMotion;
	DefaultPreset->WeakAttack3.MotionData = OriginalMotion;
	DefaultPreset->WeakAttack4.MotionData = OriginalMotion;
	DefaultPreset->StrongAttack = OriginalMotion;
	DefaultPreset->BurstAttack1 = OriginalMotion;
	DefaultPreset->BurstAttack2 = OriginalMotion;
	DefaultPreset->BurstAttack3 = OriginalMotion;
	DefaultPreset->BurstAttack4 = OriginalMotion;
	DefaultPreset->WeakAttack1.PlayRate = 0.8f;
	DefaultPreset->WeakAttack2.PlayRate = 1.2f;
	DefaultPreset->WeakAttack3.PlayRate = 1.5f;
	DefaultPreset->WeakAttack4.PlayRate = 2.0f;

	FTerPlayerSpec SourceSpec;
	FObjectPropertyBase* DefaultProperty = FindFProperty<FObjectPropertyBase>(
		FTerPlayerSpec::StaticStruct(), TEXT("DefaultAttackPreset"));
	if (!TestNotNull(TEXT("Default preset property exists"), DefaultProperty))
	{
		return false;
	}
	DefaultProperty->SetObjectPropertyValue_InContainer(&SourceSpec, DefaultPreset);
	FTerPlayerSpec FirstSpec = SourceSpec;
	FTerPlayerSpec SecondSpec = SourceSpec;
	FirstSpec.ResetCurrentAttackPreset(GetTransientPackage());
	SecondSpec.ResetCurrentAttackPreset(GetTransientPackage());
	TestTrue(TEXT("Default remains the source asset"), FirstSpec.GetDefaultAttackPreset() == DefaultPreset);
	TestNull(TEXT("Source Spec has no mutable runtime preset"), SourceSpec.GetCurrentAttackPreset());
	TestTrue(TEXT("Current is a separate preset"), FirstSpec.GetCurrentAttackPreset() != DefaultPreset);
	TestTrue(TEXT("Current preset is transient"), FirstSpec.GetCurrentAttackPreset()->HasAnyFlags(RF_Transient));

	for (const FGameplayTag AttackTag : AttackTags)
	{
		UTerAttackMotionData* FirstMotion = FirstSpec.GetAttackData(AttackTag);
		UTerAttackMotionData* SecondMotion = SecondSpec.GetAttackData(AttackTag);
		if (!TestNotNull(TEXT("First Spec has each attack"), FirstMotion) ||
			!TestNotNull(TEXT("Second Spec has each attack"), SecondMotion))
		{
			return false;
		}
		TestTrue(TEXT("Motion copies do not share mutable data"),
			FirstMotion != OriginalMotion && FirstMotion != SecondMotion);
		TestTrue(TEXT("Attack tag is preserved"), FirstMotion->AttackTag == OriginalMotion->AttackTag);
		TestEqual(TEXT("Damage is preserved"), FirstMotion->DamageSettings.DamageMultiplier, 2.0f);
		TestEqual(TEXT("Poise damage multiplier is preserved"), FirstMotion->DamageSettings.PoiseDamageMultiplier, 10.0f);
		TestEqual(TEXT("Name is preserved"), FirstMotion->Name.ToString(), FString(TEXT("Original")));
		TestEqual(TEXT("Description is preserved"), FirstMotion->Description.ToString(), FString(TEXT("Description")));
		TestTrue(TEXT("Montage asset is referenced without duplication"), FirstMotion->Montage == OriginalMotion->Montage);
		TestTrue(TEXT("Runtime copy preserves the burst type"), FirstMotion->BurstType == ETerBurstType::FollowUp);
		if (!TestNotNull(TEXT("Runtime copy has follow-up settings"), FirstMotion->FollowUpData.Get()))
		{
			return false;
		}
		TestTrue(TEXT("Runtime follow-up settings are separate"), FirstMotion->FollowUpData != OriginalMotion->FollowUpData);
		if (!TestEqual(TEXT("Runtime copy preserves the follow-up list length"), FirstMotion->FollowUpData->FollowUpList.Num(), 2))
		{
			return false;
		}
		TestTrue(TEXT("First follow-up preserves its asset and position"), FirstMotion->FollowUpData->FollowUpList[0] == FollowUpMotion);
		TestTrue(TEXT("Second follow-up preserves its asset and position"), FirstMotion->FollowUpData->FollowUpList[1] == SecondFollowUpMotion);
	}

	UTerAttackMotionPreset* FirstPreset = FirstSpec.GetCurrentAttackPreset();
	TestEqual(TEXT("Weak one preserves its own rate"), FirstPreset->GetAttackPlayRate(TerItemTags::Equipment_Katana_Attack1), 0.8f);
	TestEqual(TEXT("Weak two preserves its own rate"), FirstPreset->GetAttackPlayRate(TerItemTags::Equipment_Katana_Attack2), 1.2f);
	TestEqual(TEXT("Weak three preserves its own rate"), FirstPreset->GetAttackPlayRate(TerItemTags::Equipment_Katana_Attack3), 1.5f);
	TestEqual(TEXT("Weak four preserves its own rate"), FirstPreset->GetAttackPlayRate(TerItemTags::Equipment_Katana_Attack4), 2.0f);
	TestEqual(TEXT("Strong retains normal speed"), FirstPreset->GetAttackPlayRate(TerItemTags::Equipment_GreatSword_Attack1), 1.0f);
	TestEqual(TEXT("Burst retains normal speed"), FirstPreset->GetAttackPlayRate(TerItemTags::Equipment_GreatSword_Burst2), 1.0f);
	FirstPreset->WeakAttack1.PlayRate = 0.5f;
	TestEqual(TEXT("Changing a runtime rate does not change the default"), DefaultPreset->WeakAttack1.PlayRate, 0.8f);
	TestEqual(TEXT("Changing a runtime rate does not change another player"), SecondSpec.GetCurrentAttackPreset()->WeakAttack1.PlayRate, 0.8f);

	UTerAttackMotionData* ChangedMotion = FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1);
	ChangedMotion->AttackTag = TerItemTags::Equipment_GreatSword_Attack1;
	ChangedMotion->DamageSettings.DamageMultiplier = 9.0f;
	ChangedMotion->DamageSettings.PoiseDamageMultiplier = 99.0f;
	ChangedMotion->Name = FText::FromString(TEXT("Changed"));
	ChangedMotion->Description = FText::FromString(TEXT("Changed description"));
	ChangedMotion->Montage = nullptr;
	ChangedMotion->BurstType = ETerBurstType::Normal;
	ChangedMotion->FollowUpData->FollowUpList.Reset();
	TestTrue(TEXT("Editing a runtime follow-up preserves the default"),
		OriginalMotion->BurstType == ETerBurstType::FollowUp && OriginalMotion->FollowUpData->FollowUpList.Num() == 2);
	TestTrue(TEXT("Editing a runtime follow-up preserves another player's configuration"),
		SecondSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Burst2)->FollowUpData->FollowUpList.Num() == 2);
	TestTrue(TEXT("Default attack tag is unchanged"), OriginalMotion->AttackTag == TerItemTags::Equipment_GreatSword_Burst2);
	TestTrue(TEXT("Other character attack tag is unchanged"),
		SecondSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->AttackTag == TerItemTags::Equipment_GreatSword_Burst2);
	TestEqual(TEXT("Default damage is unchanged"), OriginalMotion->DamageSettings.DamageMultiplier, 2.0f);
	TestEqual(TEXT("Default poise damage multiplier is unchanged"), OriginalMotion->DamageSettings.PoiseDamageMultiplier, 10.0f);
	TestEqual(TEXT("Default name is unchanged"), OriginalMotion->Name.ToString(), FString(TEXT("Original")));
	TestEqual(TEXT("Default description is unchanged"), OriginalMotion->Description.ToString(), FString(TEXT("Description")));
	TestNotNull(TEXT("Default Montage is unchanged"), OriginalMotion->Montage.Get());
	TestEqual(TEXT("Other character is unchanged"), SecondSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageSettings.DamageMultiplier, 2.0f);
	TestEqual(TEXT("Another slot sharing the source DA is unchanged"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack2)->DamageSettings.DamageMultiplier, 2.0f);

	UTerAttackMotionPreset* WeaponPreset = NewObject<UTerAttackMotionPreset>();
	UTerAttackMotionData* WeaponMotion = NewObject<UTerAttackMotionData>();
	WeaponMotion->DamageSettings.DamageMultiplier = 3.0f;
	WeaponPreset->WeakAttack1.MotionData = WeaponMotion;
	WeaponPreset->WeakAttack1.PlayRate = 1.4f;
	WeaponPreset->WeakAttack2.PlayRate = 2.5f;
	FirstSpec.SetAttackPresetForSlot(TerEquipmentSlots::Katana, WeaponPreset, GetTransientPackage());
	TestEqual(TEXT("Weapon preset replaces Current"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageSettings.DamageMultiplier, 3.0f);
	TestEqual(TEXT("Weapon overrides its weak attack rate"), FirstSpec.GetCurrentAttackPreset()->WeakAttack1.PlayRate, 1.4f);
	TestEqual(TEXT("An empty weapon slot preserves the default rate"), FirstSpec.GetCurrentAttackPreset()->WeakAttack2.PlayRate, 1.2f);
	TestTrue(TEXT("Weapon motion is copied"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1) != WeaponMotion);
	TestEqual(TEXT("Missing weapon slots fall back to Default"),
		FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1)->DamageSettings.DamageMultiplier, 2.0f);
	TestTrue(TEXT("Default fallback remains a runtime copy"),
		FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1) != OriginalMotion);
	FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageSettings.DamageMultiplier = 4.0f;
	TestEqual(TEXT("Weapon source asset is unchanged"), WeaponMotion->DamageSettings.DamageMultiplier, 3.0f);
	UTerAttackMotionPreset* GreatSwordPreset = NewObject<UTerAttackMotionPreset>();
	UTerAttackMotionData* GreatSwordMotion = NewObject<UTerAttackMotionData>();
	GreatSwordMotion->DamageSettings.DamageMultiplier = 5.0f;
	GreatSwordPreset->StrongAttack = GreatSwordMotion;
	GreatSwordPreset->BurstAttack2 = GreatSwordMotion;
	FirstSpec.SetAttackPresetForSlot(TerEquipmentSlots::GreatSword, GreatSwordPreset, GetTransientPackage());
	TestEqual(TEXT("Katana override remains after GreatSword overlay"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageSettings.DamageMultiplier, 3.0f);
	TestEqual(TEXT("GreatSword override is applied"), FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1)->DamageSettings.DamageMultiplier, 5.0f);
	TestEqual(TEXT("Weapon burst overrides the default slot"), FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Burst2)->DamageSettings.DamageMultiplier, 5.0f);
	TestTrue(TEXT("Strong and burst do not share mutable motion data"), FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1) != FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Burst2));
	FirstSpec.ClearAttackPresetForSlot(TerEquipmentSlots::Katana, GetTransientPackage());
	TestEqual(TEXT("Clearing Katana restores its Default value"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageSettings.DamageMultiplier, 2.0f);
	TestEqual(TEXT("Clearing Katana preserves GreatSword override"), FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1)->DamageSettings.DamageMultiplier, 5.0f);
	FirstSpec.ClearAttackPresetForSlot(TerEquipmentSlots::GreatSword, GetTransientPackage());
	TestEqual(TEXT("Clearing GreatSword restores its Default value"), FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1)->DamageSettings.DamageMultiplier, 2.0f);
	FirstSpec.SetAttackPresetForSlot(TerEquipmentSlots::Katana, WeaponPreset, GetTransientPackage());
	FirstSpec.ResetCurrentAttackPreset(GetTransientPackage());
	TestEqual(TEXT("Reset clears equipped overrides and restores Default"),
		FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageSettings.DamageMultiplier, 2.0f);
	TestEqual(TEXT("Reset restores the default weak rate"), FirstSpec.GetCurrentAttackPreset()->WeakAttack1.PlayRate, 0.8f);
	TestEqual(TEXT("Reset restores default burst data"), FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Burst2)->DamageSettings.DamageMultiplier, 2.0f);
	TestTrue(TEXT("Default reference is preserved"), FirstSpec.GetDefaultAttackPreset() == DefaultPreset);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerBurstWeaponHitValuesTest,
	"Ter.Combat.BurstWeaponHitValues",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBurstWeaponHitValuesTest::RunTest(const FString& Parameters)
{
	UTerAttackMotionData* Motion = NewObject<UTerAttackMotionData>();
	Motion->AttackType = ETerAttackType::Burst;
	Motion->DamageSettings.DamageMultiplier = 2.0f;
	Motion->DamageSettings.PoiseDamageMultiplier = 0.5f;
	const FGameplayTag KatanaTags[] = {
		TerItemTags::Equipment_Katana, TerItemTags::Equipment_Katana_SSW,
		TerItemTags::Equipment_Katana_WSW, TerItemTags::Equipment_Katana_WWW
	};
	const FGameplayTag GreatSwordTags[] = {
		TerItemTags::Equipment_GreatSword, TerItemTags::Equipment_GreatSword_SSS,
		TerItemTags::Equipment_GreatSword_WSS, TerItemTags::Equipment_GreatSword_WWS
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(KatanaTags); ++Index)
	{
		Motion->AttackTag = KatanaTags[Index];
		const FTerAttackHitValues KatanaValues = UTerGameplayAbility_Attack::ResolveHitValues(*Motion, 10.0f);
		TestEqual(TEXT("Katana burst uses the motion damage multiplier"), KatanaValues.DamageMultiplier, 2.0f);
		TestEqual(TEXT("Katana burst scales impact power by the motion poise multiplier"), KatanaValues.PoiseDamage, 5.0f);
		Motion->AttackTag = GreatSwordTags[Index];
		const FTerAttackHitValues GreatSwordValues = UTerGameplayAbility_Attack::ResolveHitValues(*Motion, 10.0f);
		TestEqual(TEXT("Weapon choice preserves health damage"), KatanaValues.DamageMultiplier, GreatSwordValues.DamageMultiplier);
		TestEqual(TEXT("Weapon choice preserves poise damage"), KatanaValues.PoiseDamage, GreatSwordValues.PoiseDamage);
	}
	Motion->AttackType = ETerAttackType::Weak;
	const FTerAttackHitValues WeakValues = UTerGameplayAbility_Attack::ResolveHitValues(*Motion, 10.0f);
	TestEqual(TEXT("Weak attacks use the motion damage multiplier"), WeakValues.DamageMultiplier, 2.0f);
	TestEqual(TEXT("Weak attacks use the motion poise multiplier"), WeakValues.PoiseDamage, 5.0f);
	Motion->AttackType = ETerAttackType::Strong;
	Motion->AttackTag = TerItemTags::Equipment_Katana_SSW;
	const FTerAttackHitValues StrongValues = UTerGameplayAbility_Attack::ResolveHitValues(*Motion, 10.0f);
	TestEqual(TEXT("Standalone strong uses the motion damage multiplier"), StrongValues.DamageMultiplier, 2.0f);
	TestEqual(TEXT("Standalone strong uses the motion poise multiplier"), StrongValues.PoiseDamage, 5.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerChargeSettingsIsolationTest,
	"Ter.Combat.ChargeSettingsIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerChargeSettingsIsolationTest::RunTest(const FString& Parameters)
{
	UTerAttackMotionData* Motion = NewObject<UTerAttackMotionData>();
	Motion->BurstType = ETerBurstType::Charge;
	Motion->ChargeData = NewObject<UTerAttackChargeData>();
	Motion->ChargeData->ChargeDuration = 1.5f;
	Motion->ChargeData->ChargeMotion = NewObject<UTerChargeMotionData>();
	Motion->ChargeData->ChargeMotion->SocketName = TEXT("ChargeHand");
	Motion->ChargeData->ChargeMotion->StartMotion = NewObject<UAnimMontage>();
	Motion->ChargeData->ChargeAttack = NewObject<UTerAttackMotionData>();
	UTerAttackMotionData* Copy = Motion->CreateRuntimeCopy(GetTransientPackage());
	if (!TestNotNull(TEXT("Charge settings copied"), Copy->ChargeData.Get()) ||
		!TestNotNull(TEXT("Charge motions copied"), Copy->ChargeData->ChargeMotion.Get()))
	{
		return false;
	}
	TestTrue(TEXT("Charge settings are isolated"), Copy->ChargeData != Motion->ChargeData);
	TestTrue(TEXT("Charge motion settings are isolated"), Copy->ChargeData->ChargeMotion != Motion->ChargeData->ChargeMotion);
	TestTrue(TEXT("Charge montages remain shared assets"), Copy->ChargeData->ChargeMotion->StartMotion == Motion->ChargeData->ChargeMotion->StartMotion);
	TestTrue(TEXT("Charged attack remains a referenced asset"), Copy->ChargeData->ChargeAttack == Motion->ChargeData->ChargeAttack);
	Copy->ChargeData->ChargeDuration = 3.0f;
	Copy->ChargeData->ChargeMotion->SocketName = NAME_None;
	TestEqual(TEXT("Source charge duration is preserved"), Motion->ChargeData->ChargeDuration, 1.5f);
	TestEqual(TEXT("Source charge socket is preserved"), Motion->ChargeData->ChargeMotion->SocketName, FName(TEXT("ChargeHand")));
	TestTrue(TEXT("Charge settings do not retain standalone flags"), Copy->ChargeData->HasAnyFlags(RF_Transient) && !Copy->ChargeData->HasAnyFlags(RF_Standalone));
	return true;
}

#endif
