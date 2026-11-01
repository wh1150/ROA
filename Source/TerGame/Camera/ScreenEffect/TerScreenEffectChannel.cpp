#include "Camera/ScreenEffect/TerScreenEffectChannel.h"

#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"

void FTerScreenEffectClaim::Release()
{
	UTerScreenEffectChannel* Owner = Channel.Get();
	const uint64 PreviousGeneration = Generation;
	Channel.Reset();
	Generation = 0;
	if (Owner)
	{
		Owner->Release(PreviousGeneration);
	}
}

void UTerScreenEffectChannel::Drive(const FTerScreenEffectContext& Context, FTerScreenEffectState& State)
{
	FTerScreenEffectClaim& Claim = State.Claim;
	const bool bNewClaim = !Claim.Channel.IsValid();
	if (!bNewClaim && (Claim.Channel.Get() != this || Claim.Generation != Generation || !bActive))
	{
		return;
	}

	if (bNewClaim || bHandoffPending)
	{
		if (!Start(Context, State))
		{
			if (!bNewClaim)
			{
				Claim.Release();
			}
			Claim.Channel = this;
			Claim.Generation = 0;
			return;
		}

		bHandoffPending = false;
		++Generation;
		bActive = true;
		Claim.Channel = this;
		Claim.Generation = Generation;
	}

	Update(Context, State);
}

void UTerScreenEffectChannel::Release(uint64 ClaimGeneration)
{
	if (ClaimGeneration != 0 && ClaimGeneration == Generation && bActive)
	{
		Clear();
	}
}

bool UTerScreenEffectChannel::PrepareHandoff(uint64 ClaimGeneration)
{
	if (ClaimGeneration != 0 && ClaimGeneration == Generation && bActive)
	{
		bHandoffPending = true;
		return true;
	}
	return false;
}

void UTerScreenEffectChannel::Clear()
{
	++Generation;
	bActive = false;
	bHandoffPending = false;
	Stop();
}

int32 UTerScreenEffectChannel::GetSubmissionOrder() const
{
	return 0;
}

void UTerScreenEffectChannel::Submit(const FTerScreenEffectContext& Context)
{
}
