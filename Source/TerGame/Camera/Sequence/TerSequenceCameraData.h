#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Misc/FrameTime.h"
#include "TerSequenceCameraData.generated.h"

class ULevelSequence;

// --- 프로필 태그 마커로 연결한 순환 경로. 마지막 마커는 첫 구도를 한 바퀴 뒤에서 반복한다.
struct FTerSequenceCameraPath
{
	ULevelSequence* Sequence = nullptr;
	FGameplayTag AnchorProfile;
	TArray<FFrameTime> Stops;
	int32 TargetIndex = INDEX_NONE;
};

/** Authored sequence set for one camera request profile. */
USTRUCT(BlueprintType)
struct FTerSequenceCameraProfile
{
	GENERATED_BODY()

	/** Plays once when gameplay enters this profile. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sequence")
	TObjectPtr<ULevelSequence> EntrySequence;

	/** 기본은 반복 재생. Use Profile Path가 켜져 있으면 선택한 프로필 마커까지 구간 재생한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sequence")
	TObjectPtr<ULevelSequence> IdleSequence;

	// --- 순환 경로는 전체 반복 대신 선택한 프로필 마커에서 정지한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sequence",
		meta=(ToolTip="활성화하면 Idle Sequence를 순환 카메라 경로로 사용합니다. 경로 설정이 잘못되어도 전체 루프를 재생하지 않습니다."))
	bool bUseProfilePath = false;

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
	bool ResolveProfilePath(FGameplayTag ProfileTag, FTerSequenceCameraPath& OutPath) const;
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
