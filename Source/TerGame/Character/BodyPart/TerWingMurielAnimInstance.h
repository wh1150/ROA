#pragma once

#include "Character/BodyPart/TerWingAnimInstance.h"
#include "TerWingMurielAnimInstance.generated.h"

class UParticleSystem;
class UParticleSystemComponent;

/** 뮤리엘 날개 차지 VFX 단계. */
UENUM(BlueprintType)
enum class ETerWingChargePhase : uint8
{
	None,
	Charging,
	Charged
};

/**
 * 뮤리엘 날개(파라곤 Muriel에서 날개만 떼어 낸 외장 프레임 Wing3, 사용자 2026-11-30).
 * 블렌더 Ellie_Tool_MurielWing.py가 만든 새 날개 리그(wing_root + 뮤리엘 날개 뼈 16개 + 칼 좌석 4개)와 클립을 쓴다.
 * v004(사용자 2026-11-30 "Wing2 때처럼 기본상태에서는 초기 뮤리엘처럼 날개를 접고, 이동에 따라 펴지는 식"):
 * - 기본 층(메카닉 날개와 같은 규칙): 상태 Dash > Air > Sprint > Run > Folded. Folded = 접힘 루프(Fold, 뮤리엘 지상 Idle),
 *   펼침 = 호버 루프(Hover) / 질주는 Sprint(Travel_Fwd) 쪽으로 StateBlendTime 동안 옮겨 간다.
 *   열림 정도 o(0..1)로 Unfold 클립(접힘 -> LifeLock_Start 펼침 -> 호버)을 o * 길이에서 읽는다. 닫힘은 같은 클립을 거꾸로.
 *   o < EdgeBlend는 접힘 루프 쪽으로, o > 1 - EdgeBlend는 펼침 자세 쪽으로 섞는다. 클립이 없으면 호버만(v003 동작).
 * - 몸 클립 층(부모 규칙): 차지 Transform(LifeLock_Start 전체, 접힘에서 시작, 끝 프레임 유지), 해제 ReturnTransform(LifeLock_Fire,
 *   호버로 끝남: 끝나면 o = 1에서 기본 층이 이어받음), 대쉬 Dash. Transform 시작 = min(o * Unfold 길이, t_u)
 *   (t_u = Unfold 길이 - UnfoldBlendTime: Unfold 앞부분은 Transform과 같은 프레임이라 그 자리에서 이어짐).
 *   Dash가 관여할 때(지금/이전 클립) 몸 층 가중치에 smoothstep((o - 0.5) / 0.5)을 곱한다: 접힌 상태에서 대쉬하면 먼저
 *   Unfold로 펴지고 거의 펴졌을 때 대쉬 클립이 넘겨받는다(접힘에서 대쉬 자세로 뼈마다 180도 가까이 도는 섞기 방지).
 * - VFX(파라곤 Cascade, 블레이드 소켓 wing_blade_<A..D>_<l|r>_Socket/_start/_tip):
 *   충전 중(Charging) = ChargeUp(1회) + WingBlade_Charged 반복(흡입), 충전 완료(Charged, 차지 콤보 컴포넌트 IsChargeComplete가
 *   이번 차지에서 false였다가 true) = 충전 중 효과를 끄고 FortuneReverse_Charged_Wing(_Small) 반복, 해제 Fire(A·D)/Fire_Small(B·C),
 *   대쉬 TravelMode_Wing(_Small), 궤적(AnimTrail)은 대쉬 또는 질주 동안. 반복 효과는 상태가 끝날 때 Deactivate,
 *   애님 인스턴스가 내려갈 때(파츠 교체·해제) 남은 것을 모두 없앤다. 전용 서버·에디터 프리뷰에서는 만들지 않는다.
 */
