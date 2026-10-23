#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerSequenceCameraData.generated.h"

class ULevelSequence;

/** Authored sequence set for one camera request profile. */
USTRUCT(BlueprintType)
struct FTerSequenceCameraProfile
{
	GENERATED_BODY()

	/** Plays once when gameplay enters this profile. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sequence")
	TObjectPtr<ULevelSequence> EntrySequence;

	/** Repeats after Entry or a profile transition completes. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sequence")
	TObjectPtr<ULevelSequence> IdleSequence;

	/** Optional camera-only sequence played while the mode blends out. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sequence")
	TObjectPtr<ULevelSequence> ExitSequence;

	/** Camera blend used when no authored (From, To) transition exists. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sequence", meta=(ClampMin="0.0", Units="s"))
	float FallbackBlendTime = 0.35f;
};

/** Optional authored transition between two profiles. */
USTRUCT(BlueprintType)
struct FTerSequenceCameraTransition
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag FromProfileTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag ToProfileTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition")
	TObjectPtr<ULevelSequence> Sequence;

	// --- 같은 카메라 전환을 끝 프레임부터 역재생한다. 반대 방향의 시퀀스 중복 저작을 피한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition")
	bool bPlayReverse = false;

	/** Camera blend from the previous evaluated view into this transition. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Transition", meta=(ClampMin="0.0", Units="s"))
	float BlendInTime = 0.2f;
};

/** Designer-authored sequence catalog selected by a Sequence camera mode Blueprint. */
UCLASS(BlueprintType)
class TERGAME_API UTerSequenceCameraData : public UDataAsset
{
	GENERATED_BODY()

public:
	const FTerSequenceCameraProfile* FindProfile(const FGameplayTag& ProfileTag) const;
	const FTerSequenceCameraTransition* FindTransition(
		const FGameplayTag& FromProfileTag,
		const FGameplayTag& ToProfileTag) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sequence Camera", meta=(Categories="Ter.Camera.Profile"))
	TMap<FGameplayTag, FTerSequenceCameraProfile> Profiles;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sequence Camera")
	TArray<FTerSequenceCameraTransition> Transitions;
};
