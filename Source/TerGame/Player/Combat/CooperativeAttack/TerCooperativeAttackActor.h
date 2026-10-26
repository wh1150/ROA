#pragma once

#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TransformMotion/TerPresentationMotionTypes.h"
#include "TerCooperativeAttackActor.generated.h"

class ATerCooperativeBitActor;
class UAbilitySystemComponent;
class UAnimSequenceBase;
class UPrimitiveComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class USphereComponent;
class UTerAnimNotifyState_CoopFollowPlayer;
class UTerAttackAreaComponent;
class UTerCooperativeAttackPattern;
class UTerCooperativeAttackDebugComponent;
class UTerFloatingMotionComponent;
class UTerTransformFollowComponent;
struct FTerPlayerAttackStartedMessage;
struct FTerPlayerAttackTimingMessage;
struct FTerPlayerActionStateMessage;
struct FStreamableHandle;

UENUM(BlueprintType)
enum class ETerCooperativeAttackState : uint8
{
	Idle,
	Preparing,
	Attacking,
	Returning,
	Ready
};

UCLASS(Blueprintable)
class TERGAME_API ATerCooperativeAttackActor : public AActor
{
	GENERATED_BODY()

public:
	ATerCooperativeAttackActor();

	UFUNCTION(BlueprintCallable, Category="Cooperative Attack")
	bool PrepareAttack(UTerCooperativeAttackPattern* Pattern, bool bIgnoreCooldown = false);

	/** 즉시 공격 애니메이션을 시작합니다. 준비가 끝나지 않았어도 시작하며, 진행 중인 공격은 끊지 않습니다. */
	UFUNCTION(BlueprintCallable, Category="Cooperative Attack")
	bool RequestAttack(UTerCooperativeAttackPattern* Pattern, bool bIgnoreCooldown = false);

	UFUNCTION(BlueprintPure, Category="Cooperative Attack")
	float GetCooldownRemaining() const;

	UFUNCTION(BlueprintPure, Category="Cooperative Attack")
	float GetPreparationHoldRemaining() const;

	UFUNCTION(BlueprintPure, Category="Cooperative Attack")
	UTerCooperativeAttackPattern* GetActivePattern() const { return ActivePattern; }

	/** True while the bits blend from the end of the attack animation back to the preparation pose. */
	UFUNCTION(BlueprintPure, Category="Cooperative Attack")
	bool IsReturningFromAttack() const { return State == ETerCooperativeAttackState::Attacking && bAttackSequenceFinished; }

	/** Called by Ter Coop Follow Player notifies. Only the source that began following can end it. */
	void BeginFollowPlayer(const UTerAnimNotifyState_CoopFollowPlayer& Source);
	void EndFollowPlayer(const UTerAnimNotifyState_CoopFollowPlayer& Source);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TObjectPtr<UTerCooperativeAttackDebugComponent> DebugComponent;

