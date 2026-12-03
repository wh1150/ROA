#include "Sound/TerAmbientManager.h"

#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/TerAmbientVolume.h"

ATerAmbientManager::ATerAmbientManager()
{
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITOR
	SetIsSpatiallyLoaded(false);
#endif
}

void ATerAmbientManager::BeginPlay()
{
	Super::BeginPlay();
	FGameModeEvents::OnGameModePostLoginEvent().AddUObject(this, &ThisClass::OnPlayerLogin);
	SetListenerController(UGameplayStatics::GetPlayerController(this, 0));
}

void ATerAmbientManager::EndPlay(const EEndPlayReason::Type Reason)
{
	bShuttingDown = true;
	FGameModeEvents::OnGameModePostLoginEvent().RemoveAll(this);
	SetListenerController(nullptr);
	for (ATerAmbientVolume* Volume : RegisteredVolumes)
	{
		if (IsValid(Volume))
		{
			Volume->StopPlayback();
		}
	}
	RegisteredVolumes.Reset();
	NearbyVolumes.Reset();
	Super::EndPlay(Reason);
}

void ATerAmbientManager::OnPlayerLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	if (!ListenerController.IsValid() && GameMode->GetWorld() == GetWorld() && NewPlayer->IsLocalController())
	{
		SetListenerController(NewPlayer);
	}
}

void ATerAmbientManager::SetListenerController(APlayerController* Controller)
{
	if (APlayerController* Previous = ListenerController.Get())
	{
		Previous->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::OnListenerPawnChanged);
	}
	ListenerController = Controller;
	if (Controller)
	{
		Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::OnListenerPawnChanged);
	}
	OnListenerPawnChanged(ListenerPawn.Get(), Controller ? Controller->GetPawn() : nullptr);
}

void ATerAmbientManager::OnListenerPawnChanged(APawn*, APawn* NewPawn)
{
	ListenerPawn = NewPawn;
	if (bShuttingDown)
	{
		return;
	}
	NearbyVolumes.Reset();
	if (NewPawn)
	{
		for (ATerAmbientVolume* Volume : RegisteredVolumes)
		{
			if (IsValid(Volume) && Volume->ContainsListener(*NewPawn))
			{
				NearbyVolumes.Add(Volume);
			}
		}
	}
	UpdatePlayback();
}

void ATerAmbientManager::RegisterVolume(ATerAmbientVolume& Volume)
{
	const FTerAmbientSoundGroup* Group = SoundGroups.Find(Volume.SoundGroup);
	if (bShuttingDown || !Group || !Group->Sound || RegisteredVolumes.Contains(&Volume))
	{
		return;
	}
	Volume.ConfigureSound(*Group);
	RegisteredVolumes.Add(&Volume);
	if (APawn* Pawn = ListenerPawn.Get())
	{
		OnVolumeOverlapChanged(Volume, Pawn);
	}
}

void ATerAmbientManager::UnregisterVolume(ATerAmbientVolume& Volume)
{
	RegisteredVolumes.Remove(&Volume);
	if (NearbyVolumes.Remove(&Volume) > 0 && !bShuttingDown)
	{
		UpdatePlayback();
	}
}

void ATerAmbientManager::OnVolumeOverlapChanged(ATerAmbientVolume& Volume, const AActor* OtherActor)
{
	APawn* Pawn = ListenerPawn.Get();
	if (bShuttingDown || !Pawn || OtherActor != Pawn || !RegisteredVolumes.Contains(&Volume))
	{
		return;
	}
	const bool bInRange = Volume.ContainsListener(*Pawn);
	if (bInRange != NearbyVolumes.Contains(&Volume))
	{
		if (bInRange)
		{
			NearbyVolumes.Add(&Volume);
		}
		else
		{
			NearbyVolumes.Remove(&Volume);
		}
		UpdatePlayback();
	}
}

void ATerAmbientManager::UpdatePlayback()
{
	TArray<ATerAmbientVolume*, TInlineAllocator<16>> Candidates;
	for (ATerAmbientVolume* Volume : NearbyVolumes)
	{
		if (IsValid(Volume) && SoundGroups.Contains(Volume->SoundGroup))
		{
			Candidates.Add(Volume);
		}
	}
	const APawn* Pawn = ListenerPawn.Get();
	const FVector ListenerLocation = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
	Candidates.Sort([this, &ListenerLocation](const ATerAmbientVolume& A, const ATerAmbientVolume& B)
	{
		const int32 PriorityA = SoundGroups.FindChecked(A.SoundGroup).Priority;
		const int32 PriorityB = SoundGroups.FindChecked(B.SoundGroup).Priority;
		if (PriorityA != PriorityB)
		{
			return PriorityA > PriorityB;
		}
		const double DistanceA = FVector::DistSquared(A.GetActorLocation(), ListenerLocation);
		const double DistanceB = FVector::DistSquared(B.GetActorLocation(), ListenerLocation);
		return DistanceA == DistanceB ? A.GetUniqueID() < B.GetUniqueID() : DistanceA < DistanceB;
	});
	Candidates.SetNum(FMath::Min(Candidates.Num(), FMath::Max(1, MaxConcurrentVolumes)), EAllowShrinking::No);
	for (ATerAmbientVolume* Volume : RegisteredVolumes)
	{
		if (IsValid(Volume))
		{
			Volume->SetPlaybackRequested(Candidates.Contains(Volume));
		}
	}
}
