#include "Cinematic/TerCinematicTextWidget.h"

#include "Components/TextBlock.h"
#include "Internationalization/StringTable.h"
#include "NativeGameplayTags.h"
#include "Player/TerCinematicTypes.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

#if WITH_EDITOR
#include "AssetRegistry/IAssetRegistry.h"
#include "Editor.h"
#include "IAssetViewport.h"
#include "LevelEditor.h"
#include "LevelSequenceEditorBlueprintLibrary.h"
#include "MovieSceneSequencePlayer.h"
#include "UI/TerUIExtensionData.h"
#include "Widgets/Layout/SDPIScaler.h"
#endif

namespace TerCinematicText
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Message_CinematicText, "Ter.Message.Cinematic.Text");
	// Tag of the cinematic extension point (WBP_TerUIRootLayout, DA_CinematicUIExtensions); the editor preview looks its WBP up by it.
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Extension_Cinematic, "Ter.UI.Extension.Cinematic");
}

#if WITH_EDITOR
/**
 * Editor-only preview of the cinematic text WBP for Sequencer playback in the editor world (no game instance, HUD or message router there).
 * The WBP is overlaid on the active level viewport and removed when Sequencer closes, on rewind / loop, PIE start and world cleanup.
 */
namespace TerCinematicTextPreview
{
	struct FState
	{
		TWeakObjectPtr<UTerCinematicTextWidget> Widget;
		TWeakPtr<IAssetViewport> Viewport;
		TSharedPtr<SWidget> Overlay;
		FTSTicker::FDelegateHandle Watcher;
		FDelegateHandle WorldCleanup;
		FDelegateHandle BeginPIE;
		int32 LastFrame = 0;
	};
	FState State;

	void Remove()
	{
		if (const TSharedPtr<IAssetViewport> Viewport = State.Viewport.Pin(); Viewport && State.Overlay)
		{
			Viewport->RemoveOverlayWidget(State.Overlay.ToSharedRef());
		}
		FTSTicker::RemoveTicker(State.Watcher);
		FWorldDelegates::OnWorldCleanup.Remove(State.WorldCleanup);
		FEditorDelegates::BeginPIE.Remove(State.BeginPIE);
		State = FState();
	}

	bool Watch(float)
	{
		// Sequencer closed or jumped back (rewind, loop): drop the preview so the next play starts from the WBP's initial state.
		const int32 Frame = ULevelSequenceEditorBlueprintLibrary::GetGlobalPosition().Frame.FrameNumber.Value;
		if (!ULevelSequenceEditorBlueprintLibrary::GetCurrentLevelSequence() || !State.Widget.IsValid() || Frame < State.LastFrame)
		{
			State.Watcher.Reset();
			Remove();
			return false;
		}
		State.LastFrame = Frame;
		return true;
	}

	/** The WBP the experiences register on the cinematic extension point. */
	UClass* FindWidgetClass()
	{
		TArray<FAssetData> Assets;
		IAssetRegistry::GetChecked().GetAssetsByClass(UTerUIExtensionData::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			const UTerUIExtensionData* Data = Cast<UTerUIExtensionData>(Asset.GetAsset());
			if (!Data)
			{
				continue;
			}
			for (const FTerUIExtensionEntry& Entry : Data->ExtensionEntries)
			{
				if (Entry.ExtensionPointTag == TerCinematicText::Extension_Cinematic)
				{
					UClass* Class = Entry.WidgetClass.LoadSynchronous();
					if (Class && Class->IsChildOf<UTerCinematicTextWidget>())
					{
						return Class;
					}
				}
			}
		}
		return nullptr;
	}

