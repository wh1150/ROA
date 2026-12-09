#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Abilities/GameplayAbility.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameplayAbilitySpec.h"
#include "Misc/ScopeExit.h"
#include "TimerManager.h"
#include "UObject/Package.h"
#include "Items/TerItemTags.h"
#include "Player/Combat/Combo/Notify/State/TerAnimNotifyState_PlayerCanDash.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/TerPlayerTags.h"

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
	TestEqual(TEXT("Strong attack ends the weak combo"), Combo->GetComboIndex(), 0);

	Combo->BeginAttack(ETerAttackInput::Strong);
	Combo->OpenInputBuffer();
	Combo->QueueAttack(WeakAbility);
	Combo->EnterCanMove();
	TestEqual(TEXT("CanMove consumes a reserved attack"), TransitionCount, 3);
	TestEqual(TEXT("A reserved attack takes precedence over held movement"), CanMoveCount, 0);
	TestTrue(TEXT("A reserved attack transitions instead of entering CanMove"), Combo->GetComboState() == ETerComboState::ComboTransition);
	TestEqual(TEXT("A standalone strong attack has no weak history"), Combo->GetComboIndex(), 0);
	TestTrue(TEXT("CanMove returns the reserved attack"), Combo->FinishAttack(false) == WeakAbility);
	TestEqual(TEXT("A completed burst clears history"), Combo->GetComboIndex(), 0);

	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->OpenInputBuffer();
	Combo->QueueAttack(WeakAbility);
	TestFalse(TEXT("Completion before transition discards the reservation"), Combo->FinishAttack(false).IsValid());
	TestEqual(TEXT("Completion clears history"), Combo->GetComboIndex(), 0);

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
	FTerComboCanMoveTest,
	"Ter.Combat.CanMove",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerComboCanMoveTest::RunTest(const FString& Parameters)
{
	UTerComboComponent* Combo = NewObject<UTerComboComponent>();
	const FGameplayAbilitySpecHandle NextAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	int32 TransitionCount = 0;
	int32 CanMoveCount = 0;
	Combo->OnTransitionReady.AddLambda([&TransitionCount]() { ++TransitionCount; });
	Combo->OnCanMove.AddLambda([&CanMoveCount]() { ++CanMoveCount; });
	Combo->OnMovementRequested.AddLambda([Combo]() { Combo->FinishAttack(true); });

	Combo->BeginAttack(ETerAttackInput::Weak);
	TestTrue(TEXT("Attack has the shared action tag"), Combo->GetActionState() == TerPlayerTags::State_Action_Attack);
	TestFalse(TEXT("Movement is blocked before CanMove"), Combo->RequestMovement());
	Combo->EnterCanMove();
	Combo->EnterCanMove();
	TestEqual(TEXT("CanMove notification is emitted once"), CanMoveCount, 1);
	TestTrue(TEXT("CanMove without input keeps the attack active"), Combo->IsAttacking());
	TestEqual(TEXT("CanMove without input does not transition"), TransitionCount, 0);
	TestTrue(TEXT("CanMove opens the shared movement window"), Combo->GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_CanMove));
	TestTrue(TEXT("Movement request ends the attack once allowed"), Combo->RequestMovement());
	TestFalse(TEXT("Movement clears the action tag"), Combo->GetActionState().IsValid());
	TestTrue(TEXT("Movement clears all attack windows"), Combo->GetActionWindows().IsEmpty());

	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->OpenInputBuffer();
	Combo->QueueAttack(NextAbility);
	Combo->OpenTransition();
	TestTrue(TEXT("Transition continues the combo"), Combo->FinishAttack(false) == NextAbility);
	TestEqual(TEXT("Transition advances history"), Combo->GetComboIndex(), 1);
	Combo->BeginAttack(ETerAttackInput::Strong);
	Combo->EnterCanMove();
	TestEqual(TEXT("CanMove resets combo history"), Combo->GetComboIndex(), 0);
	TestTrue(TEXT("An attack after CanMove resolves step one"), Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Attack1);
	TestTrue(TEXT("CanMove accepts a new attack"), Combo->IsInputBufferOpen());
	Combo->QueueAttack(NextAbility);
	TestEqual(TEXT("Input during CanMove transitions immediately"), TransitionCount, 2);
	TestTrue(TEXT("CanMove returns the requested ability"), Combo->FinishAttack(false) == NextAbility);
	TestEqual(TEXT("An attack from CanMove does not advance history"), Combo->GetComboIndex(), 0);

	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->EnterCanMove();
	Combo->OpenInputBuffer();
	Combo->OpenTransition();
	TestTrue(TEXT("Late attack notifies cannot leave CanMove"), Combo->GetComboState() == ETerComboState::CanMove);
	Combo->OnTransitionReady.Clear();
	Combo->OnCanMove.Clear();
	Combo->OnMovementRequested.Clear();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerComboDashTransitionTest,
	"Ter.Combat.DashTransition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerComboDashTransitionTest::RunTest(const FString& Parameters)
{
	UTerComboComponent* Combo = NewObject<UTerComboComponent>();
	const FGameplayAbilitySpecHandle NextAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	FGameplayAbilitySpecHandle ReturnedAbility;
	int32 CancelCount = 0;
	Combo->OnMovementRequested.AddLambda([Combo, &ReturnedAbility, &CancelCount]()
	{
		++CancelCount;
		ReturnedAbility = Combo->FinishAttack(true);
	});

	Combo->BeginAttack(ETerAttackInput::Weak);
	TestFalse(TEXT("Dash is blocked before Transition"), Combo->RequestDash());
	Combo->OpenInputBuffer();
	TestFalse(TEXT("Attack pre-input does not allow dash"), Combo->RequestDash());
	TestTrue(TEXT("A rejected dash keeps the attack active"), Combo->IsAttacking());
	Combo->OpenTransition();
	TestTrue(TEXT("Opening Transition alone keeps the attack active"), Combo->IsAttacking());
	TestFalse(TEXT("Ordinary movement still requires CanMove"), Combo->RequestMovement());
	TestTrue(TEXT("Dash can cancel an attack from Transition"), Combo->RequestDash());
	TestFalse(TEXT("Dash clears the attack state"), Combo->IsAttacking());
	TestTrue(TEXT("Dash clears the attack windows"), Combo->GetActionWindows().IsEmpty());

	Combo->BeginAttack(ETerAttackInput::Strong);
	Combo->OpenInputBuffer();
	Combo->QueueAttack(NextAbility);
	Combo->OpenTransition();
	TestTrue(TEXT("Dash cancels an attack with a reservation"), Combo->RequestDash());
	TestFalse(TEXT("Dash discards the reserved attack"), ReturnedAbility.IsValid());
	TestEqual(TEXT("Dash clears combo history"), Combo->GetComboIndex(), 0);
	TestEqual(TEXT("Each accepted attack cancel happens once"), CancelCount, 2);
	TestTrue(TEXT("Dash without an attack is allowed"), Combo->RequestDash());
	TestEqual(TEXT("Dash without an attack does not emit a cancel"), CancelCount, 2);
	Combo->OnMovementRequested.Clear();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerComboDashNotifyTest,
	"Ter.Combat.DashNotify",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerComboDashNotifyTest::RunTest(const FString& Parameters)
{
	UTerComboComponent* Combo = NewObject<UTerComboComponent>();
	const FGameplayAbilitySpecHandle NextAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	FGameplayAbilitySpecHandle ReturnedAbility;
	int32 CancelCount = 0;
	Combo->OnMovementRequested.AddLambda([Combo, &ReturnedAbility, &CancelCount]()
	{
		++CancelCount;
		ReturnedAbility = Combo->FinishAttack(true);
	});

	Combo->BeginAttack(ETerAttackInput::Weak);
	TestFalse(TEXT("A dedicated dash notify starts locked"), Combo->CanDash());
	TestFalse(TEXT("Dash before the notify does not cancel the attack"), Combo->RequestDash());
	TestEqual(TEXT("Rejected dash requests do not cancel the attack"), CancelCount, 0);
	Combo->OpenDash();
	TestTrue(TEXT("Opening the dash window keeps the attack playing"), Combo->IsAttacking());
	TestTrue(TEXT("Dash is allowed after the dedicated notify"), Combo->RequestDash());
	TestTrue(TEXT("Dash cancellation clears all attack windows"), Combo->GetActionWindows().IsEmpty());

	Combo->BeginAttack(ETerAttackInput::Strong);
	Combo->OpenDash();
	TestTrue(TEXT("The dash window publishes its phase tag"),
		Combo->GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_CanDash));
	TestFalse(TEXT("An early dash window does not open attack pre-input"), Combo->IsInputBufferOpen());
	TestFalse(TEXT("An early dash window does not allow ordinary movement"), Combo->RequestMovement());
	Combo->OpenInputBuffer();
	TestTrue(TEXT("Attack pre-input still opens after an early dash notify"), Combo->IsInputBufferOpen());
	TestTrue(TEXT("Opening attack pre-input preserves the dash window"), Combo->CanDash());
	Combo->QueueAttack(NextAbility);
	TestTrue(TEXT("Dash can cancel before ComboTransition"), Combo->RequestDash());
	TestFalse(TEXT("Dash cancellation discards the reserved attack"), ReturnedAbility.IsValid());

	Combo->BeginAttack(ETerAttackInput::Weak);
	TestFalse(TEXT("A new attack does not inherit the previous dash window"), Combo->CanDash());
	Combo->OpenTransition();
	TestTrue(TEXT("Transition independently allows dash"), Combo->RequestDash());
	TestEqual(TEXT("Each accepted dash cancels once"), CancelCount, 3);
	Combo->OpenDash();
	TestTrue(TEXT("A late dash notify cannot reopen windows after the attack"), Combo->GetActionWindows().IsEmpty());
	Combo->OnMovementRequested.Clear();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerComboDashWindowTest,
	"Ter.Combat.DashWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerComboDashWindowTest::RunTest(const FString& Parameters)
{
	UTerComboComponent* Combo = NewObject<UTerComboComponent>();
	UTerAnimNotifyState_PlayerCanDash* FirstWindow = NewObject<UTerAnimNotifyState_PlayerCanDash>();
	UTerAnimNotifyState_PlayerCanDash* SecondWindow = NewObject<UTerAnimNotifyState_PlayerCanDash>();
	Combo->OnMovementRequested.AddLambda([Combo]() { Combo->FinishAttack(true); });

	Combo->BeginAttack(ETerAttackInput::Weak);
	TestFalse(TEXT("Dash is blocked before the window"), Combo->RequestDash());
	Combo->BeginDashWindow(FirstWindow);
	TestTrue(TEXT("Opening the window keeps the attack playing"), Combo->IsAttacking());
	TestTrue(TEXT("Dash is allowed inside the window"), Combo->CanDash());
	Combo->OpenInputBuffer();
	Combo->EndDashWindow(FirstWindow);
	TestFalse(TEXT("Dash is blocked after the window before Transition"), Combo->RequestDash());
	TestFalse(TEXT("Closing the window removes its phase tag"),
		Combo->GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_CanDash));
	TestTrue(TEXT("Closing the dash window preserves attack pre-input"), Combo->IsInputBufferOpen());

	Combo->BeginDashWindow(FirstWindow);
	Combo->BeginDashWindow(SecondWindow);
	Combo->EndDashWindow(FirstWindow);
	TestTrue(TEXT("An overlapping window remains open"), Combo->CanDash());
	Combo->EndDashWindow(SecondWindow);
	TestFalse(TEXT("Closing the last window locks dash"), Combo->CanDash());

	Combo->BeginDashWindow(FirstWindow);
	Combo->OpenTransition();
	Combo->EndDashWindow(FirstWindow);
	TestFalse(TEXT("The dash phase closes independently of Transition"),
		Combo->GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_CanDash));
	TestTrue(TEXT("Transition keeps dash allowed after the window closes"), Combo->RequestDash());
	TestTrue(TEXT("Dash cancellation clears all attack windows"), Combo->GetActionWindows().IsEmpty());

	Combo->BeginAttack(ETerAttackInput::Strong);
	Combo->OpenTransition();
	TestTrue(TEXT("Transition allows dash before any range opens"), Combo->CanDash());
	Combo->BeginDashWindow(FirstWindow);
	Combo->EndDashWindow(FirstWindow);
	TestTrue(TEXT("A later range cannot close the Transition permission"), Combo->CanDash());

	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->BeginDashWindow(FirstWindow);
	Combo->OpenDash();
	Combo->EndDashWindow(FirstWindow);
	TestTrue(TEXT("A point notify remains effective after a range ends"), Combo->CanDash());
	Combo->ResetCombo();
	Combo->BeginDashWindow(FirstWindow);
	TestTrue(TEXT("Late range notifies cannot reopen a completed attack"), Combo->GetActionWindows().IsEmpty());

	Combo->BeginAttack(ETerAttackInput::Weak);
	TestFalse(TEXT("A new attack does not inherit dash permission"), Combo->CanDash());
	Combo->BeginDashWindow(FirstWindow);
	Combo->FinishAttack(true);
	Combo->BeginAttack(ETerAttackInput::Strong);
	Combo->BeginDashWindow(SecondWindow);
	Combo->EndDashWindow(FirstWindow);
	TestTrue(TEXT("An old window ending cannot close another attack's window"), Combo->CanDash());
	TestTrue(TEXT("Dash inside the range can cancel an attack"), Combo->RequestDash());
	Combo->OnMovementRequested.Clear();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerComboBurstPathsTest,
	"Ter.Combat.ComboBurstPaths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerComboBurstPathsTest::RunTest(const FString& Parameters)
{
	const FGameplayTag WeakTags[] = {
		TerItemTags::Equipment_Katana_Attack1, TerItemTags::Equipment_Katana_Attack2,
		TerItemTags::Equipment_Katana_Attack3, TerItemTags::Equipment_Katana_Attack4
	};
	const FGameplayTag BurstTags[] = {
		TerItemTags::Equipment_GreatSword_Burst1, TerItemTags::Equipment_GreatSword_Burst2,
		TerItemTags::Equipment_GreatSword_Burst3, TerItemTags::Equipment_GreatSword_Burst4
	};
	const FGameplayAbilitySpecHandle NextAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	for (int32 WeakCount = 0; WeakCount <= 4; ++WeakCount)
	{
		UTerComboComponent* Combo = NewObject<UTerComboComponent>();
		for (int32 Index = 0; Index < WeakCount; ++Index)
		{
			TestTrue(TEXT("Weak attacks advance through four preset entries"),
				Combo->ResolveAttack(ETerAttackInput::Weak) == WeakTags[Index]);
			Combo->BeginAttack(ETerAttackInput::Weak);
			Combo->OpenInputBuffer();
			Combo->QueueAttack(NextAbility);
			Combo->OpenTransition();
			TestTrue(TEXT("Each weak attack hands off the reserved ability"), Combo->FinishAttack(false) == NextAbility);
		}
		TestTrue(TEXT("Strong selects the burst for the weak count or standalone attack one"),
			Combo->ResolveAttack(ETerAttackInput::Strong) == (WeakCount == 0
				? TerItemTags::Equipment_GreatSword_Attack1 : BurstTags[WeakCount - 1]));
		Combo->BeginAttack(ETerAttackInput::Strong);
		Combo->OpenInputBuffer();
		Combo->QueueAttack(NextAbility);
		Combo->OpenTransition();
		TestTrue(TEXT("Strong can hand off to a new combo"), Combo->FinishAttack(false) == NextAbility);
		TestEqual(TEXT("Every strong attack clears weak history"), Combo->GetComboIndex(), 0);
		TestTrue(TEXT("Weak after strong starts at one"),
			Combo->ResolveAttack(ETerAttackInput::Weak) == WeakTags[0]);
		TestTrue(TEXT("Repeated strong uses only the standalone first attack"),
			Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Attack1);
	}
	UTerComboComponent* Combo = NewObject<UTerComboComponent>();
	for (int32 Index = 0; Index < 9; ++Index)
	{
		TestTrue(TEXT("Repeated weak input cycles one through four"),
			Combo->ResolveAttack(ETerAttackInput::Weak) == WeakTags[Index % 4]);
		Combo->BeginAttack(ETerAttackInput::Weak);
		Combo->OpenInputBuffer();
		Combo->QueueAttack(NextAbility);
		Combo->OpenTransition();
		Combo->FinishAttack(false);
		TestTrue(TEXT("Burst follows the current cycle's weak count"),
			Combo->ResolveAttack(ETerAttackInput::Strong) == BurstTags[Index % 4]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerBurstFollowUpReservationTest,
	"Ter.Combat.BurstFollowUpReservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBurstFollowUpReservationTest::RunTest(const FString& Parameters)
{
	UTerComboComponent* Combo = NewObject<UTerComboComponent>();
	const FGameplayAbilitySpecHandle StrongAbility = FGameplayAbilitySpec(UGameplayAbility::StaticClass()).Handle;
	int32 TransitionCount = 0;
	Combo->OnTransitionReady.AddLambda([Combo, &TransitionCount]()
	{
		++TransitionCount;
		// Each follow-up montage consumes the queued strong input and resets its windows.
		Combo->BeginAttack(ETerAttackInput::Strong);
	});
	Combo->BeginAttack(ETerAttackInput::Strong);
	Combo->QueueAttack(StrongAbility);
	TestFalse(TEXT("Strong before the input notify is not retained"), Combo->GetPendingAbility().IsValid());
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Combo->OpenInputBuffer();
		Combo->QueueAttack(StrongAbility);
		TestTrue(TEXT("The repeated strong input reserves the current ability"), Combo->GetPendingAbility() == StrongAbility);
		TestEqual(TEXT("Each reservation waits for its transition notify"), TransitionCount, Index);
		Combo->OpenTransition();
		TestEqual(TEXT("Each transition starts the next attack without ending the combo"), TransitionCount, Index + 1);
		TestTrue(TEXT("The follow-up attack remains active"), Combo->IsAttacking());
		TestFalse(TEXT("A follow-up does not inherit the previous reservation"), Combo->GetPendingAbility().IsValid());
		TestFalse(TEXT("Each follow-up starts with its input window closed"), Combo->IsInputBufferOpen());
	}
	Combo->OnTransitionReady.Clear();
	Combo->FinishAttack(false);
	TestFalse(TEXT("Ending the last attack leaves no pending input"), Combo->GetPendingAbility().IsValid());
	TestEqual(TEXT("Ending the burst clears combo history"), Combo->GetComboIndex(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerBurstGraceTest,
	"Ter.Combat.BurstGrace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBurstGraceTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Combo owner"), Owner)) return false;
	const auto AdvanceTime = [World](const float Seconds)
	{
		// FTimerManager ticks once per frame.
		++GFrameCounter;
		World->GetTimerManager().Tick(Seconds);
	};
	const auto MakeCombo = [Owner]()
	{
		UTerComboComponent* Combo = NewObject<UTerComboComponent>(Owner);
		Combo->ComboGraceTime = 0.3f;
		Combo->BurstGraceTime = 0.5f;
		Combo->OnMovementRequested.AddLambda([Combo]() { Combo->FinishAttack(true); });
		return Combo;
	};
	// One weak attack that reaches CanMove and finishes without further input.
	const auto PlayWeakToCanMove = [](UTerComboComponent* Combo)
	{
		Combo->BeginAttack(ETerAttackInput::Weak);
		Combo->EnterCanMove();
	};

	UTerComboComponent* Combo = MakeCombo();
	PlayWeakToCanMove(Combo);
	Combo->FinishAttack(false);
	AdvanceTime(0.2f);
	TestTrue(TEXT("Within combo grace weak continues the combo"),
		Combo->ResolveAttack(ETerAttackInput::Weak) == TerItemTags::Equipment_Katana_Attack2);
	AdvanceTime(0.2f);
	TestTrue(TEXT("After combo grace weak restarts at one"),
		Combo->ResolveAttack(ETerAttackInput::Weak) == TerItemTags::Equipment_Katana_Attack1);
	TestTrue(TEXT("Burst grace still resolves strong to the burst"),
		Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Burst1);
	Combo->BeginAttack(ETerAttackInput::Weak);
	TestEqual(TEXT("A weak attack after combo grace starts a new history"), Combo->GetComboIndex(), 0);
	Combo->ResetCombo();

	PlayWeakToCanMove(Combo);
	Combo->FinishAttack(false);
	AdvanceTime(0.6f);
	TestTrue(TEXT("After burst grace strong resolves to the standalone attack"),
		Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Attack1);
	TestEqual(TEXT("Burst grace expiry clears history"), Combo->GetComboIndex(), 0);

	PlayWeakToCanMove(Combo);
	TestTrue(TEXT("Movement can cancel from CanMove"), Combo->RequestMovement());
	TestTrue(TEXT("Movement cancel keeps the burst"),
		Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Burst1);
	TestTrue(TEXT("Movement cancel ends the weak combo"),
		Combo->ResolveAttack(ETerAttackInput::Weak) == TerItemTags::Equipment_Katana_Attack1);
	Combo->ResetCombo();

	PlayWeakToCanMove(Combo);
	Combo->FinishAttack(false);
	TestTrue(TEXT("Dash during burst grace is allowed"), Combo->RequestDash());
	TestTrue(TEXT("Dash keeps the burst"),
		Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Burst1);
	TestTrue(TEXT("Guard during burst grace is allowed"), Combo->RequestGuard());
	TestTrue(TEXT("Guard keeps the burst"),
		Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Burst1);
	Combo->ResetCombo();

	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->OpenTransition();
	TestTrue(TEXT("Dash can cancel from Transition before CanMove"), Combo->RequestDash());
	TestTrue(TEXT("A dash cancel after Transition records the attack for the burst"),
		Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Burst1);
	TestTrue(TEXT("A dash cancel after Transition ends the weak combo"),
		Combo->ResolveAttack(ETerAttackInput::Weak) == TerItemTags::Equipment_Katana_Attack1);
	AdvanceTime(0.6f);
	TestTrue(TEXT("The burst from a Transition cancel also expires"),
		Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Attack1);

	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->OpenDash();
	TestTrue(TEXT("An early dash window allows the cancel"), Combo->RequestDash());
	TestEqual(TEXT("A dash cancel before Transition clears the combo"), Combo->GetComboIndex(), 0);
	TestTrue(TEXT("A dash cancel before Transition leaves no burst"),
		Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Attack1);

	// Three recorded weak attacks, then a buffered fourth that is cancelled before its Transition.
	const auto PlayThreeWeaksAndBeginFourth = [&PlayWeakToCanMove](UTerComboComponent* Combo)
	{
		for (int32 Index = 0; Index < 3; ++Index)
		{
			PlayWeakToCanMove(Combo);
			Combo->FinishAttack(false);
		}
		Combo->BeginAttack(ETerAttackInput::Weak);
	};
	PlayThreeWeaksAndBeginFourth(Combo);
	TestEqual(TEXT("Three weak attacks are recorded before the fourth"), Combo->GetComboIndex(), 3);
	Combo->OpenDash();
	TestTrue(TEXT("An early dash window allows cancelling the fourth"), Combo->RequestDash());
	TestEqual(TEXT("A dash cancel before Transition keeps earlier attacks only"), Combo->GetComboIndex(), 3);
	TestTrue(TEXT("A dash cancel before Transition keeps the burst of earlier attacks"),
		Combo->ResolveAttack(ETerAttackInput::Strong) == TerItemTags::Equipment_GreatSword_Burst3);
	TestTrue(TEXT("A dash cancel before Transition ends the weak combo"),
		Combo->ResolveAttack(ETerAttackInput::Weak) == TerItemTags::Equipment_Katana_Attack1);
	AdvanceTime(0.6f);
	TestEqual(TEXT("The burst from a cancel before Transition also expires"), Combo->GetComboIndex(), 0);

	PlayThreeWeaksAndBeginFourth(Combo);
	Combo->FinishAttack(true);
	TestEqual(TEXT("A non-player cancel before Transition clears earlier attacks"), Combo->GetComboIndex(), 0);

	Combo->BeginAttack(ETerAttackInput::Weak);
	Combo->OpenTransition();
	Combo->FinishAttack(true);
	TestEqual(TEXT("A non-player cancel after Transition still clears the combo"), Combo->GetComboIndex(), 0);

	PlayWeakToCanMove(Combo);
	Combo->FinishAttack(true);
	TestEqual(TEXT("A cancel not requested by the player still clears the combo"), Combo->GetComboIndex(), 0);
	Combo->OnMovementRequested.Clear();
	return true;
}

#endif
