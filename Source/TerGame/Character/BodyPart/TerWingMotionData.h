#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Character/BodyPart/TerWingTypes.h"
#include "TerWingMotionData.generated.h"

class UAnimSequence;
class UParticleSystem;

/** 플레이어 태그 -> 날개 기본 층 목표. 배열 순서가 우선순위다. */
USTRUCT(BlueprintType)
struct FTerWingTagRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="목록과 디버그 표시에 쓰는 규칙 이름입니다."))
	FString Label;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="플레이어에게 이 태그 중 하나라도 있으면(하위 태그 포함) 규칙이 활성화됩니다."))
	FGameplayTagContainer Tags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="규칙이 활성일 때 날개 기본 층의 목표입니다. Folded = 접힘, Hover = 펼친 호버, Sprint = 질주 자세."))
	ETerWingPoseTarget Target = ETerWingPoseTarget::Folded;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="목표가 접힘일 때 접힘 대기(Close Delay) 없이 바로 접습니다."))
	bool bCloseImmediately = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="목표가 펼침일 때 Fast Open Time으로 빠르게 폅니다."))
	bool bFastOpen = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="규칙이 활성인 동안 몸 클립(Transform·Return·Dash)을 끝내고 새로 시작하지 않습니다."))
	bool bBlockBodyClips = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="규칙이 새로 활성화되면 날개가 충분히 펴진 뒤 Fire VFX를 1회 재생합니다."))
	bool bFireOnOpen = false;
};

USTRUCT(BlueprintType)
struct FTerWingLoopClip
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="반복 재생할 애니메이션 시퀀스입니다. 바꾸면 날개를 다시 장착해야 적용됩니다."))
	TSoftObjectPtr<UAnimSequence> Anim;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ClampMin="0.05", ToolTip="재생 속도 배율입니다(1 = 원래 속도)."))
	float PlayRate = 1.f;
};

USTRUCT(BlueprintType)
struct FTerWingBodyClip
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="몸 동작 클립입니다. 바꾸면 날개를 다시 장착해야 적용됩니다."))
	TSoftObjectPtr<UAnimSequence> Anim;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ClampMin="0.05", ToolTip="재생 속도 배율입니다(1 = 원래 속도)."))
	float PlayRate = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ClampMin="0.0", ToolTip="이 클립으로 넘어올 때와 끝나고 기본 층으로 돌아갈 때의 크로스페이드 시간(초)입니다."))
	float FadeTime = 0.25f;
};

/**
 * 뮤리엘 날개의 상태 규칙과 상태별 연출 값(클립, 시간, VFX, 검 페이드). 뮤리엘 ABP의 Motion Data로 지정한다.
 * 클래스 기본값에는 규칙·시간·블레이드 이름만 있고 클립과 VFX는 에셋에서 지정한다.
 * 수치는 매 프레임 읽어 PIE 중 수정이 바로 반영된다. 클립·VFX는 장착할 때 불러오므로 바꾸면 재장착해야 한다.
 */