	UTerCinematicTextWidget* Get(UWorld* World)
	{
		const int32 Frame = ULevelSequenceEditorBlueprintLibrary::GetGlobalPosition().Frame.FrameNumber.Value;
		UTerCinematicTextWidget* Existing = State.Widget.Get();
		if (Existing && Existing->GetWorld() == World && Frame >= State.LastFrame)
		{
			State.LastFrame = Frame;
			return Existing;
		}
		Remove();

		const TSharedPtr<IAssetViewport> Viewport = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor").GetFirstActiveViewport();
		UClass* Class = FindWidgetClass();
		UTerCinematicTextWidget* Widget = Viewport && Class ? CreateWidget<UTerCinematicTextWidget>(World, Class) : nullptr;
		if (!Widget)
		{
			UE_LOG(LogTer, Warning, TEXT("Cinematic text preview: no level viewport or no WBP registered on the cinematic extension point."));
			return nullptr;
		}

		// The WBP is laid out for a 1080 px tall view: scale it with the viewport height like the game UI.
		const TSharedRef<SDPIScaler> Scaler = SNew(SDPIScaler).Visibility(EVisibility::HitTestInvisible)[Widget->TakeWidget()];
		const TWeakPtr<SDPIScaler> WeakScaler = Scaler;
		Scaler->SetDPIScale(TAttribute<float>::CreateLambda([WeakScaler]
		{
			const TSharedPtr<SDPIScaler> Pinned = WeakScaler.Pin();
			const float Height = Pinned ? Pinned->GetTickSpaceGeometry().GetLocalSize().Y : 0.f;
			return Height > 0.f ? Height / 1080.f : 1.f;
		}));
		Viewport->AddOverlayWidget(Scaler);

		State.Widget = Widget;
		State.Viewport = Viewport;
		State.Overlay = Scaler;
		State.LastFrame = Frame;
		State.WorldCleanup = FWorldDelegates::OnWorldCleanup.AddLambda([World](UWorld* Cleaned, bool, bool)
		{
			if (Cleaned == World)
			{
				Remove();
			}
		});
		State.BeginPIE = FEditorDelegates::BeginPIE.AddLambda([](bool) { Remove(); });
		State.Watcher = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Watch), 0.1f);
		return Widget;
	}
}
#endif

void UTerCinematicTextWidget::BroadcastCinematicText(const UObject* WorldContextObject, FName Target, FNKMTextRef Text, bool bVisible, float Duration)
{
	FTerCinematicTextMessage Message;
	Message.Target = Target;
	Message.bVisible = bVisible;
	Message.Duration = Duration;

	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (Text.IsSet() && !Text.TryResolve(Message.Text))
	{
#if WITH_EDITOR
		// The game preloads the String Tables (UNKMLocalizationSubsystem); the editor world does not, so load the table here.
		FName TableId;
		if (World && World->WorldType == EWorldType::Editor && FNKMTextRef::ResolveTableId(Text.TableId, TableId)
			&& LoadObject<UStringTable>(nullptr, *TableId.ToString()))
		{
			Text.TryResolve(Message.Text);
		}
#endif
		if (Message.Text.IsEmpty())
		{
			UE_LOG(LogTer, Warning, TEXT("Cinematic text: '%s' is not in its String Table (or the table is not loaded)."), *Text.ToString());
		}
	}

#if WITH_EDITOR
	if (World && World->WorldType == EWorldType::Editor)
	{
		if (UTerCinematicTextWidget* Preview = TerCinematicTextPreview::Get(World))
		{
			Preview->HandleMessage(TerCinematicText::Message_CinematicText, Message);
		}
		return;
	}
#endif

	if (UGameplayMessageSubsystem::HasInstance(WorldContextObject))
	{
		UGameplayMessageSubsystem::Get(WorldContextObject).BroadcastMessage(TerCinematicText::Message_CinematicText, Message);
	}
}

void UTerCinematicTextWidget::NativeConstruct()
{
	Super::NativeConstruct();
	ActiveSkipHint = SkipKeyHint.Get();
	if (!ActiveSkipHint)
	{
		ActiveSkipHint = Cast<UTerKeyHintWidget>(GetWidgetFromName(GET_MEMBER_NAME_CHECKED(ThisClass, SkipKeyHint)));
	}
	if (!ActiveSkipHint)
	{
		ActiveSkipHint = Cast<UTerKeyHintWidget>(GetWidgetFromName(TEXT("KeyHint")));
	}
	if (ActiveSkipHint)
	{
		ActiveSkipHint->SetVisibility(ESlateVisibility::Collapsed);
		ActiveSkipHint->SetProgress(0.0f);
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		Listener = Messages.RegisterListener<FTerCinematicTextMessage>(
			TerCinematicText::Message_CinematicText, this, &ThisClass::HandleMessage);
		CinematicListener = Messages.RegisterListener<FTerCinematicSkipState>(
			TerPlayerTags::Message_CinematicSkip_Changed, this, &ThisClass::HandleCinematicState);
		if (APlayerController* Player = GetOwningPlayer())
		{
			FTerCinematicSkipStateRequest Request;
			Request.Player = Player;
			Messages.BroadcastMessage(TerPlayerTags::Message_CinematicSkip_Request, Request);
		}
	}
}

void UTerCinematicTextWidget::NativeDestruct()
{
	Listener.Unregister();
	CinematicListener.Unregister();
	ActiveSkipHint = nullptr;
	bCinematicActive = false;
	ShownTargets.Reset();
	FTSTicker::RemoveTicker(FadeTicker);
	FadeTicker.Reset();
	Fades.Reset();
	Super::NativeDestruct();
}

