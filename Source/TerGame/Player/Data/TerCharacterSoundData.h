#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerCharacterSoundData.generated.h"

class USoundBase;

USTRUCT(BlueprintType)
struct TERGAME_API FTerCharacterRandomSoundSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	TObjectPtr<USoundBase> Sound = nullptr;

	/** 마스터/SFX 볼륨에 추가로 곱하는 재생 볼륨입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.0"))
	float Volume = 1.0f;

	/** 재생마다 선택하는 피치 범위입니다. Min과 Max가 같으면 고정 피치입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.01"))
	float PitchMin = 0.95f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.01"))
	float PitchMax = 1.05f;

	float GetRandomPitch() const
	{
		return FMath::FRandRange(FMath::Min(PitchMin, PitchMax), FMath::Max(PitchMin, PitchMax));
	}
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerCharacterHitSoundSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	TArray<FTerCharacterRandomSoundSettings> Sounds;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerCharacterChargeStartSoundSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	TObjectPtr<USoundBase> Sound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.0"))
	float Volume = 1.0f;

	/** 원본 사운드 길이 / 공격 데이터의 ChargeDuration으로 피치를 계산합니다. 음높이도 함께 바뀝니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	bool bMatchChargeDuration = true;

	/** 충전 시간에 재생 길이 맞추기를 끈 경우 사용하는 고정 피치입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.01", EditCondition="!bMatchChargeDuration", EditConditionHides))
	float Pitch = 1.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerCharacterFixedSoundSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	TObjectPtr<USoundBase> Sound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.0"))
	float Volume = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(ClampMin="0.01"))
	float Pitch = 1.0f;
};

UCLASS(BlueprintType)
class TERGAME_API UTerCharacterSoundData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dodge")
	FTerCharacterRandomSoundSettings Dash;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dodge")
	FTerCharacterRandomSoundSettings JustDodge;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	FTerCharacterRandomSoundSettings GuardHit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	FTerCharacterRandomSoundSettings PerfectGuard;

	/** 가드 브레이크 반응이 시작될 때 재생합니다. 볼륨과 랜덤 피치 범위를 지정합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	FTerCharacterRandomSoundSettings GuardBreak;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Charge")
	FTerCharacterChargeStartSoundSettings ChargeStart;

	/** 충전이 100% 완료되면 한 번 재생합니다. 랜덤 피치는 적용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Charge")
	FTerCharacterFixedSoundSettings ChargeEnd;

	/** 자세 붕괴와 사망을 제외하고, 방어 없이 체력 또는 재생 아머에 피해를 받았을 때 재생합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
	FTerCharacterRandomSoundSettings NormalHit;

	/** Small 자세 붕괴 반응의 피격음입니다. 직전 사운드를 제외하고 랜덤 선택합니다. 유효한 사운드가 하나뿐이면 반복됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
	TArray<FTerCharacterRandomSoundSettings> HitSmall;

	/** Middle 자세 붕괴 반응의 피격음입니다. 가드, 사망 등 별도 반응에는 적용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
	TArray<FTerCharacterRandomSoundSettings> HitMiddle;

	/** Large 자세 붕괴 반응의 피격음입니다. 각 항목에서 사운드, 볼륨, 피치 범위를 지정합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
	TArray<FTerCharacterRandomSoundSettings> HitLarge;

	/** Optional stage overrides. Existing HitSmall/Middle/Large remain Light/Medium/Heavy defaults. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(Categories="Ter.Combat.Reaction"))
	TMap<FGameplayTag, FTerCharacterHitSoundSet> ReactionHitSounds;

	const TArray<FTerCharacterRandomSoundSettings>* ResolveReactionHitSounds(FGameplayTag ReactionStage) const;
};