UCLASS(Transient, Blueprintable)
class TERGAME_API UTerWingMurielAnimInstance : public UTerWingAnimInstance
{
	GENERATED_BODY()

public:
	UTerWingMurielAnimInstance();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel")
	TSoftObjectPtr<UAnimSequence> HoverAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMuriel_Hover.A_Ellie_WingMuriel_Hover")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel")
	TSoftObjectPtr<UAnimSequence> FoldAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMuriel_Fold.A_Ellie_WingMuriel_Fold")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel")
	TSoftObjectPtr<UAnimSequence> UnfoldAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMuriel_Unfold.A_Ellie_WingMuriel_Unfold")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel")
	TSoftObjectPtr<UAnimSequence> SprintAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMuriel_Sprint.A_Ellie_WingMuriel_Sprint")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.05"))
	float HoverPlayRate = 1.f;

	// 보통 이동(걸음 Run)에서도 펼칠지(Wing2 규칙). 기본 false: 질주·공중·대쉬·강공에서만 편다(사용자 2026-11-30 "걸을 때 날개 안 펼치게, 뛸때만").
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel")
	bool bOpenOnRun = false;

	// 달리기로 보는 지면 속도(cm/s). 걸음이 Walk이면 펴지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.0"))
	float MinRunSpeed = 150.f;

	// 접힘 -> 펼침 시간(초, 0 = Unfold 클립 길이 그대로), 대쉬는 더 빠르게. 펼침 -> 접힘 시간.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.0"))
	float OpenTime = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.01"))
	float DashOpenTime = 0.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.01"))
	float CloseTime = 0.8f;

	// 이동이 끝난 뒤 접기 시작할 때까지 기다리는 시간(초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.0"))
	float CloseDelay = 0.4f;

	// 호버 <-> 질주 자세 전환 시간(초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.01"))
	float StateBlendTime = 0.25f;

	// 열림 정도 양 끝에서 접힘/펼침 루프로 섞는 구간(0..0.5).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.01", ClampMax="0.5"))
	float EdgeBlend = 0.25f;

	// Unfold 끝의 호버로 섞는 구간 길이(초, 블렌더 UNFOLD_BLEND와 같아야 함): t_u = Unfold 길이 - 이 값.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.0"))
	float UnfoldBlendTime = 0.2f;

	// Unfold 클립이 없을 때(호버 기본) 차지 클립 시작 시각: LifeLock_Start에서 호버와 가장 가까운 시각(블렌더 v004 t_u).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel", meta=(ClampMin="0.0"))
	float TransformOpenFallback = 0.433f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Muriel|VFX")
	bool bEnableVfx = true;

	// 충전 중: 시작 강조(1회) + 흡입 반복.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TSoftObjectPtr<UParticleSystem> ChargeUpFx;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TSoftObjectPtr<UParticleSystem> ChargingFx;

	// 충전 완료(큰 블레이드 / 작은 블레이드).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TSoftObjectPtr<UParticleSystem> ChargedFx;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TSoftObjectPtr<UParticleSystem> ChargedSmallFx;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TSoftObjectPtr<UParticleSystem> FireFx;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TSoftObjectPtr<UParticleSystem> FireSmallFx;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TSoftObjectPtr<UParticleSystem> TravelFx;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TSoftObjectPtr<UParticleSystem> TravelSmallFx;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TSoftObjectPtr<UParticleSystem> TrailFx;

	// 큰 블레이드(A·D)와 작은 블레이드(B·C) 뼈 이름. 소켓 = 뼈 이름 + 접미사.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TArray<FName> LargeBlades;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	TArray<FName> SmallBlades;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	FString FxSocketSuffix = TEXT("_Socket");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	FString TrailStartSuffix = TEXT("_start");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	FString TrailTipSuffix = TEXT("_tip");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX", meta=(ClampMin="0.0"))
	float TrailWidth = 1.f;

	// 블레이드 VFX를 블레이드 선(<블레이드>_start -> _tip 소켓) 위 BladeFxAlong 지점에, 블레이드 방향(+Z)으로 붙인다
	// (사용자 2026-11-30 "차지 시 VFX 위치 맞춰줘": 원본 A 블레이드 _Socket은 블레이드에서 약 38 cm 떨어져 있음).
	// false면 원본 <블레이드>_Socket.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX")
	bool bFxOnBladeLine = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BladeFxAlong = 0.76f;

	// 칼 좌석(UTerWingMountComponent)에 놓인 무기를 날개가 펴져 있는 동안(펴기 시작 ~ 다 접힐 때, 몸 클립 포함) 디졸브로 숨긴다
	// (사용자 2026-11-30 "대쉬나 질주 시 Fade", "날개 펴질 때는 검이 안나타나야 함").
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|Weapons")
	bool bFadeWeapons = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|Weapons", meta=(ClampMin="0.01"))
	float WeaponFadeTime = 0.25f;

	// 이 열림 정도 이상(또는 몸 클립이 절반 이상 덮는 중, 대쉬 클립은 열림 게이트를 곱한 가중치)일 때만 대쉬·질주 VFX를 켠다.
	// 날개가 접히기 시작하면 VFX를 모두 즉시 끈다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Muriel|VFX", meta=(ClampMin="0.0", ClampMax="1.0"))
	float VfxMinOpenness = 0.9f;

	// 확인용 강제 입력(PIE에서 켜고 끔): 태그와 OR.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	bool bDebugCharge = false;

	// 공격 강제(약공 = 접힘 유지, bDebugStrongAttack이면 강공 = 펼침 + Fire VFX).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	bool bDebugAttack = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	bool bDebugStrongAttack = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	bool bDebugChargeComplete = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	bool bDebugDash = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	bool bDebugForceState = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	ETerWingMechState DebugState = ETerWingMechState::Folded;

	// 열림 정도 고정(스크린샷용).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	bool bDebugFreezeOpenness = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug", meta=(ClampMin="0.0", ClampMax="1.0"))
	float DebugOpenness = 0.5f;

	// 확인값.
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	ETerWingMechState MurielState = ETerWingMechState::Folded;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float MurielOpenness = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float SprintWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	ETerWingChargePhase ChargePhase = ETerWingChargePhase::None;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	bool bTrailsActive = false;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	bool bAttacking = false;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	bool bStrongAttack = false;

	// 칼 좌석 무기 보임 정도(1 = 보임, 0 = 디졸브로 사라짐).
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float WeaponVisibility = 1.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float HoverTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	int32 HoverAffectedBones = -1;

	// Fold/Unfold/Sprint 표가 있으면 true(없으면 v003처럼 호버만).
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	bool bFoldable = false;

	// 지금 살아 있는 VFX 컴포넌트 수(차지/이동/궤적/1회성 합계).
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	int32 ActiveFxCount = 0;

	// 지금까지 만든 VFX 컴포넌트 수.
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	int32 SpawnedFxTotal = 0;

