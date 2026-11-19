#pragma once

#include "Components/ActorComponent.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/EngineTypes.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TransformMotion/TerPresentationActor.h"
#include "VFX/TerAfterimageTypes.h"
#include "TerPlayerAfterimageComponent.generated.h"

struct FStreamableHandle;
struct FTerAfterimagePose;
class UAnimMontage;
class UMaterialInterface;
class UMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UTerAfterimagePreset;
class UTerAfterimageSamplingData;
class UTerWeaponPresentationComponent;

USTRUCT()
struct FTerAfterimagePart
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> Mesh;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Niagara;

	bool bActive = false;
};

/** One capture of the body, selected skeletal components, and the hand weapon. */
USTRUCT()
struct FTerAfterimageSlot
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	FTerAfterimagePart Body;

	UPROPERTY(Transient)
	TArray<FTerAfterimagePart> Parts;

	double SpawnTime = -1.0;
	double ExpireTime = -1.0;
	ETerTimeBasis TimeBasis = ETerTimeBasis::World;
	/** Mesh snapshots only: body Niagara started at DissolveTime (slot clock). Null: the meshes just fade. */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> DissolveSystem;

	/** The started dissolve until it is handed off to UTerPlayerAfterimageComponent::DissolveEffects. */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> DissolveEffect;

	double DissolveTime = -1.0;
	uint64 DissolveFrame = 0;
	/** The dissolve has been started (or attempted). */
	bool bDissolving = false;
	FVector FeetPosition = FVector::ZeroVector;
	FVector ProjectionAxis = FVector::ZeroVector;
};

/** A dissolve Niagara detached from its snapshot; it finishes on its own and is released to the pool. */
USTRUCT()
struct FTerAfterimageEffect
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Niagara;

	ETerTimeBasis TimeBasis = ETerTimeBasis::World;
};

USTRUCT()
struct FTerAfterimageWindow
{
	GENERATED_BODY()

	TWeakObjectPtr<const UObject> Requester;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> MaterialOverride;

	/** Replaces AfterimageNiagaraSystem (body) for this window. Additional parts and weapons keep their systems. */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> NiagaraOverride;

	/** Mesh type only: body Niagara played DissolveStartTime after each snapshot spawns. Null plays nothing. */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> DissolveNiagara;

	float DissolveStartTime = 0.0f;
	float SpawnInterval = 0.05f;
	float Lifetime = 0.3f;
	ETerAfterimageType Type = ETerAfterimageType::Mesh;
	double EndTime = -1.0;
	double NextSpawnTime = 0.0;
	ETerTimeBasis SpawnTimeBasis = ETerTimeBasis::World;
	ETerTimeBasis LifetimeTimeBasis = ETerTimeBasis::World;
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
		UMaterialInterface* MaterialOverride = nullptr, ETerAfterimageType Type = ETerAfterimageType::Mesh,
		UNiagaraSystem* NiagaraOverride = nullptr);

	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage", meta=(DefaultToSelf="Requester"))
	void EndAfterimageWindow(const UObject* Requester);

	/** Starts or replaces this requester's window with every afterimage setting, including the mesh dissolve Niagara. */
	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage", meta=(DefaultToSelf="Requester"))
	bool BeginSettingsWindow(const UObject* Requester, const FTerAfterimageSettings& Settings);

	/**
	 * Keeps a continuous real-time window for Requester below every other request (debug tools). Null Settings stops it.
	 * Call it repeatedly: it does nothing while the settings match and retries while assets are still loading.
	 */
	void UpdateBackgroundWindow(const UObject* Requester, const FTerAfterimageSettings* Settings);

	/** Starts or replaces a timed request. Real time ignores time dilation. */
	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage")
	bool PlayAfterimages(float Duration, float SpawnInterval = 0.05f, float Lifetime = 0.3f,
		bool bUseRealTime = false, ETerAfterimageType Type = ETerAfterimageType::Mesh);

	/**
	 * bUseRealTime forces both clocks to Real when true. Otherwise the selected settings apply.
	 * Duration follows the spawn clock; each snapshot and its dissolve follow the lifetime clock.
	 * Timed request with full settings (e.g. from a UTerAfterimagePreset). A mesh dissolve Niagara is detached from
	 * its snapshot after its spawn burst, so slots follow only the mesh lifetime.
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage")
	bool PlayAfterimagesWithSettings(float Duration, bool bUseRealTime, const FTerAfterimageSettings& Settings);

	/** Captures one frozen pose with a real-time lifetime and optional world-space translation. Requires a non-additive, single-slot montage. */
	bool CaptureMontageAfterimage(UAnimMontage* Montage, float Position, const FTerAfterimageSettings& Settings,
		const FVector& WorldOffset = FVector::ZeroVector);

	/** Captures the evaluated pose and visible hand weapon with optional world-space translation. Uses real-time lifetime. */
	bool CaptureCurrentAfterimage(const UObject* Requester, const FTerAfterimageSettings& Settings,
		const FVector& WorldOffset = FVector::ZeroVector);

	/** Stops only the timed request; existing snapshots keep their remaining lifetime. */
	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage")
	void StopAfterimages();

	/** 요청 시작 시 자동 갱신됩니다. 진행 중에 추가 부위 컴포넌트 자체를 교체했다면 이 함수를 다시 호출하세요. */
	UFUNCTION(BlueprintCallable, Category="Ter|Afterimage")
	void RefreshAfterimageSources();

