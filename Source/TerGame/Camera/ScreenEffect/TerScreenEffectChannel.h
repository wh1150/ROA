#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TerScreenEffectChannel.generated.h"

struct FTerScreenEffectContext;
struct FTerScreenEffectState;
class UTerScreenEffectChannel;

/** A rejected request retains its channel with generation zero until the element restarts. */
struct FTerScreenEffectClaim
{
	TWeakObjectPtr<UTerScreenEffectChannel> Channel;
	uint64 Generation = 0;

	void Release();
};

/** One exclusive resource owner per channel class and camera runtime. */
UCLASS(Abstract)
class TERGAME_API UTerScreenEffectChannel : public UObject
{
	GENERATED_BODY()

public:
	void Drive(const FTerScreenEffectContext& Context, FTerScreenEffectState& State);
	void Release(uint64 ClaimGeneration);
	bool PrepareHandoff(uint64 ClaimGeneration);
	void Clear();
	virtual int32 GetSubmissionOrder() const;
	virtual void Submit(const FTerScreenEffectContext& Context);

protected:
	virtual bool Start(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) PURE_VIRTUAL(UTerScreenEffectChannel::Start, return false;);
	virtual void Update(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) PURE_VIRTUAL(UTerScreenEffectChannel::Update, );
	virtual void Stop() PURE_VIRTUAL(UTerScreenEffectChannel::Stop, );

private:
	uint64 Generation = 0;
	bool bActive = false;
	bool bHandoffPending = false;
};
