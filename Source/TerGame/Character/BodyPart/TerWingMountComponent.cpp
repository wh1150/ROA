#include "Character/BodyPart/TerWingMountComponent.h"

#include "Character/BodyPart/TerBodyPartComponent.h"
#include "Character/BodyPart/TerWingActor.h"
#include "Character/BodyPart/TerWingSeatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerWeaponPresentationComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerWingMount, Log, All);

UTerWingMountComponent::UTerWingMountComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

USceneComponent* UTerWingMountComponent::FindAnchor(const AActor* Owner, const FName AnchorName)
{
	const UTerWingMountComponent* Mount = Owner ? Owner->FindComponentByClass<UTerWingMountComponent>() : nullptr;
	return Mount ? Mount->GetAnchor(AnchorName) : nullptr;
}

USceneComponent* UTerWingMountComponent::GetAnchor(const FName AnchorName) const
{
	for (USceneComponent* Anchor : Anchors)
	{
		const UTerWingSeatComponent* Seat = Cast<UTerWingSeatComponent>(Anchor);
		if (IsValid(Seat) && Seat->AnchorName == AnchorName)
		{
			return Anchor;
		}
	}
	return nullptr;
}

ETerWingWeaponStowMode UTerWingMountComponent::GetWeaponStowMode(const AActor* Owner)
{
	const UTerWingMountComponent* Mount = Owner ? Owner->FindComponentByClass<UTerWingMountComponent>() : nullptr;
	const USkeletalMeshComponent* Wing = Mount ? Mount->FindWing() : nullptr;
	const ATerWingActor* WingActor = Wing ? Cast<ATerWingActor>(Wing->GetOwner()) : nullptr;
	return WingActor ? WingActor->WeaponStowMode : ETerWingWeaponStowMode::WingMount;
}

USkeletalMeshComponent* UTerWingMountComponent::FindWing() const
{
	const AActor* Owner = GetOwner();
	const UTerBodyPartComponent* Parts = Owner ? Owner->FindComponentByClass<UTerBodyPartComponent>() : nullptr;
	USkeletalMeshComponent* Wing = Parts ? Parts->GetPartComponent(PartSlot) : nullptr;
	return Wing && Wing->GetSkeletalMeshAsset() ? Wing : nullptr;
}

void UTerWingMountComponent::BuildAnchors(USkeletalMeshComponent* Wing)
{
	WingMesh = Wing;
	TArray<UTerWingSeatComponent*> Seats;
	if (const AActor* WingActor = Wing->GetOwner(); WingActor && WingActor != GetOwner())
	{
		WingActor->GetComponents(Seats);
	}
	if (Seats.IsEmpty())
	{
		if (GetWeaponStowMode(GetOwner()) == ETerWingWeaponStowMode::WingMount)
		{
			UE_LOG(LogTerWingMount, Warning, TEXT("%s: the wing %s has no UTerWingSeatComponent: weapons stay floating"),
				*GetNameSafe(GetOwner()), *GetNameSafe(Wing->GetOwner()));
		}
		NotifyPresentation();
		return;
	}
	for (UTerWingSeatComponent* Seat : Seats)
	{
		Anchors.Add(Seat);
	}
	AddTickPrerequisiteComponent(Wing);
	UE_LOG(LogTerWingMount, Log, TEXT("%s: %d wing seats from %s"), *GetNameSafe(GetOwner()), Anchors.Num(), *GetNameSafe(Wing->GetOwner()));
	NotifyPresentation();
}

void UTerWingMountComponent::DestroyAnchors(const bool bNotify)
{
	if (USkeletalMeshComponent* Wing = WingMesh.Get())
	{
		RemoveTickPrerequisiteComponent(Wing);
	}
	WingMesh.Reset();
	// forget the seats first and tell the presentation: the weapons move back to floating (the seats belong to the wing actor)
	Anchors.Reset();
	if (bNotify)
	{
		NotifyPresentation();
	}
}

void UTerWingMountComponent::NotifyPresentation() const
{
	if (const AActor* Owner = GetOwner())
	{
		if (UTerWeaponPresentationComponent* Weapons = Owner->FindComponentByClass<UTerWeaponPresentationComponent>())
		{
			Weapons->RefreshStowedTargets();
		}
	}
}

void UTerWingMountComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	// the wing part loads async and is destroyed on swap (no event): check every tick
	USkeletalMeshComponent* Wing = FindWing();
	if (WingMesh.IsStale() || (WingMesh.IsValid() && WingMesh.Get() != Wing))
	{
		DestroyAnchors();
	}
	if (Wing && WingMesh.Get() != Wing)
	{
		BuildAnchors(Wing);
	}
	if (bDrawDebug)
	{
		for (const USceneComponent* Anchor : Anchors)
		{
			if (IsValid(Anchor))
			{
				const FVector A = Anchor->GetComponentLocation();
				DrawDebugLine(GetWorld(), A, A + Anchor->GetComponentQuat().GetAxisY() * 60.0 * Anchor->GetComponentScale().Y, FColor::Cyan, false, -1.f, 0, 0.6f);
				DrawDebugLine(GetWorld(), A, A + Anchor->GetComponentQuat().GetAxisX() * 10.0, FColor::Red, false, -1.f, 0, 0.6f);
			}
		}
	}
}

void UTerWingMountComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyAnchors(false);
	Super::EndPlay(EndPlayReason);
}