protected:
	virtual void OnSetupExtra() override;
	virtual void UpdateWingPose(float DeltaSeconds) override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeUninitializeAnimation() override;
	virtual float GetTransformStartTime() const override;
	virtual void OnBodyClipFinished(ETerWingBodyState State) override;

private:
	ETerWingMechState ReadState() const;
	float UnfoldEndTime() const;
	void ComposeMuriel();
	void UpdateVfx();
	bool IsChargeCompleteNow();
	bool CanSpawnVfx() const;
	UParticleSystemComponent* SpawnAt(UParticleSystem* Template, FName Socket);
	UParticleSystemComponent* SpawnOnBone(UParticleSystem* Template, FName Bone, const FTransform& Relative);
	void BuildBladeFx();
	void SpawnOnBlades(UParticleSystem* Large, UParticleSystem* Small, TArray<TObjectPtr<UParticleSystemComponent>>* Keep);
	void SpawnTrails();
	static void StopGroup(TArray<TObjectPtr<UParticleSystemComponent>>& Group, bool bTrails);
	void DestroyAllVfx();

	TMap<FName, FTransform> BladeFxRelative;  // blade bone -> FX transform in that bone's space (bFxOnBladeLine)
	FTerWingClipTable HoverTable;
	FTerWingClipTable FoldTable;
	FTerWingClipTable UnfoldTable;
	FTerWingClipTable SprintTable;
	float FoldTime = 0.f;
	float SprintTime = 0.f;
	float Openness = 0.f;
	float CloseTimer = 0.f;
	ETerWingBodyState VfxState = ETerWingBodyState::Idle;
	bool bSawChargeIncomplete = false;
	bool bWantOpen = false;        // base layer heading open (state or close delay)
	bool bTravelActive = false;    // dash aura spawned
	bool bStrongFxPending = false; // strong attack started: Fire burst once the wing is open
	bool bWasAttacking = false;
	bool bWasStrong = false;
	bool bWeaponFadeApplied = false;

	void ReadAttack();
	void UpdateWeaponFade(float DeltaSeconds);
	void SetWeaponVisibility(float Visibility);

	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedChargeUp;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedCharging;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedCharged;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedChargedSmall;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedFire;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedFireSmall;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedTravel;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedTravelSmall;
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystem> LoadedTrail;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UParticleSystemComponent>> ChargingComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UParticleSystemComponent>> ChargedComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UParticleSystemComponent>> TravelComps;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UParticleSystemComponent>> TrailComps;
	// 만든 모든 컴포넌트(1회성 포함): 인스턴스가 내려갈 때 남은 것을 없앤다.
	TArray<TWeakObjectPtr<UParticleSystemComponent>> AllComps;
};
