#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Character/BodyPart/TerTailAnimInstance.h"
#include "TerTailSheathComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class USceneComponent;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTerWeaponPresentationComponent;

/**
 * 벽 세우기(사용자 2026-11-12: 검집이 움직이는 쪽 벽에 부딪힐 것 같으면 초록 축 기준으로 검집을 세로로 세워 좁은 곳도 통과).
 * 0.1 s마다 칼 선을 구 스윕(캡슐 검사)한다. 기본 자세가 막히면 30/60/90도씩 세운 자세를 차례로 보고, 처음 비는 자세를 쓴다.
 */
USTRUCT(BlueprintType)
struct FTerTailSheathWallFlip
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WallFlip")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WallFlip", meta=(ClampMin="0.5"))
	float ProbeRadius = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WallFlip", meta=(ClampMin="0.02"))
	float EvalInterval = 0.1f;

	// 검집이 이만큼(초) 뒤에 있을 자리에서 검사한다(움직이는 쪽 벽을 미리).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WallFlip", meta=(ClampMin="0.0"))
	float Lookahead = 0.15f;

	// 세운 뒤 기본 자세(0)가 이만큼 연속으로 비어야 기본으로 돌아간다(벽 앞에서 왔다 갔다 하지 않게). 중간 단계로는 내려가지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WallFlip", meta=(ClampMin="1"))
	int32 ClearEvalsToReturn = 4;  // 2(0.2 s)는 벽을 따라 걸을 때 7 s에 9번 바뀌었다(PIE 2026-11-12)

	// 세우고 눕히는 회전 속도(도/초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WallFlip", meta=(ClampMin="1.0"))
	float RollRateDeg = 540.0f;
};

/**
 * 검집이 보이는 조건(사용자 2026-11-12: 꼬리 가동 범위를 넘어가면 검집이 무기째로 디졸브로 사라지고, 꼬리가 안정되면 다시 나타난다.
 * 가동 범위 = 기존 문턱 - 꼬리 끝이 급격히 움직이거나 공격 중). 속도·거리는 몸 루트 뼈 좌표계에서 본 꼬리 끝(걸러지기 전)의 값이다.
 */
USTRUCT(BlueprintType)
struct FTerTailSheathRelease
{
	GENERATED_BODY()

	// false = 늘 보인다(이 기능 이전 모습).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release")
	bool bEnabled = true;

	// 공격 중(Ter.Player.State.Action.Attack 태그)에는 사라진다. 이 태그는 복제되지 않아 로컬 캐릭터에서만 동작한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release")
	bool bWhileAttacking = true;

	// 이 태그 중 하나라도 있으면 공격과 같이 사라진다(예: 차지). 비어 있으면 안 본다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release")
	FGameplayTagContainer ExtraTags;

	// 꼬리 끝 속도(cm/s)가 이 값을 ReleaseFrames 틱 연속으로 넘으면 사라진다. 0 = 속도로는 안 함.
	// PIE 2026-11-12 측정: 달리기·멈춤·뒤돌기·옆걸음 최대 549~881, 공격 연타 1757~1880, 대시 1025~1096(여유가 작다).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release", meta=(ClampMin="0.0"))
	float ReleaseTipSpeed = 1000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release", meta=(ClampMin="1"))
	int32 ReleaseFrames = 2;

	// 다시 나타나는 조건: 꼬리 끝 속도가 이 값 아래이고 원 위치에서 CombineDistance 안에 SettleTime 동안 있을 때.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release", meta=(ClampMin="0.0"))
	float CombineTipSpeed = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release", meta=(ClampMin="0.0"))
	float CombineDistance = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release", meta=(ClampMin="0.0"))
	float SettleTime = 0.3f;

	// 다시 나타나는 것은 플레이어 수평 속도가 이 값(cm/s) 아래일 때만(사용자 2026-11-12: 달릴 때는 안 붙고 꼬리가 안정됐을 때만).
	// 사라진 동안 이보다 빠르면 계속 사라져 있다. 이미 보이는 검집은 달려도 그대로다. 0 = 속도 무관.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release", meta=(ClampMin="0.0"))
	float DockMaxOwnerSpeed = 150.0f;

