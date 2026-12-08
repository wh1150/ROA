#include "Player/Combat/TerPlayerCombatStateComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Character/TerCharacter.h"
#include "Combat/Message/TerEnemyDeathMessage.h"
#include "Combat/Message/TerEnemyPlayerDetectedMessage.h"
#include "Combat/Message/TerEnemyPlayerLostMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerTags.h"
#include "Sound/TerMusicRegionSubsystem.h"
#include "World/Event/TerEventTrainingDummy.h"

UTerPlayerCombatStateComponent::UTerPlayerCombatStateComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UTerPlayerCombatStateComponent::IsInCombat() const
{
	return bInCombat;
}

void UTerPlayerCombatStateComponent::GetCombatOpponents(TArray<TObjectPtr<AActor>>& OutOpponents) const
{
	OutOpponents.Reset();
	if (!bInCombat)
	{
		return;
	}

	for (const FEnemyEvidence& Entry : Enemies)
	{
		if (AActor* Enemy = Entry.Enemy.Get(); IsValid(Enemy))
		{
			OutOpponents.Add(Enemy);
		}
	}
}

void UTerPlayerCombatStateComponent::BeginPlay()
{
	Super::BeginPlay();

	if (ATerCharacter* Character = Cast<ATerCharacter>(GetOwner()))
	{
		InitializeWithAbilitySystem(Character->GetAbilitySystemComponent());
	}
}

void UTerPlayerCombatStateComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

void UTerPlayerCombatStateComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* AbilitySystem)
{
	if (bEndingPlay || bUninitializing || !AbilitySystem || !GetOwner()->HasAuthority()
		|| AbilitySystem->GetAvatarActor() != GetOwner())
	{
		return;
	}

	if (bAcceptingInput && PlayerASC.Get() == AbilitySystem)
	{
		return;
	}

	UninitializeFromAbilitySystem();
	if (bEndingPlay || !IsValid(AbilitySystem) || AbilitySystem->GetAvatarActor() != GetOwner())
	{
		return;
	}

	PlayerASC = AbilitySystem;
	bAcceptingInput = true;
	ExchangeEventTags.Reset();
	ExchangeEventTags.AddTag(TerPlayerEventTags::Attack_Hit);
	ExchangeEventTags.AddTag(TerPlayerEventTags::Damaged);
	ExchangeEventHandle = AbilitySystem->AddGameplayEventTagContainerDelegate(
		ExchangeEventTags,
		FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::HandleExchange));
	DeathTagHandle = AbilitySystem->RegisterGameplayTagEvent(
		TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).AddUObject(
			this, &ThisClass::HandlePlayerDeath);

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		DetectedListener = Messages.RegisterListener(
			TerCombatGameplayTags::Event_PlayerDetected, this, &ThisClass::HandleDetected);
		LostListener = Messages.RegisterListener(
			TerCombatGameplayTags::Event_PlayerLost, this, &ThisClass::HandleLost);
		EnemyDeathListener = Messages.RegisterListener(
			TerCombatGameplayTags::Event_EnemyDeath, this, &ThisClass::HandleEnemyDeath);
	}

	if (IsPlayerDead())
	{
		ResetForDeath();
	}
}

void UTerPlayerCombatStateComponent::UninitializeFromAbilitySystem()
{
	if (bUninitializing)
	{
		return;
	}

	bUninitializing = true;
	bAcceptingInput = false;
	ClearTimers();
	DetectedListener.Unregister();
	LostListener.Unregister();
	EnemyDeathListener.Unregister();
	if (UAbilitySystemComponent* ASC = PlayerASC.Get())
	{
		ASC->RemoveGameplayEventTagContainerDelegate(ExchangeEventTags, ExchangeEventHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead,
			EGameplayTagEventType::NewOrRemoved).Remove(DeathTagHandle);
	}
	ExchangeEventHandle.Reset();
	DeathTagHandle.Reset();
	Enemies.Reset();
	bEvidenceInCombat = false;
	bDebugOverrideEnabled = false;
	bDebugInCombat = false;

	// Keep the old ASC available until Ended and our loose-tag contribution are released.
	SetCombatState(false);
	bOwnsInCombatTag = false;
	PlayerASC.Reset();
	bUninitializing = false;
}

