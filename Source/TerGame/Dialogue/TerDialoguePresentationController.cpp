#include "Dialogue/TerDialoguePresentationController.h"

#include "Components/AudioComponent.h"
#include "UI/FrontEnd/TerGameUserSettings.h"
#include "Sound/SoundClass.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Internationalization/BreakIterator.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialoguePresentationController)

#define LOCTEXT_NAMESPACE "TerDialoguePresentation"

UTerDialoguePresentationController* UTerDialoguePresentationController::CreatePresentationController(UObject* WorldContextObject)
{
	if (!IsValid(WorldContextObject)) { return nullptr; }
	UObject* Outer = WorldContextObject;
	if (GEngine)
	{
		if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
		{ Outer = World->GetGameInstance() ? static_cast<UObject*>(World->GetGameInstance()) : World; }
	}
	return NewObject<UTerDialoguePresentationController>(Outer);
}

UWorld* UTerDialoguePresentationController::GetWorld() const
{
	return HasAnyFlags(RF_ClassDefaultObject) || !GetOuter() ? nullptr : GetOuter()->GetWorld();
}

bool UTerDialoguePresentationController::BindRunner(UTerDialogueRunner* InRunner,
	const FTerDialoguePresentationOptions& InOptions, FText& OutError)
{
	OutError = FText();
	if (!IsValid(InRunner) || !FMath::IsFinite(InOptions.GraphemesPerSecond)
		|| InOptions.GraphemesPerSecond < 0 || InOptions.GraphemesPerSecond > 10000
		|| (InOptions.GraphemesPerSecond > 0 && InOptions.GraphemesPerSecond < 0.01f))
	{ OutError = LOCTEXT("InvalidOptions", "A valid runner and typing rate (0 or 0.01 to 10000) are required."); return false; }
	if (GetWorld() != InRunner->GetWorld() || (!GetWorld() && (InOptions.GraphemesPerSecond > 0 || InOptions.bPlayVoice)))
	{ OutError = LOCTEXT("InvalidWorld", "Runner and presentation controller must share a World. Typing and audio require a World."); return false; }
	UnbindRunner();
	const uint64 ExpectedGeneration = Generation + 1;
	ResetPresentation(false);
	if (Generation != ExpectedGeneration)
	{ OutError = LOCTEXT("BindSuperseded", "Presentation changed during audio cleanup. The new binding was not replaced."); return false; }
	Options = InOptions;
	Runner = InRunner;
	Runner->OnLineReady.AddDynamic(this, &ThisClass::HandleLine);
	Runner->OnChoicesReady.AddDynamic(this, &ThisClass::HandleChoices);
	Runner->OnPresentationInvalidated.AddDynamic(this, &ThisClass::HandleInvalidated);
	if (Runner->GetCurrentLine().PresentationId.IsValid()
		&& Runner->GetCurrentPresentationId() == Runner->GetCurrentLine().PresentationId)
	{
		HandleLine(Runner->GetCurrentLine());
	}
	else if (Runner->GetState() == ETerDialogueRunnerState::WaitingForChoice) { HandleChoices(Runner->GetCurrentChoices()); }
	else { NotifyChanged(); }
	return true;
}

void UTerDialoguePresentationController::UnbindRunner()
{
	if (IsValid(Runner))
	{
		Runner->OnLineReady.RemoveDynamic(this, &ThisClass::HandleLine);
		Runner->OnChoicesReady.RemoveDynamic(this, &ThisClass::HandleChoices);
		Runner->OnPresentationInvalidated.RemoveDynamic(this, &ThisClass::HandleInvalidated);
	}
	Runner = nullptr;
	LastLine = FTerDialogueLineViewData();
}

void UTerDialoguePresentationController::Detach()
{
	UnbindRunner();
	ResetPresentation(true);
}

void UTerDialoguePresentationController::BeginDestroy()
{
	UnbindRunner();
	ResetPresentation(false);
	Super::BeginDestroy();
}

void UTerDialoguePresentationController::ResetPresentation(const bool bNotify)
{
	const uint64 ExpectedGeneration = ++Generation;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TypingTimer);
		World->GetTimerManager().ClearTimer(RevealTimer);
	}
	if (VoiceLoad.IsValid()) { VoiceLoad->CancelHandle(); VoiceLoad.Reset(); }
	UAudioComponent* PreviousVoice = VoiceComponent;
	VoiceComponent = nullptr;
	Presentation = FTerDialoguePresentationState();
	CharacterEnds.Reset(); PlainText.Reset();
	if (IsValid(PreviousVoice)) { PreviousVoice->Stop(); }
	if (bNotify && Generation == ExpectedGeneration) { NotifyChanged(); }
}

