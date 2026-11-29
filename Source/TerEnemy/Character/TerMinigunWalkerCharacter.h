#pragma once

#include "CoreMinimal.h"
#include "TerRifleWalkerCharacter.h"
#include "TerMinigunWalkerCharacter.generated.h"

class UAnimMontage;
class UAudioComponent;
class UBoxComponent;
class UPointLightComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UTerGA_MinigunWalkerAttack;


/**
 * 미니건 Walker. 엘리트 장갑형(장갑 부품은 BP 에서 추가), 느리고 화력이 강하다.
 * 평소에는 총을 하반신 앞에 내린 낮춤 자세, 사격할 때만 조준 자세로 든다.
 * 총은 "Rifle" 태그를 붙인 스켈레탈 메시(SKM_Minigun)이며 "Muzzle" 소켓(+X = 총열 앞)을 쓴다.
 * 총열 회전은 총 메시의 반복 회전 애니메이션 재생 속도(BarrelSpinRate)로 표현한다.
 * 사격은 UTerGA_MinigunWalkerAttack 이 맡고, 캐릭터는 조준·열·총열 회전·과열 연출 상태를 가진다.
 */
UCLASS()
class TERENEMY_API ATerMinigunWalkerCharacter : public ATerRifleWalkerCharacter {
	GENERATED_BODY()

public:
	ATerMinigunWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual bool StartAttack() override;
	virtual bool IsAttackActive() const override;
	virtual void CancelCombatAbilities() override;
	virtual bool CanDodge() const override { return false; }
	// 순찰·배회는 미니건 전용 순찰을 쓴다.
	virtual bool SupportsIdleMovement() const override { return false; }
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	// --------- 자세 ---------
	// 낮춤 ↔ 조준 자세. AnimBP 가 전환 애니(LowToAim / AimToLow)로 옮긴다.
	UFUNCTION(BlueprintCallable, Category = "Minigun")
	void SetAimStance(bool bAim);

	// 사격 중(AnimBP 가 조준 idle 대신 사격 루프를 재생)
	void SetFiring(bool bInFiring);

	// --------- 조준 (Sniper Walker 와 같은 AO 기준점·총열 보정 방식) ---------
	// 조준 목표(AimTargetRotation) → AnimBP 가 읽는 AimWorldRotation·ContinuousAimYaw.
	// 컨트롤러가 매 프레임 애님 갱신 직전, 몸 회전(UpdateDrivenTurn)을 적용한 뒤에 부른다.
	// 목표가 한 프레임에 크게 바뀌어도 각속도 제한으로 이어 주고, 몸 방향과 같은 프레임 값으로 AO 각도를 계산한다.
	void UpdateAnimAim(float DeltaTime);
	// 조준 AO 각도를 AimRaiseYawSpeed·AimRaisePitchSpeed 로 천천히 움직이게 한다(목표에 닿으면 풀린다).
	// bFromBodyForward: AO 를 켜는 순간(AO 없이 몸 정면을 보던 상태)이면 AO 각도를 몸 정면·피치 0 에서 시작한다.
	void BeginAimSettle(bool bFromBodyForward);
	bool IsAimSettling() const { return bAimSettling; }
	// 제자리 Turn. 몽타주 루트모션을 끄고, 몽타주의 루트 회전 곡선대로 UpdateDrivenTurn 이 몸을 돌린다.
	// (루트모션은 애님 갱신 뒤에 적용돼 AO 가 한 프레임 늦은 몸 방향으로 계산되고, 빠른 회전 중 상체가 튄다.)
	bool StartDrivenTurn(float TargetYaw);
	// 컨트롤러가 매 프레임 애님 갱신 직전에 부른다.
	void UpdateDrivenTurn(float DeltaTime);
	void InitializeAimReference(const FVector& MuzzleStart, const FVector& MuzzleDirection);
	FRotator GetAimPoseRotation(const FVector& AimPoint, float AimYaw) const;
	FVector GetAimReferenceLocation(float AimYaw) const;
	void UpdateAimFeedback(const FVector& MuzzleStart, const FVector& MuzzleDirection, float DeltaTime);
	bool GetPlayerAimLocation(FVector& OutLocation) const;
	bool CanSeeTarget() const;
	// Start→End 사이를 전투 판정을 막는 월드가 가리는지(아군 Walker·플레이어 무시)
	bool IsAimBlockedByWorld(const FVector& Start, const FVector& End, const AActor& Player) const;

