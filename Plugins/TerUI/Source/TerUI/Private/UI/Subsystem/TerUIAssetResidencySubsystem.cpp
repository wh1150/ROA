#include "UI/Subsystem/TerUIAssetResidencySubsystem.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

void UTerUIAssetLease::Initialize(
	UTerUIAssetResidencySubsystem* InOwner,
	const TArray<TSoftObjectPtr<UObject>>& InAssets,
	FTerUIAssetLeaseCompletedNative InNativeCompletion,
	FTerUIAssetLeaseCompleted InDynamicCompletion)
{
	Owner = InOwner;
	NativeCompletion = MoveTemp(InNativeCompletion);
	DynamicCompletion = MoveTemp(InDynamicCompletion);
	State = ETerUIAssetLeaseState::Loading;

	TSet<FSoftObjectPath> UniquePaths;
	for (const TSoftObjectPtr<UObject>& Asset : InAssets)
	{
		const FSoftObjectPath AssetPath = Asset.ToSoftObjectPath();
		if (!Asset.IsNull() && !UniquePaths.Contains(AssetPath))
		{
			UniquePaths.Add(AssetPath);
			RequestedAssets.Add(Asset);
		}
	}
}

void UTerUIAssetLease::StartLoading()
{
	if (RequestedAssets.IsEmpty())
	{
		State = ETerUIAssetLeaseState::Failed;
		Complete(ETerUIAssetLoadResult::InvalidRequest);
		return;
	}

	TArray<FSoftObjectPath> Paths;
	Paths.Reserve(RequestedAssets.Num());
	for (const TSoftObjectPtr<UObject>& Asset : RequestedAssets)
	{
		Paths.Add(Asset.ToSoftObjectPath());
	}

	Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		Paths,
		FStreamableDelegate::CreateWeakLambda(this, [this]()
		{
			HandleLoadCompleted();
		}),
		FStreamableManager::DefaultAsyncLoadPriority,
		false,
		true,
		TEXT("TerUIAssetLease"));

	if (!Handle.IsValid())
	{
		State = ETerUIAssetLeaseState::Failed;
		Complete(ETerUIAssetLoadResult::LoadFailed);
		return;
	}

	Handle->StartStalledHandle();
}

void UTerUIAssetLease::HandleLoadCompleted()
{
	if (State != ETerUIAssetLeaseState::Loading)
	{
		return;
	}

	LoadedAssets.Reserve(RequestedAssets.Num());
	for (const TSoftObjectPtr<UObject>& Asset : RequestedAssets)
	{
		UObject* LoadedAsset = Asset.Get();
		if (!LoadedAsset)
		{
			LoadedAssets.Reset();
			State = ETerUIAssetLeaseState::Failed;
			if (Handle.IsValid())
			{
				Handle->ReleaseHandle();
				Handle.Reset();
			}
			Complete(ETerUIAssetLoadResult::LoadFailed);
			return;
		}

		LoadedAssets.Add(LoadedAsset);
	}

	State = ETerUIAssetLeaseState::Ready;
	Complete(ETerUIAssetLoadResult::Succeeded);
}

void UTerUIAssetLease::Complete(ETerUIAssetLoadResult Result)
{
	if (UTerUIAssetResidencySubsystem* OwnerSubsystem = Owner.Get())
	{
		OwnerSubsystem->NotifyLeaseLoadFinished(this);
	}

	FTerUIAssetLeaseCompletedNative LocalNativeCompletion = MoveTemp(NativeCompletion);
	FTerUIAssetLeaseCompleted LocalDynamicCompletion = MoveTemp(DynamicCompletion);
	NativeCompletion.Unbind();
	DynamicCompletion.Unbind();

	LocalNativeCompletion.ExecuteIfBound(Result, this);
	LocalDynamicCompletion.ExecuteIfBound(Result, this);
}

void UTerUIAssetLease::Release()
{
	ReleaseInternal(true);
}

