#include "Player/Input/TerUIInput.h"

#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/NavigationConfig.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/CommonUIActionRouterBase.h"
#include "InputMappingContext.h"
#include "Layout/WidgetPath.h"
#include "Player/Input/TerInputConfig.h"
#include "Player/Input/TerInputSettings.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "Widgets/SViewport.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerUIInput)

namespace TerUIInputPrivate
{
	const UTerInputConfig* GetConfig(const ULocalPlayer* LocalPlayer)
	{
		const UGameInstance* GameInstance = LocalPlayer ? LocalPlayer->GetGameInstance() : nullptr;
		const UTerUIInputSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UTerUIInputSubsystem>() : nullptr;
		return Subsystem ? Subsystem->GetInputConfig() : nullptr;
	}

	// --- 플레이어가 바꾼 키가 있으면 그 키, 없으면 IMC 매핑의 기본 키다. 미할당으로 바꾼 슬롯은 Invalid가 된다.
	FKey GetMappedKey(const UEnhancedPlayerMappableKeyProfile* Profile, const FEnhancedActionKeyMapping& Mapping)
	{
		if (Profile && Mapping.IsPlayerMappable())
		{
			if (const FKeyMappingRow* Row = Profile->FindKeyMappingRow(Mapping.GetMappingName()))
			{
				for (const FPlayerKeyMapping& PlayerMapping : Row->Mappings)
				{
					if (PlayerMapping.GetDefaultKey() == Mapping.Key)
					{
						return PlayerMapping.GetCurrentKey();
					}
				}
			}
		}
		return Mapping.Key;
	}

	// --- 이 Slate 사용자의 포커스가 게임 뷰포트 안에 있고 맨 위 화면이 메뉴 입력을 받는 로컬 플레이어다.
	const ULocalPlayer* FindMenuPlayer(const FInputEvent& Event)
	{
		if (!GEngine || !FSlateApplication::IsInitialized())
		{
			return nullptr;
		}
		const FSlateApplication& Slate = FSlateApplication::Get();
		const int32 UserIndex = Event.GetUserIndex();
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			const UGameInstance* GameInstance = Context.OwningGameInstance;
			if (!GameInstance)
			{
				continue;
			}
			for (const ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
			{
				if (!LocalPlayer || Slate.GetUserIndexForController(LocalPlayer->GetControllerId()) != UserIndex)
				{
					continue;
				}
				const TSharedPtr<SViewport> Viewport = LocalPlayer->ViewportClient ? LocalPlayer->ViewportClient->GetGameViewportWidget() : nullptr;
				if (!Viewport || !Slate.HasUserFocusedDescendants(Viewport.ToSharedRef(), UserIndex))
				{
					continue;
				}
				const UCommonUIActionRouterBase* Router = LocalPlayer->GetSubsystem<UCommonUIActionRouterBase>();
				return Router && Router->GetActiveInputMode() == ECommonInputMode::Menu ? LocalPlayer : nullptr;
			}
		}
		return nullptr;
	}

	// --- 글자 입력칸은 글자를, Ctrl·Alt·Cmd 조합은 단축키를 그대로 받도록 Slate 기본 규칙에 맡긴다.
	bool UsesDefaultDirectionRules(const FKeyEvent& Event)
	{
		if (Event.IsControlDown() || Event.IsAltDown() || Event.IsCommandDown())
		{
			return true;
		}
		const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetUserFocusedWidget(Event.GetUserIndex());
		return Focused.IsValid() && Focused->GetType().ToString().Contains(TEXT("EditableText"));
	}

	class FMenuNavigationConfig : public FNavigationConfig
	{
	public:
		virtual EUINavigation GetNavigationDirectionFromKey(const FKeyEvent& Event) const override
		{
			const ULocalPlayer* LocalPlayer = UsesDefaultDirectionRules(Event) ? nullptr : FindMenuPlayer(Event);
			if (!LocalPlayer)
			{
				return FNavigationConfig::GetNavigationDirectionFromKey(Event);
			}
			const EUINavigation Direction = TerUIInput::GetDirection(LocalPlayer, Event.GetKey());
			// --- 엔진 기본 방향키도 IMC에 없으면 이동하지 않는다. 그 밖의 키(Tab)는 기본 규칙을 따른다.
			if (Direction != EUINavigation::Invalid || KeyEventRules.Contains(Event.GetKey()))
			{
				return bKeyNavigation ? Direction : EUINavigation::Invalid;
			}
			return FNavigationConfig::GetNavigationDirectionFromKey(Event);
		}

		virtual EUINavigationAction GetNavigationActionFromKey(const FKeyEvent& Event) const override
		{
			const ULocalPlayer* LocalPlayer = FindMenuPlayer(Event);
			if (!LocalPlayer)
			{
				return FNavigationConfig::GetNavigationActionFromKey(Event);
			}
			if (TerUIInput::IsActionKey(LocalPlayer, TerPlayerTags::Input_UI_Confirm, Event.GetKey()))
			{
				return EUINavigationAction::Accept;
			}
			if (TerUIInput::IsActionKey(LocalPlayer, TerPlayerTags::Input_UI_Back, Event.GetKey()))
			{
				return EUINavigationAction::Back;
			}
			return EUINavigationAction::Invalid;
		}
	};

	// --- PIE 다중 클라이언트도 Slate 설정 하나를 함께 쓴다. 마지막 게임 인스턴스가 내려갈 때 원래 설정을 돌려놓는다.
	int32 InstalledCount = 0;
	TSharedPtr<FNavigationConfig> PreviousConfig;

