#pragma once

#include "GameFramework/CheatManager.h"
#include "TerCinematicCheatExtension.generated.h"

class ULevelSequencePlayer;

/** Development-only console helpers for testing level sequences in PIE. Frames are in each sequence's display rate. */
UCLASS()
class TERGAME_API UTerCinematicCheatExtension : public UCheatManagerExtension
{
	GENERATED_BODY()
public:
	/** Lists every level sequence actor: frame, range, rate, state, the shot/sub-sequence under the playhead, and the view target. */
	UFUNCTION(Exec)
	void TerSeqStatus();
	/** TerSeqJump <Frame> [NameFilter]: moves a sequence to Frame and keeps playing; events after Frame still fire. */
	UFUNCTION(Exec)
	void TerSeqJump(int32 Frame, const FString& NameFilter = TEXT(""));
	/** TerSeqRate <Rate> [NameFilter]: sequence-only play rate (1 = normal). */
	UFUNCTION(Exec)
	void TerSeqRate(float Rate, const FString& NameFilter = TEXT(""));
	/** TerSeqPause [NameFilter]: toggles pause on a sequence. */
	UFUNCTION(Exec)
	void TerSeqPause(const FString& NameFilter = TEXT(""));
	/** Presses Start on the in-level main menu (same path as the button), so the title flow goes to the game start cinematic. */
	UFUNCTION(Exec)
	void TerTitleSkip();

private:
	/** NameFilter matches the sequence name (substring). Empty prefers a playing sequence, then a paused one. */
	ULevelSequencePlayer* FindPlayer(const FString& NameFilter) const;
};
