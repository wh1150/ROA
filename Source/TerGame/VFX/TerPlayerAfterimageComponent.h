#pragma once

#include "Components/ActorComponent.h"
#include "TerPlayerAfterimageComponent.generated.h"

struct FStreamableHandle;
class UMaterialInterface;
class UPoseableMeshComponent;
class USkeletalMesh;
class USkeletalMeshComponent;

USTRUCT()
struct FTerAfterimageSlot
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UPoseableMeshComponent> Mesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> AppliedMaterial;

	double SpawnTime = -1.0;
	double ExpireTime = -1.0;
	bool bUseRealTime = false;
};

USTRUCT()
struct FTerAfterimageWindow
{
	GENERATED_BODY()

	TWeakObjectPtr<const UObject> Requester;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> MaterialOverride;

	float SpawnInterval = 0.05f;
	float Lifetime = 0.3f;
	double EndTime = -1.0;
	double NextSpawnTime = 0.0;
	bool bUseRealTime = false;
#if WITH_EDITOR
	uint64 LastPreviewUpdateFrame = 0;
#endif
};

UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerAfterimageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPlayerAfterimageComponent();

	/** Starts or replaces this requester's window. Other requesters are unaffected. */
	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage", meta=(DefaultToSelf="Requester"))
	bool BeginAfterimageWindow(const UObject* Requester, float SpawnInterval, float Lifetime,
		UMaterialInterface* MaterialOverride = nullptr);

	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage", meta=(DefaultToSelf="Requester"))
	void EndAfterimageWindow(const UObject* Requester);

	/** Starts or replaces a timed request. Real time ignores time dilation. */
	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage")
	bool PlayAfterimages(float Duration, float SpawnInterval = 0.05f, float Lifetime = 0.3f,
		bool bUseRealTime = false);

	/** Stops only the timed request; existing snapshots keep their remaining lifetime. */
	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage")
	void StopAfterimages();

#if WITH_EDITOR
	void UpdatePreviewWindow(USkeletalMeshComponent* PreviewMesh, const UObject* Requester,
		float SpawnInterval, float Lifetime, UMaterialInterface* MaterialOverride);
#endif

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage")
	TSoftObjectPtr<USkeletalMesh> AfterimageMesh;

	/** Optional override for every slot. CPD: 0/1 time/lifetime, 2-4 feet origin, 6-8 feet-to-head projection. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage")
	TObjectPtr<UMaterialInterface> AfterimageMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage", meta=(ClampMin="1"))
	int32 PoolSize = 8;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;

private:
	void InitializePool();
	void ResetAfterimages();
	double GetAfterimageTime() const;
	void CaptureAfterimage(double Now, float Lifetime, UMaterialInterface* MaterialOverride, bool bUseRealTime);

	UPROPERTY(Transient)
	TArray<FTerAfterimageSlot> Pool;

	UPROPERTY(Transient)
	TArray<FTerAfterimageWindow> Windows;
	TWeakObjectPtr<USkeletalMeshComponent> SourceMesh;
	TSharedPtr<FStreamableHandle> MeshLoadHandle;
};