bool UTerPlayerCombatStateComponent::HasCurrentAvatar() const
{
	const UAbilitySystemComponent* ASC = PlayerASC.Get();
	return ASC && ASC->GetAvatarActor() == GetOwner();
}

bool UTerPlayerCombatStateComponent::IsPlayerDead() const
{
	const UAbilitySystemComponent* ASC = PlayerASC.Get();
	return ASC && ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
}

bool UTerPlayerCombatStateComponent::CanProcessInput() const
{
	return bAcceptingInput && HasCurrentAvatar() && !IsPlayerDead();
}

bool UTerPlayerCombatStateComponent::IsLivingEnemy(const AActor* Enemy) const
{
	if (!IsValid(Enemy) || Enemy == GetOwner() || Cast<ITerEventTrainingDummy>(Enemy))
	{
		return false;
	}

	const UAbilitySystemComponent* EnemyASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Enemy);
	return !EnemyASC || !EnemyASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
}

UTerPlayerCombatStateComponent::FEnemyEvidence& UTerPlayerCombatStateComponent::FindOrAddEnemy(AActor* Enemy)
{
	const TWeakObjectPtr<AActor> Identity(Enemy);
	for (FEnemyEvidence& Entry : Enemies)
	{
		if (Entry.Enemy.HasSameIndexAndSerialNumber(Identity))
		{
			return Entry;
		}
	}

	FEnemyEvidence& Entry = Enemies.AddDefaulted_GetRef();
	Entry.Enemy = Enemy;
	return Entry;
}

void UTerPlayerCombatStateComponent::HandleDetected(FGameplayTag Channel, const FTerEnemyPlayerDetectedMessage& Message)
{
	if (!CanProcessInput() || Message.TargetPlayer != GetOwner() || !IsLivingEnemy(Message.DiscovererCharacter))
	{
		return;
	}

	FindOrAddEnemy(Message.DiscovererCharacter).bDetected = true;
	EvaluateCombat();
}

void UTerPlayerCombatStateComponent::HandleLost(FGameplayTag Channel, const FTerEnemyPlayerLostMessage& Message)
{
	if (!CanProcessInput() || Message.TargetPlayer != GetOwner() || !Message.Instigator)
	{
		return;
	}

	// Lost can name a pending-destruction enemy; compare weak identities without dereferencing it.
	const TWeakObjectPtr<AActor> Identity(Message.Instigator.Get());
	for (FEnemyEvidence& Entry : Enemies)
	{
		if (Entry.Enemy.HasSameIndexAndSerialNumber(Identity))
		{
			Entry.bDetected = false;
			break;
		}
	}
	EvaluateCombat();
}

void UTerPlayerCombatStateComponent::HandleEnemyDeath(FGameplayTag Channel, const FTerEnemyDeathMessage& Message)
{
	if (!CanProcessInput() || !Message.Instigator)
	{
		return;
	}

	const TWeakObjectPtr<AActor> Identity(Message.Instigator.Get());
	Enemies.RemoveAll([&Identity](const FEnemyEvidence& Entry)
	{
		return Entry.Enemy.HasSameIndexAndSerialNumber(Identity);
	});
	EvaluateCombat();
}

void UTerPlayerCombatStateComponent::HandleExchange(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
	if (!CanProcessInput() || !Payload)
	{
		return;
	}

	const AActor* Enemy = nullptr;
	if (EventTag == TerPlayerEventTags::Attack_Hit)
	{
		Enemy = Payload->Target.Get();
	}
	else if (EventTag == TerPlayerEventTags::Damaged)
	{
		Enemy = Payload->Instigator.Get();
	}

	if (!IsLivingEnemy(Enemy))
	{
		return;
	}

	FindOrAddEnemy(const_cast<AActor*>(Enemy)).LastExchangeTime = GetWorld()->GetTimeSeconds();
	EvaluateCombat();
}

