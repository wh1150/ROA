#if WITH_DEV_AUTOMATION_TESTS

#include "Items/TerItemTags.h"
#include "Misc/AutomationTest.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Combat/Data/TerAttackMotionPreset.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "Player/Combat/Data/TerPlayerSpec.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerBurstSlotUpgradeModuleTest,
	"Ter.Combat.BurstSlotUpgradeModule",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBurstSlotUpgradeModuleTest::RunTest(const FString& Parameters)
{
	UTerAttackMotionPreset* Preset = NewObject<UTerAttackMotionPreset>();
	UTerAttackMotionData* Burst = NewObject<UTerAttackMotionData>();
	Burst->AttackType = ETerAttackType::Burst;
	Preset->BurstAttack1 = Burst;
	Preset->BurstAttack2 = Burst;
	Preset->StrongAttack = NewObject<UTerAttackMotionData>();
	Preset->StrongAttack->AttackType = ETerAttackType::Strong;

	FTerPlayerSpec FirstSpec;
	FTerPlayerSpec SecondSpec;
	FirstSpec.SetAttackPresetForSlot(ETerEquipmentSlot::GreatSword, Preset, GetTransientPackage());
	SecondSpec.SetAttackPresetForSlot(ETerEquipmentSlot::GreatSword, Preset, GetTransientPackage());
	const FGameplayTag FirstTag = TerItemTags::Equipment_GreatSword_Burst1;
	const FGameplayTag SecondTag = TerItemTags::Equipment_GreatSword_Burst2;
	UTerBurstSlotUpgradeModuleData* ModuleA = NewObject<UTerBurstSlotUpgradeModuleData>();
	UTerBurstSlotUpgradeModuleData* ModuleB = NewObject<UTerBurstSlotUpgradeModuleData>();
	FString Error;

	TestNull(TEXT("A new slot is empty"), FirstSpec.GetEquippedBurstSlotUpgradeModule(FirstTag));
	TestTrue(TEXT("An empty slot accepts a module"),
		FirstSpec.TryEquipBurstSlotUpgradeModule(FirstTag, ModuleA, Error));
	TestTrue(TEXT("The equipped module can be queried"),
		FirstSpec.GetEquippedBurstSlotUpgradeModule(FirstTag) == ModuleA);
	TestNull(TEXT("Players sharing a preset have independent slots"),
		SecondSpec.GetEquippedBurstSlotUpgradeModule(FirstTag));
	TestTrue(TEXT("The same module can be equipped in another slot"),
		FirstSpec.TryEquipBurstSlotUpgradeModule(SecondTag, ModuleA, Error));
	TestTrue(TEXT("A module can be replaced"),
		FirstSpec.TryEquipBurstSlotUpgradeModule(FirstTag, ModuleB, Error));
	TestTrue(TEXT("Replacement updates only its slot"),
		FirstSpec.GetEquippedBurstSlotUpgradeModule(FirstTag) == ModuleB &&
		FirstSpec.GetEquippedBurstSlotUpgradeModule(SecondTag) == ModuleA);

	TestFalse(TEXT("A missing module is rejected"),
		FirstSpec.TryEquipBurstSlotUpgradeModule(FirstTag, nullptr, Error));
	TestFalse(TEXT("Rejection provides a reason"), Error.IsEmpty());
	TestTrue(TEXT("A failed replacement preserves the module"),
		FirstSpec.GetEquippedBurstSlotUpgradeModule(FirstTag) == ModuleB);
	TestFalse(TEXT("An invalid tag is rejected"),
		FirstSpec.TryEquipBurstSlotUpgradeModule(FGameplayTag(), ModuleA, Error));
	TestFalse(TEXT("A non-Burst attack is rejected"), FirstSpec.TryEquipBurstSlotUpgradeModule(
		TerItemTags::Equipment_GreatSword_Attack1, ModuleA, Error));
	TestFalse(TEXT("An unconfigured Burst slot is rejected"), FirstSpec.TryEquipBurstSlotUpgradeModule(
		TerItemTags::Equipment_GreatSword_Burst3, ModuleA, Error));

	FirstSpec.ClearAttackPresetForSlot(ETerEquipmentSlot::GreatSword, GetTransientPackage());
	FirstSpec.SetAttackPresetForSlot(ETerEquipmentSlot::GreatSword, Preset, GetTransientPackage());
	TestTrue(TEXT("Rebuilding the preset preserves equipped modules"),
		FirstSpec.GetEquippedBurstSlotUpgradeModule(FirstTag) == ModuleB &&
		FirstSpec.GetEquippedBurstSlotUpgradeModule(SecondTag) == ModuleA);
	TestTrue(TEXT("Re-equipping the same module succeeds"),
		FirstSpec.TryEquipBurstSlotUpgradeModule(FirstTag, ModuleB, Error));
	TestTrue(TEXT("Success clears an earlier error"), Error.IsEmpty());
	return true;
}

#endif
