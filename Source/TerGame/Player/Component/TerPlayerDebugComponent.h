#pragma once

#include "Components/ActorComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "InputCoreTypes.h"
#include "TimerManager.h"
#include "TerPlayerDebugComponent.generated.h"

struct FTerPlayerActionStateMessage;

UENUM(BlueprintType)
enum class ETerPlayerDebugMode : uint8
{
	Off,
	Simple,
	Full,
	Charge,
	Hit,
	JumpAttack UMETA(ToolTip="점프 공격의 현재 높이, End 전환 높이, 목표 및 실제 전진 거리와 전진 막힘 상태를 표시합니다.")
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(ToolTip="플레이어 상태 표시 모드입니다. JumpAttack을 선택하면 현재 높이, 발동 높이, 목표 및 실제 전진 거리와 전진 막힘 여부를 표시합니다."))
	ETerPlayerDebugMode DebugMode = ETerPlayerDebugMode::Simple;

	/** Controls attack trace shapes and hit markers independently of the state text DebugMode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug|Attack Trace")
	bool bShowAttackTrace = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode != ETerPlayerDebugMode::Off", EditConditionHides))
	FVector TextOffset = FVector(0.0, 0.0, 120.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides))
	FKey DebugHitKey = EKeys::F9;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="0.0"))
	float DebugHitDamage = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="0.0"))
	float DebugHitPoiseDamage = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="1"))
	int32 DebugHitCount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="0.0", Units="s"))
	float DebugHitStartDelay = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(EditCondition="DebugMode == ETerPlayerDebugMode::Hit", EditConditionHides, ClampMin="0.01", Units="s"))
	float DebugHitInterval = 0.5f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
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