	/** 공격 애니메이션을 재생하는 숨겨진 비트 리그입니다. 비트 세 개는 항상 bit_a, bit_b, bit_c 본 자세를 따릅니다. 게임에는 보이지 않습니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TObjectPtr<USkeletalMeshComponent> BitRig;

	/** 애니메이션의 Ter Attack Area 노티파이가 사용하는 판정 컴포넌트입니다. 맞은 적에게 패턴의 고정 대미지를 줍니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	TObjectPtr<UTerAttackAreaComponent> AttackArea;

	/** 비트 리그 메시입니다. SK_CoopBits를 지정합니다. 기본 자세(Ref Pose)가 합체 대기 자세(막대)가 됩니다. 비어 있으면 장치가 생성되지 않습니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack")
	TObjectPtr<USkeletalMesh> BitRigMesh;

	/** 비트 세 개로 생성할 액터 클래스입니다(BP_CoopBit 등). 메시·머티리얼·트레일은 이 BP에서 정합니다. 없으면 장치가 생성되지 않습니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack")
	TSubclassOf<ATerCooperativeBitActor> BitClass;

	/** 협공 재사용 대기 시간입니다. 협공 애니메이션이 끝난 순간부터 계산합니다. 준비 자세로 돌아오는 블렌드 중에도 쿨타임이 끝났으면 블렌드를 끊고 다음 협공을 시작합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s"))
	float Cooldown = 1.0f;

	/** 준비 자세를 유지하는 시간입니다. 협공 모션(복귀 블렌드 포함)이 끝난 순간과 마지막 플레이어 공격 시작 중 더 늦은 쪽부터 계산합니다. 끝나면 합체 대기 자세(막대)로 돌아갑니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s"))
	float PreparationHoldDuration = 2.0f;

	/** 준비 자세와 공격 후 복귀 중 공격 기준점이 플레이어를 따라가는 속도입니다. 클수록 바짝 따라붙습니다. 합체 대기 상태는 Idle Follow Settings를 따릅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack", meta=(ClampMin="0.01"))
	float PreparationFollowSpeed = 10.0f;

	/** 대기에서 준비 자세로 모이는 동안 비트 트레일을 켭니다. 공격 중 트레일은 몽타주의 Ter Coop Trail 노티파이 구간으로 정합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Trail")
	bool bShowTrailWhilePreparing = true;

	/** 합체 대기 자세(막대)에서 준비 자세로 모이는 시간입니다. 패턴 DA에서 덮어쓸 수 있습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s"))
	float PreparationDuration = 0.15f;

	/** 합체·분리(막대 ↔ 준비 자세) 중 비트가 플레이어 몸을 가로지르면 머리 위로 넘어가게 합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion")
	bool bPassOverPlayer = false;

	/** 머리 위로 넘어갈 때 경로 꼭대기 높이입니다. 플레이어 중심(캡슐 중심) 기준입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion", meta=(Units="cm", EditCondition="bPassOverPlayer"))
	float PassOverHeight = 140.0f;

	/** 직선 경로가 플레이어 중심축에서 이 거리 안으로 들어오면 머리 위로 넘깁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion", meta=(ClampMin="0.0", Units="cm", EditCondition="bPassOverPlayer"))
	float PassOverRadius = 70.0f;

	/** 준비 유지가 끝난 뒤 준비 자세에서 합체 대기 자세(막대)로 바뀌는 시간입니다. 자세 블렌드와 위치 이동이 함께 ease in-out으로 진행됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s"))
	float ReturnToIdleDuration = 0.45f;

	/** 공통 준비 자세 애니메이션입니다. 첫 프레임을 준비 자세로 쓰며, 공격이 끝나면 이 자세로 돌아옵니다. 패턴 DA의 Preparation Pose Override가 우선합니다. 비우면 각 공격 애니메이션의 첫 프레임을 씁니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack")
	TObjectPtr<UAnimSequenceBase> PreparationPoseAnimation;

	/** 켜면 준비 자세를 유지하는 동안 Preparation Pose Animation을 처음부터 반복 재생해 비트가 떠다니게 합니다. 모이기·복귀·출격 블렌드는 첫 프레임 기준입니다. 패턴의 Preparation Pose Override를 쓰는 패턴은 반복하지 않습니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack")
	bool bLoopPreparationPose = true;

	/** 준비 자세의 기준 위치입니다. 플레이어 기준(X 앞, Y 오른쪽, Z 위)이며, 준비 중과 공격 후 복귀 목표에 씁니다. 공격 기준점(패턴 DA의 Origin Offset)과 별개입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack")
	FVector PreparationOriginOffset = FVector(180.0, 0.0, 20.0);

	/** 출격할 때 현재 자세(보통 준비 자세)에서 공격 애니메이션으로 섞이는 시간입니다. 0이면 바로 바뀝니다. 패턴 DA에서 덮어쓸 수 있습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s"))
	float AttackBlendInDuration = 0.1f;

	/** 합체 대기 자세가 따라갈 플레이어 소켓입니다. 비우거나 없는 소켓이면 플레이어 루트를 따라갑니다. 무기를 띄우는 방식과 같습니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack|Idle")
	FName IdleTargetSocketName;

	/** 합체 대기 자세의 위치·회전입니다. Idle Target Socket Name 기준이며, 소켓이 없으면 플레이어 루트 기준(X 앞, Y 오른쪽, Z 위)입니다. 막대는 이 기준의 X축 방향으로 놓입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack|Idle")
	FTransform IdleTargetTransform = FTransform(FVector(-30.0, 70.0, 60.0));

	/** 합체 대기 자세가 플레이어를 따라가는 방식입니다. 보간 속도, 순간이동 거리, 회피를 설정합니다. 회피는 합체 대기 상태에서만 동작합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack|Idle")
	FTerTransformFollowSettings IdleFollowSettings;

	/** 합체 대기 중 위아래로 떠다니는 움직임입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack|Idle")
	FTerFloatingMotionSettings IdleFloatingSettings;

	/** 켜면 준비 자세와 복귀 블렌드 중에 비트가 벽에 묻히지 않도록, 플레이어 몸 중심에서 비트까지 사이에 벽이 있으면 비트를 벽 앞으로 당깁니다. 공격 애니메이션 재생 중에는 적용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Wall")
	bool bAvoidWalls = true;

	/** 벽 검사에 쓰는 비트 크기(구 반지름)입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Wall", meta=(ClampMin="1.0", Units="cm", EditCondition="bAvoidWalls"))
	float WallProbeRadius = 15.0f;

	/** 벽과 비트 사이에 남길 여유 거리입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Wall", meta=(ClampMin="0.0", Units="cm", EditCondition="bAvoidWalls"))
	float WallMargin = 5.0f;

	/** 벽에서 벗어난 뒤 비트가 원래 자세 위치로 돌아가는 속도입니다. 벽 쪽으로 당겨질 때는 바로 적용됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Wall", meta=(ClampMin="0.1", EditCondition="bAvoidWalls"))
	float WallRecoverSpeed = 10.0f;

	/** 켜면 합체 대기·준비·복귀(공격 후 복귀 포함) 중 비트가 각자 스프링처럼 늦게 따라오고, 움직이는 방향으로 기울어집니다. 공격 애니메이션 재생 중에는 적용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion")
	bool bReactToMovement = true;

	/** 비트가 자기 자리로 끌려가는 세기입니다. 클수록 바짝 따라붙고, 작을수록 늘어지며 늦게 따라옵니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion", meta=(ClampMin="1.0", EditCondition="bReactToMovement"))
	float FollowStiffness = 60.0f;

	/** 비트마다 따라오는 세기를 다르게 하는 비율입니다. 0이면 셋이 같고, 0.4면 마지막 비트가 40% 약하게 따라옵니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion", meta=(ClampMin="0.0", ClampMax="0.9", EditCondition="bReactToMovement"))
	float FollowStiffnessSpread = 0.35f;

	/** 감쇠 비율입니다. 1이면 넘치지 않고 멈추고, 1보다 작을수록 멈출 때 살짝 밀려 나갔다가 돌아옵니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion", meta=(ClampMin="0.1", ClampMax="2.0", EditCondition="bReactToMovement"))
	float FollowDampingRatio = 0.7f;

	/** 비트가 자기 자리에서 뒤처질 수 있는 최대 거리입니다. 대쉬처럼 빠를 때 이 거리까지 늘어집니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion", meta=(ClampMin="0.0", Units="cm", EditCondition="bReactToMovement"))
	float MaxFollowLag = 80.0f;

	/** 움직이는 방향으로 기울어지는 최대 각도입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion", meta=(ClampMin="0.0", ClampMax="60.0", Units="deg", EditCondition="bReactToMovement"))
	float MaxMovementTilt = 18.0f;

	/** 최대 기울기에 도달하는 비트 속도입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Motion", meta=(ClampMin="1.0", Units="cm/s", EditCondition="bReactToMovement"))
	float TiltFullSpeed = 700.0f;

	/** 벽으로 볼 오브젝트 타입입니다. 기본은 WorldStatic(지형·벽)만 봅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Wall", meta=(EditCondition="bAvoidWalls"))
	TArray<TEnumAsByte<EObjectTypeQuery>> WallObjectTypes;

	/** 바닥 맞춤 패턴(Align To Ground)이 바닥으로 볼 오브젝트 타입입니다. 기본은 WorldStatic만 봐서 적 위에 올라서지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Ground")
	TArray<TEnumAsByte<EObjectTypeQuery>> GroundObjectTypes;

	/** 바닥 검사를 공격 기준점보다 얼마나 위에서 시작할지입니다. 기준점보다 높은 계단·경사를 찾을 수 있는 범위입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Ground", meta=(ClampMin="0.0", Units="cm"))
	float GroundTraceUp = 100.0f;

	/** 바닥 검사를 애니메이션 바닥 높이보다 얼마나 더 아래까지 할지입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Ground", meta=(ClampMin="0.0", Units="cm"))
	float GroundTraceDown = 200.0f;

	/** 합체 대기 자세 회피에 쓰는 구 반지름입니다. 막대를 감쌀 정도로 둡니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack|Idle", meta=(ClampMin="1.0", Units="cm"))
	float IdleAvoidanceRadius = 65.0f;

	/** 테스트용입니다. 켜면 장착된 협공 모듈 대신 Test Patterns를 순서대로 모든 플레이어 공격에서 출격합니다. 끄면 버스트 슬롯에 장착된 협공 모듈(Cooperative Attack Module)의 패턴을 씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Test")
	bool bTestAllPlayerAttacks = true;

	/** 테스트용입니다. 켜면 쿨타임을 무시합니다. 공격 애니메이션 중에는 여전히 새 출격을 받지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Test")
	bool bTestIgnoreCooldown = false;

	/** 테스트용 패턴 목록입니다. 출격에 성공할 때마다 다음 패턴으로 넘어갑니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Test")
	TArray<TObjectPtr<UTerCooperativeAttackPattern>> TestPatterns;

	/** 현재 장치 상태입니다. (읽기 전용) */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Cooperative Attack")
	ETerCooperativeAttackState State = ETerCooperativeAttackState::Idle;