#if WITH_EDITOR
	void UpdatePreviewWindow(USkeletalMeshComponent* PreviewMesh, const UObject* Requester,
		const FTerAfterimageSettings& Settings);
#endif

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage")
	TSoftObjectPtr<USkeletalMesh> AfterimageMesh;

	/**
	 * 캐릭터 기본 잔상 설정입니다. 설정 없이 들어온 요청(예: 프리셋 없는 디버그)은 이 값을 그대로 씁니다.
	 * 요청이 Material / Niagara / Dissolve Niagara를 비워 두면 이 프리셋의 값으로 채우고, 여기도 비어 있으면 아래 컴포넌트 기본 에셋을 씁니다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Afterimage")
	TObjectPtr<UTerAfterimagePreset> DefaultPreset;

	/** DefaultPreset's settings, or the built-in defaults when it is empty. */
	FTerAfterimageSettings GetDefaultSettings() const;

	/**
	 * 캐릭터 BP의 실제 Skeletal Mesh 컴포넌트만 선택합니다. 메시 에셋이나 모든 자식 컴포넌트를 수집하지 않습니다.
	 * 머리카락/옷 등 추가 부위를 지정하며, 무기는 Include Weapons 옵션으로 별도 처리합니다.
	 * 현재 표시되는 지정 부위만 캡처합니다. SK_Complete에 이미 포함된 부위는 중복 지정하지 마세요.
	 * 본 포즈를 복사하므로 Cloth 시뮬레이션과 머티리얼 WPO 변형은 복사하지 않습니다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Afterimage",
		meta=(UseComponentPicker, AllowedClasses="/Script/Engine.SkeletalMeshComponent"))
	TArray<FComponentReference> AdditionalSkeletalMeshes;

	/** 실제 Action 무기를 포함합니다. 지정 포즈 캡처는 손으로 전환 중인 무기도 목표 위치에 남깁니다. 수납/부유/Ghost는 제외합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Afterimage")
	bool bIncludeWeapons = true;

	/** Optional override for every slot. CPD: 0/1 time/lifetime, 2-4 feet origin, 6-8 feet-to-head projection. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage")
	TObjectPtr<UMaterialInterface> AfterimageMaterial;

	/** GPU burst: sample the attached PoseableMesh in Particle Spawn; User.Lifetime holds the pose before scattering. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage")
	TSoftObjectPtr<UNiagaraSystem> AfterimageNiagaraSystem;

	/** 본체 전용 사전 베이크. SurfaceSampling의 본체 Niagara와 함께 사용하며 LOD 0 / AfterimageMesh가 일치해야 합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage|Niagara")
	TObjectPtr<UTerAfterimageSamplingData> BodySamplingData;

	/** Additional skeletal meshes sample their whole surface, without SK_Complete's named sampling region. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage")
	TSoftObjectPtr<UNiagaraSystem> AdditionalSkeletalNiagaraSystem;

	/** Static Mesh Location burst sampling the attached frozen weapon mesh; shares the body's hold/scatter settings. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage")
	TSoftObjectPtr<UNiagaraSystem> WeaponStaticNiagaraSystem;

	/** Niagara 전용: Lifetime 동안 포즈를 유지한 뒤 머리부터 발까지 흩어지며 사라지는 시간입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Afterimage|Niagara", meta=(DisplayName="Scatter Duration", ClampMin="0", Units="s"))
	float NiagaraScatterDuration = 0.4f;

	/** 흩어지는 속도(cm/s). 새로 생성되는 잔상부터 적용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Afterimage|Niagara", meta=(DisplayName="Scatter Strength", ClampMin="0"))
	float NiagaraScatterStrength = 100.0f;

	/** 발 0 ~ 머리 1 기준. 이 높이 이하는 입자를 생성하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Afterimage|Niagara", meta=(DisplayName="Fade Start Height", ClampMin="0", ClampMax="1"))
	float NiagaraFadeStartHeight = 0.1f;

	/** 이 높이 이상은 입자 밀도 100%, Start~End 사이는 점차 증가합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Afterimage|Niagara", meta=(DisplayName="Fade End Height", ClampMin="0", ClampMax="1"))
	float NiagaraFadeEndHeight = 0.5f;

	/**
	 * Number of complete snapshots, not the number of individual body/attachment meshes.
	 * 모든 슬롯이 사용 중이면 새 잔상 생성을 건너뜁니다. 재생 중에는 풀을 늘리지 않습니다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Afterimage", meta=(ClampMin="1"))
	int32 PoolSize = 16;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;

private:
	friend class FTerAfterimageTimeTest;
	friend class FTerAfterimageSplitTimeTest;
	/** Fills assets the request left empty from DefaultPreset. */
	FTerAfterimageSettings ResolveSettings(const FTerAfterimageSettings& Requested) const;
	void InitializePool();
	UMeshComponent* CreateSnapshotMesh(USkeletalMesh* SkeletalAsset, UStaticMesh* StaticAsset);
	/** Creates or retargets Part.Mesh for the given asset; the afterimage material is applied on creation or asset change. */
	void PreparePartMesh(FTerAfterimagePart& Part, USkeletalMesh* SkeletalAsset, UStaticMesh* StaticAsset);
	void ApplyAfterimageMaterial(UMeshComponent& Mesh) const;
	/** Prepares Parts[PartIndex] of every idle slot for Source, so combat captures do not create components. */
	void PrewarmPart(int32 PartIndex, UMeshComponent* Source);
	void PrewarmAdditionalParts();
	void PrewarmWeaponParts(FTerEquipmentSlot EquipmentSlot);
	UFUNCTION()
	void HandleWeaponPresentationStateChanged(FTerEquipmentSlot EquipmentSlot, ETerWeaponPresentationState PresentationState);
	void ResetAfterimages();
	double GetAfterimageTime(ETerTimeBasis TimeBasis = ETerTimeBasis::World) const;
