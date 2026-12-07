#pragma once

#include "Boss/Stalker/TerStalkerDoubleStabAbility.h"
#include "TerStalkerMissileStabAbility.generated.h"

class AStalkerMissileActor;

// 미사일 착탄점 배치. 기준: 타겟 위치가 원점, 보스 -> 타겟 방향이 앞(+)이다.
UENUM(BlueprintType)
enum class EStalkerMissileLayout : uint8
{
	// ImpactAreaSize 직사각형 안 무작위
	Random,
	// 타겟을 둘러싼 반지름 HerdRadius 호. 보스 쪽 HerdGapAngle만 비워 둔다(가운데는 비운다).
	Horseshoe,
	// 뒤(WallBehind) 띠 + 양옆(WallHalfWidth) 띠를 보스 앞(보스 중심에서 WallBossGap)까지 이은 길. 보스 쪽만 열려 있다.
	// 옆 띠는 WallSpacing 간격이라 미사일 수가 거리에 비례한다(사이클의 Missiles는 쓰지 않는다).
	// 보스와 WallCenterMinDistance 이상 떨어져 있으면 타겟 자리에도 HerdCenterCount발을 떨어뜨려 앞으로 나오게 한다.
	Wall
};

// 한 사이클의 미사일 구간 설정.
USTRUCT(BlueprintType)
struct FStalkerMissileCycle
{
	GENERATED_BODY()

	FStalkerMissileCycle() = default;
	FStalkerMissileCycle(float InPlayRate, int32 InMissiles, EStalkerMissileLayout InLayout, float InFlightDuration)
		: PlayRate(InPlayRate), Missiles(InMissiles), Layout(InLayout), FlightDuration(InFlightDuration) {}

	// Missile 섹션 재생 속도. 경고 시간(MissileLeadTime)과 버티는 동작이 그만큼 짧아진다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.1"))
	float PlayRate = 1.0f;

	// 발사 노티파이(VolleyNotifyCount개)에 고르게 나눠 쏜다. 많으면 한 노티파이에 여러 발. Wall 배치는 거리로 정해져 쓰지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1"))
	int32 Missiles = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EStalkerMissileLayout Layout = EStalkerMissileLayout::Random;

	// 비행 시간. 섹션이 빨라져도 찍기 Commit 전에 떨어지도록 함께 줄인다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.1", Units="s"))
	float FlightDuration = 1.6f;
};

