#pragma once

#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerCooperativeBitActor.generated.h"

class UNiagaraComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTerHitVFXComponent;
struct FHitResult;

/**
 * One visible cooperative attack bit. The cooperative attack actor moves it every frame and tells it when to show
 * the trail; a Blueprint child sets the mesh, materials and trail effect.
 * The root carries location and rotation only. The animation's bit scale goes to the mesh, never to the trail.
 */
UCLASS(Blueprintable)
class TERGAME_API ATerCooperativeBitActor : public AActor
{
	GENERATED_BODY()

public:
	ATerCooperativeBitActor();

	/** 칼날이 완전히 나타나거나 사라지는 시간입니다. 0이면 다음 업데이트에서 즉시 전환합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Cooperative Attack|Blade", meta=(ClampMin="0.0", Units="s"))
	float BladeTransitionDuration = 0.15f;

	/** 모든 협공 공격이 공유하는 순간 타격 효과와 Effect Tag입니다. Scratch 효과는 사용하지 않습니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack|Hit VFX")
	FTerHitVFXRequest HitVFX;

	/** 바닥·벽 접촉 효과입니다. 로컬 +Z를 표면 법선에 맞춥니다. 비우면 지형 충돌 검사를 하지 않습니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack|Surface Impact")
	FTerHitVFXSettings SurfaceImpactVFX;

	/** 지형 타격 효과를 검사할 오브젝트 유형입니다. 비우면 검사하지 않습니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack|Surface Impact")
	TArray<TEnumAsByte<EObjectTypeQuery>> SurfaceImpactObjectTypes;

	/** Weapon Default 모드에서 사용할 비트의 기본 Attack VFX Profile입니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Hit VFX")
	TObjectPtr<UTerHitVFXComponent> AttackHitVFX;

	/** 비트별 메시입니다. 0 = a, 1 = b, 2 = c. 비어 있거나 항목이 없으면 Mesh 컴포넌트에 지정한 메시를 그대로 씁니다. OnBitInitialized보다 먼저 적용합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack|Bit")
	TArray<TObjectPtr<UStaticMesh>> BitMeshes;

	/** Called once right after spawn. 0 = bit_a, 1 = bit_b, 2 = bit_c. */
	void InitializeBit(int32 InBitIndex);

	/** Places the bit. The transform's scale multiplies the mesh's own scale set in the Blueprint. */
	void ApplyBitTransform(const FTransform& Transform);
	void SetBladeVisible(bool bVisible);
	void UpdateBladeVisibility(float DeltaSeconds);

	/**
	 * Shows or hides the trail. Showing starts a pooled copy of the Trail template attached to the bit; hiding detaches
	 * that copy so its tail fades out where it is (it never follows a teleport) and returns to the Niagara pool by itself.
	 */
	void SetTrailActive(bool bActive);

	void BeginTrailFrame();
	void AddTrailSample(const FTransform& BitTransform, float Age);
	void FlushTrailSamples(bool bClear = false);
	void SampleDisplayedTrail();
	bool CanCheckSurfaceImpact() const;
	FVector GetBladeTipPosition(const FTransform& BitTransform) const;
	void PlaySurfaceImpact(const FHitResult& Hit);

	UFUNCTION(BlueprintPure, Category="Cooperative Attack|Bit")
	int32 GetBitIndex() const { return BitIndex; }

	UFUNCTION(BlueprintPure, Category="Cooperative Attack|Bit")
	bool IsTrailActive() const { return bTrailActive; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 비트 번호가 정해진 직후 호출됩니다. 비트별 머티리얼 등을 여기서 바꿉니다. (0 = a, 1 = b, 2 = c) */
	UFUNCTION(BlueprintImplementableEvent, Category="Cooperative Attack|Bit")
	void OnBitInitialized(int32 Index);

	/** 트레일이 켜지거나 꺼질 때 호출됩니다. 트레일 외의 연출을 맞출 때 씁니다. */
	UFUNCTION(BlueprintImplementableEvent, Category="Cooperative Attack|Bit")
	void OnTrailChanged(bool bActive);

	/** 위치·회전만 받는 루트입니다. 원점이 비트 본(손잡이) 위치입니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Bit")
	TObjectPtr<USceneComponent> BitRoot;

	/** 비트 메시입니다. 손잡이가 원점, 칼끝이 +X가 되도록 메시·상대 위치를 맞춥니다. 여기 스케일에 애니메이션 스케일이 곱해집니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Bit")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** 트레일 원본입니다. 이펙트와 위치·회전·크기를 BP에서 정합니다. 이 컴포넌트 자체는 켜지지 않고, 트레일이 켜질 때마다 같은 에셋·배치로 엔진 풀에서 꺼낸 사본이 붙습니다. 꺼지면 사본은 그 자리에 남아 꼬리가 자연스럽게 사라집니다. 사용자 파라미터(User Parameter) 덮어쓰기는 사본에 복사되지 않으니 이펙트 에셋에서 정합니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Cooperative Attack|Bit")
	TObjectPtr<UNiagaraComponent> Trail;

private:
	FVector BaseMeshScale = FVector::OneVector;
	FVector CurrentBitScale = FVector::OneVector;
	int32 BitIndex = INDEX_NONE;
	bool bTrailActive = false;
	bool bBladeVisible = false;
	float CurrentBladeAmount = 0.0f;
	static const FName BladeAmountParameter;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BladeMaterial;

	bool bTrailAcceptsSamples = false;
	bool bTrailAcceptsSides = false;
	bool bHasTrailSample = false;
	FVector LastTrailBase;
	FVector LastTrailTip;
	TArray<FVector> TrailBaseSamples;
	TArray<FVector> TrailTipSamples;
	TArray<FVector> TrailSideSamples;
	TArray<float> TrailSampleAges;
	/** Ended windows emit their final samples this frame, then deactivate at the next frame's start. */
	TArray<TWeakObjectPtr<UNiagaraComponent>> TrailsToFinish;

	/** Current window's copy. Manual release keeps it reserved until its final sample batch is consumed. */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveTrail;

	void ReleaseActiveTrail();
	FTransform GetMeshWorldTransform(const FTransform& BitTransform) const;
};
