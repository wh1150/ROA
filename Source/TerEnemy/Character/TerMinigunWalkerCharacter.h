#pragma once

#include "CoreMinimal.h"
#include "TerRifleWalkerCharacter.h"
#include "TerMinigunWalkerCharacter.generated.h"

class UAnimMontage;
class UAudioComponent;
class UBoxComponent;
class UNiagaraSystem;
class UTerGA_MinigunWalkerAttack;


/**
 * 미니건 Walker. 엘리트 장갑형(장갑 부품은 BP 에서 추가), 느리고 화력이 강하다.
 * 미발견 중에는 총을 하반신 앞에 내린 낮춤 자세, 플레이어를 인식하면 총을 들고 인식하는 동안 내리지 않는다.
 * 총은 "Rifle" 태그를 붙인 스켈레탈 메시(SKM_Minigun)이며 "Muzzle" 소켓(+X = 총열 앞)을 쓴다.
 * 총열 회전은 총 메시의 반복 회전 애니메이션 재생 속도(BarrelSpinRate)로 표현한다.
 * 사격(FireDuration 동안)은 UTerGA_MinigunWalkerAttack 이 맡고, 캐릭터는 자세·조준·총열 회전 상태를 가진다.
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
	// 총열 소리: SpinUp(SC_MinigunSpinUp = MinigunWindup → MinigunSpinLoop 루프)를 예열 시작부터 총열이 멈추기 시작할 때까지,
	//           멈추기 시작하면 SpinDown(SC_MinigunWindDown).
	// 사격 소리: Fire(SC_MinigunFireLoop = MinigunStartup → MinigunLoop 루프)를 사격하는 동안(SetFiring), 사격이 끝나면 바로 끊는다.
	//           사격이 끝날 때(피격으로 끊길 때 제외) Overheat 를 함께 낸다(사격 GA).
	// 총열 예열 길이(초). 사격 GA 가 첫 탄을 예열 끝 이후로 맞춘다.
	float GetSpinUpSoundDuration() const;
	// SpinUp 태그 소리를 총열이 멈추기 시작할 때까지 재생
	void PlaySpinUpSound();

	// 총열 예열 길이. 회전 소리가 시작되고 최소 이만큼 지나야 첫 탄이 나간다(MinigunWindup 길이 0.74s). 0 이면 SpinUp 소리 전체 길이(루프 없는 소리일 때)를 쓴다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float SpinUpSoundLength = 0.74f;

	// 회전 소리(SpinUp)가 0 에서 최대 음량까지 커지는 시간. 0 이면 바로 최대 음량(Windup 시작음이 그대로 들린다).
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float SpinUpSoundFadeInTime = 0.f;

	// --------- 총 들기(인식하는 동안 내리지 않음) ---------
	// 총을 다 들어 조준 AO 가 켜져 있는지. 이때만 사격 위치로 걷거나 사격을 시작한다.
	bool IsWeaponReady() const { return bAimStance && bAimOffsetEnabled && !bRaisingWeapon; }
	// 지난 사격이 끝나고 FireRestTime 이 지났는지
	bool IsReadyToFire() const;
	// 조준 AO 목표를 플레이어로 정한다. AO 각도는 AimRaise 속도로 따라간다(사격 전·사격 사이·이동 중).
	void TrackAimToPlayer();

	UTerGA_MinigunWalkerAttack* GetActiveMinigunAttackGA() const;
	bool ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const;

	// --------- 인식 중 자세·상체 추적 ---------
	// 컨트롤러가 매 틱 부른다. 인식하면 총을 들고(처음 한 번은 뒤에 공간이 있으면 뒷걸음), 사격 GA 가 없는 동안
	// 조준 AO 로 상체를 플레이어 쪽으로 돌리며, bAllowTurn(정지 중)일 때 FiringTurnStartYaw 를 넘으면 하체 Turn 으로 몸을 돌린다.
	// 인식을 잃으면 AO 를 정면으로 되돌린 뒤 총을 내린다.
	void UpdateTargetTracking(float DeltaTime, bool bAllowTurn);
	// 걷기 시작하면 컨트롤러가 부른다. 진행 중인 추적 Turn 을 멈춘다(몸 회전은 이동에 맡김).
	void CancelTrackTurnForMove();
	bool IsTrackTurning() const { return bTrackTurning; }

	// AnimBP: 낮춤 AO(AO_Minigun_Idle_Low)를 쓸지. 총을 내린 자세에서 상체가 아직 정면이 아닐 때(밀치기·인식 상실 직후) true.
	UFUNCTION(BlueprintPure, Category = "Animation")
	bool IsLowAimOffsetActive() const;

	virtual const UTerCommonEnemyMontageData* GetTurnMontageData() const override;

	// --------- 뒷걸음 ---------
	// 인식 후 처음 총을 들 때 뒷걸음한다. 뒤에 물러날 공간이 없으면 false.
	bool ShouldBackStep() const;

	// --------- 밀치기 ---------
	// 피격 반응을 정하기 전에 전투 컴포넌트가 부른다. 연속 피격 조건이 맞으면 밀치기를 시작하고 true.
	bool TryStartShoveForHit(const FTerCombatReactionResult& PendingReaction);
	bool IsShoving() const { return bShoving; }

	// 사격 중에만 플레이어를 막는 총 충돌. BeginPlay 에서 총 메시에 붙이고 총 메시 범위에 맞춘다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Minigun")
	TObjectPtr<UBoxComponent> GunBlocker;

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

	// 0~1 총열 회전 정도
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Minigun")
	float BarrelSpin = 0.f;

	// --------- 이동 ---------
	// 낮춤 걸음 속도(BS_Minigun_LowWalk 앞 걸음 약 125cm/s). 순찰·접근·복귀에 쓴다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "cm/s", ClampMin = "0.0"))
	float MoveSpeed = 120.f;

	// 플레이어를 보며 옆으로 걷는 속도(사격 뒤 자리 옮기기)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "cm/s", ClampMin = "0.0"))
	float StrafeSpeed = 110.f;

	// 걸을 때 몸이 도는 속도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "deg", ClampMin = "0.0"))
	float MoveTurnRate = 90.f;

	// 걷기 시작부터 몸 회전 속도가 0 에서 MoveTurnRate 까지 올라가는 시간. 멈추면 다시 0 부터.
	// (걸음이 시작되는 프레임에 바로 MoveTurnRate 로 돌면 몸이 휙 돌아 보인다.)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "s", ClampMin = "0.0"))
	float MoveTurnRampTime = 0.5f;

	// 사격이 끝난 뒤(사격 시간 끝) 옆으로 옮기는 거리. 쉬는 시간(FireRestTime) 중 옆걸음에도 쓴다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Move", meta = (Units = "cm", ClampMin = "0.0"))
	FVector2D FireRepositionDistance = FVector2D(200.f, 300.f);

	// --------- 낮춤 자세 상체 ---------
	// (낮춤 AO 범위 Yaw -60~60 는 AO_Minigun_Idle_Low 블렌드스페이스가 자르므로 AO 각도는 조준 AO 와 같은 값을 쓴다.)
	// 총을 내린 자세에서 상체(낮춤 AO)가 도는 최대 각속도(밀치기 전 Turn 중 플레이어 쪽으로, 대상이 없을 때 정면으로)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|LowAim", meta = (Units = "deg", ClampMin = "0.0"))
	float LowTrackYawSpeed = 180.f;

	// --------- 뒷걸음(인식 후 처음 총을 들 때) ---------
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

	// 플레이어가 몸 정면에서 이 각도보다 벌어져 있으면 밀치기 전에 그 방향으로 Turn 을 1회 한다(돌고 나서 다시 재지 않음).
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Shove", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "180.0"))
	float ShoveTurnStartAngle = 30.f;
	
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
	float ShotsPerSecond = 35.f;

	// 한 번 사격하는 시간(첫 탄부터). 끝나면 쏘기를 멈추고 총을 든 채 옆으로 자리를 옮긴다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.1"))
	float FireDuration = 1.5f;

	// 사격이 끝난 뒤 다음 사격까지 최소 쉬는 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float FireRestTime = 5.f;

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

	// 사격 시작 전 총열 예열(회전만, 조준 자세)
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float SpinUpTime = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.01"))
	float SpinDownTime = 1.2f;

	// 총열 회전 1 일 때 총 메시 회전 애니메이션 재생 속도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (ClampMin = "0.0"))
	float MaxBarrelSpinPlayRate = 4.f;

	// 사격 전(예열 중) 플레이어가 몸 정면에서 이 각도를 넘으면 하체 Turn 으로 먼저 몸을 플레이어에게 돌린다(한 번만).
	// 그 뒤 플레이어가 다시 벗어나도 돌지 않고 쏘며, 사격 중 따라가기(AO + 하체 Turn)가 쫓는다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float FireStartFacingYaw = 15.f;

	// 첫 조준점(사격 시작 순간 총구가 가리키는 곳)에서 플레이어까지 조준이 다가오는 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun|WalkIn", meta = (Units = "s", ClampMin = "0.01"))
	float WalkInDuration = 0.8f;

	// 다가온 뒤 조준점이 플레이어를 따라가는 최대 각속도. 빠르게 옆으로 달리면 벗어날 수 있다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0"))
	float TrackYawSpeed = 30.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0"))
	float TrackPitchSpeed = 40.f;

	// 총을 든 동안(사격 중·사격 사이 정지 중)은 AO 로만 따라가다가 조준이 몸 정면에서 이 각도를 넘으면 하체 Turn 으로 몸을 조준 방향까지 돌린다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float FiringTurnStartYaw = 75.f;

	// 플레이어가 가려진 채 이 시간이 지나면 사격을 멈춘다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Minigun", meta = (Units = "s", ClampMin = "0.0"))
	float LoseTargetDelay = 1.5f;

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
	// 단계가 바뀌며 목표가 한 번에 바뀔 때(사격 시작·보정값 변화)만 몇 프레임에 걸쳐 잇는다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "1.0"))
	float AnimAimMaxYawSpeed = 360.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "1.0"))
	float AnimAimMaxPitchSpeed = 120.f;

	// 총을 든 뒤 사격하지 않는 동안 조준 AO 가 플레이어 쪽으로 도는 각속도(초당).
	// 사격 중 추적(TrackYawSpeed·TrackPitchSpeed)보다 빨라야 움직이는 목표를 따라잡는다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "1.0"))
	float AimRaiseYawSpeed = 90.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "1.0"))
	float AimRaisePitchSpeed = 60.f;

protected:
	virtual void InitAbilitySystemComponent() override;
	virtual bool ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const override;

private:
	// 낮춤 → 물러나며 조준(루트모션). 인식 후 처음 총을 들 때 쓴다.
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

	// 총 들기: 낮춤 → 조준(뒷걸음 몽타주 또는 AnimBP LowToAim). 끝나면 지금 총열로 조준 기준점을 잡고 조준 AO 를 켠다.
	void BeginWeaponRaise(bool bAllowBackStep);
	void FinishWeaponRaise();
	bool bRaisingWeapon = false;
	bool bBackStepRaising = false;
	bool bRaisedForTarget = false;   // 이번 인식에서 이미 한 번 들었음(뒷걸음은 처음 한 번만)
	double RaiseEndTime = 0.0;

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
	bool BeginShoveMontage();
	void HandleShoveTurnBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	void HandleShoveMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	bool IsTargetInFront(float MaxDistance, float MaxAngle) const;
	
	TWeakObjectPtr<UAnimMontage> ShoveTurnMontage;
	FTimerHandle ShoveContactTimerHandle;
	bool bShoveTurning = false;
	bool bShoving = false;
	bool bCancellingAttackForShove = false;
	double LastHitTime = -1000.0;
	double LastShoveTime = -1000.0;
	float ShoveDamage = 0.f;
	float ShovePoiseDamage = 0.f;

	UFUNCTION()
	void HandleMinigunCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	void RefreshTickEnabled();

	// 총열 회전 시작·정지 소리(총 메시에 붙음). 새 소리가 나면 이전 소리는 짧게 줄인다.
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> SpinAudio;

	void PlaySpinSound(FGameplayTag SoundTag, float FadeInTime = 0.f);
	void StopSpinSound(float FadeTime);

	// 사격 소리(Fire 태그, 시작음 → 루프). SetFiring 이 켜고 끈다.
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FireAudio;
	void StopFireSound();

	FVector AimReferenceOffset = FVector::ZeroVector;
	FTransform LastAimFeedbackMuzzle = FTransform::Identity;
	bool bHasAimFeedbackSample = false;
	float BarrelSpinTarget = 0.f;
};