// 스토커 미사일+더블스탭 콤보. 몽타주 하나의 섹션을 Cycles 수만큼 돈다:
//   Missile   제자리에 버티고, 섹션에 들어오는 순간 착탄점을 정해 경고를 먼저 띄운다(사이클 설정의 수/배치/속도).
//             Missile.Left/Right 노티파이마다 해당 쪽 포탑 소켓에서 그 지점으로 쏜다.
//   Approach  (반복 섹션) 타겟이 StabStartDistance 안이고 정면 MaxStartAngle 안이면 바로 찍기 섹션으로 넘어간다.
//             아니면 루트 모션 걸음으로 다가가며 ApproachTurnSpeed로 돈다(최대 ApproachMaxTime).
//   Stab      앞다리 두 번 찍기(왼쪽, 오른쪽. 애니에 키로 찍어 가운데선 좌우로 꽂힌다). 추적 구간마다 몸을 돌리고
//             맞춤 이동으로 타겟을 StrikePoint에 둔다. 판정은 몽타주 공격 판정 노티파이. 다음은 Approach를 거쳐 다시 Missile:
//             타겟이 MissileMaxDistance 안이면 바로 Missile, 멀면 그 안까지 걸어 들어간 뒤 쏜다(최대 ApproachMaxTime).
//   Finale    마지막 사이클의 찍기: 첫 찍기 + 온 체중을 싣는 두 번째 찍기(노티파이 피해 덮어쓰기 1.5배)로 다리가 박혀 몇 초 묶인다.
// Recovery 노티파이는 Finale에만 둔다(사이클 사이에 넣으면 추적이 막힌다). 끝은 몽타주 종료로 처리한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerMissileStabAbility : public UStalkerDoubleStabAbility
{
	GENERATED_BODY()

public:
	// 공격 중 이동(UStalkerAttackAbility)을 쓰지 않는다. MissileStab: 미사일 구간은 제자리, 접근 구간은 자체 걸음이 맡는다.
	virtual bool AllowsAttackMove() const override { return false; }
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	// AI 컨트롤러가 패턴 중 매 틱 부른다. 섹션 전환/접근을 여기서 처리하고 Stab 섹션에서만 기본 선딜 접근을 쓴다.
	virtual void UpdateWindupApproach(float DeltaSeconds) override;

	// 사이클마다 하나씩. 개수가 사이클 수이고, 마지막 사이클은 Stab 대신 Finale로 찍는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab")
	TArray<FStalkerMissileCycle> Cycles = {
		FStalkerMissileCycle(1.0f, 8, EStalkerMissileLayout::Random, 1.6f),
		FStalkerMissileCycle(1.33f, 12, EStalkerMissileLayout::Horseshoe, 1.2f),
		FStalkerMissileCycle(1.55f, 16, EStalkerMissileLayout::Wall, 1.05f) };

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab")
	FName MissileSection = TEXT("Missile");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab")
	FName ApproachSection = TEXT("Approach");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab")
	FName StabSection = TEXT("Stab");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab")
	FName FinaleSection = TEXT("Finale");

	// 앞다리가 꽂히는 지점(보스 기준 cm, X 앞, Y 오른쪽). 애니 키: 찍는 순간 루트에서 앞 약 795, 좌우 ±90(두 발 사이가 가운데).
	// 추적 구간(Tracking ~ Commit) 동안 타겟이 이 지점에 오도록 몸을 옮긴다. 다음 찍기까지 남은 루트 모션 전진을 빼고 잰다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab", meta=(Units="cm"))
	FVector2D StrikePoint = FVector2D(795.0f, 0.0f);

	// 맞춤 이동 최대 속도(루트 모션 위에 더한다). 속도는 남은 거리 ÷ 확정(Commit)까지 남은 시간. 0이면 맞추지 않는다.
	// 몽타주가 루트 모션이라 이동 입력은 무시되므로 몸을 직접 쓸어 옮긴다(충돌/바닥 끊김에서 멈춘다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab", meta=(ClampMin="0", Units="cm/s"))
	float AlignSpeed = 1000.0f;

	// 이 거리 안이면 맞춘 것으로 보고 멈춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab", meta=(ClampMin="0", Units="cm"))
	float AlignTolerance = 30.0f;

	// 0에서 최대 맞춤 속도까지 걸리는 시간(무거운 몸이 버티다 끌려가는 느낌, 갑자기 미끄러지지 않게).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab", meta=(ClampMin="0.01", Units="s"))
	float AlignAccelTime = 0.2f;

	// 이 거리 안(그리고 정면 MaxStartAngle 안)이면 다가가지 않고 바로 찍는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab", meta=(ClampMin="0", Units="cm"))
	float StabStartDistance = 900.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab", meta=(ClampMin="0", Units="s"))
	float ApproachMaxTime = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab", meta=(ClampMin="0", Units="deg/s"))
	float ApproachTurnSpeed = 90.0f;

	// 찍기 뒤 다음 미사일 전: 타겟이 이보다 멀면 이 안으로 걸어 들어간 뒤 쏜다. Wall 길도 이 거리까지만 잇는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab", meta=(ClampMin="0", Units="cm"))
	float MissileMaxDistance = 1800.0f;

	// 접근 중 이 거리보다 가까우면 앞으로 걷지 않고 돌기만 한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|MissileStab", meta=(ClampMin="0", Units="cm"))
	float ApproachMinDistance = 350.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile")
	TSubclassOf<AStalkerMissileActor> MissileClass;

	// 몽타주 Missile 섹션의 발사 노티파이(Missile.Left/Right) 수. 사이클 미사일을 이 수에 나눠 쏜다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="1"))
	int32 VolleyNotifyCount = 8;

	// 재생 속도 1에서 경고를 띄운 뒤 첫 발까지의 시간(경고가 차오르는 속도 기준). 실제 발사는 노티파이 시점이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0", Units="s"))
	float MissileLeadTime = 1.0f;

	// 경고를 한꺼번에 띄우지 않고 줄마다 이 간격(재생 속도 1 기준, 사이클 속도만큼 짧아진다)으로 차례로 띄운다. 같은 줄은 함께 뜬다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0", Units="s"))
	float ArmInterval = 0.1f;

	// true: 타겟 뒤(보스에서 먼 쪽)부터 보스 쪽으로. false: 보스 쪽부터 멀리. 쏘는(착탄) 순서도 같다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile")
	bool bArmFarFirst = true;

	// Random 배치: 착탄점을 뽑을 직사각형(가로 X, 세로 Y, cm). 타겟 위치가 중심, 보스->타겟 방향이 세로축이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="1", Units="cm"))
	FVector2D ImpactAreaSize = FVector2D(1200.0f, 800.0f);

	// Wall 배치: 멀 때 타겟 자리(제자리에 버티면 맞는다)에 떨어뜨릴 수.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0"))
	int32 HerdCenterCount = 1;

	// Wall 배치: 보스-타겟 거리가 이 이상이면 가운데에도 떨어뜨린다(가까우면 가운데는 비운다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0", Units="cm"))
	float WallCenterMinDistance = 900.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0", Units="cm"))
	// 650: 480이면 폭발 VFX가 타겟 바로 옆이라 이어지는 다리 찍기가 가려졌다.
	float HerdRadius = 650.0f;

	// Horseshoe에서 보스 쪽으로 비워 두는 각도.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0", ClampMax="360", Units="deg"))
	float HerdGapAngle = 90.0f;

	// Wall: 타겟 뒤 띠까지의 거리와 양옆 띠까지의 거리.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0", Units="cm"))
	// 500: 300이면 뒤 띠 폭발 VFX가 마지막 찍기를 가렸다.
	float WallBehind = 500.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0", Units="cm"))
	float WallHalfWidth = 380.0f;

	// Wall: 뒤 띠 미사일 수(양쪽에 반씩). 4: 6발이 촘촘히 덮어 마지막 찍기가 안 보였다(user 2026-11-25).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="1"))
	int32 WallBackCount = 4;

	// Wall: 뒤 띠 안쪽 발의 가운데선에서의 거리. 폭발 반지름과 같으면 두 폭발이 가운데에서 맞닿는다(가운데에 중심이 오지 않는다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0", Units="cm"))
	float WallBackInnerOffset = 200.0f;

	// Wall: 옆 띠 미사일 간격(길이 길수록 많이 쏜다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="50", Units="cm"))
	float WallSpacing = 150.0f;

	// Wall: 옆 띠가 끝나는 곳(보스 중심에서 타겟 쪽으로 이 거리, 앞다리 찍기 범위쯤).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0", Units="cm"))
	float WallBossGap = 450.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="1", Units="cm"))
	float ExplosionRadius = 200.0f;

	// 미사일 폭발 피해. 시트(패턴 데이터)의 피해 값은 다리 찍기에 쓴다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0"))
	float MissileDamage = 15.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(ClampMin="0"))
	float MissilePoiseDamage = 30.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag MissileReactionStage;

	// Missile.Left/Right 노티파이마다 이 소켓들을 차례로 쓴다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile")
	TArray<FName> LeftLaunchSockets = { TEXT("weapon_1_l"), TEXT("weapon_2_l") };

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Missile")
	TArray<FName> RightLaunchSockets = { TEXT("weapon_1_r"), TEXT("weapon_2_r") };

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;
	// 앞다리는 애니 키로 찍고 판정은 몽타주 공격 판정 노티파이가 한다.
	virtual bool UsesStabLeg() const override { return false; }

