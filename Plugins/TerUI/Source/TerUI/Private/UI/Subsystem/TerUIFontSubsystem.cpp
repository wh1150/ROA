#include "UI/Subsystem/TerUIFontSubsystem.h"

#include "Containers/Ticker.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Internationalization/Text.h"
#include "Rendering/SlateRenderer.h"
#include "UI/Fonts/TerUIFontPreloadSet.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerUIFontSubsystem)

namespace
{
	constexpr double FontFaceWarmupTimeoutSeconds = 10.0;
}

void UTerUIFontLease::Initialize(
	UTerUIFontSubsystem* InOwner,
	const TArray<TSoftObjectPtr<UTerUIFontPreloadSet>>& InFontSets,
	FTerUIFontLeaseCompleted InCompletion)
{
	Owner = InOwner;
	Completion = MoveTemp(InCompletion);
	State = ETerUIFontLeaseState::LoadingAssets;

	TSet<FSoftObjectPath> UniquePaths;
	for (const TSoftObjectPtr<UTerUIFontPreloadSet>& FontSet : InFontSets)
	{
		const FSoftObjectPath Path = FontSet.ToSoftObjectPath();
		if (!FontSet.IsNull() && !UniquePaths.Contains(Path))
		{
			UniquePaths.Add(Path);
			RequestedFontSets.Add(FontSet);
		}
	}
}

void UTerUIFontLease::StartLoading()
{
	if (RequestedFontSets.IsEmpty())
	{
		State = ETerUIFontLeaseState::Failed;
		Complete(ETerUIFontLoadResult::InvalidRequest);
		return;
	}

	UTerUIFontSubsystem* OwnerSubsystem = Owner.Get();
	UGameInstance* GameInstance = OwnerSubsystem ? OwnerSubsystem->GetGameInstance() : nullptr;
	UTerUIAssetResidencySubsystem* Residency = GameInstance
		? GameInstance->GetSubsystem<UTerUIAssetResidencySubsystem>()
		: nullptr;
	if (!Residency)
	{
		State = ETerUIFontLeaseState::Failed;
		Complete(ETerUIFontLoadResult::AssetLoadFailed);
		return;
	}

	TArray<TSoftObjectPtr<UObject>> Assets;
	Assets.Reserve(RequestedFontSets.Num());
	for (const TSoftObjectPtr<UTerUIFontPreloadSet>& FontSet : RequestedFontSets)
	{
		Assets.Emplace(FontSet.ToSoftObjectPath());
	}
	SetAssetLease = Residency->AcquireAssetsAsync(
		Assets,
		FTerUIAssetLeaseCompletedNative::CreateUObject(
			this, &ThisClass::HandleSetAssetsLoaded));
}

void UTerUIFontLease::HandleSetAssetsLoaded(
	ETerUIAssetLoadResult Result,
	UTerUIAssetLease* Lease)
{
	if (State != ETerUIFontLeaseState::LoadingAssets)
	{
		return;
	}
	if (Result != ETerUIAssetLoadResult::Succeeded || !Lease)
	{
		State = ETerUIFontLeaseState::Failed;
		Complete(Result == ETerUIAssetLoadResult::Cancelled
			? ETerUIFontLoadResult::Cancelled
			: ETerUIFontLoadResult::AssetLoadFailed);
		return;
	}

	TArray<UObject*> LoadedAssets;
	Lease->GetLoadedAssets(LoadedAssets);
	TSet<FSoftObjectPath> UniqueFontPaths;
	TArray<TSoftObjectPtr<UObject>> FontAssets;
	for (UObject* LoadedAsset : LoadedAssets)
	{
		const UTerUIFontPreloadSet* FontSet = Cast<UTerUIFontPreloadSet>(LoadedAsset);
		if (!FontSet)
		{
			State = ETerUIFontLeaseState::Failed;
			Complete(ETerUIFontLoadResult::AssetLoadFailed);
			return;
		}
		for (const FTerUIFontWarmupEntry& Entry : FontSet->GetEntries())
		{
			if (Entry.Font.IsNull() || Entry.TypefaceFontName.IsNone()
				|| Entry.FontSize <= 0.0f || Entry.WarmupText.IsEmpty())
			{
				State = ETerUIFontLeaseState::Failed;
				Complete(ETerUIFontLoadResult::InvalidRequest);
				return;
			}

			FLoadedWarmupEntry& LoadedEntry = LoadedWarmupEntries.AddDefaulted_GetRef();
			LoadedEntry.FontPath = Entry.Font.ToSoftObjectPath();
			LoadedEntry.TypefaceFontName = Entry.TypefaceFontName;
			LoadedEntry.FontSize = Entry.FontSize;
			LoadedEntry.WarmupText = Entry.WarmupText;

			const FSoftObjectPath FontPath = Entry.Font.ToSoftObjectPath();
			if (!UniqueFontPaths.Contains(FontPath))
			{
				UniqueFontPaths.Add(FontPath);
				FontAssets.Emplace(FontPath);
			}
		}
	}

	if (LoadedWarmupEntries.IsEmpty() || FontAssets.IsEmpty())
	{
		State = ETerUIFontLeaseState::Failed;
		Complete(ETerUIFontLoadResult::InvalidRequest);
		return;
	}

	UTerUIFontSubsystem* OwnerSubsystem = Owner.Get();
	UGameInstance* GameInstance = OwnerSubsystem ? OwnerSubsystem->GetGameInstance() : nullptr;
	UTerUIAssetResidencySubsystem* Residency = GameInstance
		? GameInstance->GetSubsystem<UTerUIAssetResidencySubsystem>()
		: nullptr;
	if (!Residency)
	{
		State = ETerUIFontLeaseState::Failed;
		Complete(ETerUIFontLoadResult::AssetLoadFailed);
		return;
	}

	FontAssetLease = Residency->AcquireAssetsAsync(
		FontAssets,
		FTerUIAssetLeaseCompletedNative::CreateUObject(
			this, &ThisClass::HandleFontAssetsLoaded));
}

