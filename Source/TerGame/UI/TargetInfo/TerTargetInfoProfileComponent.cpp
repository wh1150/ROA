#include "UI/TargetInfo/TerTargetInfoProfileComponent.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "UI/TargetInfo/TerTargetInfoProfile.h"

void UTerTargetInfoProfileComponent::BeginPlay()
{
	Super::BeginPlay();
	if (Profile.IsValid())
	{
		LoadEffectCurves();
	}
	if (!Profile.IsNull())
	{
		ProfileLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Profile.ToSoftObjectPath(),
			FStreamableDelegate::CreateUObject(this, &ThisClass::LoadEffectCurves));
	}
}

void UTerTargetInfoProfileComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ProfileLoad) ProfileLoad->CancelHandle();
	if (EffectLoad) EffectLoad->CancelHandle();
	ProfileLoad.Reset();
	EffectLoad.Reset();
	bProfileReady = false;
	Super::EndPlay(EndPlayReason);
}

void UTerTargetInfoProfileComponent::LoadEffectCurves()
{
	const UTerTargetInfoProfile* Settings = Profile.Get();
	if (!Settings || EffectLoad || bProfileReady)
	{
		return;
	}

	TArray<FSoftObjectPath> Paths;
	Settings->CollectAssetPaths(Paths, false);
	if (!Paths.IsEmpty())
	{
		EffectLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths),
			FStreamableDelegate::CreateUObject(this, &ThisClass::HandleProfileAssetsLoaded));
	}
	else
	{
		HandleProfileAssetsLoaded();
	}
}

void UTerTargetInfoProfileComponent::HandleProfileAssetsLoaded()
{
	bProfileReady = Profile.IsValid();
}
