#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Common/TerDroneCorpseDissolve.h"
#include "TerDroneCarrierDeathComponent.generated.h"

class ATerStrafeDrone;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UTerArmorVFXEffects;
class UStaticMesh;
class UStaticMeshComponent;
class USplineMeshComponent;

USTRUCT()
struct FTerDroneDebrisArc
{
	GENERATED_BODY()
	UPROPERTY(Transient) TObjectPtr<USplineMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
	TWeakObjectPtr<UStaticMeshComponent> Source;
	TWeakObjectPtr<UStaticMeshComponent> Target;
	FVector SourceLocal = FVector::ZeroVector;
	FVector TargetLocal = FVector::ZeroVector;
	float EndTime = 0.0f;
};

UENUM()
enum class ETerDroneCarrierDeathPhase : uint8
{
	None,
	/** 공중에서 부들부들 떨며 장갑이 터져 나가고, 드러난 회로에서 스파크·전기가 튄다. */
	Shaking,
	/** 떨어지는 중. */
	Falling,
	/** 바닥에서 폭발해 LED 줄을 따라 크게 조각났다. */
	Exploded
};

/**
 * 드론 모체 구체의 사망 연출.
 * 사망하면 본체(Body)를 같은 모양의 껍데기 조각 묶음(LED 줄을 따라 미리 잘라 둔 메시)으로 바꿔치기한다.
 * 떨며 장갑 패널이 몇 장 터져 나가 내부 기계(코어 구)가 드러나고, 떨어져 바닥에서 크게 폭발하며 조각과 드론 시체가 흩어진다.
 * 조각 메시는 본체와 같은 로컬 좌표·스케일로 만들어 헐 머티리얼 무늬가 그대로 이어진다.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerDroneCarrierDeathComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerDroneCarrierDeathComponent();

	/** 사망 연출을 시작한다. 조각 메시가 없으면 false(호출한 쪽이 기존 방식으로 정리한다). */
	bool BeginDeath(const FVector& AttackDirection);

	bool IsDying() const { return Phase != ETerDroneCarrierDeathPhase::None; }
	/** 탑승 미니건의 유효 명중. 같은 표면 조각의 다섯 번째 명중에서 장갑을 떼어낸다. */
	void ReceiveRideMinigunHit(const FVector& ImpactPoint, const FVector& ShotDirection);
	/** 남아 있는 장갑과 코어 중 진행선에 먼저 닿는 표면. 열린 장갑 안쪽에서만 코어 명중을 허용한다. */
	bool TraceThrownDroneImpact(const FVector& Start, const FVector& End, FHitResult& OutHit, bool& bOutCoreHit) const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	virtual void BeginPlay() override;
	// --------- 메시 ---------
	/** 본체 컴포넌트 이름(BP). 조각은 이 컴포넌트의 변환을 그대로 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	FName BodyComponentName = TEXT("Body");

	/** 떨리는 피벗(BP). 조각·코어는 이 아래에 붙는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	FName PivotComponentName = TEXT("HoverPivot");

	/** 바닥 폭발 때 흩어지는 큰 껍데기 조각(LED 줄을 따라 자른 쐐기·렌즈·꼭대기). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TArray<TObjectPtr<UStaticMesh>> ShellChunkMeshes;

	/** 구 둘레에 깔린 장갑 패널. 떨리는 동안 대상(캐릭터)을 향한 PanelPopCount장이 하나씩 터져 나가고, 나머지는 폭발 때 함께 흩어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TArray<TObjectPtr<UStaticMesh>> ArmorPanelMeshes;

	/** 장갑 아래 드러나는 내부 기계 코어(구). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TObjectPtr<UStaticMesh> CoreMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TObjectPtr<UMaterialInterface> CoreMaterial;

	/** 본체 대비 코어 크기. 껍데기 안쪽 면 바로 아래에 오게 둔다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	float CoreScale = 0.92f;

	/** 조각 메시의 내부·절단면 머티리얼 슬롯 이름. 각각 MID 하나를 모든 조각이 함께 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	FName InteriorSlotName = TEXT("Interior");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	FName CutSlotName = TEXT("Cut");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh", meta=(ClampMin="0"))
	int32 PanelPopCount = 6;

	// --------- 떨림 ---------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Shake", meta=(Units="s"))
	float ShakeDuration = 2.8f;

	/** 떨림 위치 폭. 끝으로 갈수록 두 배까지 커진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Shake", meta=(Units="cm"))
	float ShakeAmplitude = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Shake", meta=(Units="deg"))
	float ShakeAngle = 2.0f;

	/** 장갑이 터져 나가는 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Shake", meta=(Units="cm/s"))
	float PanelEjectSpeed = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX")
	TObjectPtr<UNiagaraSystem> PanelPopFX;

	/** 드러난 회로에서 번갈아 튀는 스파크. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX")
	TArray<TObjectPtr<UNiagaraSystem>> HoleSparkFX;

	/** 드러난 회로에서 지직거리는 전기 불꽃. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX")
	TArray<TObjectPtr<UNiagaraSystem>> HoleElectricFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX", meta=(Units="s"))
	float HoleFXIntervalMin = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX", meta=(Units="s"))
	float HoleFXIntervalMax = 0.25f;

	// --------- 낙하·폭발 ---------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode")
	float FallGravity = 1600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX")
	TArray<TObjectPtr<UNiagaraSystem>> FinalExplosionFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX")
	float FinalExplosionScale = 1.5f;

	/** 폭발 이펙트가 새 입자를 내뿜는 시간. 이후엔 방출을 멈추고 이미 나온 입자만 사라진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX", meta=(Units="s"))
	float FinalExplosionEmitTime = 1.0f;

	/** 폭발 뒤 시체 조각에서 무작위로 하나씩 재생할 불꽃. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX")
	TArray<TObjectPtr<UNiagaraSystem>> DebrisSparkFX;

	/** 장갑 파괴의 공용 연기 설정. 조각에서 첫 스파크가 난 지점부터 지속 재생한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX")
	TObjectPtr<UTerArmorVFXEffects> DebrisSmokeEffects;

	/** 폭발 뒤 흩어진 조각에서 간헐적으로 튀는 스파크·전기 불꽃 간격(절단면이 식는 동안만). 모든 조각을 섞어 돌아가며 튄다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX", meta=(Units="s"))
	float DebrisFXIntervalMin = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX", meta=(Units="s"))
	float DebrisFXIntervalMax = 0.35f;

	/** 스파크·전기 불꽃 하나가 입자를 내뿜는 시간. 반복 재생 이펙트도 이 시간 뒤 방출을 멈춘다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX", meta=(Units="s"))
	float SparkBurstTime = 0.3f;

	/** 조각에서 튀는 불꽃 크기 배율(구멍에서 튀던 것 대비). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|FX")
	float DebrisFXScale = 0.6f;

	/** LightningFast 빔의 렌더링 에셋. 시체 조각 표면 사이를 연결한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Lightning")
	TObjectPtr<UStaticMesh> DebrisLightningMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Lightning")
	TObjectPtr<UMaterialInterface> DebrisLightningMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Lightning", meta=(ClampMin="0", Units="cm"))
	float DebrisLightningMaxDistance = 800.0f;

	/** LightningFast의 MeshWidthScale. 셰이더가 그리는 전기 폭을 제어하며 기존 빔에도 변경값을 반영한다. 0이면 끈다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Death|Lightning", meta=(ClampMin="0"))
	float DebrisLightningWidth = 35.0f * (2.0f / 3.0f);

	/** 껍데기 조각이 바깥으로 튀는 속도(±20% 무작위). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(Units="cm/s"))
	float ChunkEjectSpeed = 1100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(Units="cm/s"))
	float ChunkUpSpeed = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(Units="deg/s"))
	float ChunkSpin = 220.0f;

	/** 폭발 속에서 흩어지는 조각난 드론 시체. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode")
	TSubclassOf<ATerStrafeDrone> CorpseDroneClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(ClampMin="0"))
	int32 CorpseCount = 8;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(Units="cm/s"))
	float CorpseEjectSpeed = 900.0f;

	/** 폭발 뒤 잔해가 남아 있는 시간. 끝나면 액터가 사라진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(Units="s"))
	float DebrisLifetime = 6.5f;

	/** 잔해 수명의 마지막에 디졸브할 시간. 0이면 즉시 제거한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Death|Dissolve", meta=(Units="s", ClampMin="0"))
	float CorpseDissolveDuration = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Death|Dissolve")
	TObjectPtr<UMaterialInterface> CorpseDissolveMaterial;

	/** 절단면의 붉은 빛이 식는 시간. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(Units="s"))
	float CutFaceCoolTime = 7.0f;

	/** 다 식은 뒤 남는 절단면 밝기 비율. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(ClampMin="0", ClampMax="1"))
	float CutFaceMinHeat = 0.12f;

private:
	friend class UTerGameFeatureAction_PreloadDroneAssets;
	friend class FTerDroneDebrisLightningTest;
	void InitializeDebrisLightning();
	void SpawnDebrisLightning(UStaticMeshComponent* DetachedPiece = nullptr);
	void UpdateDebrisLightning();
	void ClearDebrisLightning();
	UPROPERTY(Transient)
	TArray<FTerDroneDebrisArc> DebrisArcs;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> LightningPieces;
	int32 NextLightningPiece = 0;
	float NextLightningTime = 0.0f;
	float AppliedLightningWidth = -1.0f;
	void BeginCorpseDissolve();
	FTimerHandle CorpseDissolveTimer;
	UPROPERTY(EditAnywhere, Category="Death|Dissolve")
	FTerDroneCorpseDissolve CorpseDissolve;
	friend class FTerDroneCarrierArmorTest;
	friend class FTerDroneCarrierWeakPointTest;
	static constexpr uint8 ArmorHitsToBreak = 5;
	bool PrepareArmorPieces();
	void ShowArmorPieces();
	void SpawnArmorSpark();
	void PopArmorPiece(UStaticMeshComponent* Piece, const FVector& HolePoint);
	TMap<TWeakObjectPtr<UStaticMeshComponent>, uint8> ArmorHitCounts;
	FTimerHandle ArmorPrepareTimer;
	FTimerHandle ArmorSparkTimer;
	bool bArmorVisible = false;
	UStaticMeshComponent* AddPiece(UStaticMesh* Mesh, const FTransform& Relative, UMaterialInterface* HullMaterial);
	void PopPanel(int32 Index);
	void SpawnHoleFX();
	/** 흩어진 조각 하나의 절단면 근처에서 작은 불꽃을 튀긴다. */
	void SpawnDebrisFX();
	void StartDebrisSmoke(UStaticMeshComponent* Piece, const FVector& Location);
	/** 이펙트를 띄우고 EmitTime 뒤 방출을 멈추도록 등록한다(반복 재생 이펙트가 계속 남지 않게). */
	void SpawnBurst(UNiagaraSystem* System, const FVector& Location, const FRotator& Rotation, const FVector& Scale, float EmitTime);
	void StopFinishedBursts();
	void Explode(const FVector& GroundPoint);
	void SetHullPower(float Power) const;
	FVector GetCenter() const;
	USceneComponent* FindOwnerComponent(FName Name) const;

	ETerDroneCarrierDeathPhase Phase = ETerDroneCarrierDeathPhase::None;
	float Elapsed = 0.0f;
	float FallSpeed = 0.0f;
	float NextHoleFXTime = 0.0f;
	float NextFlickerTime = 0.0f;
	float BodyRadius = 0.0f;
	FTransform PivotBase;

	TWeakObjectPtr<USceneComponent> Pivot;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Chunks;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Panels;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Core;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> InteriorMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CutMID;

	/** 표면 LED(헐) 머티리얼 MID들. 떨림 중 깜빡이고 폭발하면 꺼진다. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> HullMIDs;

	TArray<float> PanelPopTimes;
	TArray<bool> PanelPopped;
	/** 터진 패널 자리(피벗 기준 위치·바깥 방향). 스파크·전기 불꽃이 여기서 튄다. */
	TArray<FVector> HoleLocal;

	/** 아직 이번 바퀴에 불꽃이 안 튄 조각 순서(섞어 둔 것). 비면 다시 섞는다. */
	TArray<TWeakObjectPtr<UStaticMeshComponent>> DebrisBag;

	/** 조각마다 첫 발화 지점 하나만 유지한다. 액터 종료 시 풀로 반환한다. */
	TMap<TWeakObjectPtr<UStaticMeshComponent>, TWeakObjectPtr<UNiagaraComponent>> DebrisSmoke;

	/** 띄운 이펙트와 방출을 멈출 시각(Elapsed가 아니라 월드 시간). */
	TArray<TPair<TWeakObjectPtr<UNiagaraComponent>, float>> Bursts;
};