void UTerUIFontLease::HandleFontAssetsLoaded(
	ETerUIAssetLoadResult Result,
	UTerUIAssetLease* Lease)
{
	if (State != ETerUIFontLeaseState::LoadingAssets)
	{
		return;
	}
	if (Result != ETerUIAssetLoadResult::Succeeded || !Lease)
	{
		State = ETerUIFontLeaseState::Failed;
		Complete(Result == ETerUIAssetLoadResult::Cancelled
			? ETerUIFontLoadResult::Cancelled
			: ETerUIFontLoadResult::AssetLoadFailed);
		return;
	}

	TArray<UObject*> LoadedFonts;
	Lease->GetLoadedAssets(LoadedFonts);
	TMap<FSoftObjectPath, UFont*> FontsByPath;
	for (UObject* LoadedAsset : LoadedFonts)
	{
		if (UFont* Font = Cast<UFont>(LoadedAsset))
		{
			FontsByPath.Add(FSoftObjectPath(Font), Font);
		}
	}
	for (FLoadedWarmupEntry& Entry : LoadedWarmupEntries)
	{
		UFont* const* LoadedFont = FontsByPath.Find(Entry.FontPath);
		Entry.Font = LoadedFont ? *LoadedFont : nullptr;
		if (!Entry.Font.IsValid())
		{
			State = ETerUIFontLeaseState::Failed;
			Complete(ETerUIFontLoadResult::AssetLoadFailed);
			return;
		}
	}

	State = ETerUIFontLeaseState::WarmingFontFaces;
	WarmupStartTimeSeconds = FPlatformTime::Seconds();
	if (UTerUIFontSubsystem* OwnerSubsystem = Owner.Get())
	{
		OwnerSubsystem->QueueFontFaceWarmup(this);
	}
	else
	{
		State = ETerUIFontLeaseState::Failed;
		Complete(ETerUIFontLoadResult::Cancelled);
	}
}

void UTerUIFontLease::PollFontFaceReadiness()
{
	if (State != ETerUIFontLeaseState::WarmingFontFaces)
	{
		return;
	}
	if (FPlatformTime::Seconds() - WarmupStartTimeSeconds >= FontFaceWarmupTimeoutSeconds)
	{
		State = ETerUIFontLeaseState::Failed;
		Complete(ETerUIFontLoadResult::TimedOut);
		return;
	}

	if (!FSlateApplication::IsInitialized())
	{
		State = ETerUIFontLeaseState::Ready;
		Complete(ETerUIFontLoadResult::Succeeded);
		return;
	}

	FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
	if (!Renderer)
	{
		return;
	}
	const TSharedRef<FSlateFontCache> FontCache = Renderer->GetFontCache();
	bool bAnyFontFaceLoading = false;
	for (const FLoadedWarmupEntry& Entry : LoadedWarmupEntries)
	{
		UFont* Font = Entry.Font.Get();
		if (!Font)
		{
			State = ETerUIFontLeaseState::Failed;
			Complete(ETerUIFontLoadResult::FontFaceLoadFailed);
			return;
		}

		const FSlateFontInfo FontInfo(
			Font,
			FMath::Max(1, FMath::RoundToInt(Entry.FontSize)),
			Entry.TypefaceFontName);
		TArray<TWeakPtr<FFreeTypeFace>> LoadingFontFaces;
		const FShapedGlyphSequenceRef ShapedText = FontCache->ShapeBidirectionalText(
			Entry.WarmupText,
			FontInfo,
			1.0f,
			TextBiDi::ComputeBaseDirection(Entry.WarmupText),
			GetDefaultTextShapingMethod(),
			&LoadingFontFaces);
		if (!LoadingFontFaces.IsEmpty())
		{
			bAnyFontFaceLoading = true;
			continue;
		}
		if (ShapedText->GetMeasuredWidth() <= 0)
		{
			State = ETerUIFontLeaseState::Failed;
			Complete(ETerUIFontLoadResult::FontFaceLoadFailed);
			return;
		}
	}

	if (!bAnyFontFaceLoading)
	{
		State = ETerUIFontLeaseState::Ready;
		Complete(ETerUIFontLoadResult::Succeeded);
	}
}