void UTerPlayerCombatStateComponent::HandlePlayerDeath(FGameplayTag Tag, int32 NewCount)
{
	if (bAcceptingInput && HasCurrentAvatar() && NewCount > 0)
	{
		ResetForDeath();
	}
}

void UTerPlayerCombatStateComponent::ResetForDeath()
{
	ClearTimers();
	Enemies.Reset();
	bEvidenceInCombat = false;
	bDebugOverrideEnabled = false;
	bDebugInCombat = false;
	SetCombatState(false);
}

void UTerPlayerCombatStateComponent::SetDebugCombatOverride(bool bEnabled, bool bForcedInCombat)
{
	if (!CanProcessInput())
	{
		return;
	}

	bDebugOverrideEnabled = bEnabled;
	bDebugInCombat = bForcedInCombat;
	EvaluateCombat();
}

void UTerPlayerCombatStateComponent::EvaluateCombat()
{
	if (!bAcceptingInput || !HasCurrentAvatar())
	{
		return;
	}
	if (IsPlayerDead())
	{
		ResetForDeath();
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	Enemies.RemoveAll([this, Now](const FEnemyEvidence& Entry)
	{
		return !IsLivingEnemy(Entry.Enemy.Get())
			|| (!Entry.bDetected && Now - Entry.LastExchangeTime >= ExchangeExpireSeconds);
	});

	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(ExchangeExpiryTimer);
	if (!Enemies.IsEmpty())
	{
		bEvidenceInCombat = true;
		Timers.ClearTimer(ExitGraceTimer);
		double NextExpiry = TNumericLimits<double>::Max();
		for (const FEnemyEvidence& Entry : Enemies)
		{
			if (!Entry.bDetected)
			{
				NextExpiry = FMath::Min(NextExpiry, Entry.LastExchangeTime + ExchangeExpireSeconds - Now);
			}
		}
		if (NextExpiry != TNumericLimits<double>::Max())
		{
			Timers.SetTimer(ExchangeExpiryTimer, this, &ThisClass::EvaluateCombat,
				FMath::Max(static_cast<float>(NextExpiry), 0.001f), false);
		}
		if (!Timers.IsTimerActive(SafetyTimer))
		{
			Timers.SetTimer(SafetyTimer, this, &ThisClass::EvaluateCombat, 0.5f, true);
		}
	}
	else
	{
		Timers.ClearTimer(SafetyTimer);
		if (bEvidenceInCombat && !Timers.IsTimerActive(ExitGraceTimer))
		{
			if (ExitGraceSeconds > 0.0f)
			{
				Timers.SetTimer(ExitGraceTimer, this, &ThisClass::HandleExitGraceElapsed, ExitGraceSeconds, false);
			}
			else
			{
				bEvidenceInCombat = false;
			}
		}
	}

	UpdateCombatState();
}

void UTerPlayerCombatStateComponent::HandleExitGraceElapsed()
{
	// Recheck even if the expiry and a message are dispatched in the same frame.
	bEvidenceInCombat = false;
	EvaluateCombat();
}

void UTerPlayerCombatStateComponent::UpdateCombatState()
{
	bool bDesiredInCombat = bEvidenceInCombat;
	if (bDebugOverrideEnabled)
	{
		bDesiredInCombat = bDebugInCombat;
	}
	SetCombatState(bDesiredInCombat);
}

void UTerPlayerCombatStateComponent::SetCombatState(bool bNewInCombat)
{
	if (bInCombat == bNewInCombat)
	{
		if (bInCombat)
		{
			UpdateMusic();
		}
		PublishCombatOpponents();
		return;
	}

	bInCombat = bNewInCombat;
	const uint32 Revision = ++StateRevision;
	if (bInCombat)
	{
		UpdateMusic();
	}
	else
	{
		if (LastRequestedMusicTag.IsValid() && GetWorld())
		{
			if (UTerMusicRegionSubsystem* Regions = GetWorld()->GetSubsystem<UTerMusicRegionSubsystem>())
			{
				Regions->ClearBossMusic(Cast<APawn>(GetOwner()));
			}
		}
		LastRequestedMusicTag = FGameplayTag();
	}

	if (UAbilitySystemComponent* ASC = PlayerASC.Get())
	{
		if (bInCombat && HasCurrentAvatar() && !bOwnsInCombatTag)
		{
			bOwnsInCombatTag = true;
			ASC->AddLooseGameplayTag(TerPlayerTags::State_InCombat);
		}
		else if (!bInCombat && bOwnsInCombatTag)
		{
			// Remove only this component's count, including a late old-pawn teardown.
			bOwnsInCombatTag = false;
			ASC->RemoveLooseGameplayTag(TerPlayerTags::State_InCombat);
		}
	}
	if (StateRevision != Revision)
	{
		return;
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerCombatStateMessage Message;
		Message.Instigator = GetOwner();
		Message.bInCombat = bInCombat;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_CombatState, Message);
	}
	if (StateRevision == Revision)
	{
		PublishCombatOpponents();
	}
	if (StateRevision != Revision || !HasCurrentAvatar())
	{
		return;
	}

	FGameplayEventData Payload;
	Payload.Instigator = GetOwner();
	Payload.Target = GetOwner();
	FGameplayTag EventTag = TerPlayerEventTags::Combat_Ended;
	if (bInCombat)
	{
		EventTag = TerPlayerEventTags::Combat_Started;
	}
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(PlayerASC->GetOwnerActor(), EventTag, Payload);
}