void UTerUIAssetLease::ReleaseInternal(bool bNotifyCancellation)
{
	if (State == ETerUIAssetLeaseState::Released)
	{
		return;
	}

	const bool bWasLoading = State == ETerUIAssetLeaseState::Loading;
	State = ETerUIAssetLeaseState::Released;
	LoadedAssets.Reset();
	RequestedAssets.Reset();

	if (Handle.IsValid())
	{
		if (bWasLoading)
		{
			Handle->CancelHandle();
		}
		else
		{
			Handle->ReleaseHandle();
		}
		Handle.Reset();
	}

	if (UTerUIAssetResidencySubsystem* OwnerSubsystem = Owner.Get())
	{
		OwnerSubsystem->NotifyLeaseReleased(this);
	}
	Owner.Reset();

	if (bWasLoading && bNotifyCancellation)
	{
		FTerUIAssetLeaseCompletedNative LocalNativeCompletion = MoveTemp(NativeCompletion);
		FTerUIAssetLeaseCompleted LocalDynamicCompletion = MoveTemp(DynamicCompletion);
		NativeCompletion.Unbind();
		DynamicCompletion.Unbind();
		LocalNativeCompletion.ExecuteIfBound(ETerUIAssetLoadResult::Cancelled, this);
		LocalDynamicCompletion.ExecuteIfBound(ETerUIAssetLoadResult::Cancelled, this);
	}
	else
	{
		NativeCompletion.Unbind();
		DynamicCompletion.Unbind();
	}
}

void UTerUIAssetLease::GetLoadedAssets(TArray<UObject*>& OutAssets) const
{
	OutAssets.Reset(LoadedAssets.Num());
	for (UObject* Asset : LoadedAssets)
	{
		OutAssets.Add(Asset);
	}
}

void UTerUIAssetLease::BeginDestroy()
{
	ReleaseInternal(false);
	Super::BeginDestroy();
}

void UTerUIAssetResidencySubsystem::Deinitialize()
{
	const TArray<TWeakObjectPtr<UTerUIAssetLease>> LeasesToRelease = ActiveLeases;
	for (const TWeakObjectPtr<UTerUIAssetLease>& WeakLease : LeasesToRelease)
	{
		if (UTerUIAssetLease* Lease = WeakLease.Get())
		{
			Lease->ReleaseInternal(false);
		}
	}

	PendingLeases.Reset();
	ActiveLeases.Reset();
	Super::Deinitialize();
}

UTerUIAssetLease* UTerUIAssetResidencySubsystem::AcquireAssetsAsync(
	const TArray<TSoftObjectPtr<UObject>>& Assets,
	FTerUIAssetLeaseCompletedNative OnComplete)
{
	return CreateLease(
		Assets,
		MoveTemp(OnComplete),
		FTerUIAssetLeaseCompleted());
}

UTerUIAssetLease* UTerUIAssetResidencySubsystem::K2_AcquireAssetsAsync(
	const TArray<TSoftObjectPtr<UObject>>& Assets,
	FTerUIAssetLeaseCompleted OnComplete)
{
	return CreateLease(
		Assets,
		FTerUIAssetLeaseCompletedNative(),
		MoveTemp(OnComplete));
}

UTerUIAssetLease* UTerUIAssetResidencySubsystem::CreateLease(
	const TArray<TSoftObjectPtr<UObject>>& Assets,
	FTerUIAssetLeaseCompletedNative NativeCompletion,
	FTerUIAssetLeaseCompleted DynamicCompletion)
{
	UTerUIAssetLease* Lease = NewObject<UTerUIAssetLease>(this);
	PendingLeases.Add(Lease);
	ActiveLeases.Add(Lease);
	Lease->Initialize(this, Assets, MoveTemp(NativeCompletion), MoveTemp(DynamicCompletion));
	Lease->StartLoading();
	return Lease;
}

void UTerUIAssetResidencySubsystem::NotifyLeaseLoadFinished(UTerUIAssetLease* Lease)
{
	PendingLeases.RemoveSingleSwap(Lease);
}

void UTerUIAssetResidencySubsystem::NotifyLeaseReleased(UTerUIAssetLease* Lease)
{
	PendingLeases.RemoveSingleSwap(Lease);
	ActiveLeases.RemoveAllSwap([Lease](const TWeakObjectPtr<UTerUIAssetLease>& WeakLease)
	{
		return !WeakLease.IsValid() || WeakLease.Get() == Lease;
	});
}
