#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Boss/TerBossGunComponent.h"
#include "QTE/TerQTEGate.h"
#include "GameFramework/WorldSettings.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "AI/Combat/TerAIAnimNotifyState_AttackTrace.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/Stalker/TerStalkerGrabAbility.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossPatternData.h"
#include "Character/TerCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Combat/Component/TerGrabHoldComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "EnhancedPlayerInput.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "CoreGlobals.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerState.h"
#include "TimerManager.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerGrabHoldTest, "Ter.Boss.Grab.HoldLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerGrabHoldTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	auto* Captor = World->SpawnActor<ATargetPoint>();
	auto* Player = World->SpawnActor<ACharacter>();
	auto* Controller = World->SpawnActor<APlayerController>();
	Controller->Possess(Player);
	auto* ASC = NewObject<UAbilitySystemComponent>(Player);
	ASC->RegisterComponent();
	ASC->InitAbilityActorInfo(Player, Player);
	auto* CaptorASC = NewObject<UAbilitySystemComponent>(Captor);
	CaptorASC->RegisterComponent();
	CaptorASC->InitAbilityActorInfo(Captor, Captor);
	auto* Hold = NewObject<UTerGrabHoldComponent>(Captor);
	Hold->RegisterComponent();
	auto* OtherHold = NewObject<UTerGrabHoldComponent>(Captor);
	OtherHold->RegisterComponent();
	Player->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Player->bUseControllerRotationYaw = true;
	Player->SetActorScale3D(FVector(1.1));
	Captor->SetActorScale3D(FVector(3));
	Controller->SetIgnoreMoveInput(true); // another system owns this block
	const FGameplayTagContainer Attack(TerPlayerTags::State_Action_Attack);
	ASC->BlockAbilitiesWithTags(Attack);
	int32 Released = 0;
	Hold->OnReleased.AddLambda([&Released] { ++Released; });
	auto Capture = [&] { return Hold->Capture(Player, Captor->GetRootComponent(), NAME_None, FVector(0, 0, 100), FRotator::ZeroRotator, 4); };

	TestFalse(TEXT("Unknown anchor socket is rejected without side effects"),
		Hold->Capture(Player, Captor->GetRootComponent(), TEXT("Missing"), FVector::ZeroVector, FRotator::ZeroRotator, 4));
	ASC->AddLooseGameplayTag(TerCombatGameplayTags::State_DodgeInvulnerable);
	TestFalse(TEXT("Dodge avoids capture"), Capture());
	ASC->RemoveLooseGameplayTag(TerCombatGameplayTags::State_DodgeInvulnerable);
	TestTrue(TEXT("Valid player is captured"), Capture());
	TestTrue(TEXT("Captured state is published"), ASC->HasMatchingGameplayTag(TerPlayerTags::State_Grabbed));
	TestTrue(TEXT("Movement is disabled"), Player->GetCharacterMovement()->MovementMode == MOVE_None);
	TestTrue(TEXT("New guard actions are blocked"), ASC->AreAbilityTagsBlocked(FGameplayTagContainer(TerPlayerTags::State_Action_Guard)));
	TestTrue(TEXT("Player follows the chosen anchor"), Player->GetRootComponent()->GetAttachParent() == Captor->GetRootComponent());
	Captor->SetActorRotation(FRotator(45, 30, 70));
	TestTrue(TEXT("Rotating claw does not tip the player capsule"),
		FMath::IsNearlyZero(Player->GetActorRotation().Pitch, 0.01) && FMath::IsNearlyZero(Player->GetActorRotation().Roll, 0.01));
	TestTrue(TEXT("Hold isolates capsule rotation"), Player->GetRootComponent()->IsUsingAbsoluteRotation());
	TestTrue(TEXT("Boss scale does not scale the player"), Player->GetActorScale3D().Equals(FVector(1.1), 0.001));
	TestFalse(TEXT("One hold cannot capture twice"), Capture());
	TestFalse(TEXT("A second holder cannot steal the player"),
		OtherHold->Capture(Player, Captor->GetRootComponent(), NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, 4));
	Hold->Release();
	Hold->Release();
	TestEqual(TEXT("Release is idempotent"), Released, 1);
	TestFalse(TEXT("Grab state is removed"), ASC->HasMatchingGameplayTag(TerPlayerTags::State_Grabbed));
	TestNull(TEXT("Player is detached"), Player->GetRootComponent()->GetAttachParent());
	TestTrue(TEXT("Released player falls"), Player->GetCharacterMovement()->MovementMode == MOVE_Falling);
	TestTrue(TEXT("Capsule collision is restored"), Player->GetCapsuleComponent()->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
	TestTrue(TEXT("Facing policy is restored"), Player->bUseControllerRotationYaw);
	TestFalse(TEXT("Original rotation inheritance is restored"), Player->GetRootComponent()->IsUsingAbsoluteRotation());
	TestTrue(TEXT("Another system's input block remains"), Controller->IsMoveInputIgnored());
	TestFalse(TEXT("Our look block is removed"), Controller->IsLookInputIgnored());
	TestTrue(TEXT("Another system's ability block remains"), ASC->AreAbilityTagsBlocked(Attack));
	ASC->UnBlockAbilitiesWithTags(Attack);
	TestFalse(TEXT("No grab ability block leaks"), ASC->AreAbilityTagsBlocked(Attack));
	TestFalse(TEXT("Guard activation is restored"), ASC->AreAbilityTagsBlocked(FGameplayTagContainer(TerPlayerTags::State_Action_Guard)));
	Controller->SetIgnoreMoveInput(false);

	TestTrue(TEXT("Capture can be reused"), Capture());
	ASC->AddLooseGameplayTag(TerCombatGameplayTags::State_Dead);
	TestFalse(TEXT("Player death releases capture"), Hold->IsHolding());
	TestTrue(TEXT("Death does not reenable movement"), Player->GetCharacterMovement()->MovementMode == MOVE_None);
	ASC->RemoveLooseGameplayTag(TerCombatGameplayTags::State_Dead);
	TestTrue(TEXT("Capture after cleanup"), Capture());
	CaptorASC->AddLooseGameplayTag(BossGameplayTags::State_Dead);
	TestFalse(TEXT("Captor death releases capture"), Hold->IsHolding());
	CaptorASC->RemoveLooseGameplayTag(BossGameplayTags::State_Dead);
	TestTrue(TEXT("Capture before component removal"), Capture());
	Hold->DestroyComponent();
	TestFalse(TEXT("Component removal clears captured state"), ASC->HasMatchingGameplayTag(TerPlayerTags::State_Grabbed));
	TestFalse(TEXT("Component removal restores input"), Controller->IsMoveInputIgnored());
	TestTrue(TEXT("Another holder can capture after cleanup"),
		OtherHold->Capture(Player, Captor->GetRootComponent(), NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, 0.1f));
	{
		const uint64 OriginalFrame = GFrameCounter;
		ON_SCOPE_EXIT { GFrameCounter = OriginalFrame; };
		++GFrameCounter;
		World->GetTimerManager().Tick(0.001f); // activate pending timers
		++GFrameCounter;
		World->GetTimerManager().Tick(0.2f);
	}
	TestFalse(TEXT("Safety timeout releases the player"), OtherHold->IsHolding());
	TestFalse(TEXT("Timeout restores input"), Controller->IsMoveInputIgnored());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerGrabAssetContactTest, "Ter.Boss.Grab.AssetContact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerGrabAssetContactTest::RunTest(const FString& Parameters)
{
	auto* Pattern = LoadObject<UBossPatternData>(nullptr,
		TEXT("/Game/Ter/Enemy/Boss/Etasphera37/Data/DA_Stalker_Grab.DA_Stalker_Grab"));
	UClass* BossClass = LoadClass<ABossBaseCharacter>(nullptr,
		TEXT("/Game/Ter/Enemy/Boss/Etasphera37/BP_BossEtasphera37.BP_BossEtasphera37_C"));
	if (!TestNotNull(TEXT("Saved grab pattern exists"), Pattern)
		|| !TestNotNull(TEXT("Boss Blueprint loads"), BossClass)) { return false; }
	const auto* Defaults = Cast<UStalkerGrabAbility>(Pattern->AbilityClass->GetDefaultObject());
	if (!TestNotNull(TEXT("Pattern uses the capture Ability"), Defaults)) { return false; }
	const int32 SuccessSection = Defaults->AttackMontage->GetSectionIndex(TEXT("GrabSuccess"));
	const int32 HoldSection = Defaults->AttackMontage->GetSectionIndex(TEXT("GrabHold"));
	if (!TestTrue(TEXT("Montage owns success and hold sections"), SuccessSection != INDEX_NONE && HoldSection != INDEX_NONE)) { return false; }
	float SuccessStart = 0, SuccessEnd = 0;
	Defaults->AttackMontage->GetSectionStartAndEndTime(SuccessSection, SuccessStart, SuccessEnd);
	float MissStart = 0, MissEnd = 0;
	Defaults->AttackMontage->GetSectionStartAndEndTime(0, MissStart, MissEnd);
	TestTrue(TEXT("Miss section ends at the success boundary"), FMath::IsNearlyEqual(MissEnd, SuccessStart));
	TestTrue(TEXT("Miss stops before the success branch"), Defaults->AttackMontage->CompositeSections[0].NextSectionName.IsNone());
	TestTrue(TEXT("Success leads to hold"), Defaults->AttackMontage->CompositeSections[SuccessSection].NextSectionName == TEXT("GrabHold"));
	TestTrue(TEXT("Hold loops until released"), Defaults->AttackMontage->CompositeSections[HoldSection].NextSectionName == TEXT("GrabHold"));
	UAIAnimNotifyState_AttackTrace* TraceNotify = nullptr;
	for (const FAnimNotifyEvent& Event : Defaults->AttackMontage->Notifies)
	{
		if (auto* Notify = Cast<UAIAnimNotifyState_AttackTrace>(Event.NotifyStateClass))
		{
			TraceNotify = Notify;
			TestTrue(TEXT("Grab starts after 0.8 seconds"), FMath::IsNearlyEqual(Event.GetTime(), 0.8f));
			TestTrue(TEXT("Miss recovery lasts 2.5 seconds"),
				FMath::IsNearlyEqual(SuccessStart - Event.GetEndTriggerTime(), 2.5f));
		}
	}
	if (!TestNotNull(TEXT("Montage owns a grab trace"), TraceNotify)) { return false; }
	TestFalse(TEXT("Grab cannot be guarded"), TraceNotify->TraceData->bCanBeGuarded);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Boss = World->SpawnActor<ABossBaseCharacter>(BossClass, FVector(0, 0, 300), FRotator::ZeroRotator, Spawn);
	auto* Player = World->SpawnActor<ATerCharacter>(ATerCharacter::StaticClass(), FVector(750, 0, 300), FRotator::ZeroRotator, Spawn);
	auto* State = World->SpawnActor<ATerPlayerState>();
	auto* PlayerController = World->SpawnActor<APlayerController>();
	PlayerController->SetAsLocalPlayerController();
	PlayerController->Possess(Player);
	Player->SetPlayerState(State);
	UAbilitySystemComponent* PlayerASC = State->GetAbilitySystemComponent();
	PlayerASC->InitAbilityActorInfo(State, Player);
	auto* Controller = World->SpawnActor<ABossAIController>();
	Controller->Possess(Boss);
	Controller->TargetActor = Player;
	Boss->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	// Test gameplay with the real mesh and montage, without procedural AnimBP dependencies.
	Boss->GetMesh()->SetAnimInstanceClass(UAnimInstance::StaticClass());
	Boss->GetMesh()->InitAnim(true);
	Boss->GetMesh()->TickAnimation(0.0f, false);
	Boss->GetMesh()->RefreshBoneTransforms();
	Boss->AttackTrace->SetTraceMesh(Boss->GetMesh());
	Boss->AbilitySystemComponent->InitAbilityActorInfo(Boss, Boss);
	const FGameplayAbilitySpecHandle Handle = Boss->AbilitySystemComponent->GiveAbility(
		FGameplayAbilitySpec(Pattern->AbilityClass, 1, INDEX_NONE, Pattern));
	TestTrue(TEXT("Saved GA activates"), Boss->AbilitySystemComponent->TryActivateAbility(Handle));
	auto* Spec = Boss->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle);
	auto* Ability = Spec ? Cast<UStalkerGrabAbility>(Spec->GetPrimaryInstance()) : nullptr;
	if (!TestNotNull(TEXT("Grab instance exists"), Ability) || !TestTrue(TEXT("Grab stays active"), Ability->IsActive())) { return false; }
	// This isolated world has no LocalPlayer HUD; prompt rendering is checked in PIE.
	Ability->QTEPromptWidgetClass = nullptr;
	TestTrue(TEXT("Configured montage is playing"), Boss->GetMesh()->GetAnimInstance()->Montage_IsPlaying(Defaults->AttackMontage));
	// First trace deliberately misses; then overlap the real finger trace with the player capsule.
	Player->SetActorLocation(FVector(10000, 0, 300));
	TestTrue(TEXT("Miss trace opens"), Boss->AttackTrace->StartTrace(TraceNotify->TraceData, TraceNotify,
		TraceNotify->HitId, FVector::ZeroVector, FVector::ZeroVector));
	Boss->AttackTrace->EndTrace(TraceNotify);
	TestNull(TEXT("A missed trace never captures"), Ability->GetCapturedPlayer());
	const FAIAttackTracePart& Part = TraceNotify->TraceData->Parts[0];
	Player->GetCapsuleComponent()->SetCollisionProfileName(TEXT("Player"));
	Player->SetActorLocation(Boss->GetMesh()->GetSocketTransform(Part.BaseSocket).TransformPosition(Part.BaseOffset));
	Boss->AttackTrace->StartTrace(TraceNotify->TraceData, TraceNotify, TraceNotify->HitId,
		FVector::ZeroVector, FVector::ZeroVector);
	TestTrue(TEXT("Actual finger overlap captures the player"), Ability->GetCapturedPlayer() == Player);
	TestTrue(TEXT("Capture publishes Grabbed"), PlayerASC->HasMatchingGameplayTag(TerPlayerTags::State_Grabbed));
	TestFalse(TEXT("Capture stops the trace immediately"), Boss->AttackTrace->IsTracing());
	TestTrue(TEXT("Capture keeps the claw montage playing"), Boss->GetMesh()->GetAnimInstance()->Montage_IsPlaying(Defaults->AttackMontage));
	TestTrue(TEXT("Capture enters the success section"), Boss->GetMesh()->GetAnimInstance()->Montage_GetCurrentSection(Defaults->AttackMontage) == TEXT("GrabSuccess"));
	const FVector CapturedLocation = Player->GetActorLocation();
	const FVector CarryDelta(0, 100, 120);
	Boss->AddActorWorldOffset(CarryDelta, false, nullptr, ETeleportType::TeleportPhysics);
	TestTrue(TEXT("Captured player follows the moving boss anchor"),
		Player->GetActorLocation().Equals(CapturedLocation + CarryDelta, 0.01));
	Boss->AbilitySystemComponent->CancelAbilityHandle(Handle);
	TestFalse(TEXT("Ability cancellation removes Grabbed"), PlayerASC->HasMatchingGameplayTag(TerPlayerTags::State_Grabbed));
	TestNull(TEXT("Ability cancellation detaches the player"), Player->GetRootComponent()->GetAttachParent());
	TestTrue(TEXT("Ability cancellation restores collision"), Player->GetCapsuleComponent()->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	TestFalse(TEXT("Ability cancellation ends grab"), Ability->IsActive());
	auto CaptureAgain = [&]
	{
		Player->SetActorLocation(Boss->GetActorLocation() + FVector(750, 0, 0));
		Boss->AbilitySystemComponent->TryActivateAbility(Handle);
		Player->SetActorLocation(Boss->GetMesh()->GetSocketTransform(Part.BaseSocket).TransformPosition(Part.BaseOffset));
		Boss->AttackTrace->StartTrace(TraceNotify->TraceData, TraceNotify, TraceNotify->HitId,
			FVector::ZeroVector, FVector::ZeroVector);
		FGameplayEventData Event;
		Event.EventTag = BossGameplayTags::Event_Grab_QTE;
		Boss->AbilitySystemComponent->HandleGameplayEvent(Event.EventTag, &Event);
	};
	auto* InputASC = CastChecked<UTerPlayerAbilitySystemComponent>(PlayerASC);
	auto* Gun = Boss->FindComponentByClass<UBossGunComponent>();
	CaptureAgain();
	TestTrue(TEXT("Lift arrival opens the QTE"), Ability->IsGrabQTEActive());
	TestTrue(TEXT("Captured minigun spins"), Gun && Gun->IsFiring());
	InputASC->AbilityInputTagPressed(TerPlayerTags::Input_Guard);
	TestTrue(TEXT("Wrong button does not escape"), Ability->IsGrabQTEActive());
	InputASC->AbilityInputTagPressed(TerPlayerTags::Input_Dash);
	TestTrue(TEXT("Dodge no longer escapes the E-key QTE"), Ability->IsGrabQTEActive());
	InputASC->AbilityInputTagPressed(TerPlayerTags::Input_Interact);
	TestTrue(TEXT("Interaction F does not escape the physical E-key QTE"), Ability->IsGrabQTEActive());
	auto* KeyInput = PlayerController->FindComponentByClass<UInputComponent>();
	if (!TestNotNull(TEXT("QTE owns a temporary E input component"), KeyInput)) { return false; }
	PlayerController->PlayerInput = NewObject<UEnhancedPlayerInput>(PlayerController);
	TArray<UInputComponent*> InputStack{KeyInput};
	PlayerController->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
		EKeys::F, IE_Pressed, FPlatformTime::Cycles64()));
	PlayerController->PlayerInput->ProcessInputStack(InputStack, 0.016f, false);
	TestTrue(TEXT("Physical F cannot complete E QTE"), Ability->IsGrabQTEActive());
	// Mash QTE (2026-11-24): one press only fills part of the gauge; MashPressesToEscape presses escape.
	auto PressE = [&]
	{
		PlayerController->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
			EKeys::E, IE_Pressed, FPlatformTime::Cycles64()));
		PlayerController->PlayerInput->ProcessInputStack(InputStack, 0.016f, false);
		PlayerController->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
			EKeys::E, IE_Released, FPlatformTime::Cycles64()));
		PlayerController->PlayerInput->ProcessInputStack(InputStack, 0.016f, false);
	};
	PressE();
	TestTrue(TEXT("One E press does not escape the mash QTE"), Ability->IsGrabQTEActive() && Ability->GetEscapeGauge() > 0.0f);
	for (int32 i = 1; i < Ability->MashPressesToEscape && Ability->IsGrabQTEActive(); ++i) { PressE(); }
	TestTrue(TEXT("Mashing E escapes while normal abilities are blocked"), Ability->QTEResult == EStalkerGrabQTEResult::Escaped);
	TestNull(TEXT("Escape detaches player"), Player->GetRootComponent()->GetAttachParent());
	TestFalse(TEXT("Escape stops minigun"), Gun->IsFiring());
	TestFalse(TEXT("Escape closes QTE"), Ability->IsGrabQTEActive());
	CaptureAgain();
	{
		const uint64 OriginalFrame = GFrameCounter;
		ON_SCOPE_EXIT { GFrameCounter = OriginalFrame; };
		++GFrameCounter;
		World->GetTimerManager().Tick(0.001f);
		++GFrameCounter;
		World->GetTimerManager().Tick(Ability->GunSpinUpTime + 0.01f);
		TestTrue(TEXT("After the spin-up the minigun fires at the held player"),
			Gun->IsFiring() && Ability->GetCapturedPlayer() == Player
			&& Player->GetCapsuleComponent()->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
		++GFrameCounter;
		World->GetTimerManager().Tick(Ability->QTETimeLimit + 0.01f);
		TestTrue(TEXT("Mash time-out fails the QTE"), Ability->QTEResult == EStalkerGrabQTEResult::Failed);
	}
	TestFalse(TEXT("Punishment completes the ability"), Ability->IsActive());
	TestFalse(TEXT("Punishment stops minigun"), Gun->IsFiring());
	TestFalse(TEXT("Punishment removes grab state"), PlayerASC->HasMatchingGameplayTag(TerPlayerTags::State_Grabbed));
	CaptureAgain();
	Boss->AbilitySystemComponent->CancelAbilityHandle(Handle);
	TestFalse(TEXT("Cancellation during QTE hides prompt and stops gun"), Ability->IsGrabQTEActive() || Gun->IsFiring());
	TestFalse(TEXT("Cancellation removes QTE raw input subscription"), InputASC->OnInputTagPressed.IsBound());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerQTEMidActionTest, "Ter.QTE.Gate.MidActionInput",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerQTEMidActionTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	auto* Player = World->SpawnActor<ATerCharacter>();
	auto* State = World->SpawnActor<ATerPlayerState>();
	Player->SetPlayerState(State);
	auto* ASC = CastChecked<UTerPlayerAbilitySystemComponent>(State->GetAbilitySystemComponent());
	ASC->InitAbilityActorInfo(State, Player);
	auto* Gate = NewObject<UTerQTEGate>(Player);
	FTerQTEGateParams Params;
	Params.Player = Player;
	Params.InputTag = TerPlayerTags::State_Action_Dash;
	int32 Completed = 0;
	for (const bool bAlreadyDashing : {true, false})
	{
		if (bAlreadyDashing) { ASC->AddLooseGameplayTag(TerPlayerTags::State_Action_Dash); }
		else { Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling); }
		TestTrue(TEXT("QTE enters during dash or jump"), Gate->Start(Params, FSimpleDelegate::CreateLambda([&] { ++Completed; })));
		TestTrue(TEXT("Existing action never auto-completes a fresh QTE"), Gate->IsActive());
		ASC->AbilityInputTagPressed(TerPlayerTags::Input_Guard);
		TestTrue(TEXT("Wrong input keeps gate active"), Gate->IsActive());
		ASC->AbilityInputTagPressed(TerPlayerTags::Input_Dash);
		TestFalse(TEXT("Fresh dash press releases QTE even without new dash activation"), Gate->IsActive());
		TestTrue(TEXT("Normal time is restored"), FMath::IsNearlyEqual(World->GetWorldSettings()->TimeDilation, 1.0f));
		TestFalse(TEXT("QTE input listener is removed"), ASC->OnInputTagPressed.IsBound());
		if (bAlreadyDashing) { ASC->RemoveLooseGameplayTag(TerPlayerTags::State_Action_Dash); }
	}
	TestEqual(TEXT("Each fresh input completes once"), Completed, 2);
	TestTrue(TEXT("Gate can be reused before cancellation"), Gate->Start(Params, FSimpleDelegate()));
	Gate->Cancel();
	ASC->AbilityInputTagPressed(TerPlayerTags::Input_Dash);
	TestFalse(TEXT("Cancelled gate stays closed"), Gate->IsActive());
	TestFalse(TEXT("Cancelled gate removes listener"), ASC->OnInputTagPressed.IsBound());
	return true;
}

#endif
