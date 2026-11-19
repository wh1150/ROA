#include "QTE/TerQTEGate.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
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

	FRichCurve Curve;
	Curve.AddKey(0.0f, Params.TimeMultiplier);
	SlowMotionHandle = TimeControl->RequestSlowMotion(Curve, TerQTEGatePrivate::HoldDuration, Params.Priority);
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

void UTerQTEGate::Restore(ETerQTEPromptEndReason Reason, bool bPublishPrompt)
{
	if (!bActive)
	{
		return;
	}
	bActive = false;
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
	}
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