	/** 현재 공격의 재생 속도입니다. (읽기 전용) */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Cooperative Attack")
	float ActivePlayRate = 1.0f;

	/** 현재 공격 애니메이션의 실제 재생 시간입니다. 복귀 시간은 포함하지 않습니다. (읽기 전용) */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Cooperative Attack")
	float ActiveAttackDuration = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Idle")
	TObjectPtr<UTerTransformFollowComponent> IdleFollow;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Idle")
	TObjectPtr<UTerFloatingMotionComponent> IdleFloating;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Idle")
	TObjectPtr<USphereComponent> IdleAvoidanceShape;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool CanAcceptRequest(bool bIgnoreCooldown) const;
	bool AreBitsValid() const;
	FTransform GetPlayerFrame() const;
	FTransform GetAttackOrigin(const UTerCooperativeAttackPattern& Pattern) const;
	FTransform GetPreparationOrigin() const;
	void CaptureTransition();
	void BeginPreparation();
	void BeginReturn();
	void UpdateTrails();
	void TickFormation(float DeltaSeconds);
	void TickAttack(float DeltaSeconds);
	void FinishAttackAnimation();
	void ApplyRig(const FTransform& Root, const TArray<FTransform>& Pose, float DeltaSeconds);
	bool ShouldReactToMovement() const;
	void ApplyMovementReaction(int32 Index, FTransform& Transform, float DeltaSeconds);
	bool ShouldAvoidWalls() const;
	FVector GetWallCorrection(const FVector& DesiredLocation) const;
	bool SamplePose(const UAnimSequenceBase* Animation, float Time, TArray<FTransform>& OutPose) const;
	void ReadRigPose(TArray<FTransform>& OutPose) const;
	static void BlendPose(const TArray<FTransform>& From, const TArray<FTransform>& To, float Alpha, TArray<FTransform>& OutPose);
	FTransform GetIdleRoot() const;
	const UAnimSequenceBase* GetPreparationAnimation(const UTerCooperativeAttackPattern& Pattern) const;
	float GetPreparationDuration(const UTerCooperativeAttackPattern& Pattern) const;
	float GetPassOverLift(const FVector& From, const FVector& To) const;
	void UpdateFollowPlayer(const UTerAnimNotifyState_CoopFollowPlayer& Follow, float DeltaSeconds);
	bool DispatchHit(UAbilitySystemComponent& AbilitySystem, AActor* Target, UPrimitiveComponent* HitComponent,
		const FVector& Center, ETerHitStopOverride HitStopOverride) const;
	void OnPlayerAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
	void OnPlayerAttackTiming(FGameplayTag Channel, const FTerPlayerAttackTimingMessage& Message);
	void OnPlayerActionState(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message);
	/** 장착된 협공 모듈(테스트 패턴 포함)의 애니메이션을 비동기로 미리 로드합니다. 장비 액터 변경 때마다 다시 요청합니다. */
	void PreloadEquippedPatterns();
	/** 미리 로드가 끝나지 않았을 때를 위한 동기 로드입니다. */
	static void LoadPatternAnimations(const UTerCooperativeAttackPattern& Pattern);

