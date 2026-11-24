#pragma once

#include "Components/ActorComponent.h"
#include "Math/OrientedBox.h"
#include "Combat/Execution/TerExecutionTarget.h"
#include "VFX/TerArmorVFXProfile.h"
#include "TerMuleExecutionComponent.generated.h"

class ATerMuleCarrier;
class ATerSuget;
class UAnimSequence;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UNiagaraSystem;

/** Authored on the actual outer surface, then carried by its rigid skin bone. */
USTRUCT(BlueprintType)
struct FTerMuleExecutionSurface
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere) FName Bone;
	UPROPERTY(EditAnywhere) FTransform Relative;
};

/** Presentation only: no combat actors, damage, AI or mine-count dependency. */
UCLASS()
class TERENEMY_API UTerMuleExecutionComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTerMuleExecutionComponent();
	void Begin(AActor* Executor);
	void Beat(ETerExecutionBeat Beat);
	void Finish();
	UPROPERTY(EditDefaultsOnly, Category="Execution", meta=(ClampMin="1", ClampMax="192")) int32 MineCount = 60;
	UPROPERTY(EditDefaultsOnly, Category="Execution") TArray<FTerMuleExecutionSurface> SurfaceMounts;
	UPROPERTY(EditDefaultsOnly, Category="Execution") TObjectPtr<UAnimSequence> MineWalkAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Execution") TObjectPtr<UMaterialInterface> HeatMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Execution") TObjectPtr<UStaticMesh> HackingPanelMesh;
	UPROPERTY(EditDefaultsOnly, Category="Execution") TObjectPtr<UMaterialInterface> HackingPanelMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Execution") TArray<FTerArmorDebrisPiece> CoverParts;
	UPROPERTY(EditDefaultsOnly, Category="Execution") FName CoverMaterialSlot = TEXT("MuleExecutionCover");
	UPROPERTY(EditDefaultsOnly, Category="Execution") TObjectPtr<UNiagaraSystem> CoverSparkFX;
	UPROPERTY(EditDefaultsOnly, Category="Execution") TObjectPtr<UStaticMesh> CircuitMesh;
	UPROPERTY(EditDefaultsOnly, Category="Execution") TObjectPtr<UStaticMesh> OpenHeadDebrisMesh;
	UPROPERTY(EditDefaultsOnly, Category="Execution") FTransform CircuitRelative;
protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	friend class FTerMuleHackingExecutionTest;
	void StartSwarm();
	static FOrientedBox MakeBettyMountBox(const FBoxSphereBounds& Bounds, const FTransform& Pose, double Padding);
	static bool DoBettyMountsOverlap(const FOrientedBox& A, const FOrientedBox& B);
	void StartHack();
	void UpdateSugetPosition(float Arrival);
	void StartSugetRetreat();
	void UpdateSugetRetreat();
	void UpdateHackingPanel(const FVector& Position, const FVector& Forward);
	void UpdateDefense();
	void ClearDefense();
	void ClearHack();
	void RipCover();
	UPROPERTY(Transient) TArray<TObjectPtr<USkeletalMeshComponent>> Mines;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Panel;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PanelMID;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Covers;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Circuit;
	UPROPERTY(Transient) TArray<TObjectPtr<USkeletalMeshComponent>> DefendingBetties;
	TWeakObjectPtr<ATerMuleCarrier> Mule;
	TWeakObjectPtr<AActor> Character;
	TWeakObjectPtr<ATerSuget> Suget;
	struct FSwarmApproach
	{
		FVector Start;
		float TravelTime;
		float JumpStart;
	};
	TArray<FSwarmApproach> SwarmApproaches;
	TArray<int32> ActiveMountIndices;
	FVector SugetStart = FVector::ZeroVector;
	FTransform SugetHome = FTransform::Identity;
	FTransform SugetRetreatFrom = FTransform::Identity;
	FTransform SugetReturnFrom = FTransform::Identity;
	FVector SugetRetreatTo = FVector::ZeroVector;
	FQuat SugetRetreatFacing = FQuat::Identity;
	FQuat SugetVisualRotation = FQuat::Identity;
	FQuat SugetRetreatVisualRotation = FQuat::Identity;
	FVector DefenseStartPoints[UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes)] = {};
	FVector DefenseImpactPoints[UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes)] = {};
	FVector DefenseImpactVelocities[UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes)] = {};
	float DefenseImpactTimes[UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes)] = {};
	FQuat DefenseImpactRotations[UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes)] = {};
	FVector PreviousBladeBase = FVector::ZeroVector;
	FVector PreviousBladeTip = FVector::ZeroVector;
	TArray<FTransform> CoverStarts;
	FVector CoverPull = FVector::ZeroVector;
	FVector CoverGripStart = FVector::ZeroVector;
	float CallTime = -1;
	float SugetArrivalTime = -1;
	float SugetRetreatTime = -1;
	float SugetReturnTime = -1;
	float SugetMovementMaxSpeed = 0;
	bool bDefenseOpen = false;
	bool bDefenseHit[UE_ARRAY_COUNT(TerExecutionHack::DeflectTimes)] = {};
	bool bHasPreviousBlade = false;
	float Elapsed = 0;
	float SwarmTime = -1;
	float HeatTime = -1;
	float RipTime = -1;
	int32 BodyBlast = 0;
	bool bSugetTick = false;
	bool bSugetMovementTick = false;
	bool bSugetRetreatMoving = false;
	bool bSugetBehaviorTick = false;
	bool bSugetCollision = false;
	bool bHeating = false;
};