void UTerPlayerCombatStateComponent::PublishCombatOpponents()
{
	if (!UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	int32 MatchingOpponents = 0;
	bool bListChanged = false;
	if (bInCombat)
	{
		for (const FEnemyEvidence& Entry : Enemies)
		{
			if (!Entry.Enemy.IsValid())
			{
				continue;
			}

			if (!PublishedOpponents.IsValidIndex(MatchingOpponents) ||
				!PublishedOpponents[MatchingOpponents].HasSameIndexAndSerialNumber(Entry.Enemy))
			{
				bListChanged = true;
				break;
			}
			++MatchingOpponents;
		}
	}
	if (!bListChanged && MatchingOpponents == PublishedOpponents.Num())
	{
		return;
	}

	FTerCombatOpponentsMessage Message;
	GetCombatOpponents(Message.Opponents);
	PublishedOpponents.Reset(Message.Opponents.Num());
	for (AActor* Opponent : Message.Opponents)
	{
		PublishedOpponents.Add(Opponent);
	}
	Message.Instigator = GetOwner();
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_CombatOpponents, Message);
}

void UTerPlayerCombatStateComponent::UpdateMusic()
{
	if (!bInCombat || !HasCurrentAvatar())
	{
		return;
	}

	FGameplayTag MusicTag;
	bool bHasLivingEnemy = false;
	for (const FEnemyEvidence& Entry : Enemies)
	{
		const AActor* Enemy = Entry.Enemy.Get();
		if (!IsLivingEnemy(Enemy))
		{
			continue;
		}

		bHasLivingEnemy = true;
		const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(Enemy);
		if (Boss && Boss->GetCombatMusicTag().IsValid())
		{
			MusicTag = Boss->GetCombatMusicTag();
			break;
		}
	}
	if (!bHasLivingEnemy && LastRequestedMusicTag.IsValid())
	{
		MusicTag = LastRequestedMusicTag;
	}

	if (MusicTag == LastRequestedMusicTag)
	{
		return;
	}
	if (UTerMusicRegionSubsystem* Regions = GetWorld()->GetSubsystem<UTerMusicRegionSubsystem>())
	{
		APawn* Pawn = Cast<APawn>(GetOwner());
		if (MusicTag.IsValid())
		{
			if (!Regions->SetBossMusic(Pawn, MusicTag, MusicFadeInSeconds, MusicFadeOutSeconds))
			{
				return;
			}
		}
		else
		{
			Regions->ClearBossMusic(Pawn);
		}
		LastRequestedMusicTag = MusicTag;
	}
}

void UTerPlayerCombatStateComponent::ClearTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ExitGraceTimer);
		World->GetTimerManager().ClearTimer(ExchangeExpiryTimer);
		World->GetTimerManager().ClearTimer(SafetyTimer);
	}
}