	class FMenuPointerInputProcessor : public IInputProcessor
	{
	public:
		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication& Slate, const FPointerEvent& Event) override
		{
			if (Event.IsTouchEvent())
			{
				return false;
			}

			const ULocalPlayer* LocalPlayer = FindMenuPlayer(Event);
			const FKey Button = Event.GetEffectingButton();
			if (!LocalPlayer || !TerUIInput::IsActionKey(LocalPlayer, TerPlayerTags::Input_UI_Back, Button))
			{
				return false;
			}

			const TSharedPtr<SViewport> Viewport = LocalPlayer->ViewportClient->GetGameViewportWidget();
			const FWidgetPath PointerPath = Slate.LocateWindowUnderMouse(
				Event.GetScreenSpacePosition(), Slate.GetInteractiveTopLevelWindows(), false, Event.GetUserIndex());
			if (!Viewport || !PointerPath.ContainsWidget(Viewport.Get()))
			{
				return false;
			}

			// 메뉴가 이미 사용하는 뒤로가기 경로에 매핑된 버튼을 전달한다.
			const FKeyEvent BackEvent(Button, Event.GetModifierKeys(), Event.GetInputDeviceId(),
				false, 0, 0, Event.GetUserIndex());
			return Slate.ProcessKeyDownEvent(BackEvent);
		}
	};

	TSharedPtr<FMenuPointerInputProcessor> MenuPointerInputProcessor;
}

bool TerUIInput::IsActionKey(const ULocalPlayer* LocalPlayer, const FGameplayTag& ActionTag, const FKey& Key)
{
	const UTerInputConfig* Config = TerUIInputPrivate::GetConfig(LocalPlayer);
	const UInputAction* Action = Config && Key.IsValid() ? Config->FindUIInputAction(ActionTag) : nullptr;
	if (!Action)
	{
		return false;
	}
	const UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	const UEnhancedInputUserSettings* Settings = Input ? Input->GetUserSettings() : nullptr;
	const UEnhancedPlayerMappableKeyProfile* Profile = Settings ? Settings->GetActiveKeyProfile() : nullptr;
	for (const UInputMappingContext* Context : Config->UIMappings)
	{
		if (!Context)
		{
			continue;
		}
		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			if (Mapping.Action == Action && TerUIInputPrivate::GetMappedKey(Profile, Mapping) == Key)
			{
				return true;
			}
		}
	}
	return false;
}

bool TerUIInput::IsActionKey(const UUserWidget& Widget, const FGameplayTag& ActionTag, const FKey& Key)
{
	return IsActionKey(Widget.GetOwningLocalPlayer(), ActionTag, Key);
}

EUINavigation TerUIInput::GetDirection(const ULocalPlayer* LocalPlayer, const FKey& Key)
{
	if (IsActionKey(LocalPlayer, TerPlayerTags::Input_UI_Navigate_Up, Key)) { return EUINavigation::Up; }
	if (IsActionKey(LocalPlayer, TerPlayerTags::Input_UI_Navigate_Down, Key)) { return EUINavigation::Down; }
	if (IsActionKey(LocalPlayer, TerPlayerTags::Input_UI_Navigate_Left, Key)) { return EUINavigation::Left; }
	if (IsActionKey(LocalPlayer, TerPlayerTags::Input_UI_Navigate_Right, Key)) { return EUINavigation::Right; }
	return EUINavigation::Invalid;
}

EUINavigation TerUIInput::GetDirection(const UUserWidget& Widget, const FKey& Key)
{
	return GetDirection(Widget.GetOwningLocalPlayer(), Key);
}

bool UTerUIInputSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UTerUIInputSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	InputConfig = GetDefault<UTerInputSettings>()->PlayerInputConfig.Get();
	if (!InputConfig && !GetDefault<UTerInputSettings>()->PlayerInputConfig.IsNull())
	{
		InputConfigLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			GetDefault<UTerInputSettings>()->PlayerInputConfig.ToSoftObjectPath(),
			FStreamableDelegate::CreateUObject(this, &ThisClass::HandleInputConfigLoaded));
	}

	if (FSlateApplication::IsInitialized() && TerUIInputPrivate::InstalledCount++ == 0)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		TerUIInputPrivate::PreviousConfig = Slate.GetNavigationConfig();
		Slate.SetNavigationConfig(MakeShared<TerUIInputPrivate::FMenuNavigationConfig>());
		TerUIInputPrivate::MenuPointerInputProcessor = MakeShared<TerUIInputPrivate::FMenuPointerInputProcessor>();
		Slate.RegisterInputPreProcessor(TerUIInputPrivate::MenuPointerInputProcessor, EInputPreProcessorType::PreEngine);
	}
}

void UTerUIInputSubsystem::HandleInputConfigLoaded()
{
	InputConfig = GetDefault<UTerInputSettings>()->PlayerInputConfig.Get();
	InputConfigLoadHandle.Reset();
	if (!InputConfig)
	{
		UE_LOG(LogTer, Warning, TEXT("TerUIInput: input config could not be loaded."));
	}
}

void UTerUIInputSubsystem::Deinitialize()
{
	if (FSlateApplication::IsInitialized() && TerUIInputPrivate::InstalledCount > 0 && --TerUIInputPrivate::InstalledCount == 0)
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(TerUIInputPrivate::MenuPointerInputProcessor);
		TerUIInputPrivate::MenuPointerInputProcessor.Reset();
		if (TerUIInputPrivate::PreviousConfig)
		{
			FSlateApplication::Get().SetNavigationConfig(TerUIInputPrivate::PreviousConfig.ToSharedRef());
		}
		TerUIInputPrivate::PreviousConfig.Reset();
	}
	if (InputConfigLoadHandle)
	{
		InputConfigLoadHandle->CancelHandle();
		InputConfigLoadHandle.Reset();
	}
	InputConfig = nullptr;
	Super::Deinitialize();
}
