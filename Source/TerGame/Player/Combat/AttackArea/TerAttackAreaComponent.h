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

	bool StartArea(const FTransform& InTransform, const FCollisionShape& InShape, ECollisionChannel InChannel,
		UAnimNotifyState* Source);
	void UpdateArea(UAnimNotifyState* Source);
	void EndArea(UAnimNotifyState* Source = nullptr);
	bool IsAreaActive(const UAnimNotifyState* Source) const;
	const FVector& GetAreaCenter() const { return Center; }
	const FQuat& GetAreaRotation() const { return Rotation; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<UAnimNotifyState> ActiveSource;
	TSet<TWeakObjectPtr<AActor>> HitActors;
	FVector Center = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	FCollisionShape CollisionShape;
	ECollisionChannel CollisionChannel = ECC_Visibility;
	uint32 AreaRevision = 0;
	bool bActive = false;
};
