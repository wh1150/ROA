#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayAbilitySpec.h"
#include "Items/TerItemTags.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"
#include "Player/TerPlayerTags.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerChargeComboPathsTest,
	"Ter.Combat.ChargeComboPaths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerChargeComboPathsTest::RunTest(const FString& Parameters)
{
	const FGameplayTag BurstTags[] = {
		TerItemTags::Equipment_GreatSword_Burst1, TerItemTags::Equipment_GreatSword_Burst2,
		TerItemTags::Equipment_GreatSword_Burst3, TerItemTags::Equipment_GreatSword_Burst4
	};
	const FGameplayAbilitySpecHandle NextAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	for (int32 WeakCount = 1; WeakCount <= 4; ++WeakCount)
	{
		UTerChargeComboComponent* Combo = NewObject<UTerChargeComboComponent>();
		for (int32 Index = 0; Index < WeakCount; ++Index)
		{
			Combo->BeginAttack(ETerAttackInput::Weak);
			Combo->OpenInputBuffer();
			Combo->QueueAttack(NextAbility);
			Combo->OpenTransition();
			TestFalse(TEXT("Weak transitions do not offer charge"), Combo->IsChargeAvailable());
			TestTrue(TEXT("Weak attacks preserve the next input"), Combo->FinishAttack(false) == NextAbility);
		}
		TestTrue(TEXT("Existing charge component selects the new burst by weak count"),
			Combo->ResolveAttack(ETerAttackInput::Strong) == BurstTags[WeakCount - 1]);
		Combo->BeginAttack(ETerAttackInput::Strong);
		TestFalse(TEXT("Strong cannot enter charge qualification"), Combo->BeginChargeInput());
		TestTrue(TEXT("Strong starts directly in attack state"), Combo->GetComboState() == ETerComboState::Attacking);
		Combo->OpenInputBuffer();
		Combo->QueueAttack(NextAbility);
		Combo->OpenTransition();
		TestTrue(TEXT("Burst clears the displayed stack"), Combo->GetCachedAttackInputs().IsEmpty());
		Combo->FinishAttack(false);
		TestTrue(TEXT("Weak after burst starts at one"),
			Combo->ResolveAttack(ETerAttackInput::Weak) == TerItemTags::Equipment_Katana_Attack1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerChargeComboCachedInputsTest,
	"Ter.Combat.ChargeComboCachedInputs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerChargeComboCachedInputsTest::RunTest(const FString& Parameters)
{
	const FGameplayAbilitySpecHandle NextAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	UTerChargeComboComponent* Combo = NewObject<UTerChargeComboComponent>();
	for (int32 Index = 0; Index < 9; ++Index)
	{
		Combo->BeginAttack(ETerAttackInput::Weak);
		Combo->OpenInputBuffer();
		Combo->QueueAttack(NextAbility);
		Combo->OpenTransition();
		Combo->OpenTransition();
		TestEqual(TEXT("Displayed weak stack cycles one through four without duplicate notifies"),
			Combo->GetCachedAttackInputs().Num(), Index % 4 + 1);
		for (ETerAttackInput Input : Combo->GetCachedAttackInputs())
		{
			TestTrue(TEXT("The stack contains only weak attacks"), Input == ETerAttackInput::Weak);
		}
		TestFalse(TEXT("No charge state is entered"), Combo->IsChargeActive());
		Combo->FinishAttack(false);
	}
	Combo->ResetCombo();
	TestTrue(TEXT("Reset clears the displayed weak stack"), Combo->GetCachedAttackInputs().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerChargeComboFailureTest,
	"Ter.Combat.ChargeComboFailure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerChargeComboFailureTest::RunTest(const FString& Parameters)
{
	const FGameplayAbilitySpecHandle NextAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	for (int32 FailureCase = 0; FailureCase < 4; ++FailureCase)
	{
		UTerChargeComboComponent* Combo = NewObject<UTerChargeComboComponent>();
		Combo->BeginAttack(ETerAttackInput::Weak);
		Combo->OpenInputBuffer();
		Combo->QueueAttack(NextAbility);
		Combo->OpenTransition();
		Combo->FinishAttack(false);
		Combo->BeginAttack(ETerAttackInput::Weak);
		Combo->OpenTransition();
		if (FailureCase == 0)
		{
			Combo->EnterCanMove();
		}
		else if (FailureCase == 1)
		{
			Combo->FinishAttack(false);
		}
		else if (FailureCase == 2)
		{
			Combo->QueueAttack(NextAbility);
			TestFalse(TEXT("Cancellation discards pending input"), Combo->FinishAttack(true).IsValid());
		}
		else
		{
			Combo->OnMovementRequested.AddLambda([Combo]() { Combo->FinishAttack(true); });
			TestTrue(TEXT("Dash still cancels during transition"), Combo->RequestDash());
			Combo->OnMovementRequested.Clear();
		}
		TestEqual(TEXT("Existing reset points clear weak history"), Combo->GetComboIndex(), 0);
		TestTrue(TEXT("Existing reset points clear the displayed stack"), Combo->GetCachedAttackInputs().IsEmpty());
		TestFalse(TEXT("Reset never restores a charge opportunity"), Combo->IsChargeAvailable());
		TestTrue(TEXT("Strong after reset uses the standalone first attack"),
			Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Attack1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerStandaloneStrongChargeTest,
	"Ter.Combat.StandaloneStrongCharge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerStandaloneStrongChargeTest::RunTest(const FString& Parameters)
{
	for (bool bFullyCharged : { false, true })
	{
		UTerChargeComboComponent* Combo = NewObject<UTerChargeComboComponent>();
		TestTrue(TEXT("Standalone strong can enter charge without previous inputs"), Combo->BeginChargeInput());
		TestFalse(TEXT("Charge cannot be entered twice"), Combo->BeginChargeInput());
		TestTrue(TEXT("Charge starts immediately"), Combo->BeginCharge());
		TestTrue(TEXT("Charge stays active while held"), Combo->IsChargeActive());
		if (bFullyCharged)
		{
			Combo->CompleteCharge();
			TestTrue(TEXT("Full charge remains active until release"), Combo->IsChargeActive());
			TestFalse(TEXT("Full charge does not attack automatically"), Combo->IsAttacking());
			TestTrue(TEXT("Full charge state is retained"), Combo->IsChargeComplete());
		}
		Combo->BeginReleasedAttack(ETerAttackInput::Strong, bFullyCharged);
		TestTrue(TEXT("Both early and full releases start an attack"), Combo->IsAttacking());
		TestFalse(TEXT("Release exits charge state"), Combo->IsChargeActive());
		TestEqual(TEXT("Released attack retains its charge result"), Combo->IsCurrentAttackCharged(), bFullyCharged);
		Combo->FinishAttack(false);
		TestFalse(TEXT("Attack completion clears charge result"), Combo->IsCurrentAttackCharged());
		TestTrue(TEXT("Weak after charge starts at one"),
			Combo->ResolveAttack(ETerAttackInput::Weak) == TerItemTags::Equipment_Katana_Attack1);
	}
	UTerChargeComboComponent* Combo = NewObject<UTerChargeComboComponent>();
	Combo->BeginChargeInput();
	Combo->BeginCharge();
	Combo->OnMovementRequested.AddLambda([Combo]() { Combo->FinishAttack(true); });
	TestTrue(TEXT("Dash can cancel standalone charge"), Combo->RequestDash());
	TestFalse(TEXT("Cancellation clears charge"), Combo->IsChargeActive());
	Combo->OnMovementRequested.Clear();
	return true;
}

#endif