void UTerCinematicTextWidget::HandleMessage(FGameplayTag Channel, const FTerCinematicTextMessage& Message)
{
	UWidget* Widget = GetWidgetFromName(Message.Target);
	if (!Widget)
	{
		UE_LOG(LogTer, Warning, TEXT("%s: no widget named '%s' for cinematic text."), *GetName(), *Message.Target.ToString());
		return;
	}
	if (Message.bVisible && !Message.Text.IsEmpty())
	{
		if (UTextBlock* TextBlock = Cast<UTextBlock>(Widget))
		{
			TextBlock->SetText(Message.Text);
		}
	}

	// A collapsed / hidden widget starts from 0 whatever its designer opacity is.
	const bool bShown = Widget->GetVisibility() != ESlateVisibility::Collapsed && Widget->GetVisibility() != ESlateVisibility::Hidden;
	FFade Fade;
	Fade.Widget = Widget;
	Fade.From = bShown ? Widget->GetRenderOpacity() : 0.f;
	Fade.To = Message.bVisible ? 1.f : 0.f;
	Fade.Duration = FMath::Max(Message.Duration, 0.f);
	Fades.RemoveAll([Widget](const FFade& F) { return F.Widget == Widget; });
	if (Message.bVisible)
	{
		ShownTargets.AddUnique(Widget);
	}

	if (Fade.Duration <= 0.f)
	{
		ApplyOpacity(Widget, Fade.To);
	}
	else
	{
		ApplyOpacity(Widget, Fade.From);
		Fades.Add(Fade);
		if (!FadeTicker.IsValid())
		{
			FadeTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickFades));
		}
	}
	OnCinematicText(Widget, Message);
}

void UTerCinematicTextWidget::HandleCinematicState(FGameplayTag Channel, const FTerCinematicSkipState& State)
{
	if (GetOwningPlayer() && State.Player != GetOwningPlayer())
	{
		return;
	}
	if (ActiveSkipHint && State.Player)
	{
		const float Progress = State.bActive && State.bCanSkip ? FMath::Clamp(State.HoldProgress, 0.0f, 1.0f) : 0.0f;
		const bool bShow = State.bActive && (State.bShowPrompt || Progress > 0.0f);
		const ESlateVisibility SkipHintVisibility = bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (ActiveSkipHint->GetVisibility() != SkipHintVisibility)
		{
			ActiveSkipHint->SetVisibility(SkipHintVisibility);
		}
		if (!FMath::IsNearlyEqual(ActiveSkipHint->GetProgress(), Progress))
		{
			if (Progress > 0.0f)
			{
				ActiveSkipHint->RevealProgressBar();
			}
			ActiveSkipHint->SetProgress(Progress);
		}
	}
	const bool bWasActive = bCinematicActive;
	bCinematicActive = State.bActive;
	if (!bWasActive || State.bActive)
	{
		return;
	}
	// The cinematic ended (completed or skipped): its return fade covers this immediate hide.
	const TArray<TWeakObjectPtr<UWidget>> Targets = MoveTemp(ShownTargets);
	for (const TWeakObjectPtr<UWidget>& Target : Targets)
	{
		if (UWidget* Widget = Target.Get(); Widget && Widget->GetVisibility() != ESlateVisibility::Collapsed)
		{
			FTerCinematicTextMessage Hide;
			Hide.Target = Widget->GetFName();
			Hide.bVisible = false;
			Hide.Duration = 0.f;
			HandleMessage(TerCinematicText::Message_CinematicText, Hide);
		}
	}
}

bool UTerCinematicTextWidget::TickFades(float DeltaTime)
{
	for (int32 i = Fades.Num() - 1; i >= 0; --i)
	{
		FFade& Fade = Fades[i];
		UWidget* Widget = Fade.Widget.Get();
		Fade.Elapsed += DeltaTime;
		const float Alpha = FMath::Clamp(Fade.Elapsed / Fade.Duration, 0.f, 1.f);
		if (Widget)
		{
			ApplyOpacity(Widget, FMath::InterpEaseOut(Fade.From, Fade.To, Alpha, 2.f));
		}
		if (!Widget || Alpha >= 1.f)
		{
			Fades.RemoveAtSwap(i);
		}
	}
	if (Fades.IsEmpty())
	{
		FadeTicker.Reset();
		return false;
	}
	return true;
}

void UTerCinematicTextWidget::ApplyOpacity(UWidget* Widget, float Opacity)
{
	Widget->SetRenderOpacity(Opacity);
	Widget->SetVisibility(Opacity > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}