	// --------- 총열 회전 ---------
	// 0 = 정지, 1 = 사격 속도. 올릴 때 SpinUpTime, 내릴 때 SpinDownTime 이 걸린다.
	// bSpinDownSound 가 false 면 멈추기 시작할 때 정지 소리(SpinDown) 없이 회전 소리만 끈다(피격으로 사격이 끊길 때).
	void SetBarrelSpinTarget(float Target, bool bSpinDownSound = true);
	// 밀치기가 진행 중인 사격을 끊는 중(피격으로 끊김)
	bool IsCancellingAttackForShove() const { return bCancellingAttackForShove; }
	void StopBarrelSpinImmediately();
	bool IsBarrelSpunUp() const { return BarrelSpin >= 0.99f; }

	// --------- 총 사운드 ---------
	// 총열 예열 길이(초). 사격 GA 가 첫 탄을 예열 끝 이후로 맞춘다.
	float GetSpinUpSoundDuration() const;
	// SpinUp 태그 소리(회전 루프, SC_MinigunStartLoop)를 총열이 멈추기 시작할 때까지 재생
	void PlaySpinUpSound();

	// 총열 예열 길이. 회전 루프가 시작되고 최소 이만큼 지나야 첫 탄이 나간다. 0 이면 SpinUp 소리 전체 길이(루프 없는 소리일 때)를 쓴다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float SpinUpSoundLength = 0.629f;

	// 회전 루프 소리(SpinUp)가 0 에서 최대 음량까지 커지는 시간. 0 이면 바로 최대 음량.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float SpinUpSoundFadeInTime = 0.5f;

	// --------- 열 ---------
	void AddHeat(float Amount);
	bool IsOverheatLocked() const;
	// 과열 잠금이 아니고, 열이 HeatResumeThreshold 이하이며, 지난 사격 뒤 FireRestTime 이 지났는지
	bool IsReadyToFire() const;
	void BeginOverheat();
	UAnimMontage* GetOverheatMontage() const { return OverheatMontage; }

	UTerGA_MinigunWalkerAttack* GetActiveMinigunAttackGA() const;
	bool ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const;

	// --------- 인식 중 상체 추적(총을 내린 자세) ---------
	// 컨트롤러가 매 틱 부른다. 사격 GA 가 AO 를 쥐고 있지 않으면 낮춤 AO 로 상체를 플레이어 쪽으로 돌리고,
	// bAllowTurn(정지 중)일 때 플레이어가 LowTurnStartYaw 를 넘으면 Turn 몽타주로 몸을 돌린다.
	void UpdateTargetTracking(float DeltaTime, bool bAllowTurn);
	// 걷기 시작하면 컨트롤러가 부른다. 진행 중인 낮춤 추적 Turn 을 멈춘다(몸 회전은 이동에 맡김).
	void CancelTrackTurnForMove();
	bool IsTrackTurning() const { return bTrackTurning; }

	// AnimBP: 낮춤 AO(AO_Minigun_Idle_Low)를 쓸지. 인식 중이고 총을 내린 자세일 때 true.
	UFUNCTION(BlueprintPure, Category = "Animation")
	bool IsLowAimOffsetActive() const;

	virtual const UTerCommonEnemyMontageData* GetTurnMontageData() const override;

	// --------- 뒷걸음 ---------
	// 사격 전 항상 뒷걸음한다. 뒤에 물러날 공간이 없으면 false.
	bool ShouldBackStep() const;
	UAnimMontage* GetBackStepMontage() const { return BackStepMontage; }

	// --------- 밀치기 ---------
	// 피격 반응을 정하기 전에 전투 컴포넌트가 부른다. 연속 피격 조건이 맞으면 밀치기를 시작하고 true.
	bool TryStartShoveForHit(const FTerCombatReactionResult& PendingReaction);
	bool IsShoving() const { return bShoving; }

	// 사격 중에만 플레이어를 막는 총 충돌. BeginPlay 에서 총 메시에 붙이고 총 메시 범위에 맞춘다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Minigun")
	TObjectPtr<UBoxComponent> GunBlocker;

	// 총구 화염 반사광. BeginPlay 에서 총구(Muzzle 소켓)에 붙는다. 발사마다 밝아졌다가 MuzzleLightFlashTime 동안 꺼진다.
	// Walker 앞면·총열·바닥에 붉은 빛이 깜빡이며 비친다(그림자 없음).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Minigun|MuzzleLight")
	TObjectPtr<UPointLightComponent> MuzzleLight;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun|MuzzleLight")
	FLinearColor MuzzleLightColor = FLinearColor(1.f, 0.35f, 0.08f);

