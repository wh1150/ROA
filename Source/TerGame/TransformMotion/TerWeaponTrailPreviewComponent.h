#pragma once

#include "Components/ActorComponent.h"
#include "TerWeaponTrailPreviewComponent.generated.h"

class ATerPresentationActor;
class UMeshComponent;
class UNiagaraSystem;
class USkeletalMeshComponent;
class UAnimNotifyState;
struct FAnimNotifyEventReference;

#if WITH_EDITOR
struct FTerWeaponTrailPreviewRequest
{
	TWeakObjectPtr<USkeletalMeshComponent> AnimationMesh;
	TWeakObjectPtr<ATerPresentationActor> Weapon;
	TWeakObjectPtr<UAnimNotifyState> NotifyState;
	int32 NotifyInstanceId = INDEX_NONE;
	int32 MontageInstanceId = INDEX_NONE;
};
#endif

/** Owns temporary weapon actors for an animation editor preview, never shared notify state. */
UCLASS(Transient, NotBlueprintable)
class UTerWeaponTrailPreviewComponent : public UActorComponent
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	void BeginPreview(USkeletalMeshComponent* Mesh, const FAnimNotifyEventReference& EventReference,
		TSubclassOf<ATerPresentationActor> WeaponClass, FName AttachSocket, UNiagaraSystem* OverrideSystem);
	void UpdatePreview(USkeletalMeshComponent* Mesh, const UAnimNotifyState* NotifyState,
		const FAnimNotifyEventReference& EventReference, float DeltaSeconds);
	void EndPreview(USkeletalMeshComponent* Mesh, const UAnimNotifyState* NotifyState,
		const FAnimNotifyEventReference& EventReference);
#endif

protected:
	virtual void OnUnregister() override;

private:
#if WITH_EDITOR
	void RestoreHiddenMeshes();
	TArray<FTerWeaponTrailPreviewRequest> Requests;
	TArray<TWeakObjectPtr<UMeshComponent>> HiddenMeshes;
#endif
};
