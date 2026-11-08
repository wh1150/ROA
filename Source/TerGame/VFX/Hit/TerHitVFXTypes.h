#pragma once

#include "Combat/TerCombatGameplayTags.h"
#include "GameplayTagContainer.h"
#include "Math/Transform.h"
#include "TerHitVFXTypes.generated.h"

class UNiagaraSystem;
class UTerAttackVFXProfile;

USTRUCT(BlueprintType)
struct TERGAME_API FTerHitVFXSettings
{
	GENERATED_BODY()

	/** 순간 타격 효과로 생성할 나이아가라 시스템입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	TObjectPtr<UNiagaraSystem> System;

	/** 타격 위치와 공격 방향을 기준으로 적용할 위치, 회전, 크기 보정입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	FTransform Offset = FTransform::Identity;

	/** 효과를 피격 컴포넌트의 충돌 본에 부착하여 대상의 움직임을 따라가게 합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	bool bAttachToHitComponent = false;

};

USTRUCT(BlueprintType)
struct TERGAME_API FTerHitVFXEntry
{
	GENERATED_BODY()

	/** 공격 측에서 생성할 순간 타격 효과입니다. 비워 두면 공격 측 순간 효과를 생성하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	FTerHitVFXSettings AttackEffect;

	/** 기존 공격 DA의 피격 효과 호환용입니다. 대상 HitEffectProfile의 태그별 피격 설정을 우선 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Legacy")
	FTerHitVFXSettings ReceiveEffect;

	/** 플레이어 무기 궤적 판정으로 접촉한 표면에 연속 스크래치를 표시할 나이아가라 시스템입니다. 시스템의 로컬 +X축이 스크래치 방향이며, 비워 두면 스크래치를 생성하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Scratch")
	TObjectPtr<UNiagaraSystem> ScratchSystem;

	/** 켜면 피격 컴포넌트나 본을 따라갑니다. 끄면 최초 접촉 지점의 월드 위치와 회전에 생성합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Scratch", meta=(DisplayName="Attach Scratch to Target"))
	bool bAttachScratchToTarget = true;

	/** 공격자 로컬 좌표계 기준의 스크래치 방향입니다. (0, 0, 0)이면 최초 접촉 시 무기의 이동 방향을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX|Scratch")
	FVector ScratchDirection = FVector::ZeroVector;

	bool HasEffects() const { return AttackEffect.System || ReceiveEffect.System || ScratchSystem; }
};

UENUM(BlueprintType)
enum class ETerHitVFXMode : uint8
{
	WeaponDefault UMETA(DisplayName="Weapon Default", ToolTip="무기 기본 DA를 사용합니다. 무기 DA가 없으면 플레이어 예비 DA를 사용합니다."),
	Preset UMETA(DisplayName="Preset", ToolTip="지정한 오버라이드 DA에서 태그와 기본 설정을 선택합니다."),
	InlineOverride UMETA(DisplayName="Inline Override", ToolTip="직접 입력한 효과 묶음을 사용합니다. 빈 필드는 다른 DA에서 보충하지 않습니다.")
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerHitVFXRequest
{
	GENERATED_BODY()

	/** 무기 기본값, 오버라이드 DA, 직접 입력 중 효과 설정 방식을 선택합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX")
	ETerHitVFXMode Mode = ETerHitVFXMode::WeaponDefault;

	/** 공격 및 대상 피격 DA에서 함께 사용할 효과 태그입니다. Ter.VFX.Hit.None은 직접 입력·기본 효과를 포함한 접촉 VFX를 끕니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(Categories="Ter.VFX.Hit"))
	FGameplayTag EffectTag = TerCombatGameplayTags::VFX_Hit_Default;

	/** 이 공격에 사용할 오버라이드 DA입니다. 해당 태그, 이 DA의 기본 설정, 무기 기본 DA의 기본 설정 순서로 선택합니다. 무기 DA가 없으면 플레이어 예비 DA를 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(EditCondition="Mode == ETerHitVFXMode::Preset", EditConditionHides))
	TObjectPtr<UTerAttackVFXProfile> OverrideProfile;

	/** 이 공격에서만 사용할 효과 묶음입니다. 모든 시스템을 비우면 해당 공격의 타격 효과를 끕니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="VFX", meta=(DisplayName="Inline Override", EditCondition="Mode == ETerHitVFXMode::InlineOverride", EditConditionHides))
	FTerHitVFXEntry InlineEffect;

	// Filled by the attack component; not authored on shared notify assets.
	UPROPERTY(Transient)
	TObjectPtr<UTerAttackVFXProfile> DefaultProfile;

	UPROPERTY(Transient)
	bool bAlignAttackEffectToWeaponTrace = false;

	UPROPERTY(Transient)
	FVector WeaponTraceDirection = FVector::ZeroVector;

	const FTerHitVFXEntry* ResolveEffect(const UTerAttackVFXProfile* FallbackProfile = nullptr) const;
};

UENUM(BlueprintType)
enum class ETerHitVFXRole : uint8
{
	Receive,
	Attack
};
