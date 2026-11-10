#include "UI/Viewmodel/TerInteractionViewModel.h"

#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerTags.h"

void UTerInteractionTargetViewModel::Update(const FTerInteractionPromptEntry& Entry)
{
	UE_MVVM_SET_PROPERTY_VALUE(Target, TWeakObjectPtr<AActor>(Entry.Target.Get()));
	UE_MVVM_SET_PROPERTY_VALUE(Prompt, Entry.Prompt);
	UE_MVVM_SET_PROPERTY_VALUE(ActionText, Entry.ActionText);
	UE_MVVM_SET_PROPERTY_VALUE(Description, Entry.Description);
	UE_MVVM_SET_PROPERTY_VALUE(bCanInteract, Entry.bCanInteract);
	UE_MVVM_SET_PROPERTY_VALUE(bSelected, Entry.bSelected);
	UE_MVVM_SET_PROPERTY_VALUE(bNearby, true);
}

void UTerInteractionTargetViewModel::Leave()
{
	UE_MVVM_SET_PROPERTY_VALUE(bNearby, false);
}

bool UTerInteractionViewModel::StartListening(APlayerController* PlayerController)
{
	StopListening();
	if (!IsValid(PlayerController) || !UGameplayMessageSubsystem::HasInstance(PlayerController)) return false;
	OwnerController = PlayerController;
	Listener = UGameplayMessageSubsystem::Get(PlayerController).RegisterListener(
		TerPlayerTags::Message_Interaction_PromptChanged, this, &ThisClass::HandlePrompt);
	PlayerController->OnPossessedPawnChanged.AddDynamic(this, &ThisClass::HandlePawnChanged);
	RequestSnapshot();
	return true;
}

void UTerInteractionViewModel::RequestSnapshot()
{
	if (APlayerController* Player = OwnerController.Get())
	{
		FTerInteractionPromptRequest Request;
		Request.PlayerController = Player;
		UGameplayMessageSubsystem::Get(Player).BroadcastMessage(
			TerPlayerTags::Message_Interaction_PromptRequest, Request);
	}
}

void UTerInteractionViewModel::HandlePawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	for (UTerInteractionTargetViewModel* Item : Targets) Item->Leave();
	Targets.Reset();
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Targets);
	RequestSnapshot();
}

void UTerInteractionViewModel::HandlePrompt(FGameplayTag Channel, const FTerInteractionPromptMessage& Message)
{
	const APlayerController* Player = OwnerController.Get();
	if (!Player || !Message.SourcePawn || Player->GetPawn() != Message.SourcePawn) return;
	UE_MVVM_SET_PROPERTY_VALUE(bPresentationSuppressed, Message.bPresentationSuppressed);
	TArray<UTerInteractionTargetViewModel*> Next;
	Next.Reserve(Message.NearbyTargets.Num());
	for (const FTerInteractionPromptEntry& Entry : Message.NearbyTargets)
	{
		if (!IsValid(Entry.Target)) continue;
		UTerInteractionTargetViewModel** Found = Targets.FindByPredicate(
			[&Entry](const UTerInteractionTargetViewModel* Item) { return Item->Target == Entry.Target; });
		UTerInteractionTargetViewModel* Item = Found ? *Found : NewObject<UTerInteractionTargetViewModel>(this);
		Item->Update(Entry);
		Next.Add(Item);
	}
	bool bChanged = Targets.Num() != Next.Num();
	for (UTerInteractionTargetViewModel* Item : Targets)
	{
		if (!Next.Contains(Item)) { Item->Leave(); bChanged = true; }
	}
	if (!bChanged)
	{
		for (UTerInteractionTargetViewModel* Item : Next) bChanged |= !Targets.Contains(Item);
	}
	if (bChanged)
	{
		Targets = MoveTemp(Next);
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Targets);
	}
}

void UTerInteractionViewModel::StopListening()
{
	Listener.Unregister();
	if (APlayerController* Player = OwnerController.Get())
	{
		Player->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePawnChanged);
	}
	OwnerController.Reset();
	UE_MVVM_SET_PROPERTY_VALUE(bPresentationSuppressed, false);
	for (UTerInteractionTargetViewModel* Item : Targets) Item->Leave();
	Targets.Reset();
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Targets);
}

void UTerInteractionViewModel::BeginDestroy()
{
	StopListening();
	Super::BeginDestroy();
}
