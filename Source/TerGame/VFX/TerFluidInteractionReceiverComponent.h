#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UObject/FieldPath.h"
#include "TerFluidInteractionReceiverComponent.generated.h"

class UTerFluidInteractionProfile;
class UNiagaraComponent;
class UNiagaraDataChannelAsset;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture;
class UTextureRenderTarget2D;
class USkeletalMeshComponent;
class UTerFluidTrailPath;

USTRUCT()
struct FTerFluidInteractionInstance
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UTerFluidInteractionProfile> Profile;
	FTransform Transform;
	float Age = 0;
	FGuid InteractionId;
	FVector TrailStart = FVector::ZeroVector;
	TWeakObjectPtr<USkeletalMeshComponent> TrailMesh;
	FName TrailSocket;
	UPROPERTY() TObjectPtr<UTerFluidTrailPath> AuthoredPath;
	int32 PathSegment = INDEX_NONE;
	float StartRadius = 0;
	float EndRadius = 0;
};

/** Sole owner of source masking for one stationary XY NinjaLive simulation. */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerFluidInteractionReceiverComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTerFluidInteractionReceiverComponent();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FluidNinja") TObjectPtr<AActor> NinjaLiveActor;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FluidNinja") TObjectPtr<UNiagaraDataChannelAsset> InputChannel;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FluidNinja") TObjectPtr<UMaterialInterface> DensityInputMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FluidNinja", meta=(ClampMin="64", ClampMax="1024")) int32 MaskResolution = 512;
	UFUNCTION(BlueprintCallable, Category="FluidNinja") bool InitializeFluid();
	UFUNCTION(BlueprintCallable, Category="FluidNinja") bool TriggerInteraction(UTerFluidInteractionProfile* Profile, FTransform WorldTransform);
	bool CanAffect(UTerFluidInteractionProfile* Profile, const FTransform& WorldTransform);
	bool TriggerRegisteredInteraction(UTerFluidInteractionProfile* Profile, FTransform WorldTransform, const FGuid& InteractionId);
	bool AddTrailSegment(UTerFluidInteractionProfile* Profile, FVector Start, FVector End, float Scale, float DeltaTime, const FGuid& SegmentId, USkeletalMeshComponent* Mesh, FName SocketName);
	bool UpdateAuthoredTrail(UTerFluidTrailPath* Path, const FTransform& Anchor, float PreviousTime, float Time, float DeltaTime, const TArray<FGuid>& SegmentIds);
	UFUNCTION(BlueprintCallable, Category="FluidNinja") void StopInteractions();
	UFUNCTION(BlueprintPure, Category="FluidNinja") int32 GetActiveInteractionCount() const { return Active.Num(); }
	UFUNCTION(BlueprintPure, Category="FluidNinja") int32 GetActiveTrailSegmentCount() const { return Trails.Num(); }
	UFUNCTION(BlueprintPure, Category="FluidNinja|Debug") UNiagaraComponent* GetSimulationComponent() const { return NinjaComponent; }
	UFUNCTION(BlueprintPure, Category="FluidNinja|Debug") FVector GetSimulationCenter() const { return SimCenter; }
	UFUNCTION(BlueprintPure, Category="FluidNinja|Debug") FVector GetSimulationExtents() const { return SimSize; }
	UFUNCTION(BlueprintPure, Category="FluidNinja|Debug") float GetInteractionRadius() const;
	UFUNCTION(BlueprintPure, Category="FluidNinja|Debug") UTextureRenderTarget2D* GetMaskRenderTarget() const { return CurrentMaskTarget; }
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	friend class FTerFluidReceiverCacheTest;
	static const FName OwnerTag;
	static constexpr int32 MaxTrailSegments = 12;
	FProperty* FluidProperty(UObject* Object, FName Name);
	template<typename T> T ReadFluid(UObject* Object, FName Name, T Default);
	void SetFilter(UNiagaraComponent* Component, int32 Value);
	void SetTexture(UNiagaraComponent* Component, UTexture* Texture, UObject* RenderTarget);
	static float RadiusAt(const FTerFluidInteractionInstance& I);
	UMaterialInstanceDynamic* VolumeMaskMaterial(UNiagaraComponent* Component, FName EnableParameter);
	void UpdateHemisphereMasks(UNiagaraComponent* Component, const TArray<FTerFluidInteractionInstance>& Interactions, float GroundZ);
	bool ResolveSimulation();
	bool BindInput();
	void RestoreInput();
	void RenderSourceMask();
	void WriteVelocity(const FTerFluidInteractionInstance& Instance, float DeltaTime);
	void WriteVelocityPoints(const TArray<FVector>& Positions, const TArray<FVector>& Velocities, float BrushSize, float DeltaTime, const FGuid& InteractionId);
	void UpdateTrailMasks();
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> NinjaComponent;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MaskMID;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextureRenderTarget2D>> MaskTargets;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> CurrentMaskTarget;
	UPROPERTY(Transient) TObjectPtr<UTexture> OriginalTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture> OriginalRenderTarget;
	UPROPERTY(Transient) TArray<FTerFluidInteractionInstance> Active;
	UPROPERTY(Transient) TArray<FTerFluidInteractionInstance> Trails;
	TWeakObjectPtr<UClass> CachedFluidClass;
	TMap<FName, TFieldPath<FProperty>> FluidProperties;
	TWeakObjectPtr<UMaterialInstanceDynamic> PreviousTrailMaterial;
	TWeakObjectPtr<UMaterialInstanceDynamic> PreviousDomeMaterial;
	int32 PreviousTrailSlots = 0;
	int32 PreviousDomeSlots = 0;
	TArray<FVector> VelocityPositions;
	TArray<FVector> VelocityValues;
	TWeakObjectPtr<UObject> CachedChannel;
	FGuid CachedChannelVersion;
	bool bVelocityIsColor = false;
	bool bBatchSourceMask = false;
	FVector SimCenter;
	FVector SimSize;
	int32 OriginalDensityFilter = 2;
	bool bBound = false;
};
