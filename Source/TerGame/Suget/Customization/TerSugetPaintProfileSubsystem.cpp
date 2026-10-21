#include "Suget/Customization/TerSugetPaintProfileSubsystem.h"

#include "Suget/Customization/TerSugetPaintComponent.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"

bool UTerSugetPaintProfileSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UGameInstance* GameInstance = Cast<UGameInstance>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && GameInstance && !GameInstance->IsDedicatedServerInstance();
}

void UTerSugetPaintProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UGameplayStatics::AsyncLoadGameFromSlot(GetSlotName(), 0,
		FAsyncLoadGameFromSlotDelegate::CreateUObject(this, &ThisClass::HandleLoadCompleted));
}

void UTerSugetPaintProfileSubsystem::Deinitialize()
{
	bShuttingDown = true;
	bReady = false;
	OnReady.Clear();
	CachedProfile = nullptr;
	Super::Deinitialize();
}

void UTerSugetPaintProfileSubsystem::SetCachedProfile(UTerSugetPaintSaveGame* Saved)
{
	const int32 PixelCount = UTerSugetPaintComponent::TextureSize * UTerSugetPaintComponent::TextureSize;
	CachedProfile = nullptr;
	if (!Saved || (Saved->Version != 1 && Saved->Version != 2)
		|| Saved->PositivePixels.Num() != PixelCount || Saved->NegativePixels.Num() != PixelCount) return;
	// Version 1 had no visor layer; an invalid version-2 visor also used a blank layer previously.
	if (Saved->Version == 1 || Saved->VisorPixels.Num() != PixelCount)
		Saved->VisorPixels.Init(FColor(0, 0, 0, 0), PixelCount);
	CachedProfile = Saved;
}

void UTerSugetPaintProfileSubsystem::HandleLoadCompleted(const FString& SlotName, const int32 UserIndex, USaveGame* Loaded)
{
	if (bShuttingDown || bReady) return;
	SetCachedProfile(Cast<UTerSugetPaintSaveGame>(Loaded));
	bReady = true;
	OnReady.Broadcast(CachedProfile.Get());
	OnReady.Clear();
}

void UTerSugetPaintProfileSubsystem::CacheSavedProfile(UTerSugetPaintSaveGame* Saved)
{
	// SavePaint rejects writes while the one initial load is still pending.
	if (bReady && !bShuttingDown) SetCachedProfile(Saved);
}
