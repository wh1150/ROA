#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Character/BodyPart/TerWingTypes.h"
#include "TerWingMotionData.generated.h"

class UAnimMontage;
class UNiagaraSystem;

/**
 * 플레이어 태그 -> (몽타주 1회) -> 날개 기본 층 목표 루프 요청. 배열 순서는 판정에 쓰지 않는다.
 * 태그는 정확히 일치할 때만 걸리고, 플레이어에게 더 하위 태그가 함께 있으면 상위 태그는 없는 것으로 본다
 * (강공 중의 Attack + Attack.Strong은 Attack.Strong만 남는다).
 */
USTRUCT(BlueprintType)
struct FTerWingTagRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="플레이어에게 이 태그 중 하나라도 정확히 있으면 규칙이 걸립니다. 하위 태그는 포함하지 않고, 더 하위 태그가 함께 붙어 있으면 이 태그는 없는 것으로 봅니다."))
	FGameplayTagContainer Tags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="규칙이 걸렸을 때 요청하는 날개 기본 층 목표입니다. Fold = 접힘, Half = 반쯤 편 상태, Full = 완전히 편 상태, Sprint = 질주 자세."))
	ETerWingPoseTarget Target = ETerWingPoseTarget::Fold;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="규칙이 새로 적용될 때 한 번 재생할 몽타주입니다(Slot DefaultSlot, 반복 없음). 끝나면 아래에서 돌던 Target 루프로 이어집니다. 이 규칙의 태그가 플레이어에게서 모두 떨어지면(하위 태그 포함) 몽타주의 Blend Out으로 멈춥니다. 비우면 루프만 바꿉니다. 바꾸면 날개를 다시 장착해야 적용됩니다."))
	TSoftObjectPtr<UAnimMontage> Montage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(DisplayName="항상 우선", ToolTip="함께 걸린 다른 규칙보다 항상 먼저 적용합니다. 항상 우선 규칙끼리는 가장 최근에 걸린 규칙이 이깁니다."))
	bool bAlwaysWin = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(DisplayName="즉시 접힘", ToolTip="목표가 접힘일 때 접힘 대기(Close Delay) 없이 바로 접습니다."))
	bool bCloseImmediately = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(DisplayName="몽타주 차단", ToolTip="규칙이 적용되는 동안 재생 중인 몽타주를 몽타주의 Blend Out으로 멈춥니다."))
	bool bBlockBodyClips = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(DisplayName="펼칠 때 Fire", ToolTip="규칙이 새로 적용되면 날개가 충분히 펴진 뒤 Fire VFX를 1회 재생합니다. VFX 작업 때 다른 형태로 바뀔 예정입니다."))
	bool bFireOnOpen = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(DisplayName="VFX 몸 동작", ToolTip="임시: 기존 날개 VFX가 이 규칙이 적용되는 동안을 어떤 몸 동작으로 볼지입니다. Transform = 차지(끝날 때 Fire), Dash = 대시. VFX 작업 때 바뀔 예정입니다."))
	ETerWingBodyState VfxBody = ETerWingBodyState::Idle;

	// 목록 제목("Guard 외 9 → Fold", 몽타주가 있으면 "Dash → AM_X → Half"). 태그·몽타주·목표에서 자동으로 만든다.
	UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category="Wing", meta=(EditCondition="false", EditConditionHides))
	FString Title;

	void UpdateTitle();
};

/**
 * 뮤리엘 날개의 상태 규칙과 상태별 연출 값(클립, 시간, VFX, 검 페이드). 뮤리엘 ABP의 Motion Data로 지정한다.
 * 자세는 뮤리엘 ABP 상태 머신(루프)과 규칙의 몽타주가 만들고, 여기 시간 값은 C++ 열림 정도(VFX·검 페이드 시점)에만 쓴다.
 * 클래스 기본값에는 규칙·시간만 있고 몽타주와 VFX는 에셋에서 지정한다.
 * 수치는 매 프레임 읽어 PIE 중 수정이 바로 반영된다. 클립·VFX는 장착할 때 불러오므로 바꾸면 재장착해야 한다.
 */