#if WITH_EDITOR
	void AdvancePreviewPlayerTime();
#endif
	bool CaptureAfterimage(double Now, const FTerAfterimageWindow& Window, const FTerAfterimagePose* Pose = nullptr,
		bool bIncludeTransitioningWeapons = false, const FVector& WorldOffset = FVector::ZeroVector);
	bool CapturePart(FTerAfterimagePart& Part, UMeshComponent* Source, USkeletalMesh* SkeletalAsset,
		UNiagaraSystem* NiagaraSystem, double Now, const FTerAfterimageWindow& Window,
		const FVector& FeetPosition, const FVector& ProjectionAxis, UTerAfterimageSamplingData* SamplingData = nullptr,
		const FTerAfterimagePose* CapturedPose = nullptr, UMeshComponent* SnapshotBody = nullptr,
		const FVector& WorldOffset = FVector::ZeroVector);
	bool UpdatePart(FTerAfterimagePart& Part, const FTerAfterimageSlot& Slot, double Now);
	UNiagaraComponent* SpawnSnapshotNiagara(UMeshComponent& Mesh, const UPrimitiveComponent& Source,
		UNiagaraSystem* NiagaraSystem, UTerAfterimageSamplingData* SamplingData, float HoldTime, ETerTimeBasis TimeBasis,
		const FVector& FeetPosition, const FVector& ProjectionAxis);
	/** Starts the slot's DissolveSystem on the mesh snapshot's body, from its frozen pose. */
	void BeginMeshDissolve(FTerAfterimageSlot& Slot);
	void ReleaseSnapshot(FTerAfterimageSlot& Slot);
	void HideSnapshotMeshes();
	/** Detaches the slot's dissolve so the slot can be reused; the effect keeps playing until it completes. */
	void HandOffDissolve(FTerAfterimageSlot& Slot);
	/** Releases finished dissolves and preserves each effect's time basis. True while any is still playing. */
	bool UpdateDissolveEffects();
	void ReleaseNiagara(FTerAfterimagePart& Part);
	void ReleaseNiagaraComponent(UNiagaraComponent* Niagara);
	float GetNiagaraTimeDilation(const UNiagaraComponent* Niagara, ETerTimeBasis TimeBasis) const;

#if WITH_EDITOR
	FTerTimeClock PreviewPlayerTimeClock;
	double PreviewPlayerTime = 0.0;
#endif

	UPROPERTY(Transient)
	TArray<FTerAfterimageSlot> Pool;

	UPROPERTY(Transient)
	TArray<FTerAfterimageWindow> Windows;

	UPROPERTY(Transient)
	TArray<FTerAfterimageEffect> DissolveEffects;

	TWeakObjectPtr<USkeletalMeshComponent> SourceMesh;
	TArray<TWeakObjectPtr<USkeletalMeshComponent>> AdditionalSources;
	TWeakObjectPtr<UTerWeaponPresentationComponent> WeaponPresentation;
	TArray<TObjectPtr<UMeshComponent>> WeaponSources;
	TSharedPtr<FStreamableHandle> MeshLoadHandle;
	TSharedPtr<FStreamableHandle> NiagaraLoadHandle;
};