private:
	void EnterSection(FName Section);
	void UpdateApproach(float DeltaSeconds);
	// 찍기 섹션 추적 구간: 타겟이 StrikePoint에 오도록 몸을 옮긴다.
	void UpdateStrikeAlign(float DeltaSeconds);
	// Position 뒤 첫 판정 시작(AttackWindow.Begin) 시각. 없으면 -1.
	float GetNextStrikeTime(float Position) const;
	void ArmMissiles(const FStalkerMissileCycle& Cycle);
	// Horseshoe/Wall 착탄점(타겟 기준: X 앞(보스->타겟), Y 오른쪽). Random이면 비어 있다. Distance: 보스-타겟 수평 거리.
	TArray<FVector2D> GetLayoutOffsets(const FStalkerMissileCycle& Cycle, float Distance) const;
	void FireMissile(bool bLeft);
	// 다음 줄의 경고를 띄운다(타이머). 노티파이가 먼저 오면 FireMissile이 그 발까지 당겨 띄운다.
	void ArmNextStep();
	void ArmMissileAt(int32 Index);
	void ClearArmedMissiles();
	void SetNextSection(FName From, FName To) const;
	void SetPlayRate(float Rate) const;
	const FStalkerMissileCycle& GetCycle() const;
	bool IsLastCycle() const { return StabsStarted + 1 >= Cycles.Num(); }
	bool IsStrikeSection(FName Section) const { return Section == StabSection || Section == FinaleSection; }

	// 착탄점은 섹션 시작에 한 번 정하고, 경고(미사일 액터)는 줄마다 늦게 만든다. 인덱스는 ArmedMissiles와 같다(아직 안 띄웠으면 null).
	struct FPendingMissile
	{
		FVector Point = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		int32 Step = 0;
		float FireTime = 0.0f;   // 섹션 시작부터 이 발을 쏠 노티파이까지 예상 시간(경고가 차오르는 속도 기준)
	};

	UPROPERTY(Transient)
	TArray<TObjectPtr<AStalkerMissileActor>> ArmedMissiles;

	TArray<FPendingMissile> PendingMissiles;
	FTimerHandle ArmTimer;
	float ArmStartTime = 0.0f;
	float PendingFlightDuration = 1.0f;
	int32 NextToArm = 0;
	int32 ArmStep = 0;

	FName CurrentSection = NAME_None;
	int32 StabsStarted = 0;
	int32 FiredMissiles = 0;
	int32 VolleyIndex = 0;   // 이번 미사일 구간에서 받은 발사 노티파이 수
	int32 LeftShots = 0;
	int32 RightShots = 0;
	float ApproachElapsed = 0.0f;
	FVector AlignVelocity = FVector::ZeroVector;
	bool bApproachToMissile = false;   // 이번 Approach가 찍기 뒤 미사일 전 거리 조절인가(아니면 찍기 전 접근)
};
