#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "Containers/ArrayView.h"
#include "Engine/TimerHandle.h"
#include "TerArmorPresentationSubsystem.generated.h"

class AStaticMeshActor;
class UNiagaraComponent;
class UNiagaraSystem;
class USkeletalMeshComponent;
class UTerArmorVFXComponent;
class UStaticMesh;
struct FTerArmorDebrisPiece;

/** Bounded cosmetic resources; timers exist only while their tracked resources exist. */
UCLASS()
class TERGAME_API UTerArmorPresentationSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	bool IsInDetailRange(const FVector& Position) const;
	UNiagaraComponent* SpawnBurst(UNiagaraSystem* System, const FTransform& Transform);
	void SpawnDebris(TConstArrayView<FTerArmorDebrisPiece> Pieces, USkeletalMeshComponent* Source,
		const FVector& Origin, const FVector& OwnerVelocity);
	void UpdateDamageSource(UTerArmorVFXComponent* Source, bool bWanted);
	bool RegisterCorpse(UTerArmorVFXComponent* Source);
	void Unregister(UTerArmorVFXComponent* Source);
	virtual void Deinitialize() override;
private:
	struct FDebrisSlot
	{
		TWeakObjectPtr<AStaticMeshActor> Actor;
		double Expires = 0.0;
	};
	void RefreshDamageBudget();
	void ReleaseExpiredDebris();
	void ScheduleDebrisExpiry();
	void ProcessDebrisQueue();
	UFUNCTION() void HandleBurstFinished(UNiagaraComponent* Component);
	void ReleaseExpiredBursts();
	void ScheduleBurstExpiry();
	FVector ViewLocation() const;
	TArray<FDebrisSlot> Debris;
	struct FPendingDebris
	{
		TWeakObjectPtr<USkeletalMeshComponent> Source;
		TWeakObjectPtr<UStaticMesh> Mesh;
		FTransform Transform;
		FVector Velocity;
	};
	TArray<FPendingDebris> PendingDebris;
	struct FBurstSlot { TWeakObjectPtr<UNiagaraComponent> Component; double Expires=0; };
	TArray<FBurstSlot> Bursts;
	TArray<TWeakObjectPtr<UTerArmorVFXComponent>> DamageSources;
	TArray<TWeakObjectPtr<UTerArmorVFXComponent>> Corpses;
	FTimerHandle VisibilityTimer;
	FTimerHandle DebrisTimer;
	FTimerHandle QueueTimer;
	FTimerHandle BurstTimer;
	bool bShuttingDown = false;
};
