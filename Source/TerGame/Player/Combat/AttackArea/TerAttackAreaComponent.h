#pragma once

#include "Components/ActorComponent.h"
#include "CollisionShape.h"
#include "Engine/EngineTypes.h"
#include "TerAttackAreaComponent.generated.h"

class UAnimNotifyState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerAttackAreaHitDelegate, AActor*, HitActor);

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerAttackAreaComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerAttackAreaComponent();

	UPROPERTY(BlueprintAssignable, Category="Combat|Attack Area")
	FTerAttackAreaHitDelegate OnAreaHit;

	/**
	 * Each source owns one area, so overlapping notifies run side by side. InProfileName overrides InChannel when set.
	 * With a positive InRehitInterval, an actor can be hit again once that many seconds have passed; otherwise once per area.
	 */
	bool StartArea(const FTransform& InTransform, const FCollisionShape& InShape, ECollisionChannel InChannel,
		UAnimNotifyState* Source, FName InProfileName = NAME_None, float InRehitInterval = 0.0f);
	/** With NewTransform, the area sweeps from its last position to the new one so fast motion is not skipped. */
	void UpdateArea(UAnimNotifyState* Source, const FTransform* NewTransform = nullptr);
	/** Without a source, every active area ends. */
	void EndArea(UAnimNotifyState* Source = nullptr);
	bool IsAreaActive(const UAnimNotifyState* Source) const;
	bool GetAreaTransform(const UAnimNotifyState* Source, FVector& OutCenter, FQuat& OutRotation) const;
	/** Area center of the hit being broadcast through OnAreaHit. */
	const FVector& GetLastHitCenter() const { return LastHitCenter; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FArea
	{
		TWeakObjectPtr<UAnimNotifyState> Source;
		TMap<TWeakObjectPtr<AActor>, double> HitTimes;
		FVector Center = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		FCollisionShape Shape;
		ECollisionChannel Channel = ECC_Visibility;
		FName ProfileName;
		float RehitInterval = 0.0f;
	};

	FArea* FindArea(const UAnimNotifyState* Source);
	const FArea* FindArea(const UAnimNotifyState* Source) const;

	TArray<FArea> Areas;
	FVector LastHitCenter = FVector::ZeroVector;
	uint32 AreaRevision = 0;
};
