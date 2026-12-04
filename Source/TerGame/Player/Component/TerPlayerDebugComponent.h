#pragma once

#include "Components/ActorComponent.h"
#include "Animation/AnimEnums.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "InputCoreTypes.h"
#include "TimerManager.h"
#include "TerPlayerDebugComponent.generated.h"

struct FTerPlayerActionStateMessage;
class APawn;
class UAnimMontage;
class UTerAfterimagePreset;

UENUM(BlueprintType)
enum class ETerPlayerDebugMode : uint8
{
	Off,
	Simple,
	Full,
	Charge,
	Hit,
	JumpAttack UMETA(ToolTip="점프 공격의 현재 높이, End 전환 높이, 목표 및 실제 전진 거리와 전진 막힘 상태를 표시합니다."),
	RootMotion UMETA(ToolTip="연속 피격 넉백 직후 대쉬를 실행하여 루트 모션 모드의 저장 및 복구 충돌을 재현합니다."),
	Targeting UMETA(ToolTip="현재 수동 락온 및 자동 공격 보정 대상, 마지막 대상과 보정 방향을 표시합니다."),
	Capsule UMETA(ToolTip="플레이어 캡슐의 이동 모드·루트 모션·몽타주 구간·바닥/베이스·충돌을 표시하고, 공격 몽타주 동안의 캡슐 궤적과 주변 폰 캡슐을 그립니다."),
	Wing UMETA(ToolTip="장착한 날개 Actor의 이동 자세·몸 동작·차지 단계와 입력, 날개 AnimInstance의 열림 정도·몸 클립·검 페이드·VFX를 표시합니다.")
};