	// 발사 순간 밝기(칸델라)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun|MuzzleLight", meta = (Units = "cd", ClampMin = "0.0"))
	float MuzzleLightIntensity = 100.f;

	// 빛이 닿는 거리
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun|MuzzleLight", meta = (Units = "cm", ClampMin = "0.0"))
	float MuzzleLightRadius = 250.f;

	// 한 발의 빛이 꺼지는 시간(초당 10발이면 0.1초 간격이라 이보다 짧으면 깜빡인다)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun|MuzzleLight", meta = (Units = "s", ClampMin = "0.01"))
	float MuzzleLightFlashTime = 0.07f;

	// 발마다 밝기를 이 비율만큼 무작위로 낮춘다(0 = 매번 같음)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun|MuzzleLight", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MuzzleLightRandomDim = 0.3f;

	// 발사 GA 가 탄마다 부른다.
	void FlashMuzzleLight();

	// 끄면 사격 중에도 총이 플레이어를 막지 않는다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun")
	bool bGunBlocksPlayerWhileFiring = true;

	// 총 메시 범위 대비 충돌 상자 크기
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (ClampMin = "0.1"))
	float GunBlockerScale = 1.f;

	// 총열 뼈(총열 뿌리). 충돌 상자는 이 뼈가 시작하는 곳에서 끊어, 앞으로 뻗은 총열은 플레이어가 통과하고 몸통만 막는다.
	// 탄 판정도 이 뼈 위치(총열 뿌리)에서 시작한다. 비우면 총 전체를 막고 판정은 총구에서 시작한다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun")
	FName GunBlockerBarrelBone = TEXT("barrel_spin");

	// 총열 뿌리(GunBlockerBarrelBone)에서 총구까지 거리. 없으면 0.
	float GetBarrelLength() const;

	// --------- AnimBP 변수 ---------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	bool bAimStance = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	bool bFiring = false;

	// 조준 자세에서 AO 를 쓸지. 사격 GA 가 켜고 끈다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	bool bAimOffsetEnabled = false;

	// 조준 목표(월드). 사격 GA·낮춤 추적이 쓴다. AnimBP 는 이 값을 직접 읽지 않는다.
	UPROPERTY(VisibleAnywhere, Category = "Animation")
	FRotator AimTargetRotation = FRotator::ZeroRotator;

	// AO 용 월드 조준 방향(AnimBP 가 Pitch 를 읽음). UpdateAnimAim 이 AimTargetRotation 을 각속도 제한으로 따라간다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	FRotator AimWorldRotation = FRotator::ZeroRotator;

	// 몸 기준 조준 각도(AO yaw)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float ContinuousAimYaw = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	FVector AimTargetWorldLocation = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float AimFeedbackYaw = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float AimFeedbackPitch = 0.f;

	// 0~1. 1 이 되면 과열
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Minigun")
	float Heat = 0.f;

	// 0~1 총열 회전 정도
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Minigun")
	float BarrelSpin = 0.f;

	// --------- 이동 ---------
	// 낮춤 걸음 속도(BS_Minigun_LowWalk 앞 걸음 약 125cm/s). 순찰·접근·복귀에 쓴다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "cm/s", ClampMin = "0.0"))
	float MoveSpeed = 120.f;

	// 플레이어를 보며 옆으로 걷는 속도(열 배출·과열 뒤 자리 옮기기)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "cm/s", ClampMin = "0.0"))
	float StrafeSpeed = 110.f;

	// 걸을 때 몸이 도는 속도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "deg", ClampMin = "0.0"))
	float MoveTurnRate = 90.f;

	// 걷기 시작부터 몸 회전 속도가 0 에서 MoveTurnRate 까지 올라가는 시간. 멈추면 다시 0 부터.
	// (걸음이 시작되는 프레임에 바로 MoveTurnRate 로 돌면 몸이 휙 돌아 보인다.)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "s", ClampMin = "0.0"))
	float MoveTurnRampTime = 0.5f;

	// 열 80% 뒤 옆으로 옮기는 거리
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "cm", ClampMin = "0.0"))
	FVector2D HeatVentRepositionDistance = FVector2D(200.f, 300.f);

	// 100% 과열 뒤 옆으로 옮기는 거리
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "cm", ClampMin = "0.0"))
	FVector2D OverheatRepositionDistance = FVector2D(300.f, 400.f);

	// --------- 낮춤 자세 상체 추적 ---------
	// (낮춤 AO 범위 Yaw -60~60 는 AO_Minigun_Idle_Low 블렌드스페이스가 자르므로 AO 각도는 조준 AO 와 같은 값을 쓴다.)
	// 정지 중 플레이어가 몸 정면에서 이 각도를 넘으면 Turn 몽타주로 몸을 돌린다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|LowAim", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "180.0"))
	float LowTurnStartYaw = 55.f;

	// 상체가 플레이어를 따라가는 최대 각속도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|LowAim", meta = (Units = "deg", ClampMin = "0.0"))
	float LowTrackYawSpeed = 180.f;

	// --------- 뒷걸음(총을 들기 직전, 항상) ---------
	// 뒤 공간 확인 거리(AM_Minigun_BackStep 루트모션 100cm)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|BackStep", meta = (Units = "cm", ClampMin = "0.0"))
	float BackStepDistance = 100.f;

	// --------- 밀치기(연속 피격) ---------
	// 이전 피격에서 이 시간 안에 다시 맞으면 연속 피격
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (Units = "s", ClampMin = "0.0"))
	float ShoveComboWindow = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ShoveChance = 0.4f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (Units = "s", ClampMin = "0.0"))
	float ShoveCooldown = 6.f;

	// 플레이어가 몸 정면에서 이 각도 안일 때만 밀친다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "180.0"))
	float ShoveFrontAngle = 120.f;

	// 밀치기를 시작할 수 있는 플레이어 거리(몸 중심~플레이어 중심 수평)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (Units = "cm", ClampMin = "0.0"))
	float ShoveTriggerDistance = 300.f;

	// 접촉 순간 이 거리·정면 각도 안에 있어야 맞는다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (Units = "cm", ClampMin = "0.0"))
	float ShoveHitRange = 250.f;

	// 몽타주 시작부터 총이 닿는 시간(AS_Minigun_Shove 접촉 0.74s)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (Units = "s", ClampMin = "0.0"))
	float ShoveContactTime = 0.74f;

	// 플레이어 반응 단계. Falldown = 넘어지며 약 4m 밀림, Large = 서서 약 1.8m 밀림(플레이어 피격 몽타주 기준).
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (Categories = "Ter.Combat.Reaction"))
	FGameplayTag ShoveReactionStage;

	// 피해 = 테이블 약공격 피해 × 이 값, 포이즈 피해 = 테이블 강공격 포이즈 피해
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (ClampMin = "0.0"))
	float ShoveDamageScale = 1.f;

	// 총이 닿는 순간(맞든 안 맞든) 총 중심에 나오는 충격파. 몸 정면(밀어내는 방향)을 바라보게 세운다(NS_MinigunShoveRing).
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove")
	TObjectPtr<UNiagaraSystem> ShoveShockwaveVFX;

	// --------- 사격 ---------
	// 사격을 시작하는 최대 거리(StateTree 가 판단)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "cm", ClampMin = "0.0"))
	float FireRange = 2000.f;

	// 탄 판정 길이
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "cm", ClampMin = "0.0"))
	float FireTraceLength = 5000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (ClampMin = "0.1"))
	float ShotsPerSecond = 12.f;

	// 탄 하나의 무작위 퍼짐(원뿔 반각)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0"))
	float ShotSpreadAngle = 1.5f;

	// 탄에 맞는 동안 플레이어가 탄 방향(수평)으로 밀리는 속도. 피격 반응(약)과 별개인 약한 넉백. 0 이면 없음.
	// 플레이어 이동 속도에 더해진다(앞으로 걸으면 그만큼 느려지고, 서 있으면 이 속도로 밀린다).
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "cm/s", ClampMin = "0.0"))
	float ShotKnockbackSpeed = 120.f;

	// 탄 하나가 밀림을 유지하는 시간. 다음 탄이 이 안에 맞으면 이어서 밀린다(초당 ShotsPerSecond 발이면 0.1초 간격).
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float ShotKnockbackHoldTime = 0.15f;

	// 사격 시작 전 총열 예열(회전만, 낮춤 자세)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float SpinUpTime = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.01"))
	float SpinDownTime = 1.2f;

	// 총열 회전 1 일 때 총 메시 회전 애니메이션 재생 속도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (ClampMin = "0.0"))
	float MaxBarrelSpinPlayRate = 4.f;

	// 사격 전 플레이어가 몸 정면에서 이 각도를 넘으면 Turn 으로 먼저 몸을 플레이어에게 돌린다(예열 중 낮춤 Turn, 한 번만).
	// 그 뒤 플레이어가 다시 벗어나도 돌지 않고 쏘며, 사격 중 따라가기(AO + 하체 Turn)가 쫓는다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float FireStartFacingYaw = 15.f;

	// 사격이 끝날 때 상체(AO)가 몸 정면에서 이 각도를 넘게 틀어져 있으면 하체 Turn 으로 몸을 상체 방향에 맞춘 뒤 총을 내린다.
	// 이보다 작은 각도는 AO 를 천천히 0 으로 되돌린다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float EndAlignYaw = 10.f;

	// 첫 조준점(총을 들어 정면을 본 순간 총구가 가리키는 곳)에서 플레이어까지 조준이 다가오는 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun|WalkIn", meta = (Units = "s", ClampMin = "0.01"))
	float WalkInDuration = 0.8f;

	// 다가온 뒤 조준점이 플레이어를 따라가는 최대 각속도. 빠르게 옆으로 달리면 벗어날 수 있다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0"))
	float TrackYawSpeed = 60.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0"))
	float TrackPitchSpeed = 40.f;

	// 사격 중에는 AO 로만 따라가다가 조준이 몸 정면에서 이 각도를 넘으면 Turn 몽타주로 몸을 조준 방향까지 돌린다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float FiringTurnStartYaw = 75.f;

	// 플레이어가 가려진 채 이 시간이 지나면 사격을 멈춘다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float LoseTargetDelay = 1.5f;

	// --------- 열 ---------
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeatVentThreshold = 0.8f;

	// 80% 까지 오르는 시간(사격 중)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat", meta = (Units = "s", ClampMin = "0.1"))
	float TimeToVentHeat = 5.f;

	// 80% → 100% 까지 더 쏘는 시간(플레이어가 가까울 때만)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat", meta = (Units = "s", ClampMin = "0.1"))
	float TimeFromVentToOverheat = 2.5f;

	// 80% 에서 플레이어가 이 거리 안이면 100% 까지 밀어붙인다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat", meta = (Units = "cm", ClampMin = "0.0"))
	float PushToOverheatRange = 800.f;

	// 사격하지 않을 때 초당 식는 양
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat", meta = (ClampMin = "0.0"))
	float CoolPerSecond = 0.15f;

	// 열이 이 값 이하로 식어야 다시 사격을 시작한다(80% 배출 뒤 바로 다시 들지 않게).
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeatResumeThreshold = 0.5f;

	// 사격이 끝난 뒤 다음 사격까지 최소 쉬는 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat", meta = (Units = "s", ClampMin = "0.0"))
	float FireRestTime = 1.f;

	// 100% 과열 후 사격할 수 없는 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat", meta = (Units = "s", ClampMin = "0.0"))
	float OverheatLockTime = 3.f;

	// 총 메시 머티리얼의 열 스칼라 파라미터(총열 색). 비우면 쓰지 않는다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat")
	FName HeatMaterialParameter = TEXT("Heat");

	// 열이 HeatVentThreshold 이상인 동안 총구에 붙는 가는 연기
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat")
	TObjectPtr<UNiagaraSystem> OverheatSmokeVFX;

	// 100% 과열 순간 한 번 나오는 증기
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Heat")
	TObjectPtr<UNiagaraSystem> OverheatSteamVFX;

	// --------- 조준 보정 ---------
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "cm"))
	float TargetAimHeightOffset = 5.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim")
	FName TargetAimBone = TEXT("spine_05");

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg"))
	float AimYawCorrection = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg"))
	float AimPitchCorrection = 0.f;

	// 총열 오차 보정이 따라붙는 속도(초당). 프레임마다 오차의 일정 비율을 한 번에 더하면 시작 때 조준이 몇 프레임 연속 튄다.
	// 4 = 약 0.25초에 오차의 63%, 0.6초에 90%.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (ClampMin = "0.0"))
	float AimFeedbackSpeed = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg"))
	float MaxAimFeedbackAngle = 15.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "cm"))
	float AimFeedbackMinDistance = 100.f;

	// 근접 시 조준점을 기준점에서 이 거리 이상 앞으로 민다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "cm", ClampMin = "0.0"))
	float MinAimDistance = 250.f;

	// AO 범위(AO_Minigun_Idle_Aim: yaw ±90, pitch -30~45)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float MaxAimYaw = 90.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float MaxAimPitch = 45.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float MaxAimPitchDown = 30.f;

	// AnimBP 로 넘기는 조준 방향(월드)의 최대 각속도. 목표 추적(TrackYawSpeed·LowTrackYawSpeed)보다 커서 평소엔 걸리지 않고,
	// 단계가 바뀌며 목표가 한 번에 바뀔 때(사격 시작·내림·과열·보정값 변화)만 몇 프레임에 걸쳐 잇는다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "1.0"))
	float AnimAimMaxYawSpeed = 360.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "1.0"))
	float AnimAimMaxPitchSpeed = 120.f;

	// 총을 다 든 뒤 조준 AO 가 들기 끝 각도에서 플레이어 쪽으로 도는 각속도(초당).
	// 사격 중 추적(TrackYawSpeed·TrackPitchSpeed)보다 빨라야 움직이는 목표를 따라잡는다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "1.0"))
	float AimRaiseYawSpeed = 90.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "1.0"))
	float AimRaisePitchSpeed = 60.f;

