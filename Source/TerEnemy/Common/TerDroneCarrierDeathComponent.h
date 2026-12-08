#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Common/TerDroneCorpseDissolve.h"
#include "TerDroneCarrierDeathComponent.generated.h"

class ATerItemPickupActor;
class ATerStrafeDrone;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UTerArmorVFXEffects;
class USoundBase;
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

/** 떨어지는 잔해 하나. 바닥에 닿으면 물리를 멈추고 진행 방향으로 짧게 파고든다. */
struct FTerDroneDebrisFall
{
	TWeakObjectPtr<UStaticMeshComponent> Piece;
	FVector LastVelocity = FVector::ZeroVector;
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
	float EmbedStart = 0.0f;
	/** 박히기 전에 바닥에서 튀어 오를 남은 횟수(동력 코어). */
	uint8 BouncesLeft = 0;
	/** 방금 튄 직후의 같은 접촉을 다시 착지로 읽지 않는다. */
	float IgnoreHitsUntil = 0.0f;
	bool bEmbedded = false;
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

UENUM()
enum class ETerDroneCarrierDropPiece : uint8
{
	None,
	PowerCore,
	ShellChunk,
	ArmorPanel,
	InnerShell,
	FloorPiece,
	CeilingPiece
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
	/** 발로 차 날린 드론이 장갑에 직접 맞았다: 맞은 자리의 장갑을 한 번에 떼어낸다(구체 HP에는 영향 없음). */
	void BreakArmorAt(const FVector& ImpactPoint, const FVector& HitDirection);
	/** 남아 있는 장갑과 코어 중 진행선에 먼저 닿는 표면. 열린 장갑 안쪽에서만 코어 명중을 허용한다. */
	bool TraceThrownDroneImpact(const FVector& Start, const FVector& End, FHitResult& OutHit, bool& bOutCoreHit) const;
	/** 장갑 조각 바깥면의 상태 LED MID(조각 메시 Hull 머티리얼마다 하나). 소유 액터가 본체 LED와 같이 상태를 넣는다. */
	const TArray<TObjectPtr<UMaterialInstanceDynamic>>& GetPieceHullMaterials() const { return PieceHullMIDs; }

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

	/**
	 * 외부 장갑(껍데기 조각·장갑 패널) 아래의 내부 장갑 조각. 미니건·발차기로는 떨어지지 않아, 외부 장갑이 벗겨진 자리에
	 * 기계 표면이 드러나고 남은 외부 장갑이 허공에 떠 보이지 않는다. 구체가 터질 때 남은 외부 장갑과 함께 깨진다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TArray<TObjectPtr<UStaticMesh>> InnerShellMeshes;

	/** 장갑 아래 드러나는 내부 기계 코어(구). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TObjectPtr<UStaticMesh> CoreMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TObjectPtr<UMaterialInterface> CoreMaterial;

	/** 본체 대비 코어 크기. 껍데기 안쪽 면 바로 아래에 오게 둔다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	float CoreScale = 0.92f;

	/**
	 * 구체 안쪽 방의 평평한 바닥·천장을 조각낸 파편들(본체와 같은 로컬 좌표, 모으면 온전한 판이 된다).
	 * 바닥이 있으면 코어 구는 그리지 않고 명중 판정용으로만 남아, 장갑 구멍과 폭발 뒤로 방 안이 보인다.
	 * 폭발하면 껍데기와 함께 부서져 흩어진다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TArray<TObjectPtr<UStaticMesh>> FloorPieceMeshes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TArray<TObjectPtr<UStaticMesh>> CeilingPieceMeshes;

	/** 바닥 가운데에 서 있는 동력 코어(본체 로컬 좌표). 폭발하면 옆으로 구르며 튀어 올랐다 한 번 튕기고 잔해 사이에 박힌다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Mesh")
	TObjectPtr<UStaticMesh> PowerCoreMesh;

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

	/** 탑승 미니건 한 발이 장갑에 맞을 때 하나를 무작위로(동시 재생 수는 사운드의 Concurrency로 제한). */
	UPROPERTY(EditDefaultsOnly, Category="Death|Sound")
	TArray<TObjectPtr<USoundBase>> MinigunHitSounds;

	/** 장갑 조각이 떨어져 나갈 때(미니건 파괴·사망 중 순차 파열 모두). */
	UPROPERTY(EditDefaultsOnly, Category="Death|Sound")
	TObjectPtr<USoundBase> ArmorBreakSound;

	/** 사망 연출의 떨림이 시작될 때. */
	UPROPERTY(EditDefaultsOnly, Category="Death|Sound")
	TObjectPtr<USoundBase> MalfunctionSound;

