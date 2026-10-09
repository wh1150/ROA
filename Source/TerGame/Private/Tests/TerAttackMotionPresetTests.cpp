#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimMontage.h"
#include "Items/TerItemTags.h"
#include "Misc/AutomationTest.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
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
	OriginalMotion->AttackTag = TerItemTags::Equipment_GreatSword_WSS;
	OriginalMotion->Name = FText::FromString(TEXT("Original"));
	OriginalMotion->Description = FText::FromString(TEXT("Description"));
	OriginalMotion->DamageMultiplier = 2.0f;
	OriginalMotion->PoiseDamageMultiplier = 10.0f;
	OriginalMotion->Montage = NewObject<UAnimMontage>();

	UTerAttackMotionPreset* DefaultPreset = NewObject<UTerAttackMotionPreset>();
	TestEqual(TEXT("New preset starts empty"), DefaultPreset->AttackMotionsByTag.Num(), 0);
	const FGameplayTag AttackTags[] = {
		TerItemTags::Equipment_Katana_Attack1, TerItemTags::Equipment_Katana_Attack2,
		TerItemTags::Equipment_GreatSword_Attack1, TerItemTags::Equipment_GreatSword_Attack2,
		TerItemTags::Equipment_Katana_WWW, TerItemTags::Equipment_GreatSword_WWS,
		TerItemTags::Equipment_Katana_WSW, TerItemTags::Equipment_GreatSword_WSS,
		TerItemTags::Equipment_Katana_SWW, TerItemTags::Equipment_GreatSword_SWS,
		TerItemTags::Equipment_Katana_SSW, TerItemTags::Equipment_GreatSword_SSS
	};
	for (const FGameplayTag AttackTag : AttackTags)
	{
		TestNull(TEXT("New preset slots start empty"), DefaultPreset->GetAttackData(AttackTag));
		DefaultPreset->AttackMotionsByTag.Add(AttackTag, OriginalMotion);
	}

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
		TestEqual(TEXT("Damage is preserved"), FirstMotion->DamageMultiplier, 2.0f);
		TestEqual(TEXT("Poise damage multiplier is preserved"), FirstMotion->PoiseDamageMultiplier, 10.0f);
		TestEqual(TEXT("Name is preserved"), FirstMotion->Name.ToString(), FString(TEXT("Original")));
		TestEqual(TEXT("Description is preserved"), FirstMotion->Description.ToString(), FString(TEXT("Description")));
		TestTrue(TEXT("Montage asset is referenced without duplication"), FirstMotion->Montage == OriginalMotion->Montage);
	}

	UTerAttackMotionData* ChangedMotion = FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1);
	ChangedMotion->AttackTag = TerItemTags::Equipment_GreatSword_Attack1;
	ChangedMotion->DamageMultiplier = 9.0f;
	ChangedMotion->PoiseDamageMultiplier = 99.0f;
	ChangedMotion->Name = FText::FromString(TEXT("Changed"));
	ChangedMotion->Description = FText::FromString(TEXT("Changed description"));
	ChangedMotion->Montage = nullptr;
	TestTrue(TEXT("Default attack tag is unchanged"), OriginalMotion->AttackTag == TerItemTags::Equipment_GreatSword_WSS);
	TestTrue(TEXT("Other character attack tag is unchanged"),
		SecondSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->AttackTag == TerItemTags::Equipment_GreatSword_WSS);
	TestEqual(TEXT("Default damage is unchanged"), OriginalMotion->DamageMultiplier, 2.0f);
	TestEqual(TEXT("Default poise damage multiplier is unchanged"), OriginalMotion->PoiseDamageMultiplier, 10.0f);
	TestEqual(TEXT("Default name is unchanged"), OriginalMotion->Name.ToString(), FString(TEXT("Original")));
	TestEqual(TEXT("Default description is unchanged"), OriginalMotion->Description.ToString(), FString(TEXT("Description")));
	TestNotNull(TEXT("Default Montage is unchanged"), OriginalMotion->Montage.Get());
	TestEqual(TEXT("Other character is unchanged"), SecondSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageMultiplier, 2.0f);
	TestEqual(TEXT("Another slot sharing the source DA is unchanged"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack2)->DamageMultiplier, 2.0f);

	UTerAttackMotionPreset* WeaponPreset = NewObject<UTerAttackMotionPreset>();
	UTerAttackMotionData* WeaponMotion = NewObject<UTerAttackMotionData>();
	WeaponMotion->DamageMultiplier = 3.0f;
	WeaponPreset->AttackMotionsByTag.Add(TerItemTags::Equipment_Katana_Attack1, WeaponMotion);
	FirstSpec.SetAttackPresetForSlot(ETerEquipmentSlot::Katana, WeaponPreset, GetTransientPackage());
	TestEqual(TEXT("Weapon preset replaces Current"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageMultiplier, 3.0f);
	TestTrue(TEXT("Weapon motion is copied"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1) != WeaponMotion);
	TestEqual(TEXT("Missing weapon slots fall back to Default"),
		FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1)->DamageMultiplier, 2.0f);
	TestTrue(TEXT("Default fallback remains a runtime copy"),
		FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1) != OriginalMotion);
	FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageMultiplier = 4.0f;
	TestEqual(TEXT("Weapon source asset is unchanged"), WeaponMotion->DamageMultiplier, 3.0f);
	UTerAttackMotionPreset* GreatSwordPreset = NewObject<UTerAttackMotionPreset>();
	UTerAttackMotionData* GreatSwordMotion = NewObject<UTerAttackMotionData>();
	GreatSwordMotion->DamageMultiplier = 5.0f;
	GreatSwordPreset->AttackMotionsByTag.Add(TerItemTags::Equipment_GreatSword_Attack1, GreatSwordMotion);
	FirstSpec.SetAttackPresetForSlot(ETerEquipmentSlot::GreatSword, GreatSwordPreset, GetTransientPackage());
	TestEqual(TEXT("Katana override remains after GreatSword overlay"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageMultiplier, 3.0f);
	TestEqual(TEXT("GreatSword override is applied"), FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1)->DamageMultiplier, 5.0f);
	FirstSpec.ClearAttackPresetForSlot(ETerEquipmentSlot::Katana, GetTransientPackage());
	TestEqual(TEXT("Clearing Katana restores its Default value"), FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageMultiplier, 2.0f);
	TestEqual(TEXT("Clearing Katana preserves GreatSword override"), FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1)->DamageMultiplier, 5.0f);
	FirstSpec.ClearAttackPresetForSlot(ETerEquipmentSlot::GreatSword, GetTransientPackage());
	TestEqual(TEXT("Clearing GreatSword restores its Default value"), FirstSpec.GetAttackData(TerItemTags::Equipment_GreatSword_Attack1)->DamageMultiplier, 2.0f);
	FirstSpec.SetAttackPresetForSlot(ETerEquipmentSlot::Katana, WeaponPreset, GetTransientPackage());
	FirstSpec.ResetCurrentAttackPreset(GetTransientPackage());
	TestEqual(TEXT("Reset clears equipped overrides and restores Default"),
		FirstSpec.GetAttackData(TerItemTags::Equipment_Katana_Attack1)->DamageMultiplier, 2.0f);
	TestTrue(TEXT("Default reference is preserved"), FirstSpec.GetDefaultAttackPreset() == DefaultPreset);
	return true;
}

#endif
