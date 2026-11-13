#include "World/Event/TerEventActiveActor.h"

#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

ATerEventActiveActor::ATerEventActiveActor()
{
	PrimaryActorTick.bCanEverTick = false;
}

void ATerEventActiveActor::BeginPlay()
{
	bEndingPlay = false;
	bEventActive = bStartActive;
	Super::BeginPlay();

	if (bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}

	if (HasAuthority() && UGameplayMessageSubsystem::HasInstance(this))
	{
		ResetListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerWorldResetMessage>(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	}

	OnEventActiveChanged(bEventActive, true);
}

void ATerEventActiveActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	ResetListener.Unregister();
	Super::EndPlay(EndPlayReason);
}

void ATerEventActiveActor::SetEventActive_Implementation(bool bActive, bool bImmediate)
{
	if (!HasAuthority() || bEndingPlay || IsActorBeingDestroyed() || bEventActive == bActive)
	{
		return;
	}

	bEventActive = bActive;
	OnEventActiveChanged(bEventActive, bImmediate);
}

bool ATerEventActiveActor::IsEventActive_Implementation() const
{
	return bEventActive;
}

void ATerEventActiveActor::OnEventActiveChanged_Implementation(bool bActive, bool bImmediate)
{
}

void ATerEventActiveActor::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (Message.World != GetWorld() || !HasAuthority() || bEndingPlay || IsActorBeingDestroyed()
		|| !bRestoreOnWorldReset)
	{
		return;
	}

	ITerEventActivatable::Execute_SetEventActive(this, bStartActive, true);
}
