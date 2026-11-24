#include "QTE/TerQTEGate.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Player/TerPlayerTags.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "UI/QTE/TerQTEPromptWidget.h"
#include "Components/InputComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "QTE/TerQTETags.h"
#include "QTE/TerQTETypes.h"
#include "UObject/StrongObjectPtr.h"

namespace TerQTEGatePrivate
{
	// Real-time seconds; the caller releases the handle long before this, it only bounds a leaked request.
	constexpr float HoldDuration = 3600.0f;
}

bool UTerQTEGate::Start(const FTerQTEGateParams& Params, FSimpleDelegate OnInput)
{
	if (bActive || !IsValid(Params.Player) || !Params.InputTag.IsValid()
		|| !FMath::IsFinite(Params.TimeMultiplier) || Params.TimeMultiplier <= 0.0f)
	{
		return false;
	}
	UWorld* World = Params.Player->GetWorld();
	UTerTimeControlSubsystem* TimeControl = World && World->IsGameWorld()
		? World->GetSubsystem<UTerTimeControlSubsystem>() : nullptr;
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Params.Player);
	if (!TimeControl || !ASC)
	{
		return false;
	}

	GateWorld = World;
	PlayerASC = ASC;
	PromptPlayer = Params.Player->GetController<APlayerController>();
	InputTag = Params.InputTag;
	PromptId = Params.PromptId;
	GateId = FGuid::NewGuid();
	OnInputDelegate = MoveTemp(OnInput);
	bActive = true;

	// Only a new application counts: a tag that is already held must be released and applied again.
	InputTagHandle = ASC->RegisterGameplayTagEvent(InputTag, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &ThisClass::HandleInputTagChanged);
	// A dash already in progress (or a jump preventing a new dash) cannot add its owned tag again.
	// A fresh matching press must still release the gate so normal movement can finish.
	RawInputTag = InputTag;
	if (InputTag == TerPlayerTags::State_Action_Dash) { RawInputTag = TerPlayerTags::Input_Dash; }
	else if (InputTag == TerPlayerTags::State_Action_Guard) { RawInputTag = TerPlayerTags::Input_Guard; }
	RawInputASC = Cast<UTerPlayerAbilitySystemComponent>(ASC);
	if (Params.InputKey.IsValid() && PromptPlayer.IsValid() && PromptPlayer->IsLocalController())
	{
		KeyInput = NewObject<UInputComponent>(PromptPlayer.Get(), TEXT("QTEKeyInput"));
		KeyInput->Priority = 1000;
		KeyInput->RegisterComponent();
		KeyInput->BindKey(Params.InputKey, IE_Pressed, this, &ThisClass::HandleKeyPressed).bConsumeInput = true;
		PromptPlayer->PushInputComponent(KeyInput);
	}
	else if (!Params.InputKey.IsValid() && RawInputASC.IsValid())
	{
		RawInputHandle = RawInputASC->OnInputTagPressed.AddUObject(this, &ThisClass::SubmitInput);
	}

	for (AActor* Actor : Params.FreezeActors)
	{
		const ACharacter* Character = Cast<ACharacter>(Actor);
		UAnimInstance* AnimInstance = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
		FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetActiveMontageInstance() : nullptr;
		if (Instance && Instance->Montage && Instance->IsPlaying())
		{
			FFrozenMontage& Frozen = FrozenMontages.AddDefaulted_GetRef();
			Frozen.AnimInstance = AnimInstance;
			Frozen.Montage = Instance->Montage;
			Frozen.InstanceId = Instance->GetInstanceID();
			AnimInstance->Montage_Pause(Instance->Montage);
		}
	}

	if (Params.bAffectTime)
	{
		FRichCurve Curve;
		Curve.AddKey(0.0f, Params.TimeMultiplier);
		SlowMotionHandle = TimeControl->RequestSlowMotion(Curve, TerQTEGatePrivate::HoldDuration, Params.Priority);
	}
	if (Params.PromptWidgetClass && PromptPlayer.IsValid() && PromptPlayer->IsLocalController())
	{
		TArray<UUserWidget*> Widgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, Params.PromptWidgetClass, false);
		const bool bHasPrompt = Widgets.ContainsByPredicate([this](const UUserWidget* Widget)
		{
			return Widget->GetOwningPlayer() == PromptPlayer.Get()
				&& (Widget->IsInViewport() || Widget->GetParent() != nullptr);
		});
		if (!bHasPrompt)
		{
			OwnedPrompt = CreateWidget<UTerQTEPromptWidget>(PromptPlayer.Get(), Params.PromptWidgetClass);
			if (OwnedPrompt) { OwnedPrompt->AddToPlayerScreen(100); }
		}
	}
	PublishPrompt(true, ETerQTEPromptEndReason::None);
	return true;
}

