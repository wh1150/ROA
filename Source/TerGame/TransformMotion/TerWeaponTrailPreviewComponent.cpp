#include "TransformMotion/TerWeaponTrailPreviewComponent.h"

#if WITH_EDITOR
#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimNotifyQueue.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TransformMotion/TerWeaponTrailComponent.h"

namespace
{
	// A destroyed actor stays reachable through weak pointers until GC, with its components already gone.
	ATerPresentationActor* GetUsableWeapon(const FTerWeaponTrailPreviewRequest& Request)
	{
		ATerPresentationActor* Weapon = Request.Weapon.Get();
		return IsValid(Weapon) && !Weapon->IsActorBeingDestroyed() && Weapon->GetRootComponent() ? Weapon : nullptr;
	}
}

void UTerWeaponTrailPreviewComponent::BeginPreview(USkeletalMeshComponent* Mesh,
	const FAnimNotifyEventReference& EventReference, TSubclassOf<ATerPresentationActor> WeaponClass,
	FName AttachSocket, UNiagaraSystem* OverrideSystem)
{
	const FAnimNotifyEvent* NotifyEvent = EventReference.GetNotify();
	if (!Mesh || !WeaponClass || !NotifyEvent || !Mesh->DoesSocketExist(AttachSocket) ||
		!GetWorld() || GetWorld()->WorldType != EWorldType::EditorPreview)
	{
		return;
	}
	// Requests whose notify never ended (scrub, montage switch) can outlive their weapon.
	Requests.RemoveAll([](const FTerWeaponTrailPreviewRequest& Request) { return !GetUsableWeapon(Request); });
	const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	const int32 MontageInstanceId = Context ? Context->MontageInstanceID : INDEX_NONE;
	if (Requests.ContainsByPredicate([&](const FTerWeaponTrailPreviewRequest& Request)
	{
		return Request.AnimationMesh.Get() == Mesh && Request.NotifyState.Get() == NotifyEvent->NotifyStateClass.Get() &&
			Request.NotifyInstanceId == EventReference.GetNotifyInstanceID() &&
			Request.MontageInstanceId == MontageInstanceId;
	}))
	{
		return;
	}

	ATerPresentationActor* Weapon = nullptr;
	for (const FTerWeaponTrailPreviewRequest& Request : Requests)
	{
		ATerPresentationActor* Existing = GetUsableWeapon(Request);
		if (Existing && Existing->GetClass() == WeaponClass.Get() && Request.AnimationMesh.Get() == Mesh &&
			Existing->GetRootComponent()->GetAttachSocketName() == AttachSocket)
		{
			Weapon = Existing;
			break;
		}
	}
	if (!Weapon)
	{
		FActorSpawnParameters Parameters;
		Parameters.Owner = GetOwner();
		Parameters.ObjectFlags = RF_Transient;
		Parameters.bTemporaryEditorActor = true;
		Parameters.bHideFromSceneOutliner = true;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Weapon = GetWorld()->SpawnActor<ATerPresentationActor>(WeaponClass, Mesh->GetSocketTransform(AttachSocket), Parameters);
		if (!Weapon)
		{
			return;
		}
		Weapon->SetActorEnableCollision(false);
		if (!Weapon->AttachToComponent(Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, AttachSocket))
		{
			Weapon->Destroy();
			return;
		}
	}

	if (!IsValid(Weapon) || Weapon->IsActorBeingDestroyed())
	{
		return;
	}
	UTerWeaponTrailComponent* Trail = Weapon->GetTrailComponent();
	if (!IsValid(Trail) || Trail->IsBeingDestroyed())
	{
		return;
	}
	TArray<USceneComponent*> Children;
	Mesh->GetChildrenComponents(false, Children);
	for (USceneComponent* Child : Children)
	{
		UMeshComponent* PreviewMesh = Cast<UMeshComponent>(Child);
		if (PreviewMesh && PreviewMesh->GetAttachSocketName() == AttachSocket && PreviewMesh->IsVisible())
		{
			HiddenMeshes.AddUnique(PreviewMesh);
			PreviewMesh->SetVisibility(false);
		}
	}
	FTerWeaponTrailPreviewRequest& Request = Requests.AddDefaulted_GetRef();
	Request.AnimationMesh = Mesh;
	Request.Weapon = Weapon;
	Request.NotifyState = NotifyEvent->NotifyStateClass.Get();
	Request.NotifyInstanceId = EventReference.GetNotifyInstanceID();
	Request.MontageInstanceId = MontageInstanceId;
	Trail->BeginNotifyTrail(Mesh, EventReference, OverrideSystem);
}