UCLASS(BlueprintType)
class TERGAME_API UTerWingMotionData : public UDataAsset
{
	GENERATED_BODY()

public:
	UTerWingMotionData();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rules", meta=(TitleProperty="Label", ToolTip="위에서부터 처음 활성화된 규칙이 날개 기본 층 목표를 정합니다. 활성 규칙이 없으면 접힙니다. 판정은 플레이어 태그가 바뀔 때 합니다."))
	TArray<FTerWingTagRule> Rules;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Body Triggers", meta=(ToolTip="이 태그가 새로 붙으면(기본 상태일 때) Dash 몸 클립을 재생합니다."))
	FGameplayTag DashTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Body Triggers", meta=(ToolTip="이 태그가 있는 동안 Transform(차지) 클립을 유지하고, 떨어지면 Return(발사) 클립을 재생합니다."))
	FGameplayTag ChargeTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Body Triggers", meta=(ToolTip="이 태그가 붙으면 충전 완료로 봅니다. 비우면 Transform 클립이 끝에 도달했을 때를 충전 완료로 봅니다."))
	FGameplayTag ChargeCompleteTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Base Clips", meta=(ToolTip="접힘 상태의 반복 클립입니다."))
	FTerWingLoopClip FoldLoop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Base Clips", meta=(ToolTip="펼친 호버 상태의 반복 클립입니다."))
	FTerWingLoopClip HoverLoop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Base Clips", meta=(ToolTip="질주 상태의 반복 클립입니다. 호버에서 State Blend Time 동안 블렌드합니다."))
	FTerWingLoopClip SprintLoop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Base Clips", meta=(ToolTip="접힘 -> 펼침 클립입니다. 열림 정도에 따라 정방향(펴기)·역방향(접기)으로 샘플링합니다."))
	TSoftObjectPtr<UAnimSequence> UnfoldAnim;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.0", ToolTip="펴는 데 걸리는 시간(초)입니다. 0이면 Unfold 클립 길이를 씁니다."))
	float OpenTime = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.01", ToolTip="규칙의 Fast Open이 켜져 있을 때 펴는 시간(초)입니다."))
	float FastOpenTime = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.01", ToolTip="접는 데 걸리는 시간(초)입니다."))
	float CloseTime = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.0", ToolTip="목표가 접힘이 된 뒤 접기 시작할 때까지 펼친 채 기다리는 시간(초)입니다. 규칙의 Close Immediately면 건너뜁니다."))
	float CloseDelay = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.01", ToolTip="호버와 질주 자세 사이를 전환하는 시간(초)입니다."))
	float StateBlendTime = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Body Clips", meta=(ToolTip="차지 중 재생하는 클립입니다. 끝 프레임을 유지합니다."))
	FTerWingBodyClip TransformClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Body Clips", meta=(ToolTip="차지를 풀 때(발사·취소) 재생하는 클립입니다. 끝나면 펼친 채로 기본 층이 이어받습니다."))
	FTerWingBodyClip ReturnClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Body Clips", meta=(ToolTip="대시를 시작할 때 재생하는 클립입니다. 날개가 절반 이상 펴진 뒤 넘겨받습니다."))
	FTerWingBodyClip DashClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="날개 VFX를 켭니다. 끄면 차지·발사·대시·궤적 효과를 모두 만들지 않습니다."))
	bool bEnableVfx = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ClampMin="0.0", ClampMax="1.0", ToolTip="이 열림 정도 이상일 때(또는 몸 클립이 절반 이상 덮을 때)만 대시·질주 VFX를 켭니다. 날개가 접히기 시작하면 모든 VFX를 즉시 끕니다."))
	float VfxMinOpenness = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="충전을 시작할 때 블레이드마다 1회 재생하는 효과입니다."))
	TSoftObjectPtr<UParticleSystem> ChargeUpFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="충전 중(흡입) 블레이드마다 반복하는 효과입니다."))
	TSoftObjectPtr<UParticleSystem> ChargingFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="충전 완료 후 큰 블레이드(A·D)에 반복하는 효과입니다."))
	TSoftObjectPtr<UParticleSystem> ChargedFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="충전 완료 후 작은 블레이드(B·C)에 반복하는 효과입니다."))
	TSoftObjectPtr<UParticleSystem> ChargedSmallFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="발사(Return)와 강공 때 큰 블레이드에 1회 재생하는 효과입니다."))
	TSoftObjectPtr<UParticleSystem> FireFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="발사(Return)와 강공 때 작은 블레이드에 1회 재생하는 효과입니다."))
	TSoftObjectPtr<UParticleSystem> FireSmallFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="대시 클립 동안 큰 블레이드에 반복하는 오라 효과입니다."))
	TSoftObjectPtr<UParticleSystem> TravelFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="대시 클립 동안 작은 블레이드에 반복하는 오라 효과입니다."))
	TSoftObjectPtr<UParticleSystem> TravelSmallFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="대시·질주 동안 블레이드마다 그리는 궤적(AnimTrail) 효과입니다."))
	TSoftObjectPtr<UParticleSystem> TrailFx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX|Trails", meta=(ToolTip="궤적을 그릴 큰 블레이드 뼈 이름 목록입니다. 궤적 소켓 = 뼈 이름 + 시작·끝 접미사. 블레이드 VFX 위치는 날개 BP의 Wing Fx Point 컴포넌트에서 잡습니다."))
	TArray<FName> LargeBlades;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX|Trails", meta=(ToolTip="궤적을 그릴 작은 블레이드 뼈 이름 목록입니다. 궤적 소켓 = 뼈 이름 + 시작·끝 접미사."))
	TArray<FName> SmallBlades;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX|Trails", meta=(ToolTip="궤적 시작 소켓 접미사입니다(날개 메시 소켓)."))
	FString TrailStartSuffix = TEXT("_start");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX|Trails", meta=(ToolTip="궤적 끝 소켓 접미사입니다(날개 메시 소켓)."))
	FString TrailTipSuffix = TEXT("_tip");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX|Trails", meta=(ClampMin="0.0", ToolTip="궤적 폭 배율입니다."))
	float TrailWidth = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapons", meta=(ToolTip="켜면 날개가 펴져 있는 동안(펴기 시작부터 다 접힐 때까지, 몸 클립 포함) 날개 좌석의 무기를 디졸브로 숨깁니다."))
	bool bFadeWeapons = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapons", meta=(ClampMin="0.01", ToolTip="무기를 숨기고 다시 보이는 디졸브 시간(초)입니다."))
	float WeaponFadeTime = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Advanced", meta=(ClampMin="0.01", ClampMax="0.5", ToolTip="열림 정도 양 끝에서 접힘·펼침 루프로 섞는 구간(0~0.5)입니다."))
	float EdgeBlend = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Advanced", meta=(ClampMin="0.0", ToolTip="Unfold 클립 끝에서 호버로 섞이는 구간 길이(초)입니다. 블렌더 UNFOLD_BLEND와 같아야 합니다."))
	float UnfoldBlendTime = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Advanced", meta=(ClampMin="0.0", ToolTip="Unfold 클립이 없을 때 차지 클립을 시작하는 시각(초)입니다."))
	float TransformOpenFallback = 0.433f;

	/** 규칙과 몸 동작 트리거에 쓰인 모든 태그. */
	void GetObservedTags(FGameplayTagContainer& OutTags) const;

	static TArray<FTerWingTagRule> MakeDefaultRules();

#if WITH_EDITOR
	UFUNCTION(CallInEditor, Category="Rules", meta=(ToolTip="Rules를 기본 규칙(접힘 고정·대시·강공·약공·공중·질주·달리기)으로 되돌립니다."))
	void ResetRulesToDefault();
#endif
};