protected:
	virtual void InitAbilitySystemComponent() override;
	virtual bool ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UAnimMontage> OverheatMontage;

	// 낮춤 → 물러나며 조준(루트모션)
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UAnimMontage> BackStepMontage;

	// 낮춤 → 총 밀치기 → 낮춤
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UAnimMontage> ShoveMontage;

	// 총을 내린 자세에서 쓸 Turn 몽타주 묶음(DA_MinigunLowTurnMontage). 비우면 Common Montage Data 의 Turn 을 쓴다.
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UTerCommonEnemyMontageData> LowTurnMontageData;

	// 사격 중(조준 자세) 쓸 하체 전용 Turn 몽타주 묶음(DA_MinigunFiringTurnMontage, LowerBody 슬롯).
	// 상체는 사격 루프·AO 를 유지한다. 비우면 Common Montage Data 의 Turn 을 쓴다.
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UTerCommonEnemyMontageData> FiringTurnMontageData;

	bool bLowAimOffsetEnabled = false;
	bool bTrackTurning = false;

	// 몸 기준 목표 조준 각도(±MaxAimYaw). 목표가 등 뒤 반대쪽이면 지금 상체 쪽 한계.
	float BodyRelativeAimYaw(float DesiredRelative, float CurrentRelative) const;
	// BeginAimSettle 뒤 AO 각도가 목표에 닿을 때까지
	bool bAimSettling = false;

	// StartDrivenTurn 으로 시작한 Turn
	TWeakObjectPtr<UAnimMontage> DrivenTurnMontage;
	int32 DrivenTurnInstanceID = INDEX_NONE;
	float DrivenTurnStartYaw = 0.f;
	float DrivenTurnDeltaYaw = 0.f;
	float DrivenTurnRootYaw = 0.f;   // 몽타주 전체의 루트 회전(yaw, 부호 있음)
	// 몽타주 위치(1/60초 간격)별 누적 루트 yaw
	TArray<float> DrivenTurnYawCurve;
	void BuildDrivenTurnYawCurve(const UAnimMontage& Montage);
	float SampleDrivenTurnYaw(float Position) const;

	void ShoveImpact();
	void HandleShoveMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	bool IsTargetInFront(float MaxDistance, float MaxAngle) const;

	FTimerHandle ShoveContactTimerHandle;
	bool bShoving = false;
	bool bCancellingAttackForShove = false;
	double LastHitTime = -1000.0;
	double LastShoveTime = -1000.0;
	float ShoveDamage = 0.f;
	float ShovePoiseDamage = 0.f;

	UFUNCTION()
	void HandleMinigunCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	void UpdateHeatPresentation();
	void RefreshTickEnabled();

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> SmokeComponent;

	// 총열 회전 시작·정지 소리(총 메시에 붙음). 새 소리가 나면 이전 소리는 짧게 줄인다.
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> SpinAudio;

	void PlaySpinSound(FGameplayTag SoundTag, float FadeInTime = 0.f);
	void StopSpinSound(float FadeTime);

	FVector AimReferenceOffset = FVector::ZeroVector;
	FTransform LastAimFeedbackMuzzle = FTransform::Identity;
	bool bHasAimFeedbackSample = false;
	float BarrelSpinTarget = 0.f;
	// 총구 빛 밝기(0~1). 발사마다 올라가고 Tick 에서 줄어든다.
	float MuzzleLightLevel = 0.f;
	float MuzzleLightPeak = 1.f;
	float LastHeatMaterialValue = -1.f;
	double OverheatLockEndTime = -1.0;
};
