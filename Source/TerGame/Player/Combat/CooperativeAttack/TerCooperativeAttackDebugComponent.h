#pragma once

#include "Components/ActorComponent.h"
#include "TerCooperativeAttackDebugComponent.generated.h"

/** How a cooperative attack area contact ended, for the debug display. */
enum class ETerCooperativeAttackDebugHit : uint8
{
	Applied,	// Damage went through.
	Rejected,	// The hit dispatcher refused it (guard, invulnerable, ...).
	Ignored		// The area touched a target while the device was not attacking.
};

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCooperativeAttackDebugComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCooperativeAttackDebugComponent();

	UFUNCTION(BlueprintCallable, Category="Ter|Debug")
	void SetDebugEnabled(bool bEnabled);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetDebugEnabled, Category="Ter|Debug")
	bool bShowDebug = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug")
	FVector TextOffset = FVector(0.0, 0.0, 200.0);

	/** 타격 표시(구·문구)를 화면에 남기는 시간입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Debug", meta=(ClampMin="0.0", Units="s"))
	float HitDisplayDuration = 1.0f;

	/** Shows where and how a cooperative attack area touched a target. */
	void RecordHit(const AActor* Target, const FVector& Center, ETerCooperativeAttackDebugHit Result);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	struct FHitRecord
	{
		FString TargetName;
		double Time = 0.0;
		ETerCooperativeAttackDebugHit Result = ETerCooperativeAttackDebugHit::Applied;
	};

	TArray<FHitRecord> RecentHits;
	int32 AttackHitCount = 0;
	int32 TotalHitCount = 0;
	bool bWasPlayingAttack = false;
};