/** Draws the owning player's state, input results and recent combat events above its head. */
UCLASS(Blueprintable, ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPlayerDebugComponent();

	void RecordEvent(const FString& Event);
	void RecordInput(FGameplayTag InputTag, const FString& Result);
	void RecordAttackAimAssistTarget(AActor* Target, const FString& SearchResult);

	// --- Pawn에 붙은 디버그 컴포넌트의 메뉴·튜토리얼 스위치를 읽는다. 컴포넌트가 없거나 Shipping이면 false.
	static bool IsMenuAccessBypassed(const APawn* Pawn);
	static bool AreTutorialsDisabled(const APawn* Pawn);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(ToolTip="플레이어 상태 표시 모드입니다. JumpAttack은 점프 공격 상태를, Targeting은 현재 및 마지막 락온·공격 보정 대상과 보정 방향을 표시합니다."))
	ETerPlayerDebugMode DebugMode = ETerPlayerDebugMode::Simple;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(ClampMin="0.01", ClampMax="1.0"))
	float SlowMotionTimeDilation = 0.1f;

	/** Controls attack trace shapes and hit markers independently of the state text DebugMode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Attack Trace")
	bool bShowAttackTrace = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Guard", meta=(ToolTip="RifleShot을 가드하면 타이밍과 관계없이 퍼펙트 가드로 처리합니다. 끄면 일반 퍼펙트 가드 타이밍 판정을 사용합니다."))
	bool bAlwaysPerfectGuardRangedAttacks = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Skill", meta=(DisplayName="Learn All Skill", ToolTip="게임 시작 시 TerSkillLearnAll과 같이 스킬 세트의 모든 스킬을 무료로 습득합니다. 세이브 런타임과 어트리뷰트가 준비될 때까지 최대 10초간 재시도합니다. 에디터 전용."))
	bool bLearnAllSkillsOnStart = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Menu", meta=(DisplayName="Bypass Menu Access", ToolTip="인벤토리·스킬 화면을 기능 잠금·전투·일시정지 메뉴 출처와 관계없이 열고, 전투에 들어가도 닫지 않습니다. 휴식처 밖에서도 스킬을 습득할 수 있습니다. 가이드 진행 중 차단은 유지합니다. 에디터 전용."))
	bool bBypassMenuAccess = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Menu", meta=(DisplayName="Disable Tutorials", ToolTip="튜토리얼(팝업·화면 자동 열기·UI 가이드)을 시작하지 않습니다. 완료로 기록하지 않으므로 끄면 다시 나옵니다. 튜토리얼이 풀어 주는 기능 잠금은 그대로 남으므로 필요하면 Bypass Menu Access를 함께 켭니다. 에디터 전용."))
	bool bDisableTutorials = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode != ETerPlayerDebugMode::Off", EditConditionHides))
	FVector TextOffset = FVector(0.0, 0.0, 120.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides))
	FKey DebugHitKey = EKeys::F9;

	/** 플레이어 기준 공격이 들어오는 방향입니다. 0: 정면, 90: 오른쪽, 180: 뒤, -90: 왼쪽. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="-180.0", ClampMax="180.0", Units="deg"))
	float DebugHitDirectionDegrees = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="0.0"))
	float DebugHitDamage = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="0.0"))
	float DebugHitPoiseDamage = 0.0f;

	/** 디버그 피격의 공격 리액션 단계입니다. Heavy로 두면 일반 가드 시 Heavy 가드(칼 꽂고 밀림)를 시험할 수 있습니다. 비우면 Light로 처리합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, Categories="Ter.Combat.Reaction"))
	FGameplayTag DebugHitReactionStage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="1"))
	int32 DebugHitCount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="0.0", Units="s"))
	float DebugHitStartDelay = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="0.01", Units="s"))
	float DebugHitInterval = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Root Motion", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::RootMotion", EditConditionHides, ToolTip="연속 피격 넉백과 대쉬의 루트 모션 복구 충돌 시험을 시작합니다. 체력은 감소시키지 않으며 실제 넉백과 대쉬를 실행합니다."))
	FKey RootMotionDebugKey = EKeys::F10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Root Motion", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::RootMotion", EditConditionHides, ClampMin="0.001", Units="s", ToolTip="피격 넉백 처리 후 대쉬 입력까지의 게임 시간입니다. 기본 0.03초는 0.1초 넉백과 겹치며, 0.1초보다 크게 설정하면 겹치지 않는 비교 시험을 할 수 있습니다."))
	float RootMotionDebugDashDelay = 0.03f;

	/** PIE에서 잔상을 실제 시간 기준으로 계속 생성합니다. 노티파이·저스트 회피 잔상이 나오는 동안은 그쪽이 우선합니다. 에디터 전용. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Afterimage", meta=(DisplayName="Always On"))
	bool bAfterimageAlwaysOn = false;

	/** 디버그 잔상에 쓸 프리셋입니다. 비우면 잔상 컴포넌트의 Default Preset(그것도 비면 Mesh, 0.05초, 0.3초)을 씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Afterimage", meta=(DisplayName="Preset", EditCondition="bAfterimageAlwaysOn"))
	TObjectPtr<UTerAfterimagePreset> AfterimagePreset;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool bSlowMotionEnabled = false;
	/** Retries the start-of-game learn-all until the skill component accepts changes or the deadline passes. */
	void TryLearnAllSkillsOnStart();
	bool bLearnAllSkillsPending = false;
	double LearnAllSkillsDeadline = 0.0;
	void DrawTargetingDebug();

	/** One capsule pose sampled while a montage plays; kept until the next montage starts. */
	struct FCapsuleTrailSample
	{
		FVector Location = FVector::ZeroVector;
		uint8 MovementMode = 0;
		bool bRootMotion = false;
		bool bAirborneStop = false;
	};
	void DrawCapsuleDebug();
	void DrawWingDebug();
	TArray<FCapsuleTrailSample> CapsuleTrail;
	TWeakObjectPtr<const UAnimMontage> CapsuleTrailMontage;
	FString CapsuleTrailEvents;
	TWeakObjectPtr<AActor> LastLockOnTarget;
	FString LastLockOnTargetName;
	FVector LastLockOnTargetLocation = FVector::ZeroVector;
	TWeakObjectPtr<AActor> LastAimAssistTarget;
	FString LastAimAssistTargetName;
	FVector LastAimAssistTargetLocation = FVector::ZeroVector;
	FString LastAimAssistSelection;
	FString LastAimAssistSearchResult;
	int32 AimAssistAttackCount = 0;
	FVector LastAimAssistOrigin = FVector::ZeroVector;
	float LastAimAssistYaw = 0.0f;
	float LastAimAssistSelectionTime = -1.0f;

	/** Starts, updates or stops the always-on afterimage window from the current debug settings. */
	void UpdateAfterimageDebug();
	void StartRootMotionDebug();
	void DashRootMotionDebug();
	void FinishRootMotionDebug();
	FTimerHandle RootMotionDebugTimer;
	FString RootMotionDebugStatus;
	bool bRootMotionDebugRunning = false;
	TEnumAsByte<ERootMotionMode::Type> RootMotionDebugInitialMode = ERootMotionMode::NoRootMotionExtraction;

	void ExecuteDebugHit();
	void SimulateGuardHit();
	void OnActionStateChanged(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message);

	TWeakObjectPtr<AActor> DebugHitSource;
	FString DebugHitStatus;
	FTimerHandle DebugHitTimer;
	int32 RemainingDebugHits = 0;
	FGameplayMessageListenerHandle ActionStateListener;
	TArray<FString> RecentEvents;
	FGameplayTag LastInputTag;
	FString LastInputResult;
};
