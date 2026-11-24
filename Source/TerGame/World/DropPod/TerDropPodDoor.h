#pragma once

#include "GameFramework/Actor.h"
#include "Engine/TimerHandle.h"
#include "TerDropPodDoor.generated.h"

class ATerDropPod;
class ATerCharacter;
class UBoxComponent;
class UStaticMeshComponent;
struct FHitResult;

UCLASS(NotBlueprintable)
class ATerDropPodDoor : public AActor
{
	GENERATED_BODY()

public:
	ATerDropPodDoor();

private:
	friend class ATerDropPod;

	UPROPERTY(VisibleAnywhere, Category="Door")
	TObjectPtr<UBoxComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category="Door")
	TObjectPtr<UStaticMeshComponent> Mesh;

	TWeakObjectPtr<ATerDropPod> Pod;
	FTimerHandle AttackTimer;
	FTimerHandle RestTimer;
	FTransform PreviousHitboxTransform;
	double PreviousSampleTime = 0.0;
	double AttackDeadline = 0.0;
	double RestDeadline = 0.0;
	double ForceSettleDeadline = 0.0;

	void Initialize(ATerDropPod& Source, const UStaticMeshComponent& SourceMesh, const UBoxComponent& Hitbox);
	bool Start(bool bLaunch);
	void SampleAttack();
	void ResolveContact(ATerCharacter& Player, const FHitResult& Hit, const FTransform& Start, const FTransform& End);
	void TrySettle();
	bool HasFloorBelow() const;
	bool OverlapsCharacter() const;
	void Settle();
};