	UFUNCTION()
	void OnAttackAreaHit(AActor* HitActor, ETerHitStopOverride HitStopOverride);

	UPROPERTY(Transient)
	TArray<TObjectPtr<ATerCooperativeBitActor>> Bits;

	/** Trail windows of the playing attack montage, in its time. Rebuilt whenever an attack starts. */
	struct FTrailWindow
	{
		float Start = 0.0f;
		float End = 0.0f;
		uint8 BitMask = 0;
	};
	TArray<FTrailWindow> TrailWindows;

	UPROPERTY(Transient)
	TObjectPtr<UTerCooperativeAttackPattern> ActivePattern;

	/** Bone poses in rig space, Bit0..Bit2. */
	TArray<FTransform> IdlePose;
	TArray<FTransform> PreparationPose;
	TArray<FTransform> AttackPose;
	TArray<FTransform> CurrentPose;
	TArray<FTransform> TransitionFromPose;
	TArray<FVector> WallOffsets;
	TArray<FVector> FollowLocations;
	TArray<FVector> FollowVelocities;
	TArray<FVector> FollowResiduals;
	TArray<float> TransitionLifts;
	bool bTransitionLiftsValid = false;
	bool bFollowActive = false;
	FTransform CurrentRoot;
	FTransform TransitionFromRoot;
	/** Preparation origin that keeps following the player while preparing, attacking and returning. */
	FTransform FormationFrame;
	FTransform AttackEndRoot;
	/** Where the attack ended, relative to the player's location, so the return blend travels with a moving player. */
	FVector AttackEndPlayerOffset = FVector::ZeroVector;
	TWeakObjectPtr<const UTerAnimNotifyState_CoopFollowPlayer> FollowSource;
	FTransform FollowRelativeTransform;
	FVector FollowLocationOffset = FVector::ZeroVector;
	FGameplayMessageListenerHandle AttackStartedListener;
	FGameplayMessageListenerHandle AttackTimingListener;
	FGameplayMessageListenerHandle ActionStateListener;
	FDelegateHandle EquipmentActorsChangedHandle;
	TSharedPtr<FStreamableHandle> PatternPreloadHandle;
	/** Pattern of the player attack motion in progress; every timing signal of that motion may fire it. */
	UPROPERTY(Transient)
	TObjectPtr<UTerCooperativeAttackPattern> MotionPattern;
	double NextAttackTime = 0.0;
	double LastAttackRequestTime = 0.0;
	float TransitionTime = 0.0f;
	float AttackElapsed = 0.0f;
	float ActiveAttackBlendIn = 0.0f;
	int32 NextTestPatternIndex = 0;
	bool bTestAttackPrepared = false;
	bool bAttackSequenceFinished = false;
};
