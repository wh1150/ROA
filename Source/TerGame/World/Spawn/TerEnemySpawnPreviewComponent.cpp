#include "World/Spawn/TerEnemySpawnPreviewComponent.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"

#if WITH_EDITOR
#include "Components/CapsuleComponent.h"
#include "Containers/Ticker.h"
#include "CoreGlobals.h"
#include "GameFramework/Character.h"
#include "UObject/Package.h"

namespace TerEnemySpawnPreviewComponentPrivate
{
	void MarkLegacyPreviewPackageDirty(UPackage* Package)
	{
		if (Package->IsDirty() || Package->MarkPackageDirty())
		{
			return;
		}

		// Package loads can suppress MarkPackageDirty during component registration.
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[WeakPackage = TWeakObjectPtr<UPackage>(Package)](float)
			{
				UPackage* LoadedPackage = WeakPackage.Get();
				if (!LoadedPackage || LoadedPackage->IsDirty())
				{
					return false;
				}

				if (UE::GetIsEditorLoadingPackage())
				{
					return true;
				}

				LoadedPackage->MarkPackageDirty();
				return false;
			}));
	}
}
#endif

UTerEnemySpawnPreviewComponent::UTerEnemySpawnPreviewComponent()
{
	bIsEditorOnly = true;
	SetFlags(RF_Transient);

	const FBoolProperty* ChildActorIsTransientProperty =
		FindFProperty<FBoolProperty>(UChildActorComponent::StaticClass(), TEXT("bChildActorIsTransient"));
	if (ensureMsgf(ChildActorIsTransientProperty, TEXT("UChildActorComponent::bChildActorIsTransient was not found.")))
	{
		ChildActorIsTransientProperty->SetPropertyValue_InContainer(this, true);
	}

	PrimaryComponentTick.bCanEverTick = false;
	SetHiddenInGame(true);
#if WITH_EDITOR
	SetIsVisualizationComponent(true);
#endif
}

#if WITH_EDITOR
void UTerEnemySpawnPreviewComponent::OnRegister()
{
	const UWorld* World = GetWorld();
	AActor* LegacyPreview = GetChildActor();
	if (World && World->WorldType == EWorldType::Editor && !IsRunningCommandlet()
		&& IsValid(LegacyPreview) && LegacyPreview->GetWorld() == World
		&& !LegacyPreview->HasAnyFlags(RF_Transient))
	{
		const TWeakObjectPtr<AActor> WeakLegacyPreview = LegacyPreview;
		const TWeakObjectPtr<UPackage> LegacyPackage = LegacyPreview->GetPackage();
		const AActor* Owner = GetOwner();
		const TWeakObjectPtr<UPackage> OwnerPackage = Owner ? Owner->GetPackage() : nullptr;

		DestroyChildActor();
		if (!WeakLegacyPreview.IsValid())
		{
			UPackage* RemovedFromPackage = LegacyPackage.Get();
			if (RemovedFromPackage)
			{
				TerEnemySpawnPreviewComponentPrivate::MarkLegacyPreviewPackageDirty(RemovedFromPackage);
			}

			UPackage* SpawnerPackage = OwnerPackage.Get();
			if (SpawnerPackage && SpawnerPackage != RemovedFromPackage)
			{
				TerEnemySpawnPreviewComponentPrivate::MarkLegacyPreviewPackageDirty(SpawnerPackage);
			}
		}
	}

	Super::OnRegister();
}
#endif

void UTerEnemySpawnPreviewComponent::CreateChildActor(TFunction<void(AActor*)> CustomizerFunc)
{
#if WITH_EDITOR
	const UWorld* World = GetWorld();
	if (!World || (World->WorldType != EWorldType::Editor && World->WorldType != EWorldType::EditorPreview))
	{
		return;
	}

	Super::CreateChildActor([CustomizerFunc](AActor* Actor)
	{
		if (CustomizerFunc) CustomizerFunc(Actor);
		Actor->SetActorEnableCollision(false);
		if (APawn* Pawn = Cast<APawn>(Actor))
		{
			Pawn->AutoPossessAI = EAutoPossessAI::Disabled;
			Pawn->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		}
	});

	ACharacter* PreviewCharacter = Cast<ACharacter>(GetChildActor());
	if (!IsValid(PreviewCharacter))
	{
		return;
	}

	const UCapsuleComponent* Capsule = PreviewCharacter->GetCapsuleComponent();
	if (!IsValid(Capsule))
	{
		return;
	}

	// Match the placement point to the bottom of the constructed, scaled capsule.
	const double VerticalExtent = Capsule->GetScaledCapsuleRadius()
		+ Capsule->GetScaledCapsuleHalfHeight_WithoutHemisphere() * FMath::Abs(Capsule->GetUpVector().Z);
	const double CapsuleBottomZ = Capsule->GetComponentLocation().Z - VerticalExtent;
	const double VerticalOffset = GetComponentLocation().Z - CapsuleBottomZ;

	PreviewCharacter->AddActorWorldOffset(FVector(0.0, 0.0, VerticalOffset), false, nullptr, ETeleportType::TeleportPhysics);
#endif
}
