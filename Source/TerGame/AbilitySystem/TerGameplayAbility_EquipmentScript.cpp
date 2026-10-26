#include "AbilitySystem/TerGameplayAbility_EquipmentScript.h"
#include "Items/Equipment/TerEquipmentValidation.h"

#include "AbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_EquipmentScript)

UTerGameplayAbility_EquipmentScript::UTerGameplayAbility_EquipmentScript()
{
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
}

void UTerGameplayAbility_EquipmentScript::OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	if (IsActive() && ScriptAvatar.Get() != (ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, true);
	}
	Super::OnAvatarSet(ActorInfo, Spec);
}

bool UTerGameplayAbility_EquipmentScript::IsScriptRunning() const
{
	return bScriptRunning && IsActive() && ScriptASC.IsValid() && ScriptAvatar.IsValid()
		&& ScriptASC->GetAvatarActor() == ScriptAvatar.Get();
}

void UTerGameplayAbility_EquipmentScript::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	FName ItemRowName;
	FGameplayTag SetTag;
	if (!ActorInfo || !ActorInfo->IsNetAuthority() || !ActorInfo->AvatarActor.IsValid()
		|| !ResolveSourceKeys(GetSourceObject(Handle, ActorInfo), ItemRowName, SetTag))
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(TerEquipmentValidation::Path(this, TEXT("EquipmentScript.Source")), TEXT("스크립트 실행 권한, 아바타 또는 source가 유효하지 않음")));
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}
	ScriptASC = ActorInfo->AbilitySystemComponent;
	ScriptAvatar = ActorInfo->AvatarActor;
	bScriptRunning = true;
	++ScriptGeneration;
	if (!StartScript(ItemRowName, SetTag) || !IsScriptRunning())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}
	TArray<FSoftObjectPath> Assets;
	GetPreloadAssets(Assets);
	if (!Assets.IsEmpty()) PresentationHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Assets);
	SubscribedTags = EventTags;
	EventHandle = ScriptASC->AddGameplayEventTagContainerDelegate(SubscribedTags,
		FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::ReceiveEvent));
	DeadHandle = ScriptASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &ThisClass::HandleDeadTag);
	ScriptAvatar->OnEndPlay.AddDynamic(this, &ThisClass::HandleAvatarEndPlay);
}

void UTerGameplayAbility_EquipmentScript::ReceiveEvent(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
	if (!Payload || !IsScriptRunning() || bHandlingEvent) return;
	TGuardValue<bool> Guard(bHandlingEvent, true);
	HandleScriptEvent(EventTag, *Payload);
}

void UTerGameplayAbility_EquipmentScript::HandleDeadTag(FGameplayTag Tag, int32 Count)
{
	if (Count > 0 && IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, true);
}

void UTerGameplayAbility_EquipmentScript::HandleAvatarEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, true);
}

void UTerGameplayAbility_EquipmentScript::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	bScriptRunning = false;
	++ScriptGeneration;
	if (auto* ASC = ScriptASC.Get())
	{
		ASC->RemoveGameplayEventTagContainerDelegate(SubscribedTags, EventHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(DeadHandle);
	}
	if (auto* Avatar = ScriptAvatar.Get()) Avatar->OnEndPlay.RemoveDynamic(this, &ThisClass::HandleAvatarEndPlay);
	EventHandle.Reset();
	DeadHandle.Reset();
	SubscribedTags.Reset();
	StopScript();
	if (PresentationHandle) PresentationHandle->CancelHandle();
	PresentationHandle.Reset();
	ScriptAvatar.Reset();
	ScriptASC.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
