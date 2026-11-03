#include "UI/Viewmodel/TerInteractionViewModel.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Player/TerPlayerTags.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInteractionPromptTest, "Ter.UI.Interaction.RouterAndViewModel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInteractionPromptTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	APlayerController* Player = World->SpawnActor<APlayerController>();
	APawn* Pawn = World->SpawnActor<APawn>();
	APawn* OtherPawn = World->SpawnActor<APawn>();
	Player->Possess(Pawn);
	AActor* Available = World->SpawnActor<AActor>();
	AActor* Unavailable = World->SpawnActor<AActor>();
	FTerInteractionPromptMessage Message;
	Message.SourcePawn = Pawn;
	FTerInteractionPromptEntry& A = Message.NearbyTargets.AddDefaulted_GetRef();
	A.Target = Available;
	A.Prompt = FText::FromString(TEXT("TEST Interact"));
	A.ActionText = FText::FromString(TEXT("TEST Action"));
	A.Description = FText::FromString(TEXT("TEST Description"));
	A.bCanInteract = A.bSelected = true;
	FTerInteractionPromptEntry& B = Message.NearbyTargets.AddDefaulted_GetRef();
	B.Target = Unavailable;
	UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(Player);
	FGameplayMessageListenerHandle Snapshot = Router.RegisterListener<FTerInteractionPromptRequest>(
		TerPlayerTags::Message_Interaction_PromptRequest,
		[&](FGameplayTag, const FTerInteractionPromptRequest& Request)
		{
			if (Request.PlayerController == Player)
			{
				Router.BroadcastMessage(TerPlayerTags::Message_Interaction_PromptChanged, Message);
			}
		});
	TStrongObjectPtr<UTerInteractionViewModel> Model(NewObject<UTerInteractionViewModel>());
	TestFalse(TEXT("Null owner is rejected"), Model->StartListening(nullptr));
	TestTrue(TEXT("Owned UI starts listening"), Model->StartListening(Player));
	if (!TestEqual(TEXT("Late UI requests existing candidates through router"), Model->Targets.Num(), 2))
	{
		Snapshot.Unregister();
		Model->StopListening();
		Instance->Shutdown();
		return false;
	}
	UTerInteractionTargetViewModel* First = Model->Targets[0];
	TestEqual(TEXT("Action name is separate from combined prompt"), First->ActionText.ToString(), FString(TEXT("TEST Action")));
	TestEqual(TEXT("Target description reaches the view model"), First->Description.ToString(), FString(TEXT("TEST Description")));
	UTerInteractionTargetViewModel* Second = Model->Targets[1];
	TestTrue(TEXT("Available target has a leader prompt"), First->bCanInteract);
	TestFalse(TEXT("Unavailable nearby target keeps only corners"), Second->bCanInteract);
	int32 ListsChanged = 0;
	const FDelegateHandle ChangedHandle = Model->AddFieldValueChangedDelegate(
		UTerInteractionViewModel::FFieldNotificationClassDescriptor::Targets,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateLambda(
			[&](UObject*, UE::FieldNotification::FFieldId) { ++ListsChanged; }));
	Router.BroadcastMessage(TerPlayerTags::Message_Interaction_PromptChanged, Message);
	TestTrue(TEXT("Repeated messages preserve target identity"), Model->Targets[0] == First);
	TestEqual(TEXT("Unchanged list does not restart entries"), ListsChanged, 0);
	Message.NearbyTargets[0].Prompt = FText::FromString(TEXT("TEST Updated"));
	Router.BroadcastMessage(TerPlayerTags::Message_Interaction_PromptChanged, Message);
	TestEqual(TEXT("Prompt data updates the same view model"), First->Prompt.ToString(), FString(TEXT("TEST Updated")));
	TestEqual(TEXT("Text changes do not rebuild target list"), ListsChanged, 0);
	Message.bPresentationSuppressed = true;
	Router.BroadcastMessage(TerPlayerTags::Message_Interaction_PromptChanged, Message);
	TestTrue(TEXT("Lock-on or inventory suppresses presentation"), Model->bPresentationSuppressed);
	TestEqual(TEXT("Suppression keeps nearby targets"), Model->Targets.Num(), 2);
	Message.bPresentationSuppressed = false;
	Router.BroadcastMessage(TerPlayerTags::Message_Interaction_PromptChanged, Message);
	TestFalse(TEXT("Leaving blocking state restores presentation"), Model->bPresentationSuppressed);
	TestEqual(TEXT("Visibility changes do not recreate entries"), ListsChanged, 0);
	Message.SourcePawn = OtherPawn;
	Message.NearbyTargets.Reset();
	Router.BroadcastMessage(TerPlayerTags::Message_Interaction_PromptChanged, Message);
	TestEqual(TEXT("Another player's update is ignored"), Model->Targets.Num(), 2);
	Message.SourcePawn = Pawn;
	Router.BroadcastMessage(TerPlayerTags::Message_Interaction_PromptChanged, Message);
	TestFalse(TEXT("Leaving target receives an exit state"), First->bNearby);
	TestFalse(TEXT("Every leaving target exits"), Second->bNearby);
	TestEqual(TEXT("Removed targets leave active list"), Model->Targets.Num(), 0);
	TestEqual(TEXT("Membership change is notified once"), ListsChanged, 1);
	Model->RemoveFieldValueChangedDelegate(UTerInteractionViewModel::FFieldNotificationClassDescriptor::Targets, ChangedHandle);
	Snapshot.Unregister();
	Model->StopListening();
	Instance->Shutdown();
	return true;
}
#endif