	// 안정된 상태(공격 아님, 플레이어 느림, 꼬리 끝 잠잠)로 이만큼(초) 있었는데 원 위치에서 멀면 지금 자리를 새 원 위치로 삼는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release", meta=(ClampMin="0.1"))
	float MaxReleaseTime = 0.8f;

	// 원 위치 = 검집이 보이는 동안 꼬리 끝 위치의 평균(이 시정수, 초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release", meta=(ClampMin="0.05"))
	float HomeTime = 1.0f;

	// 꼬리 끝 속도의 저역 통과 시정수(초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release", meta=(ClampMin="0.0"))
	float SpeedFilterTime = 0.05f;

	// 테스트·튜닝용: 켜면 계속 사라져 있다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Release")
	bool bDebugForceRelease = false;
};

/** 칼집 하나에 꽂히는 무기 하나(무기 프레임: +Y 칼날, 원점 = 손잡이와 날 사이). */
USTRUCT(BlueprintType)
struct FTerTailSheathSeat
{
	GENERATED_BODY()

	// 무기 데이터의 StowedTargetSocketName.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	FName AnchorName;

	// 칼집 중심에서 손잡이 쪽으로 무기 원점까지(cm). 칼날 가운데가 칼집을 지나도록 잡는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	float GuardOffset = 40.0f;

	// 무기 원점에서 칼날 끝까지 / 손잡이 끝까지(cm). 벽 검사 길이.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(ClampMin="0.0"))
	float BladeLength = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(ClampMin="0.0"))
	float HiltLength = 20.0f;

	// 수납 크기(사용자 2026-11-12). 칼집에 꽂혀 있는 동안만 이 배율이다. 공격으로 뽑고 넣을 때는 위치와 함께 한 프레임에 바뀐다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(ClampMin="0.2", ClampMax="2.0", UIMin="0.3", UIMax="1.5"))
	float StowedScale = 1.0f;

	// 초록 축(꼬리 끝 방향)을 중심으로 이 칼집을 돌리는 각도(도). 0 = 수평(두 칼집이 나란히).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(UIMin="-180", UIMax="180"))
	float RollDeg = 0.0f;

	// 꼬리에 주는 무게(Load.FullLoadWeight 대비). 칼이 실제로 꽂혀 있을 때만 센다. 기본 카타나 0.4, 대검 0.6.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(ClampMin="0.0"))
	float LoadWeight = 0.5f;
};

/**
 * 칼집 무게(사용자 2026-11-13): 칼이 꽂힌 칼집이 보이는 동안 꼬리가 급격히 움직이지 않게 한다(몸 뚫림 방지).
 * 하중 = clamp(꽂힌 칼의 LoadWeight 합 * SheathVisibility / FullLoadWeight, 0, 1)을 FilterTime으로 거른 값.
 * 공격 중에는 칼집이 사라지므로 하중이 0이다(이동·회전·대시·정지에서 동작).
 */
USTRUCT(BlueprintType)
struct FTerTailSheathLoad
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Load")
	bool bEnabled = true;

	// 하중 1이 되는 무게 합. 기본: 카타나 0.4 + 대검 0.6 = 1.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Load", meta=(ClampMin="0.01"))
	float FullLoadWeight = 1.0f;

	// 하중 변화 시정수(초). 칼집이 디졸브로 나타나고 사라질 때 꼬리 반응이 튀지 않게.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Load", meta=(ClampMin="0.0"))
	float FilterTime = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Load")
	FTerTailLoadResponse Response;
};

