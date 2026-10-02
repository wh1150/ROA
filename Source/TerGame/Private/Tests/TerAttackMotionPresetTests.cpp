#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimMontage.h"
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
	OriginalMotion->AttackType = ETerAttackType::Burst_WSS;
	OriginalMotion->Name = FText::FromString(TEXT("Original"));
	OriginalMotion->Description = FText::FromString(TEXT("Description"));
	OriginalMotion->DamageMultiplier = 2.0f;
	OriginalMotion->PoiseDamage = 10.0f;
	OriginalMotion->Montage = NewObject<UAnimMontage>();

	UTerAttackMotionPreset* DefaultPreset = NewObject<UTerAttackMotionPreset>();
	TestEqual(TEXT("New preset contains all twelve slots"), DefaultPreset->AttackMotions.Num(), 12);
	const ETerAttackType AttackTypes[] = {
		ETerAttackType::Weak01, ETerAttackType::Weak02, ETerAttackType::Strong01, ETerAttackType::Strong02,
		ETerAttackType::Burst_WWW, ETerAttackType::Burst_WWS, ETerAttackType::Burst_WSW, ETerAttackType::Burst_WSS,
		ETerAttackType::Burst_SWW, ETerAttackType::Burst_SWS, ETerAttackType::Burst_SSW, ETerAttackType::Burst_SSS
	};
	for (ETerAttackType Type : AttackTypes)
	{
		TestTrue(TEXT("New preset contains each key"), DefaultPreset->AttackMotions.Contains(Type));
		TestNull(TEXT("New preset slots start empty"), DefaultPreset->GetAttackData(Type));
		DefaultPreset->AttackMotions.Add(Type, OriginalMotion);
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

	for (ETerAttackType Type : AttackTypes)
	{
		UTerAttackMotionData* FirstMotion = FirstSpec.GetAttackData(Type);
		UTerAttackMotionData* SecondMotion = SecondSpec.GetAttackData(Type);
		if (!TestNotNull(TEXT("First Spec has each attack"), FirstMotion) ||
			!TestNotNull(TEXT("Second Spec has each attack"), SecondMotion))
		{
			return false;
		}
		TestTrue(TEXT("Motion copies do not share mutable data"),
			FirstMotion != OriginalMotion && FirstMotion != SecondMotion);
		TestTrue(TEXT("Attack type is preserved"), FirstMotion->AttackType == OriginalMotion->AttackType);
		TestEqual(TEXT("Damage is preserved"), FirstMotion->DamageMultiplier, 2.0f);
		TestEqual(TEXT("Poise damage is preserved"), FirstMotion->PoiseDamage, 10.0f);
		TestEqual(TEXT("Name is preserved"), FirstMotion->Name.ToString(), FString(TEXT("Original")));
		TestEqual(TEXT("Description is preserved"), FirstMotion->Description.ToString(), FString(TEXT("Description")));
		TestTrue(TEXT("Montage asset is referenced without duplication"), FirstMotion->Montage == OriginalMotion->Montage);
	}

	UTerAttackMotionData* ChangedMotion = FirstSpec.GetAttackData(ETerAttackType::Weak01);
	ChangedMotion->AttackType = ETerAttackType::Strong01;
	ChangedMotion->DamageMultiplier = 9.0f;
	ChangedMotion->PoiseDamage = 99.0f;
	ChangedMotion->Name = FText::FromString(TEXT("Changed"));
	ChangedMotion->Description = FText::FromString(TEXT("Changed description"));
	ChangedMotion->Montage = nullptr;
	TestTrue(TEXT("Default attack type is unchanged"), OriginalMotion->AttackType == ETerAttackType::Burst_WSS);
	TestTrue(TEXT("Other character attack type is unchanged"),
		SecondSpec.GetAttackData(ETerAttackType::Weak01)->AttackType == ETerAttackType::Burst_WSS);
	TestEqual(TEXT("Default damage is unchanged"), OriginalMotion->DamageMultiplier, 2.0f);
	TestEqual(TEXT("Default poise damage is unchanged"), OriginalMotion->PoiseDamage, 10.0f);
	TestEqual(TEXT("Default name is unchanged"), OriginalMotion->Name.ToString(), FString(TEXT("Original")));
	TestEqual(TEXT("Default description is unchanged"), OriginalMotion->Description.ToString(), FString(TEXT("Description")));
	TestNotNull(TEXT("Default Montage is unchanged"), OriginalMotion->Montage.Get());
	TestEqual(TEXT("Other character is unchanged"), SecondSpec.GetAttackData(ETerAttackType::Weak01)->DamageMultiplier, 2.0f);
	TestEqual(TEXT("Another slot sharing the source DA is unchanged"), FirstSpec.GetAttackData(ETerAttackType::Weak02)->DamageMultiplier, 2.0f);

	UTerAttackMotionPreset* WeaponPreset = NewObject<UTerAttackMotionPreset>();
	UTerAttackMotionData* WeaponMotion = NewObject<UTerAttackMotionData>();
	WeaponMotion->DamageMultiplier = 3.0f;
	WeaponPreset->AttackMotions.Add(ETerAttackType::Weak01, WeaponMotion);
	FirstSpec.SetCurrentAttackPreset(WeaponPreset, GetTransientPackage());
	TestEqual(TEXT("Weapon preset replaces Current"), FirstSpec.GetAttackData(ETerAttackType::Weak01)->DamageMultiplier, 3.0f);
	TestTrue(TEXT("Weapon motion is copied"), FirstSpec.GetAttackData(ETerAttackType::Weak01) != WeaponMotion);
	TestNull(TEXT("Missing weapon slots remain missing"), FirstSpec.GetAttackData(ETerAttackType::Strong01));
	FirstSpec.GetAttackData(ETerAttackType::Weak01)->DamageMultiplier = 4.0f;
	TestEqual(TEXT("Weapon source asset is unchanged"), WeaponMotion->DamageMultiplier, 3.0f);
	FirstSpec.ResetCurrentAttackPreset(GetTransientPackage());
	TestEqual(TEXT("Reset copies the Default values"), FirstSpec.GetAttackData(ETerAttackType::Weak01)->DamageMultiplier, 2.0f);
	TestTrue(TEXT("Reset preserves the Default reference"), FirstSpec.GetDefaultAttackPreset() == DefaultPreset);
	return true;
}

#endif
