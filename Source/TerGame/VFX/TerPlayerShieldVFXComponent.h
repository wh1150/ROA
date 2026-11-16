#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerPlayerShieldVFXComponent.generated.h"

class ACharacter;
class UAbilitySystemComponent;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class UMaterialInterface;
class UCurveFloat;
class UTerCameraModifier_ShieldTransition;
class UTerDamageReceiverComponent;
class USkeletalMeshComponent;
struct FOnAttributeChangeData;
struct FTerGameplayEffectContext;
struct FTerCombatHitData;
struct FTerDamageResolution;

UENUM(BlueprintType)
enum class ETerShieldVisualEvent : uint8
{
	Impact,
	Break,
	Restore
};

/** Event-driven regenerative shield presentation. No persistent visible shell or collision changes. */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerShieldVFXComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPlayerShieldVFXComponent();
	void InitializeWithAbilitySystem(UAbilitySystemComponent* AbilitySystem);
	void UninitializeFromAbilitySystem();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shield VFX")
	FVector CenterOffset = FVector::ZeroVector;
	/** Body overlay mode. Uses the mesh/slots already assigned to this material. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Surface")
	TObjectPtr<UMaterialInterface> SurfaceOverlayMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Surface")
	FName GuardOriginBone = TEXT("hand_r");

	/** Socket or bone on the character mesh that emits the restoration wave. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Surface")
	FName RestoreOriginSocket = TEXT("spine_03");

	/** Guard hits originate from the sword hand, regardless of the supplied location. */
	UFUNCTION(BlueprintCallable, Category="Shield VFX|Preview")
	void PlaySurfaceShieldHit(FVector HitLocation, bool bGuard = false);
	/** Niagara system for chips released from the shielded armor. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Assets")
	TObjectPtr<UNiagaraSystem> ShockwaveSystem;

	// --- 카메라 전환: 생성/파괴 외형은 공통 MI, 시간과 커브는 방향별 BP 설정을 사용한다.
	// --- 소유 플레이어 카메라에 적용할 포스트 프로세스 MI. 비우면 카메라 효과만 생략한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition")
	TObjectPtr<UMaterialInterface> TransitionMaterial;

	// --- 재생 쉴드가 최대치에 도달한 뒤 중앙에서 가장자리까지 채우는 시간(초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Restore",
		meta=(ClampMin="0.001", Units="s"))
	float RestoreTransitionDuration = 0.5f;

	// --- 생성 진행 커브. X=정규화 시간 0~1, Y=진행률 0~1. (0,0)~(1,1)로 작성하며 비우면 선형이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Restore")
	TObjectPtr<UCurveFloat> RestoreProgressCurve;

	// --- 생성 진행 완료 후 왜곡·색상이 사라지는 시간(초). 높을수록 천천히 사라진다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Restore",
		meta=(ClampMin="0.001", Units="s", DisplayName="Restore Fade Out Duration"))
	float TransitionFadeOutDuration = 0.25f;

	// --- 완전 파괴 시 가장자리에서 중앙으로 되감는 시간(초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Break",
		meta=(ClampMin="0.001", Units="s"))
	float BreakTransitionDuration = 0.35f;

	// --- 파괴 진행 커브. X=정규화 시간 0~1, Y=진행률 0~1. (0,0)~(1,1)로 작성하며 비우면 선형이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Break")
	TObjectPtr<UCurveFloat> BreakProgressCurve;

	// --- 파괴 진행 완료 후 왜곡·색상이 사라지는 시간(초). 생성 페이드와 독립적으로 조절한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shield VFX|Transition|Break",
		meta=(ClampMin="0.001", Units="s"))
	float BreakFadeOutDuration = 0.25f;

	/** Manual visual preview only. Gameplay uses actual resolved shield damage and attribute changes. */
	UFUNCTION(BlueprintCallable, Category="Shield VFX|Preview")
	void PreviewShieldEffect(ETerShieldVisualEvent Event, FVector HitDirection,
		ETerAttackType AttackType = ETerAttackType::Weak, FGameplayTag AttackTag = FGameplayTag());
protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void InitializeSurfaceOverlay();
	void UpdateSurfaceShieldGaugeRatio();
	void SetSurfaceOverlayActive(bool bActive);
	void PlaySurfaceShieldContact(FVector HitLocation, bool bGuard, bool bBreak,
		const FVector& AttackDirection = FVector::ZeroVector);
	void SpawnSurfaceBreakChips(const FVector& Origin, const FVector& AttackDirection);
	FVector ResolveHeadShieldImpact(const FHitResult& Hit) const;
	void UpdateSurfaceOrigin(int32 Index);
	void ClearSurfaceContact(int32 Index);
	void PlaySurfaceShieldRestore();
	void InitializeSurfaceRadialOrigin(const ACharacter& Character);
	FVector GetSurfaceRadialOrigin() const;
	void UpdateSurfaceRadialOrigin();
	void ResetSurfaceOverlay();
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SurfaceMaterial;
	struct FSurfaceOverlaySlot
	{
		int32 Index; // INDEX_NONE is the mesh-wide overlay.
		bool bComponentOverride;
		bool bHasAssetDefault;
	};
	struct FSurfaceMesh
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		TArray<FSurfaceOverlaySlot, TInlineAllocator<2>> Slots;
	};
	TArray<FSurfaceMesh> SurfaceMeshes;
	TWeakObjectPtr<USkeletalMeshComponent> SurfaceAnchorMesh;
	struct FSurfaceContact
	{
		FName Bone;
		FVector BoneOffset = FVector::ZeroVector;
		double EndTime = 0.0;
		uint64 Order = 0;
	};
	static constexpr int32 MaxSurfaceContacts = 3;
	FSurfaceContact SurfaceContacts[MaxSurfaceContacts];
	uint64 SurfaceContactOrder = 0;
	int32 SurfaceContactCapacity = 1;
	bool bSurfaceBreaking = false;
	double SurfaceRestoreEndTime = 0.0;
	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMeshComponent> ActiveSurfaceRadialMesh;
	FName ActiveSurfaceRadialSocket;
	float SurfaceRadialRadius = 1.0f;
	bool bSurfaceOverlayActive = false;
	void PlayTransition(ETerShieldVisualEvent Event);
	// --- 카메라 등록 여부는 매 요청 시 재확인한다. 완료된 Modifier의 GC 지연과 구분한다.
	TWeakObjectPtr<UTerCameraModifier_ShieldTransition> TransitionModifier;
	void HandleCombatResolved(const FTerGameplayEffectContext& Context, const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution);
	void HandleArmorChanged(const FOnAttributeChangeData& Change);
	FVector GetShieldCenter() const;
	FVector GetImpactDirection(const FTerGameplayEffectContext& Context, const FTerCombatHitData& Hit) const;
	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	TWeakObjectPtr<UTerDamageReceiverComponent> Receiver;
	FDelegateHandle ArmorChangedHandle;
	FDelegateHandle CombatResolvedHandle;
	bool bAwaitingRestore = false;
};