	/** 바닥에서 마지막으로 터질 때. */
	UPROPERTY(EditDefaultsOnly, Category="Death|Sound")
	TObjectPtr<USoundBase> FinalExplosionSound;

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

	/** 폭발 때 동력 코어가 튀어 오르는 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(Units="cm/s"))
	float PowerCorePopSpeed = 450.0f;

	/** 폭발 때 동력 코어가 옆으로 넘어가며 도는(roll) 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(Units="deg/s"))
	float PowerCoreRollSpeed = 60.0f;

	/** 동력 코어가 처음 바닥에 닿을 때 튀어 오르는 정도(낙하 속도 대비). 한 번 튄 뒤에는 다른 잔해처럼 박힌다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(ClampMin="0", ClampMax="1"))
	float PowerCoreBounce = 0.5f;

	// --------- 잔해 착지(수백 kg짜리 조각이 바닥에 박힌다) ---------
	/** 날아가는 잔해에 적용할 중력 배율. 1보다 크면 더 빨리, 묵직하게 떨어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(ClampMin="1"))
	float DebrisGravityScale = 1.8f;

	/** 착지 속도 1 cm/s당 바닥에 파고드는 깊이. 조각 크기의 35%를 넘지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(ClampMin="0"))
	float DebrisEmbedDepthPerSpeed = 0.03f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(Units="cm", ClampMin="0"))
	float DebrisEmbedDepthMin = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(Units="cm", ClampMin="0"))
	float DebrisEmbedDepthMax = 40.0f;

	/** 바닥에 파고드는 데 걸리는 시간. 짧을수록 쿵 하고 박힌다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(Units="s", ClampMin="0"))
	float DebrisEmbedTime = 0.07f;

	/** 접촉면 법선의 수직 성분이 이 값 이상이어야 바닥으로 보고 박는다(벽에 닿으면 계속 날아간다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(ClampMin="0", ClampMax="1"))
	float DebrisGroundNormalZ = 0.55f;

	/** 잔해가 바닥에 박힐 때의 먼지 폭발. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact")
	TObjectPtr<UNiagaraSystem> DebrisImpactDustFX;

	/** 먼지 크기. 큰 조각일수록 더 커진다(조각 크기 비례 0.5~1.8배). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(ClampMin="0"))
	float DebrisImpactDustScale = 1.0f;

	/** 이보다 빠르게 떨어진 조각만 먼지를 일으킨다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(Units="cm/s", ClampMin="0"))
	float DebrisImpactDustMinSpeed = 350.0f;

	/** 동시에 재생할 먼지 폭발 최대 수. 더 필요하면 가장 먼저 재생한 먼지를 끄고 새 먼지를 재생한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(ClampMin="0"))
	int32 DebrisImpactDustBudget = 24;

	/** 이 거리 안에서 방금(DebrisImpactDustMergeTime 이내) 먼지가 일었다면 새로 일으키지 않는다.
	 * 뭉쳐 떨어진 조각들이 한 먼지를 함께 써서 겹쳐 보이지 않고, 한도가 한곳에 몰리지 않고 착지 지점 전체에 퍼진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(Units="cm", ClampMin="0"))
	float DebrisImpactDustMergeRadius = 160.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Impact", meta=(Units="s", ClampMin="0"))
	float DebrisImpactDustMergeTime = 0.5f;

	/** 폭발 속에서 흩어지는 조각난 드론 시체. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode")
	TSubclassOf<ATerStrafeDrone> CorpseDroneClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(ClampMin="0"))
	int32 CorpseCount = 8;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Death|Explode", meta=(Units="cm/s"))
	float CorpseEjectSpeed = 900.0f;

	/** 폭발 뒤 일반 잔해가 남아 있는 시간. 드랍 부착 조각은 더 오래 남을 수 있다. */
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
	UPROPERTY(EditAnywhere, Category="Death|Drop")
	ETerDroneCarrierDropPiece DropPiece = ETerDroneCarrierDropPiece::None;

	UPROPERTY(EditAnywhere, Category="Death|Drop", meta=(ClampMin="0"))
	int32 DropPieceIndex = 0;

	UPROPERTY(EditAnywhere, Category="Death|Drop")
	FName DropAttachSocket;

	UPROPERTY(EditAnywhere, Category="Death|Drop", meta=(ClampMin="0", Units="s"))
	float MaxDropHoldTime = 0.0f;

	UStaticMeshComponent* FindDropAnchor() const;
	void ClearDropHold();
	void EndDropHold();
	void ScheduleCorpseCleanup();
	void FinishCorpseCleanup();
	void ClearDebrisSmoke();

