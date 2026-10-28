#include "Sound/TerSoundCatalogComponent.h"

#include "Engine/World.h"
#include "Sound/TerSoundCatalog.h"
#include "Sound/TerSoundSubsystem.h"

UTerSoundCatalogComponent::UTerSoundCatalogComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerSoundCatalogComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!Catalog || !GetWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer) return;

	if (UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(this);
		Subsystem && Subsystem->RegisterCatalog(Catalog))
	{
		RegisteredSubsystem = Subsystem;
		RegisteredCatalog = Catalog;
	}
}

void UTerSoundCatalogComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Release the exact successful registration, even if the editable Catalog changed later.
	if (UTerSoundSubsystem* Subsystem = RegisteredSubsystem.Get())
	{
		Subsystem->UnregisterCatalog(RegisteredCatalog.Get());
	}
	RegisteredCatalog.Reset();
	RegisteredSubsystem.Reset();
	Super::EndPlay(EndPlayReason);
}