bool UTerDialoguePresentationController::IsCurrent(const FGuid Id) const
{
	return Id.IsValid() && IsValid(Runner) && Runner->GetCurrentPresentationId() == Id;
}

void UTerDialoguePresentationController::NotifyChanged()
{
	const FTerDialoguePresentationState Published = Presentation;
	OnPresentationChanged.Broadcast(Published);
}

void UTerDialoguePresentationController::HandleLine(const FTerDialogueLineViewData& Line)
{
	// Take a copy: late binding may pass the runner's mutable CurrentLine by reference.
	const FTerDialogueLineViewData Copy = Line;
	if (!IsCurrent(Copy.PresentationId)) { return; }
	const uint64 CleanupGeneration = Generation + 1;
	ResetPresentation(false);
	// Stopping audio can invoke gameplay listeners, so check again after cleanup.
	if (Generation != CleanupGeneration || !IsCurrent(Copy.PresentationId)) { return; }
	Presentation.Phase = ETerDialoguePresentationPhase::Line;
	Presentation.PresentationId = Copy.PresentationId;
	Presentation.Line = Copy;
	LastLine = Copy;
	LastLineSessionGeneration = Runner->GetSessionGeneration();
	PlainText = Copy.Content.ToString();
	const auto Iterator = FBreakIterator::CreateCharacterBoundaryIterator();
	Iterator->SetString(PlainText); Iterator->ResetToBeginning();
	for (int32 End = Iterator->MoveToNext(); End != INDEX_NONE; End = Iterator->MoveToNext()) { CharacterEnds.Add(End); }
	Presentation.TotalGraphemes = CharacterEnds.Num();
	const bool bRichText = Copy.PresentationData.ContainsByPredicate([](const FTerDialogueMetadataValue& Item)
	{ return Item.FieldId == TEXT("textFormat") && Item.Type == ETerDialogueMetadataValueType::Name && Item.NameValue == TEXT("RichText"); });
	const uint64 ExpectedGeneration = Generation;
	if (Options.GraphemesPerSecond == 0 || CharacterEnds.IsEmpty() || bRichText || Copy.AdvancePolicy == ETerDialogueAdvancePolicy::Timed)
	{
		Presentation.VisibleText = Copy.Content;
		Presentation.RevealedGraphemes = Presentation.TotalGraphemes;
		Presentation.bTextFullyRevealed = true;
		Presentation.bCanAdvance = Copy.AdvancePolicy == ETerDialogueAdvancePolicy::Manual;
	}
	else
	{
		auto& Timers = GetWorld()->GetTimerManager();
		Timers.SetTimer(RevealTimer, FTimerDelegate::CreateUObject(this, &ThisClass::RevealAll, Copy.PresentationId),
			Presentation.TotalGraphemes / Options.GraphemesPerSecond, false);
		Timers.SetTimer(TypingTimer, FTimerDelegate::CreateUObject(this, &ThisClass::UpdateTyping, Copy.PresentationId), 1.0f / 30.0f, true);
	}
	NotifyChanged();
	if (Generation == ExpectedGeneration && IsCurrent(Copy.PresentationId)) { LoadVoice(ExpectedGeneration, Copy.PresentationId); }
}

void UTerDialoguePresentationController::HandleChoices(const FTerDialogueChoiceSetViewData& Choices)
{
	const FTerDialogueChoiceSetViewData Copy = Choices;
	if (!IsCurrent(Copy.PresentationId)) { return; }
	const uint64 CleanupGeneration = Generation + 1;
	ResetPresentation(false);
	if (Generation != CleanupGeneration || !IsCurrent(Copy.PresentationId)) { return; }
	Presentation.Phase = ETerDialoguePresentationPhase::Choices;
	Presentation.PresentationId = Copy.PresentationId;
	Presentation.Choices = Copy;
	Presentation.Line = LastLineSessionGeneration == Runner->GetSessionGeneration() ? LastLine : FTerDialogueLineViewData();
	NotifyChanged();
}

void UTerDialoguePresentationController::HandleInvalidated(const FGuid Id)
{
	if (Runner && (Runner->GetState() == ETerDialogueRunnerState::Completed || Runner->GetState() == ETerDialogueRunnerState::Stopped || Runner->GetState() == ETerDialogueRunnerState::Failed))
	{ LastLine = FTerDialogueLineViewData(); }
	if (Presentation.PresentationId == Id) { ResetPresentation(true); }
}