void UTerWeaponTrailPreviewComponent::UpdatePreview(USkeletalMeshComponent* Mesh, const UAnimNotifyState* NotifyState,
	const FAnimNotifyEventReference& EventReference, const float DeltaSeconds)
{
	// Several requests can share a weapon; each weapon's matching request updates once.
	TArray<ATerPresentationActor*, TInlineAllocator<4>> Updated;
	for (const FTerWeaponTrailPreviewRequest& Request : Requests)
	{
		ATerPresentationActor* Weapon = GetUsableWeapon(Request);
		if (Weapon && Request.AnimationMesh.Get() == Mesh && !Updated.Contains(Weapon))
		{
			Updated.Add(Weapon);
			UTerWeaponTrailComponent* Trail = Weapon->GetTrailComponent();
			if (IsValid(Trail) && !Trail->IsBeingDestroyed())
			{
				Trail->UpdateNotifyTrail(Mesh, NotifyState, EventReference, DeltaSeconds);
			}
		}
	}
}

void UTerWeaponTrailPreviewComponent::EndPreview(USkeletalMeshComponent* Mesh,
	const UAnimNotifyState* NotifyState, const FAnimNotifyEventReference& EventReference)
{
	if (!NotifyState)
	{
		return;
	}
	const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	const int32 MontageInstanceId = Context ? Context->MontageInstanceID : INDEX_NONE;
	TArray<FTerWeaponTrailPreviewRequest, TInlineAllocator<4>> RequestsToEnd;
	for (int32 Index = Requests.Num() - 1; Index >= 0; --Index)
	{
		const FTerWeaponTrailPreviewRequest& Request = Requests[Index];
		if (Request.AnimationMesh.Get() != Mesh || Request.NotifyState.Get() != NotifyState ||
			Request.NotifyInstanceId != EventReference.GetNotifyInstanceID() ||
			Request.MontageInstanceId != MontageInstanceId)
		{
			continue;
		}
		RequestsToEnd.Add(Request);
		Requests.RemoveAtSwap(Index, 1, EAllowShrinking::No);
	}
	for (const FTerWeaponTrailPreviewRequest& Request : RequestsToEnd)
	{
		ATerPresentationActor* Weapon = GetUsableWeapon(Request);
		if (Weapon)
		{
			UTerWeaponTrailComponent* Trail = Weapon->GetTrailComponent();
			if (IsValid(Trail) && !Trail->IsBeingDestroyed())
			{
				Trail->EndNotifyTrail(Mesh, NotifyState, EventReference);
			}
			Weapon = GetUsableWeapon(Request);
			if (Weapon && !Requests.ContainsByPredicate([Weapon](const FTerWeaponTrailPreviewRequest& Other)
			{
				return Other.Weapon.Get() == Weapon;
			}))
			{
				Weapon->Destroy();
			}
		}
	}
	if (Requests.IsEmpty())
	{
		RestoreHiddenMeshes();
	}
}

void UTerWeaponTrailPreviewComponent::RestoreHiddenMeshes()
{
	const TArray<TWeakObjectPtr<UMeshComponent>> MeshesToRestore = MoveTemp(HiddenMeshes);
	for (const TWeakObjectPtr<UMeshComponent>& Mesh : MeshesToRestore)
	{
		if (Mesh.IsValid())
		{
			Mesh->SetVisibility(true);
		}
	}
}
#endif

void UTerWeaponTrailPreviewComponent::OnUnregister()
{
#if WITH_EDITOR
	const TArray<FTerWeaponTrailPreviewRequest> RequestsToDestroy = MoveTemp(Requests);
	for (const FTerWeaponTrailPreviewRequest& Request : RequestsToDestroy)
	{
		if (ATerPresentationActor* Weapon = GetUsableWeapon(Request))
		{
			Weapon->Destroy();
		}
	}
	RestoreHiddenMeshes();
#endif
	Super::OnUnregister();
}
