#pragma once

#include "Curves/CurveFloat.h"
#include "Engine/DataAsset.h"
#include "TerCooperativeAttackPattern.generated.h"

class UAnimSequenceBase;

UENUM(BlueprintType)
enum class ETerCooperativeAttackLength : uint8
{
	Short,
	Medium,
	Long
};

namespace TerCooperativeAttack
{
	inline constexpr int32 BitCount = 3;
	inline const FName BitBoneNames[BitCount] = {TEXT("bit_a"), TEXT("bit_b"), TEXT("bit_c")};
}

UCLASS(BlueprintType)
class TERGAME_API UTerCooperativeAttackPattern : public UDataAsset
{
	GENERATED_BODY()

public:
	UTerCooperativeAttackPattern();

	/** 세 비트의 공격 애니메이션입니다. 몽타주(AM_Coop_*)를 권장합니다. 스켈레톤은 SKEL_CoopBits(본 bit_a, bit_b, bit_c)여야 하며 Bit0, Bit1, Bit2 순서로 대응합니다. 판정은 애니메이션의 Ter Attack Area 노티파이로 넣고, 끝부분 자세 유지 구간이 공격 후 딜레이가 됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TSoftObjectPtr<UAnimSequenceBase> Animation;

	/** 이 패턴만 다른 준비 자세를 쓸 때 지정합니다. 첫 프레임을 준비 자세로 씁니다. 비우면 협공 BP의 Preparation Pose Animation을 씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TSoftObjectPtr<UAnimSequenceBase> PreparationPoseOverride;

	/** 켜면 이 패턴의 출격 블렌드 시간을 따로 정합니다. 준비 자세와 공격 첫 프레임이 많이 다를 때 늘립니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack", meta=(InlineEditConditionToggle))
	bool bOverrideAttackBlendIn = false;

	/** 출격할 때 준비 자세에서 공격 애니메이션으로 섞이는 시간입니다. 공격 애니메이션은 이 시간 동안에도 진행됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s", EditCondition="bOverrideAttackBlendIn"))
	float AttackBlendInDuration = 0.1f;

	/** 애니메이션 재생 속도입니다. 판정 시점도 함께 빨라집니다. 복귀 시간, 준비 유지 시간에는 적용되지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack", meta=(ClampMin="0.01"))
	float PlayRate = 1.0f;

	/** 공격 애니메이션이 끝난 뒤 준비 자세로 돌아오는 시간입니다. 자세 블렌드와 위치 이동이 이 시간 동안 함께 진행되며, 도착 위치는 복귀 중에도 플레이어를 따라갑니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Return", meta=(ClampMin="0.01", Units="s"))
	float ReturnDuration = 0.45f;

	/** 공격 후 복귀의 진행도 곡선입니다. 가로축은 복귀 시간 비율(0~1), 세로축은 끝 자세(0)에서 준비 자세(1)까지의 블렌드 비율입니다. 자세와 위치에 함께 적용됩니다. 기본값은 ease in-out입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Return")
	FRuntimeFloatCurve ReturnAlphaCurve;

	UFUNCTION(BlueprintPure, Category="Cooperative Attack")
	float GetSequenceDuration() const;

	/** 재생 속도 적용 전 애니메이션 길이 분류입니다. 0.6초 미만 Short, 1.2초 미만 Medium, 그 이상 Long입니다. */
	UFUNCTION(BlueprintPure, Category="Cooperative Attack")
	ETerCooperativeAttackLength GetLengthCategory() const;

	/** 공격 기준점(공격 애니메이션 원점, 비트 리그의 root)의 플레이어 기준 위치입니다. X 앞, Y 오른쪽, Z 위입니다. 출격할 때만 쓰며, 준비 위치는 협공 BP의 Preparation Origin Offset을 따릅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	FVector OriginOffset = FVector(180.0, 0.0, 20.0);

	/** 켜면 출격할 때 공격 기준점 아래의 바닥을 찾아 기준점 높이를 바닥에 맞춥니다. 땅에 닿거나 꽂히는 패턴에 씁니다. 높이만 맞추고 바닥 기울기는 따르지 않으며, 바닥을 못 찾으면 원래 높이를 씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Ground", meta=(InlineEditConditionToggle))
	bool bAlignToGround = false;

	/** 애니메이션에서 바닥으로 쓴 높이입니다(공격 기준점 기준). 바닥을 찾으면 기준점 높이를 (찾은 바닥 높이 - 이 값)으로 옮겨, 애니메이션의 바닥이 실제 바닥에 겹치게 합니다. 비트 리그 기본 배치의 바닥은 -106입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Ground", meta=(Units="cm", EditCondition="bAlignToGround"))
	float GroundHeight = -106.0f;

	/** 켜면 이 패턴의 준비 블렌드 시간을 따로 정합니다. 끄면 협공 BP의 Preparation Duration을 씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack", meta=(InlineEditConditionToggle))
	bool bOverridePreparationDuration = false;

	/** 합체 대기 자세에서 준비 자세로 블렌드되는 시간입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s", EditCondition="bOverridePreparationDuration"))
	float PreparationDuration = 0.15f;

	/** 협공 BP의 Base Damage에 곱하는 대미지 배율입니다. Ter Attack Area 노티파이 판정 한 번마다 적용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack", meta=(ClampMin="0.0"))
	float DamageMultiplier = 1.0f;

	/** 이 패턴의 판정이 맞혔을 때 히트스톱을 요청할지입니다. Ter Attack Area 노티파이의 Hit Stop Override로 판정마다 바꿀 수 있습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	bool bHitStop = false;

	float EvaluateReturnAlpha(float Time) const;
	/** 애니메이션이 로드돼 있어야 사용 가능합니다. */
	bool IsUsable() const;
	/** Animation, PreparationPoseOverride의 경로입니다. 협공 액터가 미리 로드할 때 씁니다. */
	void GetAnimationPaths(TArray<FSoftObjectPath>& OutPaths) const;
};
