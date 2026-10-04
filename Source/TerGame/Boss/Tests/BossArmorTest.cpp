#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/BossArmorComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossArmorTest, "Ter.Boss.Armor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossArmorTest::RunTest(const FString& Parameters)
{
	using enum EBossArmorType;
	TestTrue(TEXT("Weak first hit maps to weak armor"), UBossArmorComponent::GetArmorTypeForAttack(ETerAttackInput::Weak, 0) == Weak);
	TestTrue(TEXT("Strong second hit maps to strong armor"), UBossArmorComponent::GetArmorTypeForAttack(ETerAttackInput::Strong, 1) == Strong);
	TestTrue(TEXT("Burst maps to special armor"), UBossArmorComponent::GetArmorTypeForAttack(ETerAttackInput::Weak, 2) == Special);

	UBossArmorComponent* Armor = NewObject<UBossArmorComponent>();
	TestEqual(TEXT("No armor means no reduction"), Armor->ResolveHit(Weak, 1, 100.0f), 100.0f);

	Armor->InitArmor(4, 4, 2, 0.5f);
	TestEqual(TEXT("Full armor uses full reduction"), Armor->GetDamageReduction(), 0.5f);
	TestEqual(TEXT("Damage is reduced by armor before the break"), Armor->ResolveHit(Weak, 2, 100.0f), 50.0f);
	TestEqual(TEXT("Weak hit breaks only weak armor"), Armor->GetArmor(Weak), 2);
	TestEqual(TEXT("Strong armor untouched by weak hit"), Armor->GetArmor(Strong), 4);
	TestEqual(TEXT("Special armor untouched by weak hit"), Armor->GetArmor(Special), 2);
	TestEqual(TEXT("Reduction scales with remaining armor"), Armor->GetDamageReduction(), 0.4f);

	TestEqual(TEXT("Over-break clamps at zero"), Armor->ResolveHit(Weak, 5, 100.0f), 60.0f);
	TestEqual(TEXT("Weak armor depleted"), Armor->GetArmor(Weak), 0);
	Armor->ResolveHit(Weak, 1, 100.0f);
	TestEqual(TEXT("Weak hit on depleted weak armor does not touch others"), Armor->GetArmor(Strong), 4);

	Armor->ResolveHit(Strong, 4, 100.0f);
	Armor->ResolveHit(Special, 2, 100.0f);
	TestEqual(TEXT("All armor broken leaves no reduction"), Armor->ResolveHit(Strong, 1, 100.0f), 100.0f);

	Armor->RestoreArmor();
	TestEqual(TEXT("Restore refills weak armor"), Armor->GetArmor(Weak), 4);
	TestEqual(TEXT("Restore refills reduction"), Armor->GetDamageReduction(), 0.5f);

	Armor->InitArmor(0, 2, 0, 0.3f);
	TestEqual(TEXT("Re-init applies new phase values"), Armor->GetArmor(Strong), 2);
	TestEqual(TEXT("Re-init clears old armor types"), Armor->GetArmor(Weak), 0);
	return true;
}
#endif
