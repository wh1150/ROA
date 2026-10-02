#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayAbilitySpec.h"
#include "Items/TerItemTags.h"
#include "Player/Combat/Combo/TerComboComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerComboStateTransitionsTest,
	"Ter.Combat.ComboStateTransitions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerComboStateTransitionsTest::RunTest(const FString& Parameters)
{
	UTerComboComponent* Combo = NewObject<UTerComboComponent>();
	const FGameplayAbilitySpecHandle WeakAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	const FGameplayAbilitySpecHandle StrongAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	int32 TransitionCount = 0;
	int32 CanMoveCount = 0;
	Combo->OnTransitionReady.AddLambda([&TransitionCount]() { ++TransitionCount; });
	Combo->OnCanMove.AddLambda([&CanMoveCount]() { ++CanMoveCount; });

	TestTrue(TEXT("Initial state allows movement"), Combo->GetComboState() == ETerComboState::CanMove);
	Combo->BeginAttack(ETerAttackInput::Weak);
	TestTrue(TEXT("Attack starts in Attacking"), Combo->GetComboState() == ETerComboState::Attacking);
	TestFalse(TEXT("Input is locked before the reservation notify"), Combo->IsInputBufferOpen());
	Combo->QueueAttack(WeakAbility);
	Combo->OpenTransition();
	TestEqual(TEXT("Input before reservation was ignored"), TransitionCount, 0);
	Combo->QueueAttack(StrongAbility);
	TestEqual(TEXT("Input after transition requests the next attack immediately"), TransitionCount, 1);
	TestTrue(TEXT("Transition returns the next ability"), Combo->FinishAttack(false) == StrongAbility);
	TestEqual(TEXT("Successful transition advances history"), Combo->GetComboIndex(), 1);

	Combo->BeginAttack(ETerAttackInput::Strong);
	Combo->OpenInputBuffer();
	TestTrue(TEXT("Reservation notify enters InputBuffer"), Combo->GetComboState() == ETerComboState::InputBuffer);
	Combo->QueueAttack(WeakAbility);
	Combo->QueueAttack(StrongAbility);
	TestEqual(TEXT("Reservation alone does not transition"), TransitionCount, 1);
	Combo->OpenTransition();
	TestEqual(TEXT("Transition notify consumes the reservation"), TransitionCount, 2);
	Combo->OpenInputBuffer();
	TestTrue(TEXT("Late reservation notify cannot reverse the state"), Combo->GetComboState() == ETerComboState::ComboTransition);
	TestTrue(TEXT("The last reserved input wins"), Combo->FinishAttack(false) == StrongAbility);
	TestEqual(TEXT("Second transition advances history"), Combo->GetComboIndex(), 2);

	Combo->BeginAttack(ETerAttackInput::Strong);
	Combo->OpenInputBuffer();
	Combo->QueueAttack(WeakAbility);
	Combo->EnterCanMove();
	TestEqual(TEXT("CanMove requests attack cleanup"), CanMoveCount, 1);
	TestTrue(TEXT("CanMove changes state immediately"), Combo->GetComboState() == ETerComboState::CanMove);
	TestEqual(TEXT("CanMove clears history immediately"), Combo->GetComboIndex(), 0);
	TestFalse(TEXT("CanMove disables reservation"), Combo->IsInputBufferOpen());
	TestFalse(TEXT("CanMove discards the queued input"), Combo->FinishAttack(false).IsValid());
	TestEqual(TEXT("Late completion cannot restore history"), Combo->GetComboIndex(), 0);

	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->OpenInputBuffer();
	Combo->QueueAttack(WeakAbility);
	TestFalse(TEXT("Completion without a transition notify discards reservation"), Combo->FinishAttack(false).IsValid());
	TestTrue(TEXT("Natural completion enters CanMove"), Combo->GetComboState() == ETerComboState::CanMove);

	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->OpenInputBuffer();
	Combo->QueueAttack(StrongAbility);
	Combo->OpenTransition();
	TestFalse(TEXT("Cancellation discards the next attack"), Combo->FinishAttack(true).IsValid());
	TestEqual(TEXT("Cancellation clears history"), Combo->GetComboIndex(), 0);
	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->ResetCombo();
	Combo->OpenInputBuffer();
	Combo->OpenTransition();
	TestTrue(TEXT("Late notifies cannot undo reset"), Combo->GetComboState() == ETerComboState::CanMove);
	TestFalse(TEXT("Completion after reset does not advance"), Combo->FinishAttack(false).IsValid());
	Combo->OnTransitionReady.Clear();
	Combo->OnCanMove.Clear();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerComboBurstPathsTest,
	"Ter.Combat.ComboBurstPaths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerComboBurstPathsTest::RunTest(const FString& Parameters)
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
		UTerComboComponent* Combo = NewObject<UTerComboComponent>();
		for (int32 Index = 0; Index < 2; ++Index)
		{
			Combo->BeginAttack(ComboCase.Inputs[Index]);
			Combo->OpenInputBuffer();
			Combo->QueueAttack(NextAbility);
			Combo->OpenTransition();
			TestTrue(TEXT("Each combo step transitions successfully"), Combo->FinishAttack(false) == NextAbility);
		}
		TestTrue(TEXT("Third input selects the expected attack tag"), Combo->ResolveAttack(ComboCase.Inputs[2]) == ComboCase.AttackTag);
		Combo->BeginAttack(ComboCase.Inputs[2]);
		Combo->OpenInputBuffer();
		Combo->QueueAttack(NextAbility);
		Combo->OpenTransition();
		TestTrue(TEXT("Burst can transition into a new combo"), Combo->FinishAttack(false) == NextAbility);
		TestEqual(TEXT("Burst clears the previous history"), Combo->GetComboIndex(), 0);
		TestTrue(TEXT("Next weak attack starts at step one"), Combo->ResolveAttack(Weak) == TerItemTags::Equipment_Katana_Attack1);
		TestTrue(TEXT("Next strong attack starts at step one"), Combo->ResolveAttack(Strong) == TerItemTags::Equipment_GreatSword_Attack1);
	}
	return true;
}

#endif
