#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "LoadingScreenManager.h"
#include "UI/FrontEnd/TerLoadingScreenWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "GameFeaturesSubsystem.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerGameFeatureAction_PreloadEnemyClasses.h"
#include "GameModes/TerGameMode.h"
#include "Misc/AutomationTest.h"
#include "NiagaraSystem.h"
#include "Player/TerPlayerController.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLoadingReadinessTest, "Ter.Loading.TextureCompletion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerLoadingReadinessTest::RunTest(const FString&)
{
	TestFalse(TEXT("Minimum display time is preserved"), UTerExperienceManagerComponent::CanFinishTextureStreaming(0.49, 0, 30));
	TestFalse(TEXT("Five seconds does not skip outstanding textures"), UTerExperienceManagerComponent::CanFinishTextureStreaming(5.1, 23, 300));
	TestFalse(TEXT("A stalled request never becomes success through elapsed time"), UTerExperienceManagerComponent::CanFinishTextureStreaming(3600, 1, 10000));
	TestFalse(TEXT("A transient empty queue is not sufficient"), UTerExperienceManagerComponent::CanFinishTextureStreaming(10, 0, 2));
	TestTrue(TEXT("Only minimum time plus an empty stable queue allows release"), UTerExperienceManagerComponent::CanFinishTextureStreaming(10, 0, 3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerNiagaraWarmupReadinessTest, "Ter.Loading.NiagaraWaitsForReadiness",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerNiagaraWarmupReadinessTest::RunTest(const FString&)
{
	const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	AGameStateBase* State = World->SpawnActor<AGameStateBase>();
	World->SetGameState(State);
	UTerExperienceManagerComponent* Manager = NewObject<UTerExperienceManagerComponent>(State);
	Manager->RegisterComponent();
	Manager->LoadState = ETerExperienceLoadState::WarmingUp;
	Manager->NiagaraWarmupStartTime = FPlatformTime::Seconds();
	Manager->PollNiagaraWarmup();
	TestEqual(TEXT("An empty queue still respects minimum warmup time"), uint8(Manager->LoadState), uint8(ETerExperienceLoadState::WarmingUp));
	UNiagaraSystem* PendingSystem = NewObject<UNiagaraSystem>(Manager);
	TestFalse(TEXT("An uncompiled system is not ready to run"), PendingSystem->IsReadyToRun());
	Manager->NiagaraWarmupSystems.Add(PendingSystem);
	Manager->NiagaraWarmupStartTime = FPlatformTime::Seconds() - 3600.0;
	Manager->PollNiagaraWarmup();
	TestEqual(TEXT("A long warmup remains pending instead of failing or completing"), uint8(Manager->LoadState), uint8(ETerExperienceLoadState::WarmingUp));
	TestEqual(TEXT("The outstanding system remains visible"), Manager->RemainingNiagaraWarmupCount, 1);
	TestTrue(TEXT("Elapsed time does not become a loading error"), Manager->LastError.IsEmpty());
	TestTrue(TEXT("Readiness continues to be polled"), World->GetTimerManager().IsTimerActive(Manager->NiagaraWarmupTimerHandle));
	FString Reason;
	TestTrue(TEXT("The loading screen remains visible"), Manager->ShouldShowLoadingScreen(Reason));
	TestTrue(TEXT("The pending Niagara count is reported"), Reason.Contains(TEXT("Warming Niagara systems (1 remaining)")));
	World->GetTimerManager().ClearTimer(Manager->NiagaraWarmupTimerHandle);
	World->GetOutermost()->SetDirtyFlag(false);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLoadingPlacementTest, "Ter.Loading.PlayerPlacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerLoadingPlacementTest::RunTest(const FString&)
{
	const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false)
		.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	ATerGameMode* Mode = World->SpawnActor<ATerGameMode>();
	ACharacter* Character = World->SpawnActor<ACharacter>();
	Character->GetCapsuleComponent()->SetCapsuleSize(34.f, 88.f);
	const FTransform Placement(FVector(1000, 0, 90));
	FString Error;
	TestFalse(TEXT("A missing floor rejects placement"), Mode->ValidateLoadingPlacement(Character, Placement, Error));
	TestFalse(TEXT("Missing floor provides an actionable error"), Error.IsEmpty());
	AActor* Terrain = World->SpawnActor<AActor>();
	UBoxComponent* Floor = NewObject<UBoxComponent>(Terrain);
	Terrain->SetRootComponent(Floor);
	Floor->SetBoxExtent(FVector(2000, 2000, 10));
	Floor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Floor->SetCollisionObjectType(ECC_WorldStatic);
	Floor->SetCollisionResponseToAllChannels(ECR_Block);
	Floor->RegisterComponent();
	Floor->SetWorldLocation(FVector(0, 0, -10));
	Error.Reset();
	TestTrue(TEXT("Registered walkable terrain permits placement"), Mode->ValidateLoadingPlacement(Character, Placement, Error));
	Floor->SetWorldLocation(FVector(0, 0, 90));
	TestFalse(TEXT("Intersecting terrain rejects the capsule"), Mode->ValidateLoadingPlacement(Character, Placement, Error));
	Character->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	Mode->HoldStartupPlayer(Character);
	TestEqual(TEXT("Preparing player cannot fall while resources load"), uint8(Character->GetCharacterMovement()->MovementMode), uint8(MOVE_None));
	Mode->ReleaseStartupPlayers();
	TestEqual(TEXT("Release restores the original movement mode"), uint8(Character->GetCharacterMovement()->MovementMode), uint8(MOVE_Falling));
	FTerStartupLevelRequirement Requirement;
	Requirement.Map = World;
	Requirement.Level = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Ter/Map/MissingTerrain.MissingTerrain")));
	Mode->StartupLevelRequirements = {Requirement};
	FString Reason;
	Error.Reset();
	TestFalse(TEXT("A configured mandatory level cannot be silently skipped"), Mode->PrepareLoadingWorld(NewObject<UTerExperienceDefinition>(), Reason, Error));
	TestTrue(TEXT("Missing terrain is a failure rather than a pending wait"), Error.Contains(TEXT("Required terrain level is missing")));
	World->GetOutermost()->SetDirtyFlag(false);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLoadingFailureTest, "Ter.Loading.ActionFailure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerLoadingFailureTest::RunTest(const FString&)
{
	const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	AGameStateBase* State = World->SpawnActor<AGameStateBase>();
	World->SetGameState(State);
	UTerExperienceManagerComponent* Manager = NewObject<UTerExperienceManagerComponent>(State);
	Manager->RegisterComponent();
	UTerGameFeatureAction_PreloadEnemyClasses* Action = NewObject<UTerGameFeatureAction_PreloadEnemyClasses>();
	FGameFeatureActivatingContext Activation;
	Activation.SetRequiredWorldContextHandle(Context.ContextHandle);
	bool bSucceeded = false;
	AddExpectedError(TEXT("Enemy preload requires nonempty"), EAutomationExpectedErrorFlags::Contains, 2);
	Action->OnGameFeatureActivatingAsync(Activation, FSimpleDelegate::CreateLambda([&bSucceeded]() { bSucceeded = true; }));
	TestFalse(TEXT("An invalid preload never reports success"), bSucceeded);
	TestEqual(TEXT("An invalid preload reaches the terminal failed state"), uint8(Manager->GetDebugSnapshot().LoadState), uint8(ETerExperienceLoadState::Failed));
	FString Reason;
	TestTrue(TEXT("Failure keeps gameplay covered"), Manager->ShouldShowLoadingScreen(Reason));
	TestTrue(TEXT("Failure exposes its cause"), Reason.Contains(TEXT("Enemy preload")));
	GEngine->DestroyWorldContext(World);
	World->GetOutermost()->SetDirtyFlag(false);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLoadingInputTest, "Ter.Loading.InputLock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerLoadingInputTest::RunTest(const FString&)
{
	const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false)
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	ATerPlayerController* PC = World->SpawnActor<ATerPlayerController>();
	PC->HandleLoadingVisibilityChanged(true);
	TestTrue(TEXT("PIE/editor loading uses the same gameplay lock"), PC->IsTransitionInputBlocked());
	TestTrue(TEXT("Movement is ignored"), PC->IsMoveInputIgnored());
	TestTrue(TEXT("Look is ignored"), PC->IsLookInputIgnored());
	PC->SetTransitionInputBlocked(true);
	PC->HandleLoadingVisibilityChanged(false);
	TestTrue(TEXT("Hiding the screen preserves an independent transition lock"), PC->IsMoveInputIgnored());
	PC->SetTransitionInputBlocked(false);
	TestFalse(TEXT("All owners released restores movement"), PC->IsMoveInputIgnored());
	TestFalse(TEXT("All owners released restores look"), PC->IsLookInputIgnored());
	World->GetOutermost()->SetDirtyFlag(false);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLoadingErrorPresentationTest, "Ter.Loading.ErrorPresentation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerLoadingErrorPresentationTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	Instance->InitializeStandalone();
	ULoadingScreenManager* Loading = Instance->GetSubsystem<ULoadingScreenManager>();
	Loading->SetLoadingFailure(TEXT("Missing required terrain: validation fixture"));
	TStrongObjectPtr<UTerLoadingScreenWidget> Widget(CreateWidget<UTerLoadingScreenWidget>(Instance.Get(), UTerLoadingScreenWidget::StaticClass()));
	Widget->IndicatorMaterial.Reset();
	const TSharedRef<SWidget> Slate = Widget->TakeWidget();
	Widget->RefreshReason();
	TestNotNull(TEXT("The error UI is independent of the Experience UI policy"), Widget->ErrorPanel.Get());
	if (Widget->ErrorPanel)
	{
		TestEqual(TEXT("Failure panel is visible"), Widget->ErrorPanel->GetVisibility(), ESlateVisibility::Visible);
		TestTrue(TEXT("The failing resource is shown"), Widget->ErrorText->GetText().ToString().Contains(TEXT("Missing required terrain")));
		TestTrue(TEXT("Menu recovery remains available"), Widget->MenuButton->GetIsEnabled());
		TestTrue(TEXT("Menu recovery is wired"), Widget->MenuButton->OnClicked.IsBound());
	}
	Widget->ReleaseSlateResources(true);
	Instance->Shutdown();
	return true;
}

#endif
