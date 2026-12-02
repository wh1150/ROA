#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Character/BodyPart/TerWingTypes.h"
#include "TerWingMotionData.generated.h"

class ATerWingActor;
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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(Categories="Ter.BodyParts.Wing.VFX", ToolTip="이 규칙의 태그가 정확히 붙을 때(더 하위 태그가 붙으면 끝) 블레이드마다 만드는 VFX입니다. Loop.* 는 태그가 떨어지거나 몽타주 차단 규칙이 오면 끄고, Once.* 는 한 번 나오고 끊지 않습니다. 효과는 MotionData의 Vfx 표에서 연결합니다."))
	FGameplayTagContainer Vfx;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="함께 걸린 규칙 중 이 값이 큰 규칙이 이깁니다. 같으면 가장 최근에 걸린 규칙, 같은 순간이면 배열 앞쪽 규칙이 이깁니다. 대부분 0으로 두고 꼭 이겨야 하는 규칙만 올립니다."))
	int32 Priority = 0;

	// 2026-12-02 이전의 '항상 우선' 체크. 불러올 때 Priority 50으로 옮긴다.
	UPROPERTY()
	bool bAlwaysWin_DEPRECATED = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(DisplayName="몽타주 차단", ToolTip="규칙이 적용되는 동안 재생 중인 몽타주를 몽타주의 Blend Out으로 멈추고, 날개 VFX를 모두 끕니다."))
	bool bBlockBodyClips = false;

	// 목록 제목("Guard 외 9 → Fold", 몽타주가 있으면 "Dash → AM_X → Half"). 태그·몽타주·목표에서 자동으로 만든다.
	UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category="Wing", meta=(EditCondition="false", EditConditionHides))
	FString Title;

	void UpdateTitle();
};

/** VFX 태그 -> 블레이드 위치(Wing Fx Point)마다 붙는 나이아가라. 위치 하나에는 효과 하나(큰·작은이 없으면 전체). */
USTRUCT(BlueprintType)
struct FTerWingVfx
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(Categories="Ter.BodyParts.Wing.VFX"))
	FGameplayTag Tag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing", meta=(ToolTip="붙일 곳별 효과입니다(키 중복 불가). 위쪽 블레이드 위치는 '위쪽 블레이드' 효과, 없으면 '전체' 효과를 쓰고, 아래쪽 블레이드 위치도 같은 식입니다."))
	TMap<ETerWingVfxTarget, TSoftObjectPtr<UNiagaraSystem>> Effects;

	// 목록 제목("Fire → 큰·작은"). 태그와 들어 있는 붙일 곳에서 자동으로 만든다.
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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rules", meta=(ClampMin="0.0", ToolTip="Half 목표 규칙의 태그가 떨어진 뒤 그 규칙을 유지하는 시간(초)입니다. 유지 시간이 더 짧은 상태(Fold)로 내려갈 때만 기다리고, Priority가 더 높은 규칙이 걸리면 바로 넘어갑니다. 유지 중에는 그 규칙의 몽타주와 Loop VFX도 이어집니다."))
	float HalfHoldTime = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rules", meta=(ClampMin="0.0", ToolTip="Full 목표 규칙의 태그가 떨어진 뒤 그 규칙을 유지하는 시간(초)입니다. 유지 시간이 더 짧은 상태(Half·Fold)로 내려갈 때만 기다리고, Priority가 더 높은 규칙이 걸리면 바로 넘어갑니다. Fold·Sprint는 유지하지 않습니다."))
	float FullHoldTime = 0.4f;

	/** 목표별 유지 시간(Fold·Sprint는 0). */
	float GetHoldTime(ETerWingPoseTarget Target) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rules", meta=(TitleProperty="Title", ToolTip="태그별 목표 요청입니다. 여러 규칙이 함께 걸리면 Priority가 큰 규칙, 같으면 가장 최근에 걸린 규칙(같은 순간이면 배열 앞쪽)을 따르고, 없으면 Default를 따릅니다. 판정은 플레이어 태그가 바뀔 때 합니다."))
	TArray<FTerWingTagRule> Rules;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.01", ToolTip="C++ 열림 정도가 펴지는 시간(초)입니다. 자세는 AnimBP 상태 머신이 만들고, 이 값은 VFX·검 페이드 시점에만 씁니다. Opening 클립 길이에 맞춥니다."))
	float OpenTime = 0.633f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.01", ToolTip="C++ 열림 정도가 접히는 시간(초)입니다. VFX·검 페이드 시점에만 씁니다."))
	float CloseTime = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.01", ToolTip="C++ 상태가 Full과 질주 사이를 넘어가는 시간(초)입니다."))
	float StateBlendTime = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing|Half", meta=(ClampMin="0.01", ToolTip="C++ Half 진행도가 Fold에서 Half까지 가는 시간(초)입니다. VFX·검 페이드 시점에만 씁니다."))
	float HalfOpenTime = 1.07f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing|Half", meta=(ClampMin="0.0", ToolTip="C++ Half 진행도가 Half에서 Fold로 가는 시간(초)입니다. 0이면 Half Open Time과 같습니다."))
	float HalfCloseTime = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing|Half", meta=(ClampMin="0.01", ToolTip="C++ 상태가 Half와 Full(질주 포함) 사이를 넘어가는 시간(초)입니다."))
	float HalfFullBlendTime = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(ToolTip="날개 VFX를 켭니다. 끄면 규칙과 노티파이의 VFX를 모두 만들지 않습니다."))
	bool bEnableVfx = true;

#if WITH_EDITORONLY_DATA
	UPROPERTY(EditAnywhere, Category="VFX", meta=(ToolTip="에디터 전용: 몽타주 미리보기(Persona)에서 Wing VFX 노티파이가 효과를 붙일 위치(Wing Fx Point)를 가져올 날개 BP입니다. 미리보기에서는 그 BP의 Fx Point가 붙은 뼈와 오프셋에 효과를 만듭니다."))
	TSoftClassPtr<ATerWingActor> PreviewWingActor;
#endif

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(TitleProperty="Title", ToolTip="VFX 태그별 나이아가라입니다. 규칙의 Vfx 칸과 Ter Wing VFX 노티파이가 이 태그로 효과를 고릅니다. 바꾸면 날개를 다시 장착해야 적용됩니다."))
	TArray<FTerWingVfx> Vfx;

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