void UTerQTEGate::HandleInputTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (!bActive || NewCount <= 0)
	{
		return;
	}
	const TStrongObjectPtr<UTerQTEGate> KeepAlive(this);
	FSimpleDelegate Callback = MoveTemp(OnInputDelegate);
	Restore(ETerQTEPromptEndReason::Input, true);
	Callback.ExecuteIfBound();
}

void UTerQTEGate::Cancel()
{
	OnInputDelegate.Unbind();
	Restore(ETerQTEPromptEndReason::Cancelled, true);
}

void UTerQTEGate::SubmitInput(FGameplayTag Tag)
{
	if (bActive && Tag == RawInputTag) { HandleInputTagChanged(InputTag, 1); }
}

void UTerQTEGate::HandleKeyPressed()
{
	HandleInputTagChanged(InputTag, 1);
}

void UTerQTEGate::Restore(ETerQTEPromptEndReason Reason, bool bPublishPrompt)
{
	if (!bActive)
	{
		return;
	}
	bActive = false;
	if (KeyInput)
	{
		if (PromptPlayer.IsValid()) { PromptPlayer->PopInputComponent(KeyInput); }
		KeyInput->DestroyComponent();
		KeyInput = nullptr;
	}
	if (RawInputASC.IsValid()) { RawInputASC->OnInputTagPressed.Remove(RawInputHandle); }
	RawInputASC.Reset();
	RawInputHandle.Reset();
	RawInputTag = FGameplayTag();
	if (UAbilitySystemComponent* ASC = PlayerASC.Get())
	{
		ASC->RegisterGameplayTagEvent(InputTag, EGameplayTagEventType::NewOrRemoved).Remove(InputTagHandle);
	}
	InputTagHandle.Reset();
	if (UWorld* World = GateWorld.Get())
	{
		if (UTerTimeControlSubsystem* TimeControl = World->GetSubsystem<UTerTimeControlSubsystem>())
		{
			TimeControl->CancelSlowMotion(SlowMotionHandle);
		}
	}
	SlowMotionHandle.Invalidate();
	for (const FFrozenMontage& Frozen : FrozenMontages)
	{
		UAnimInstance* AnimInstance = Frozen.AnimInstance.Get();
		UAnimMontage* Montage = Frozen.Montage.Get();
		const FAnimMontageInstance* Instance = AnimInstance && Montage
			? AnimInstance->GetActiveInstanceForMontage(Montage) : nullptr;
		// A montage replaced or stopped while frozen is not resumed.
		if (Instance && Instance->GetInstanceID() == Frozen.InstanceId)
		{
			AnimInstance->Montage_Resume(Montage);
		}
	}
	FrozenMontages.Reset();
	if (bPublishPrompt)
	{
		PublishPrompt(false, Reason);
		if (OwnedPrompt) { OwnedPrompt->RemoveFromParent(); }
	}
	OwnedPrompt = nullptr;
	PlayerASC.Reset();
	PromptPlayer.Reset();
	GateWorld.Reset();
}

void UTerQTEGate::PublishPrompt(bool bVisible, ETerQTEPromptEndReason Reason) const
{
	UWorld* World = GateWorld.Get();
	if (!World || !UGameplayMessageSubsystem::HasInstance(World))
	{
		return;
	}
	FTerQTEPromptMessage Message;
	Message.PlayerController = PromptPlayer.Get();
	Message.GateId = GateId;
	Message.PromptId = PromptId;
	Message.bVisible = bVisible;
	Message.EndReason = bVisible ? ETerQTEPromptEndReason::None : Reason;
	UGameplayMessageSubsystem::Get(World).BroadcastMessage(TerQTETags::UI_Prompt, Message);
}

bool UTerQTEGate::IsActive() const
{
	return bActive;
}

FGuid UTerQTEGate::GetGateId() const
{
	return GateId;
}

void UTerQTEGate::BeginDestroy()
{
	// Safety net only; owners cancel explicitly. Do not broadcast from garbage collection.
	OnInputDelegate.Unbind();
	Restore(ETerQTEPromptEndReason::Cancelled, false);
	Super::BeginDestroy();
}
