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
	const ETerAttackInput Weak = ETerAttackInput::Weak;
	const ETerAttackInput Strong = ETerAttackInput::Strong;
	struct FComboCase
	{
		ETerAttackInput Inputs[3];
		FGameplayTag AttackTag;
	};
	const FComboCase Cases[] = {
		{{Weak, Weak, Weak}, TerItemTags::Equipment_Katana_WWW},
		{{Weak, Weak, Strong}, TerItemTags::Equipment_GreatSword_WWS},
		{{Weak, Strong, Weak}, TerItemTags::Equipment_Katana_WSW},
		{{Weak, Strong, Strong}, TerItemTags::Equipment_GreatSword_WSS},
		{{Strong, Weak, Weak}, TerItemTags::Equipment_Katana_SWW},
		{{Strong, Weak, Strong}, TerItemTags::Equipment_GreatSword_SWS},
		{{Strong, Strong, Weak}, TerItemTags::Equipment_Katana_SSW},
		{{Strong, Strong, Strong}, TerItemTags::Equipment_GreatSword_SSS}
	};
	const FGameplayAbilitySpecHandle NextAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	for (const FComboCase& ComboCase : Cases)
	{
		UTerChargeComboComponent* Combo = NewObject<UTerChargeComboComponent>();
		for (int32 Index = 0; Index < 2; ++Index)
		{
			Combo->BeginAttack(ComboCase.Inputs[Index]);
			Combo->OpenInputBuffer();
			Combo->QueueAttack(NextAbility);
			Combo->OpenTransition();
			TestEqual(TEXT("Only the second transition opens a charge opportunity"), Combo->IsChargeAvailable(), Index == 1);
			TestTrue(TEXT("The next ability is preserved"), Combo->FinishAttack(false) == NextAbility);
		}
		TestTrue(TEXT("Charge selects the original third-hit combination"),
			Combo->ResolveAttack(ComboCase.Inputs[2]) == ComboCase.AttackTag);
		Combo->BeginAttack(ComboCase.Inputs[2]);
		TestTrue(TEXT("The held third input can enter charge input"), Combo->BeginChargeInput());
		TestFalse(TEXT("Movement is blocked during input qualification"), Combo->RequestMovement());
		TestTrue(TEXT("Dash is allowed during input qualification"), Combo->CanDash());
		TestTrue(TEXT("Charge consumes the available opportunity"), Combo->BeginCharge());
		TestFalse(TEXT("Consumed charge cannot be entered again"), Combo->BeginChargeInput());
		TestEqual(TEXT("Charge clears the reusable combo history"), Combo->GetComboIndex(), 0);
		Combo->OpenInputBuffer();
		Combo->OpenTransition();
		Combo->EnterCanMove();
		TestTrue(TEXT("Attack notifies cannot overwrite the charge state"),
			Combo->GetComboState() == ETerComboState::Charging);
		Combo->CompleteCharge();
		TestTrue(TEXT("Completion changes the visible charge state"), Combo->GetComboState() == ETerComboState::Charged);
		Combo->BeginReleasedAttack(ComboCase.Inputs[2], true);
		TestTrue(TEXT("Charged release preserves the combination being executed"),
			Combo->ResolveAttack(ComboCase.Inputs[2]) == ComboCase.AttackTag);
		TestTrue(TEXT("The released third hit records full charge"), Combo->IsCurrentAttackCharged());
		TestFalse(TEXT("Release does not restore a charge opportunity"), Combo->IsChargeAvailable());
		Combo->OpenInputBuffer();
		Combo->QueueAttack(NextAbility);
		Combo->OpenTransition();
		Combo->FinishAttack(false);
		TestEqual(TEXT("The attack after the charged third hit starts a new combo"), Combo->GetComboIndex(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerChargeComboCachedInputsTest,
	"Ter.Combat.ChargeComboCachedInputs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerChargeComboCachedInputsTest::RunTest(const FString& Parameters)
{
	const ETerAttackInput Inputs[] = {
		ETerAttackInput::Weak, ETerAttackInput::Strong, ETerAttackInput::Weak, ETerAttackInput::Strong
	};
	const FGameplayAbilitySpecHandle NextAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	for (int32 AttackCount : {3, 4})
	{
		UTerChargeComboComponent* Combo = NewObject<UTerChargeComboComponent>();
		for (int32 Index = 0; Index < AttackCount; ++Index)
		{
			Combo->PrepareAttack(false);
			TestEqual(TEXT("Normal attacks repeat the first and second hit"), Combo->GetComboIndex(), Index % 2);
			Combo->BeginAttack(Inputs[Index]);
			Combo->OpenInputBuffer();
			Combo->QueueAttack(NextAbility);
			Combo->OpenTransition();
			TestEqual(TEXT("Only the most recent two inputs are retained"),
				Combo->GetCachedAttackInputs().Num(), FMath::Min(Index + 1, 2));
			TestTrue(TEXT("The chain continues without consuming charge"), Combo->FinishAttack(false) == NextAbility);
		}
		TestTrue(TEXT("Charge remains available beyond the second hit"), Combo->IsChargeAvailable());
		const ETerAttackInput ChargeInput = AttackCount == 3 ? ETerAttackInput::Strong : ETerAttackInput::Weak;
		Combo->PrepareAttack(true);
		TestTrue(TEXT("Charge uses the last two inputs instead of the normal combo index"),
			Combo->ResolveAttack(ChargeInput) == (AttackCount == 3
				? TerItemTags::Equipment_GreatSword_SWS : TerItemTags::Equipment_Katana_WSW));
		Combo->BeginAttack(ChargeInput);
		TestTrue(TEXT("The cached inputs allow charge entry"), Combo->BeginChargeInput());
		TestTrue(TEXT("Entering charge consumes the cache"), Combo->BeginCharge());
		TestTrue(TEXT("Charge clears the cached inputs"), Combo->GetCachedAttackInputs().IsEmpty());
		Combo->BeginReleasedAttack(ChargeInput, false);
		TestEqual(TEXT("Incomplete charge restarts at the first hit"), Combo->GetComboIndex(), 0);
		TestTrue(TEXT("Incomplete release does not restore the cache"), Combo->GetCachedAttackInputs().IsEmpty());
	}
	UTerChargeComboComponent* WeakCombo = NewObject<UTerChargeComboComponent>();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		WeakCombo->PrepareAttack(false);
		WeakCombo->BeginAttack(ETerAttackInput::Weak);
		WeakCombo->OpenInputBuffer();
		WeakCombo->QueueAttack(NextAbility);
		WeakCombo->OpenTransition();
		WeakCombo->OpenTransition();
		TestEqual(TEXT("Repeated transition notifies do not duplicate a cached attack"),
			WeakCombo->GetCachedAttackInputs().Num(), FMath::Min(Index + 1, 2));
		WeakCombo->FinishAttack(false);
	}
	TestTrue(TEXT("Three normal weak attacks still allow charge"), WeakCombo->IsChargeAvailable());
	WeakCombo->PrepareAttack(true);
	TestTrue(TEXT("Three weak attacks select charge using the last two weak inputs"),
		WeakCombo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_WWS);
	WeakCombo->ResetCombo();
	TestTrue(TEXT("Reset clears the separate cache"), WeakCombo->GetCachedAttackInputs().IsEmpty());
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
		for (int32 Index = 0; Index < 2; ++Index)
		{
			Combo->BeginAttack(ETerAttackInput::Weak);
			Combo->OpenInputBuffer();
			Combo->QueueAttack(NextAbility);
			Combo->OpenTransition();
			Combo->FinishAttack(false);
		}
		Combo->BeginAttack(ETerAttackInput::Strong);
		TestTrue(TEXT("Two attacks allow charge input"), Combo->BeginChargeInput());
		if (FailureCase != 0)
		{
			TestTrue(TEXT("Input can proceed to charge"), Combo->BeginCharge());
		}
		if (FailureCase < 2)
		{
			Combo->BeginReleasedAttack(ETerAttackInput::Strong, false);
			TestTrue(TEXT("Incomplete release starts the selected weapon's first attack"),
				Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Attack1);
			TestFalse(TEXT("Incomplete attack is not marked charged"), Combo->IsCurrentAttackCharged());
		}
		else if (FailureCase == 2)
		{
			Combo->OnMovementRequested.AddLambda([Combo]() { Combo->FinishAttack(true); });
			TestTrue(TEXT("Dash cancels charge without a dash notify"), Combo->RequestDash());
			TestFalse(TEXT("Dash clears the charge action"), Combo->GetActionState().IsValid());
			Combo->OnMovementRequested.Clear();
		}
		else
		{
			Combo->FinishAttack(true);
			TestFalse(TEXT("External cancellation clears the charge action"), Combo->GetActionState().IsValid());
		}
		TestEqual(TEXT("Failure clears combo history"), Combo->GetComboIndex(), 0);
		TestTrue(TEXT("Failure clears the separate charge cache"), Combo->GetCachedAttackInputs().IsEmpty());
		TestFalse(TEXT("Failure consumes the charge opportunity"), Combo->IsChargeAvailable());
		TestFalse(TEXT("Failure prevents another charge using the old input"), Combo->BeginChargeInput());
		Combo->BeginAttack(ETerAttackInput::Strong);
		Combo->OpenInputBuffer();
		Combo->QueueAttack(NextAbility);
		Combo->OpenTransition();
		Combo->FinishAttack(false);
		TestEqual(TEXT("A new first hit advances normally"), Combo->GetComboIndex(), 1);
		Combo->BeginAttack(ETerAttackInput::Weak);
		Combo->OpenTransition();
		TestTrue(TEXT("A new second hit restores the charge opportunity"), Combo->IsChargeAvailable());
		Combo->EnterCanMove();
		TestFalse(TEXT("CanMove clears history and the unused charge opportunity"), Combo->IsChargeAvailable());
		TestEqual(TEXT("Combo retention still ends at CanMove"), Combo->GetComboIndex(), 0);
		TestTrue(TEXT("CanMove clears the separate charge cache"), Combo->GetCachedAttackInputs().IsEmpty());
	}
	return true;
}

#endif