	UFUNCTION()
	void HandleDropDestroyed(AActor* Actor);

	void HandleDropCollected(ATerItemPickupActor* Pickup);

	TWeakObjectPtr<ATerItemPickupActor> HeldDrop;
	TWeakObjectPtr<UStaticMeshComponent> DropAnchor;
	FDelegateHandle DropCollectedHandle;
	FTimerHandle DropHoldTimer;
	double ExplosionTime = 0.0;
	double CorpseDissolveStartTime = 0.0;
	double DropDissolveStartTime = 0.0;
	float CorpseDissolveLeadIn = 0.0f;
	bool bCorpseCleanupStarted = false;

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
	FTimerHandle CorpseCleanupTimer;
	UPROPERTY(EditAnywhere, Category="Death|Dissolve")
	FTerDroneCorpseDissolve CorpseDissolve;
	UPROPERTY(Transient)
	FTerDroneCorpseDissolve DropDissolve;
	friend class FTerDroneCarrierArmorTest;
	friend class FTerDroneCarrierWeakPointTest;
	friend class FTerDroneRideFinisherTest;
	// The carrier prepares pieces in BeginPlay so their LED MIDs join its status MIDs before the first status update.
	friend class ATerDroneCarrierSphere;
	static constexpr uint8 ArmorHitsToBreak = 5;
	bool PrepareArmorPieces();
	void ShowArmorPieces();
	void SpawnArmorSpark();
	void PopArmorPiece(UStaticMeshComponent* Piece, const FVector& HolePoint);
	TMap<TWeakObjectPtr<UStaticMeshComponent>, uint8> ArmorHitCounts;
	FTimerHandle ArmorPrepareTimer;
	FTimerHandle ArmorSparkTimer;
	bool bArmorVisible = false;
	/** bArmorHull이면 Interior·Cut 외의 슬롯을 그 슬롯 머티리얼의 공유 LED MID로 바꾼다(LED 파라미터가 없으면 에셋 그대로). */
	UStaticMeshComponent* AddPiece(UStaticMesh* Mesh, const FTransform& Relative, bool bArmorHull);
	UMaterialInterface* FindOrCreatePieceHullMaterial(UMaterialInterface* Source);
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
	/** 떨어져 나간 조각인가(날아가는 중이거나 이미 바닥에 박힘). */
	bool IsReleased(const UStaticMeshComponent* Piece) const;
	/** 맞은 표면의 장갑 조각에 명중 수를 더하고, ArmorHitsToBreak에 이르면 떼어낸다. */
	void ApplyArmorHits(const FVector& ImpactPoint, const FVector& ShotDirection, uint8 Hits);
	/** 조각을 날리고 바닥 착지를 감시한다. */
	void LaunchDebris(UStaticMeshComponent* Piece, const FVector& LinearVelocity, const FVector& AngularDegrees, uint8 Bounces = 0);
	void UpdateFallingDebris();
	UFUNCTION()
	void HandleDebrisHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	/** 착지 지점에 흙먼지를 일으킨다(가까운 곳에서 방금 일었으면 생략, 한도를 넘으면 가장 오래된 먼지를 끈다). */
	void SpawnImpactDust(const FVector& At, float PieceRadius, float Speed);
	TArray<FTerDroneDebrisFall> FallingDebris;
	TSet<TWeakObjectPtr<UStaticMeshComponent>> LandedDebris;
	/** 재생 중인 먼지(재생한 순서). 한도를 넘으면 앞에서부터 끈다. */
	TArray<TWeakObjectPtr<UNiagaraComponent>> ActiveDust;
	/** 최근 먼지 폭발 위치와 시각(가까운 착지끼리 먼지를 함께 쓰기 위해). */
	TArray<TPair<FVector, float>> RecentDust;
	/** 사망 연출이 직접 다루는 조각(껍데기·장갑·코어·방 바닥/천장/동력 코어)인가. */
	bool IsDeathPiece(const UPrimitiveComponent* Component) const;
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

	/** 내부 장갑. 명중 판정(미니건·던진 드론)에는 쓰지 않고 폭발 때만 날아간다. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> InnerChunks;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Core;

	/** 안쪽 방의 바닥·천장 파편. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> DeckPieces;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> PowerCore;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> InteriorMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CutMID;

	/** 표면 LED(헐) 머티리얼 MID들. 떨림 중 깜빡이고 폭발하면 꺼진다. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> HullMIDs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PieceHullMIDs;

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

	/** 떨림 시작에 튼 오작동음. 바닥에서 터지는 순간 끈다. */
	TWeakObjectPtr<UAudioComponent> MalfunctionVoice;
};