/**
 * 꼬리 끝 검집(2026-11-12 디졸브 방식): 꼬리(UTerBodyPartComponent 슬롯) 끝에 칼집 큐브와 칼 거치 앵커(Stowed 소켓 이름)를 둔다.
 * - 초록 축 = 꼬리 끝 방향. 칼집 둘은 이 축 위에 나란히(SheathSideOffset 간격) 놓이고, 축이 각 칼집 가운데를 지난다. 칼집마다 RollDeg로 축을 중심으로 돈다.
 * - 꼬리가 급격히 움직이거나 공격 중이면 칼집이 무기째로 디졸브로 사라지고, 안정되면 꼬리 끝에서 디졸브로 나타난다.
 *   디졸브는 칼의 뽑기·넣기 디졸브(무기 데이터의 Dissolve 효과)를 그대로 쓴다(UTerWeaponPresentationComponent::SetSheathVisibility).
 * - 움직이는 쪽 벽에 부딪힐 것 같으면 축을 중심으로 세로로 세운다.
 * 장착된 꼬리 메시에 TipBone이 있을 때만 만든다(다른 꼬리면 없음 → 칼은 기존처럼 떠 있다). 연출 전용(복제 안 함).
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerTailSheathComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerTailSheathComponent();

	// Owner의 칼집 앵커(없으면 null). 무기 표현 컴포넌트가 Stowed 소켓 이름으로 찾는다.
	static USceneComponent* FindAnchor(const AActor* Owner, FName AnchorName);

	UFUNCTION(BlueprintPure, Category="Ter|TailSheath")
	USceneComponent* GetAnchor(FName AnchorName) const;

	// 게임 쪽에서 검집을 감춘다(예: 연출 중). true인 동안 사라져 있다.
	UFUNCTION(BlueprintCallable, Category="Ter|TailSheath")
	void SetLandingBlocked(bool bBlocked) { bLandingBlocked = bBlocked; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	// 꼬리 바디 파츠 슬롯 = 외형 스태틱 포인트 "Tailbone"(2026-11-25, 이전 "Tail").
	FName PartSlot = TEXT("Tailbone");

	// 이 뼈가 있는 꼬리에서만 동작한다(예: tailD_09).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	FName TipBone;

	// 끝 뼈 머리에서 꼬리 방향으로 더 나간 거리(cm). UE 뼈에는 꼬리 끝 위치가 없다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	float TipOffset = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	TSoftObjectPtr<UStaticMesh> SheathMesh;

	// 비어 있으면 SheathDissolveMaterial(칼과 같은 DigitalDissolve 계열)을 쓴다. 디졸브하려면 칼 디졸브와 같은 파라미터가 있어야 한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	TObjectPtr<UMaterialInterface> SheathMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	TSoftObjectPtr<UMaterialInterface> SheathDissolveMaterial;

	// 칼집 큐브 크기(cm): X 두께(초록 축 방향), Y 폭, Z 길이(칼 방향).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	FVector SheathSize = FVector(5.0, 8.0, 26.0);

	// 두 칼집의 초록 축 위 간격 절반(cm). 두께(SheathSize.X)의 절반보다 커야 겹치지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	float SheathSideOffset = 3.5f;

	// 초록 축(꼬리 끝 방향)을 거르는 시정수(초). 꼬리 흔들림에 칼집 방향이 덜 흔들린다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath", meta=(ClampMin="0.0"))
	float AxisSmoothTime = 0.12f;

	// 위치 스테빌라이저: 꼬리 끝 위치를 몸 루트 뼈 좌표계에서 이 시정수(초)로 거른다. 0 = 끔.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath", meta=(ClampMin="0.0"))
	float PositionSmoothTime = 0.15f;

	// 걸러진 위치가 실제 꼬리 끝에서 떨어질 수 있는 최대 거리(cm).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath", meta=(ClampMin="0.0"))
	float MaxPositionLag = 10.0f;

	// 위치 스테빌라이저의 좌표계: 꼬리가 붙은 몸 메시의 이 뼈.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	FName BodyRootBone = TEXT("root");

	// 칼집마다 손잡이 방향을 번갈아 뒤집는다(초록 축 중심 180도).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	bool bAlternateHilts = true;

	// 칼집 하나에 무기 하나, 순서대로.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	TArray<FTerTailSheathSeat> Seats;

	// 칼집 프레임(Z = 손잡이 방향)에서 무기 프레임으로의 회전. 기본: 무기 +Y(칼날) = 칼집 -Z, 무기 +X = 칼집 +X.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	FRotator WeaponRotation = FRotator(0.0, 0.0, 90.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	FTerTailSheathWallFlip WallFlip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	FTerTailSheathRelease Release;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	FTerTailSheathLoad Load;

	// 예전 설정(리그 루프 EllieRigLoop.py가 쓴다). 디졸브 방식에서는 쓰지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath|Legacy")
	float SheathPitchDeg = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath|Legacy")
	bool bStabilize = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath|Legacy")
	float StabilizeInterpSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="TailSheath")
	bool bDrawDebug = false;

	// 확인값.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	bool bSheathAvailable = true;

	// 0 = 사라짐, 1 = 보임.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	float SheathVisibility = 1.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	float TipSpeedLocal = 0.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	float TipHomeDistance = 0.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	float MaxTipSpeedSeen = 0.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	int32 UnavailableCount = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	int32 FallbackAvailableCount = 0;

	// 벽 세우기 정도(0 = 기본 자세, 1 = 세로)와 목표, 마지막 검사에서 고른 후보가 비어 있었는지.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	float WallUpright = 0.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	float WallUprightTarget = 0.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	bool bWallClear = true;

	// 꼬리에 넘기는 하중(0..1)과 지금 꽂혀 있는 칼의 무게 합.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	float LoadAlpha = 0.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="TailSheath|State")
	float SeatedLoadWeight = 0.0f;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	USkeletalMeshComponent* FindTail() const;
	bool BuildSheaths(USkeletalMeshComponent* Tail);
	// bNotify false: 액터가 끝날 때(무기 표현도 함께 정리되는 중) 다시 붙이지 않는다.
	void DestroySheaths(bool bNotify = true);
	UTerWeaponPresentationComponent* Presentation() const;
	void NotifyPresentation() const;
	// 걸러지기 전 꼬리 끝(+TipOffset)과 꼬리 끝 방향. false = 뼈를 못 찾음.
	bool ComputeTip(FVector& OutTip, FVector& OutTangent) const;
	FTransform BodyRootTransform() const;
	// 피벗 프레임: X = 초록 축, Z = 축에 수직인 수평(이전 프레임과 같은 쪽).
	FQuat MakeFrame(const FVector& Axis);
	// 칼집 i의 피벗 기준 변환(스케일 없음). Upright 0..1 = 벽 세우기 정도.
	FTransform SheathLocal(int32 Index, float Upright) const;
	FTransform AnchorLocal(int32 Index, float Upright) const;
	float SeatScale(int32 Index) const;
	// 칼집 i를 세로로 세우는 추가 회전(도, 초록 축 중심, 작은 쪽 부호). 축이 거의 수직이면 0.
	float UprightRollDeg(int32 Index) const;
	// 한 세우기 정도에서 칼 선들이 처음 부딪히는 Hit.Time의 최솟값(1 = 비어 있음).
	float ProbeUpright(const FVector& PivotLocation, const FQuat& Frame, float Upright) const;
	void UpdateWallFlip(float DeltaTime, const FVector& PivotLocation, const FQuat& Frame);
	void UpdateAvailability(float DeltaTime, const FVector& TipLocal);
	void UpdateDissolve(float DeltaTime);
	void UpdateLoad(float DeltaTime);
	// 꼬리 애님 인스턴스에 하중을 넘긴다(꼬리 교체 때 인스턴스가 바뀌므로 매번 찾는다).
	void PushLoad(USkeletalMeshComponent* Tail, float Alpha) const;
	bool IsOwnerAttacking() const;
	void ResetState();

	TWeakObjectPtr<USkeletalMeshComponent> TailMesh;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Pivot;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Sheaths;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> Anchors;

	FName PrevBone;
	bool bWarnedNoParent = false;
	bool bWarnedNoDissolve = false;
	bool bLandingBlocked = false;

	// 프레임
	FVector SmoothedAxis = FVector::ZeroVector;
	bool bHasAxis = false;
	FVector PrevFrameZ = FVector::ZeroVector;
	FQuat FrameQuat = FQuat::Identity;
	FVector SmoothedTipLocal = FVector::ZeroVector;
	bool bHasSmoothedTip = false;
	FVector PrevPivot = FVector::ZeroVector;
	FVector PivotVelocity = FVector::ZeroVector;
	bool bHasPrevPivot = false;
	float AppliedUpright = -1.0f;

	// 벽 세우기
	float EvalTimer = 0.0f;
	int32 ClearEvals = 0;

	// 보이는 조건
	FVector PrevTipLocal = FVector::ZeroVector;
	bool bHasPrevTip = false;
	FVector TipHome = FVector::ZeroVector;
	bool bHasTipHome = false;
	int32 FastFrames = 0;
	float SettleTimer = 0.0f;
	float FreeTimer = 0.0f;
	bool bSheathDirectionSet = false;
	float AppliedSheathVisibility = -1.0f;
};
