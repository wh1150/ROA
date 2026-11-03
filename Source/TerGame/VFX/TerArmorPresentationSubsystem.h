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

/** Higher priority bursts may replace lower or equal priority bursts when the world budget is full. */
enum class ETerArmorBurstPriority : uint8
{
	Break,
	Death,
};

/** Bounded cosmetic resources; timers exist only while their tracked resources exist. */
UCLASS()
class TERGAME_API UTerArmorPresentationSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	bool IsInDetailRange(const FVector& Position) const;
	UNiagaraComponent* SpawnBurst(UNiagaraSystem* System, const FTransform& Transform, ETerArmorBurstPriority Priority);
	/** Pieces are placed from the source bone pose when they activate, not when they are queued. */
	void SpawnDebris(TConstArrayView<FTerArmorDebrisPiece> Pieces, USkeletalMeshComponent* Source,
		const FVector& Origin, const FVector& OwnerVelocity, bool bKeepUntilLevelUnload);
	void UpdateDamageSource(UTerArmorVFXComponent* Source, bool bWanted);
	/** Tracks a holding corpse. Over budget, the farthest holding corpse (possibly Source) starts dissolving at once. */
	void RegisterCorpse(UTerArmorVFXComponent* Source);
	void Unregister(UTerArmorVFXComponent* Source);
	virtual void Deinitialize() override;
private:
	struct FDebrisSlot
	{
		TWeakObjectPtr<AStaticMeshActor> Actor;
		double Expires = 0.0;
	};
	struct FPendingDebris
	{
		TWeakObjectPtr<USkeletalMeshComponent> Source;
		TWeakObjectPtr<UStaticMesh> Mesh;
		FName Bone;
		FTransform BoneLocalTransform;
		FVector Origin = FVector::ZeroVector;
		FVector OwnerVelocity = FVector::ZeroVector;
		bool bKeepUntilLevelUnload = false;
		FVector LaunchDirection = FVector::ZeroVector;
	};
	struct FBurstSlot
	{
		TWeakObjectPtr<UNiagaraComponent> Component;
		double Expires = 0.0;
		FVector Location = FVector::ZeroVector;
		ETerArmorBurstPriority Priority = ETerArmorBurstPriority::Break;
	};

	void RefreshDamageBudget();
	void ReleaseExpiredDebris();
	void ScheduleDebrisExpiry();
	void ProcessDebrisQueue();
	UFUNCTION() void HandleBurstFinished(UNiagaraComponent* Component);
	bool ReleaseBurst(UNiagaraComponent* Component, bool bImmediate);
	void ReleaseExpiredBursts();
	void ScheduleBurstExpiry();
	FVector ViewLocation() const;

	TArray<FDebrisSlot> Debris;
	TArray<FPendingDebris> PendingDebris;
	TArray<FBurstSlot> Bursts;
	TArray<TWeakObjectPtr<UTerArmorVFXComponent>> DamageSources;
	TArray<TWeakObjectPtr<UTerArmorVFXComponent>> Corpses;
	FTimerHandle VisibilityTimer;
	FTimerHandle DebrisTimer;
	FTimerHandle QueueTimer;
	FTimerHandle BurstTimer;
	bool bShuttingDown = false;
};