void UTerDialoguePresentationController::UpdateTyping(const FGuid Id)
{
	if (Presentation.PresentationId != Id || !IsCurrent(Id) || Presentation.bTextFullyRevealed) { return; }
	const float Elapsed = GetWorld()->GetTimerManager().GetTimerElapsed(RevealTimer);
	const int32 Count = FMath::Clamp(FMath::FloorToInt(FMath::Max(0.0f, Elapsed) * Options.GraphemesPerSecond), 0, CharacterEnds.Num());
	if (Count == CharacterEnds.Num()) { RevealAll(Id); return; }
	if (Count == Presentation.RevealedGraphemes) { return; }
	Presentation.RevealedGraphemes = Count;
	Presentation.VisibleText = FText::AsCultureInvariant(PlainText.Left(Count > 0 ? CharacterEnds[Count - 1] : 0));
	NotifyChanged();
}

void UTerDialoguePresentationController::RevealAll(const FGuid Id)
{
	if (Presentation.PresentationId != Id || !IsCurrent(Id)) { return; }
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TypingTimer);
		World->GetTimerManager().ClearTimer(RevealTimer);
	}
	Presentation.RevealedGraphemes = Presentation.TotalGraphemes;
	Presentation.VisibleText = Presentation.Line.Content; // Preserve the localized FText, not a literal copy.
	Presentation.bTextFullyRevealed = true;
	Presentation.bCanAdvance = Presentation.Line.AdvancePolicy == ETerDialogueAdvancePolicy::Manual;
	NotifyChanged();
}

bool UTerDialoguePresentationController::RequestAdvance(const FGuid Id)
{
	if (Presentation.Phase != ETerDialoguePresentationPhase::Line || Presentation.PresentationId != Id || !IsCurrent(Id)
		|| !Runner->CanContinue()) { return false; }
	if (!Presentation.bTextFullyRevealed) { RevealAll(Id); return true; }
	return Runner->ContinueDialogue();
}

bool UTerDialoguePresentationController::ChooseChoice(const FGuid Id, const FName ChoiceId)
{
	return Presentation.Phase == ETerDialoguePresentationPhase::Choices && Presentation.PresentationId == Id && IsCurrent(Id)
		&& Runner->SelectChoice(ChoiceId);
}

void UTerDialoguePresentationController::LoadVoice(const uint64 ExpectedGeneration, const FGuid Id)
{
	const FSoftObjectPath Path = Presentation.Line.VoiceAsset;
	if (!Options.bPlayVoice || Path.IsNull()) { return; }
	TArray<FSoftObjectPath> Paths{Path};
	if (auto* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings()))
	{
		if (!Settings->DialogueSoundClass.IsNull() && !Settings->DialogueSoundClass.IsValid())
		{ Paths.AddUnique(Settings->DialogueSoundClass.ToSoftObjectPath()); }
	}
	if (Paths.Num() == 1 && Path.ResolveObject()) { HandleVoiceLoaded(ExpectedGeneration, Id); return; }
	VoiceLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleVoiceLoaded, ExpectedGeneration, Id));
	if (!VoiceLoad.IsValid()) { ReportVoiceFailure(Id); }
}

void UTerDialoguePresentationController::HandleVoiceLoaded(const uint64 ExpectedGeneration, const FGuid Id)
{
	if (Generation != ExpectedGeneration || Presentation.PresentationId != Id || !IsCurrent(Id)) { return; }
	USoundBase* Sound = Cast<USoundBase>(Presentation.Line.VoiceAsset.ResolveObject());
	if (Sound)
	{
		VoiceComponent = UGameplayStatics::CreateSound2D(this, Sound);
		if (VoiceComponent)
		{
			if (auto* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings()))
			{ VoiceComponent->SoundClassOverride = Settings->GetDialogueSoundClass(); }
			VoiceComponent->Play();
		}
	}
	// Hold the load until the audio component owns the Sound.
	VoiceLoad.Reset();
	if (!Sound) { ReportVoiceFailure(Id); }
}

void UTerDialoguePresentationController::ReportVoiceFailure(const FGuid Id)
{
	if (!IsCurrent(Id)) { return; }
	const FText Error = FText::Format(LOCTEXT("VoiceLoadFailed", "Optional Dialogue voice could not be loaded as a Sound: {0}"),
		FText::FromString(Presentation.Line.VoiceAsset.ToString()));
	OnVoiceFailed.Broadcast(Id, Error);
}

#undef LOCTEXT_NAMESPACE