void UTerUIFontLease::Complete(ETerUIFontLoadResult Result)
{
	if (UTerUIFontSubsystem* OwnerSubsystem = Owner.Get())
	{
		OwnerSubsystem->NotifyLeaseLoadFinished(this);
	}
	FTerUIFontLeaseCompleted LocalCompletion = MoveTemp(Completion);
	Completion.Unbind();
	LocalCompletion.ExecuteIfBound(Result, this);
}

void UTerUIFontLease::Release()
{
	ReleaseInternal(true);
}

void UTerUIFontLease::ReleaseInternal(bool bNotifyCancellation)
{
	if (State == ETerUIFontLeaseState::Released)
	{
		return;
	}
	const bool bWasPending = State == ETerUIFontLeaseState::LoadingAssets
		|| State == ETerUIFontLeaseState::WarmingFontFaces;
	State = ETerUIFontLeaseState::Released;
	LoadedWarmupEntries.Reset();
	RequestedFontSets.Reset();
	if (FontAssetLease)
	{
		FontAssetLease->Release();
		FontAssetLease = nullptr;
	}
	if (SetAssetLease)
	{
		SetAssetLease->Release();
		SetAssetLease = nullptr;
	}
	if (UTerUIFontSubsystem* OwnerSubsystem = Owner.Get())
	{
		OwnerSubsystem->NotifyLeaseReleased(this);
	}
	Owner.Reset();

	FTerUIFontLeaseCompleted LocalCompletion = MoveTemp(Completion);
	Completion.Unbind();
	if (bWasPending && bNotifyCancellation)
	{
		LocalCompletion.ExecuteIfBound(ETerUIFontLoadResult::Cancelled, this);
	}
}

void UTerUIFontLease::BeginDestroy()
{
	ReleaseInternal(false);
	Super::BeginDestroy();
}

void UTerUIFontSubsystem::Deinitialize()
{
	if (WarmupTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(WarmupTickerHandle);
		WarmupTickerHandle.Reset();
	}
	const TArray<TWeakObjectPtr<UTerUIFontLease>> LeasesToRelease = ActiveLeases;
	for (const TWeakObjectPtr<UTerUIFontLease>& WeakLease : LeasesToRelease)
	{
		if (UTerUIFontLease* Lease = WeakLease.Get())
		{
			Lease->ReleaseInternal(false);
		}
	}
	PendingWarmupLeases.Reset();
	ActiveLeases.Reset();
	Super::Deinitialize();
}

UTerUIFontLease* UTerUIFontSubsystem::AcquireFontSetsAsync(
	const TArray<TSoftObjectPtr<UTerUIFontPreloadSet>>& FontSets,
	FTerUIFontLeaseCompleted OnComplete)
{
	UTerUIFontLease* Lease = NewObject<UTerUIFontLease>(this);
	ActiveLeases.Add(Lease);
	Lease->Initialize(this, FontSets, MoveTemp(OnComplete));
	Lease->StartLoading();
	return Lease;
}

void UTerUIFontSubsystem::QueueFontFaceWarmup(UTerUIFontLease* Lease)
{
	if (!Lease)
	{
		return;
	}
	PendingWarmupLeases.AddUnique(Lease);
	if (!WarmupTickerHandle.IsValid())
	{
		WarmupTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &ThisClass::TickFontFaceWarmups));
	}
}

void UTerUIFontSubsystem::NotifyLeaseLoadFinished(UTerUIFontLease* Lease)
{
	PendingWarmupLeases.RemoveSingleSwap(Lease);
}

void UTerUIFontSubsystem::NotifyLeaseReleased(UTerUIFontLease* Lease)
{
	PendingWarmupLeases.RemoveSingleSwap(Lease);
	ActiveLeases.RemoveAllSwap([Lease](const TWeakObjectPtr<UTerUIFontLease>& WeakLease)
	{
		return !WeakLease.IsValid() || WeakLease.Get() == Lease;
	});
}

bool UTerUIFontSubsystem::TickFontFaceWarmups(float DeltaTime)
{
	const TArray<TObjectPtr<UTerUIFontLease>> Leases = PendingWarmupLeases;
	for (UTerUIFontLease* Lease : Leases)
	{
		if (Lease)
		{
			Lease->PollFontFaceReadiness();
		}
	}
	if (PendingWarmupLeases.IsEmpty())
	{
		WarmupTickerHandle.Reset();
		return false;
	}
	return true;
}