UCLASS(BlueprintType)
class TERGAME_API UTerWingMotionData : public UDataAsset
{
	GENERATED_BODY()

public:
	UTerWingMotionData();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rules", meta=(DisplayName="Default", ToolTip="걸린 규칙이 없을 때의 날개 기본 층 목표입니다."))
	ETerWingPoseTarget DefaultTarget = ETerWingPoseTarget::Fold;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rules", meta=(TitleProperty="Title", ToolTip="태그별 목표 요청입니다. 여러 규칙이 함께 걸리면 항상 우선 규칙, 그다음 가장 최근에 걸린 규칙을 따르고, 없으면 Default를 따릅니다. 배열 순서는 판정에 쓰지 않습니다. 판정은 플레이어 태그가 바뀔 때 합니다."))
	TArray<FTerWingTagRule> Rules;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rules", meta=(ToolTip="이 태그가 붙으면 충전 완료로 봅니다(VFX 차지 단계 Charged, VFX 몸 동작이 Transform인 규칙이 적용 중일 때)."))
	FGameplayTag ChargeCompleteTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.01", ToolTip="C++ 열림 정도가 펴지는 시간(초)입니다. 자세는 AnimBP 상태 머신이 만들고, 이 값은 VFX·검 페이드 시점에만 씁니다. Opening 클립 길이에 맞춥니다."))
	float OpenTime = 0.633f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.01", ToolTip="C++ 열림 정도가 접히는 시간(초)입니다. VFX·검 페이드 시점에만 씁니다."))
	float CloseTime = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.0", ToolTip="C++ 상태에서 목표가 접힘이 된 뒤 접기 시작할 때까지 기다리는 시간(초)입니다(HoldOpen). 규칙의 즉시 접힘이면 건너뜁니다. 그래프에는 접힘 대기가 없습니다."))
	float CloseDelay = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.01", ToolTip="C++ 상태가 Full과 질주 사이를 넘어가는 시간(초)입니다."))
	float StateBlendTime = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing|Half", meta=(ClampMin="0.01", ToolTip="C++ Half 진행도가 Fold에서 Half까지 가는 시간(초)입니다. VFX·검 페이드 시점에만 씁니다."))
	float HalfOpenTime = 1.07f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing|Half", meta=(ClampMin="0.0", ToolTip="C++ Half 진행도가 Half에서 Fold로 가는 시간(초)입니다. 0이면 Half Open Time과 같습니다."))
	float HalfCloseTime = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing|Half", meta=(ClampMin="0.01", ToolTip="C++ 상태가 Half와 Full(질주 포함) 사이를 넘어가는 시간(초)입니다."))
	float HalfFullBlendTime = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="날개 VFX를 켭니다. 끄면 차지·발사·대시·궤적 효과를 모두 만들지 않습니다."))
	bool bEnableVfx = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ClampMin="0.0", ClampMax="1.0", ToolTip="이 열림 정도 이상일 때(또는 몽타주가 절반 이상 덮을 때)만 대시·질주 VFX를 켭니다. 날개가 접히기 시작하면 모든 VFX를 즉시 끕니다."))
	float VfxMinOpenness = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="충전을 시작할 때 블레이드마다 1회 재생하는 효과입니다."))
	TSoftObjectPtr<UNiagaraSystem> ChargeUpFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="충전 중(흡입) 블레이드마다 반복하는 효과입니다."))
	TSoftObjectPtr<UNiagaraSystem> ChargingFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="충전 완료 후 큰 블레이드(A·D)에 반복하는 효과입니다."))
	TSoftObjectPtr<UNiagaraSystem> ChargedFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="충전 완료 후 작은 블레이드(B·C)에 반복하는 효과입니다."))
	TSoftObjectPtr<UNiagaraSystem> ChargedSmallFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="발사(Return)와 강공 때 큰 블레이드에 1회 재생하는 효과입니다."))
	TSoftObjectPtr<UNiagaraSystem> FireFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="발사(Return)와 강공 때 작은 블레이드에 1회 재생하는 효과입니다."))
	TSoftObjectPtr<UNiagaraSystem> FireSmallFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="대시 클립 동안 큰 블레이드에 반복하는 오라 효과입니다."))
	TSoftObjectPtr<UNiagaraSystem> TravelFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="대시 클립 동안 작은 블레이드에 반복하는 오라 효과입니다."))
	TSoftObjectPtr<UNiagaraSystem> TravelSmallFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="대시·질주 동안 블레이드마다(Wing Fx Point) 따라가는 리본 궤적 효과입니다."))
	TSoftObjectPtr<UNiagaraSystem> TrailFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapons", meta=(ToolTip="켜면 날개가 펴져 있는 동안(펴기 시작부터 다 접힐 때까지, 몸 클립 포함) 날개 좌석의 무기를 디졸브로 숨깁니다."))
	bool bFadeWeapons = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapons", meta=(ClampMin="0.01", ToolTip="무기를 숨기고 다시 보이는 디졸브 시간(초)입니다."))
	float WeaponFadeTime = 0.25f;

	/** 규칙에 쓰인 모든 태그. */
	void GetObservedTags(FGameplayTagContainer& OutTags) const;

	static TArray<FTerWingTagRule> MakeDefaultRules();

	virtual void PostLoad() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;

	UFUNCTION(CallInEditor, Category="Rules", meta=(ToolTip="Rules를 기본 규칙(접힘 고정·대시·강공·약공·공중·질주·달리기)으로 되돌립니다."))
	void ResetRulesToDefault();
#endif
};
