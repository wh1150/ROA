#if WITH_DEV_AUTOMATION_TESTS

#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Combat/Data/TerHitEffectProfile.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossArmorResolveTest, "Ter.Boss.ArmorResolve",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossArmorResolveTest::RunTest(const FString& Parameters)
{
	AActor* Owner = NewObject<AActor>(GetTransientPackage());
	TStrongObjectPtr<AActor> OwnerGuard(Owner);
	UAIHurtboxComponent* ArmHurtBox = NewObject<UAIHurtboxComponent>(Owner, TEXT("HurtBox_Arm"));
	UBossArmorComponent* Armor = NewObject<UBossArmorComponent>(Owner, TEXT("Armor"));

	FBossArmorEntryDefinition Global;
	Global.EntryId = TEXT("Global");
	Global.MaxArmor = 100.0f;
	Global.MaxDamageReduction = 0.5f;
	Global.DestroyedDamageMultiplier = 1.5f;
	Armor->ArmorEntries.Add(Global);
	FBossArmorEntryDefinition Arm;
	Arm.EntryId = TEXT("Arm");
	Arm.MaxArmor = 30.0f;
	Arm.HurtBoxes.Add(ArmHurtBox->GetFName());
	Armor->ArmorEntries.Add(Arm);

	FBossArmorEntryState State;

	// Reduction scales with the armor left before the hit; consumption uses the raw damage.
	FBossArmorHitResult Result = Armor->ResolveArmorHit(nullptr, 40.0f);
	TestTrue(TEXT("Full global armor applies"), Result.bHadApplicableArmor);
	TestEqual(TEXT("Full armor halves damage"), Result.Damage, 20.0f);
	TestTrue(TEXT("Global state readable"), Armor->GetArmorEntryState(TEXT("Global"), State));
	TestEqual(TEXT("Raw damage consumes armor"), State.CurrentArmor, 60.0f);
	TestFalse(TEXT("Not depleted yet"), Result.bAnyEntryDepleted);

	Result = Armor->ResolveArmorHit(nullptr, 60.0f);
	TestEqual(TEXT("Partial armor reduces proportionally"), Result.Damage, 42.0f);
	TestTrue(TEXT("Reaching zero depletes"), Result.bAnyEntryDepleted);

	Result = Armor->ResolveArmorHit(nullptr, 10.0f);
	TestEqual(TEXT("Destroyed armor multiplies damage"), Result.Damage, 15.0f);
	TestFalse(TEXT("Depletion fires once"), Result.bAnyEntryDepleted);

	// Part hits consume their own entry; an interval-owned set prevents double consumption.
	TSet<FName> Applied;
	Result = Armor->ResolveArmorHit(ArmHurtBox, 10.0f, &Applied, false);
	TestTrue(TEXT("Arm state readable"), Armor->GetArmorEntryState(TEXT("Arm"), State));
	TestEqual(TEXT("Part armor consumed"), State.CurrentArmor, 20.0f);
	TestFalse(TEXT("Armor-only contact skips global"), Applied.Contains(TEXT("Global")));
	Armor->ResolveArmorHit(ArmHurtBox, 10.0f, &Applied, false);
	Armor->GetArmorEntryState(TEXT("Arm"), State);
	TestEqual(TEXT("Same interval does not consume twice"), State.CurrentArmor, 20.0f);

	Result = Armor->ResolveArmorHit(ArmHurtBox, 25.0f);
	TestTrue(TEXT("Part depletion requests a reaction"), Result.bAnyEntryDepleted);
	TestEqual(TEXT("Depleted part is reported"), Result.DepletedEntryId, FName(TEXT("Arm")));

	Armor->RestoreArmor();
	Armor->GetArmorEntryState(TEXT("Arm"), State);
	TestEqual(TEXT("Restore refills parts"), State.CurrentArmor, 30.0f);

	UTerHitEffectProfile* CommonVFX = NewObject<UTerHitEffectProfile>(Armor);
	UTerHitEffectProfile* PartVFX = NewObject<UTerHitEffectProfile>(Armor);
	UTerHitEffectProfile* GlobalVFX = NewObject<UTerHitEffectProfile>(Armor);
	TestNull(TEXT("Unconfigured armor preserves target VFX"),
		Armor->ResolveArmorHit(ArmHurtBox, 0.0f).HitVFXOverrideProfile);
	Armor->ArmorHitVFXProfile = CommonVFX;
	TestTrue(TEXT("Part without override uses common armor VFX"),
		Armor->ResolveArmorHit(ArmHurtBox, 0.0f).HitVFXOverrideProfile == CommonVFX);
	Armor->ArmorEntries[0].HitVFXOverrideProfile = GlobalVFX;
	Armor->ArmorEntries[1].HitVFXOverrideProfile = PartVFX;
	TestTrue(TEXT("Hit part takes priority over global entry and common armor VFX"),
		Armor->ResolveArmorHit(ArmHurtBox, 0.0f).HitVFXOverrideProfile == PartVFX);
	TestTrue(TEXT("Global-only hit uses its entry override"),
		Armor->ResolveArmorHit(nullptr, 0.0f).HitVFXOverrideProfile == GlobalVFX);
	TestNull(TEXT("Common profile is not used without applicable armor"),
		Armor->ResolveArmorHit(nullptr, 0.0f, nullptr, false).HitVFXOverrideProfile);
	Result = Armor->ResolveArmorHit(ArmHurtBox, 30.0f, nullptr, false);
	TestTrue(TEXT("Breaking hit retains the intact part's profile"), Result.HitVFXOverrideProfile == PartVFX);
	TestNull(TEXT("Already broken part no longer selects armor VFX"),
		Armor->ResolveArmorHit(ArmHurtBox, 0.0f, nullptr, false).HitVFXOverrideProfile);
	Armor->RestoreArmorEntry(TEXT("Arm"));
	Armor->ArmorEntries[1].HitVFXOverrideProfile = nullptr;
	TestTrue(TEXT("Removing the part override restores common fallback"),
		Armor->ResolveArmorHit(ArmHurtBox, 0.0f, nullptr, false).HitVFXOverrideProfile == CommonVFX);
	return true;
}

#endif
