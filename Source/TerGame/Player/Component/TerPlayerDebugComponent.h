#pragma once

#include "Components/ActorComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerPlayerDebugComponent.generated.h"

struct FTerPlayerActionStateMessage;

UENUM(BlueprintType)
enum class ETerPlayerDebugMode : uint8
{
	Off,
	Simple,
	Full,
	Charge
};

/** Draws the owning player's state, input results and recent combat events above its head. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPlayerDebugComponent();

	void RecordEvent(const FString& Event);
	void RecordInput(FGameplayTag InputTag, const FString& Result);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug")
	ETerPlayerDebugMode DebugMode = ETerPlayerDebugMode::Simple;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug")
	FVector TextOffset = FVector(0.0, 0.0, 120.0);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	void OnActionStateChanged(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message);

	FGameplayMessageListenerHandle ActionStateListener;
	TArray<FString> RecentEvents;
	FGameplayTag LastInputTag;
	FString LastInputResult;
};
