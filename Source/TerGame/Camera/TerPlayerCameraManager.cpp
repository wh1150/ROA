#include "Camera/TerPlayerCameraManager.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/TerCameraSettings.h"
#include "Camera/TerCameraTags.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "GameModes/TerExperienceManagerComponent.h"

ATerPlayerCameraManager::ATerPlayerCameraManager(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultFOV = TER_CAMERA_DEFAULT_FOV;
	ViewPitchMin = TER_CAMERA_DEFAULT_PITCH_MIN;
	ViewPitchMax = TER_CAMERA_DEFAULT_PITCH_MAX;
}

FTerScreenEffectHandle ATerPlayerCameraManager::PlayScreenEffect(const FTerScreenEffectRequest& Request)
{
	return PlayScreenEffectRequest(Request, 1.0f);
}

FTerScreenEffectHandle ATerPlayerCameraManager::PlayHitScreenEffect(APawn* InTarget, AActor* InInstigator, FGameplayTag AttackStage,
	const bool bRegenerativeArmor)
{
	if (!EnsureScreenEffectLibraries())
	{
		return FTerScreenEffectHandle();
	}
	FTerScreenEffectRequest Request;
	Request.Target = InTarget;
	Request.Instigator = InInstigator;
	Request.EntryTag = ScreenEffectLibraries.ResolveHitEntry(AttackStage, bRegenerativeArmor);
	return PlayScreenEffect(Request);
}

void ATerPlayerCameraManager::PlayScreenEffectInRadius(FGameplayTag EntryTag, const FVector& Location,
	float InnerRadius, float OuterRadius, AActor* InInstigator)
{
	const APlayerController* Controller = GetOwningPlayerController();
	APawn* ReceiverPawn = Controller ? Controller->GetPawn() : nullptr;
	if (!IsValid(ReceiverPawn) || ReceiverPawn->IsActorBeingDestroyed() || Location.ContainsNaN())
	{
		return;
	}
	const float Attenuation = UTerScreenEffectFunctions::CalculateRadiusAttenuation(
		FVector::Distance(ReceiverPawn->GetActorLocation(), Location), InnerRadius, OuterRadius);
	if (Attenuation <= 0.0f)
	{
		return;
	}

	FTerScreenEffectRequest Request;
	Request.EntryTag = EntryTag;
	Request.Instigator = InInstigator;
	Request.Target = ReceiverPawn;
	PlayScreenEffectRequest(Request, Attenuation);
}

FTerScreenEffectHandle ATerPlayerCameraManager::PlayScreenEffectRequest(const FTerScreenEffectRequest& Request,
	float RadiusAttenuation)
{
	FTerScreenEffectHandle Handle;
	PruneCinematicEffectBlockers();
	const APlayerController* Controller = GetOwningPlayerController();
	if (!Controller || !Controller->IsLocalController() || !IsValid(Request.Target)
		|| Request.Target->IsActorBeingDestroyed() || Controller->GetPawn() != Request.Target
		|| !ScreenEffectModifier || IsActorBeingDestroyed())
	{
		return Handle;
	}

	// Experience preload owns residency. Never synchronously load on a presentation request.
	if (!EnsureScreenEffectLibraries())
	{
		return Handle;
	}
	const FTerScreenEffectEntry* Entry = FindScreenEffectEntry(Request.EntryTag);
	if (!Entry || (bCinematicEffectsBlocked && !Entry->bAllowDuringCinematic))
	{
		return Handle;
	}
	Handle.Id = ScreenEffectModifier->Play(Request, RadiusAttenuation);
	if (Handle.Id != 0)
	{
		Handle.Camera = this;
	}
	return Handle;
}

void ATerPlayerCameraManager::StopScreenEffect(FTerScreenEffectHandle Handle)
{
	if (Handle.Camera.Get() == this && ScreenEffectModifier)
	{
		ScreenEffectModifier->Stop(Handle.Id);
	}
}

void ATerPlayerCameraManager::InitializeScreenEffectLibraries()
{
	if (bScreenEffectLibrariesInitialized)
	{
		return;
	}
	TArray<UTerScreenEffectLibrary*> Libraries;
	if (!GetDefault<UTerCameraSettings>()->GetLoadedScreenEffectLibraries(Libraries))
	{
		// Both callers wait for Experience preload; missing assets now require fixing settings/restarting PIE.
		bScreenEffectLibrariesInitialized = true;
		UE_LOG(LogTemp, Error, TEXT("Ter Camera: a configured library is empty or not resident after Experience preload. Fix settings and restart PIE."));
		return;
	}
	TArray<FText> Errors;
	bScreenEffectLibrariesValid = ScreenEffectLibraries.Build(Libraries, Errors);
	bScreenEffectLibrariesInitialized = true;
	for (const FText& Error : Errors)
	{
		UE_LOG(LogTemp, Error, TEXT("Ter Camera library index: %s"), *Error.ToString());
	}
}

bool ATerPlayerCameraManager::EnsureScreenEffectLibraries()
{
	if (!bScreenEffectLibrariesInitialized)
	{
		const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
		const UTerExperienceManagerComponent* Experience = GameState
			? GameState->FindComponentByClass<UTerExperienceManagerComponent>() : nullptr;
		if (Experience && Experience->IsExperienceLoaded())
		{
			InitializeScreenEffectLibraries();
		}
	}
	return bScreenEffectLibrariesInitialized && bScreenEffectLibrariesValid;
}

const FTerScreenEffectEntry* ATerPlayerCameraManager::FindScreenEffectEntry(FGameplayTag Tag, UTerScreenEffectLibrary** OutLibrary) const
{
	return ScreenEffectLibraries.FindEntry(Tag, OutLibrary);
}

void ATerPlayerCameraManager::ResetScreenEffectLibraries()
{
	if (ScreenEffectModifier)
	{
		ScreenEffectModifier->Clear();
	}
	ScreenEffectLibraries = FTerScreenEffectLibrarySet();
	bScreenEffectLibrariesInitialized = false;
	bScreenEffectLibrariesValid = false;
}

void ATerPlayerCameraManager::DrawScreenEffectDebug(UCanvas* Canvas) const
{
	Canvas->DisplayDebugManager.DrawString(FString::Printf(TEXT("   Screen-effect libraries: %s"),
		bScreenEffectLibrariesValid ? TEXT("ready (structural edits require PIE restart)") : TEXT("not ready / invalid")));
	if (ScreenEffectModifier)
	{
		ScreenEffectModifier->DrawDebug(Canvas);
	}
}

void ATerPlayerCameraManager::ScreenEffectPlay(FString Tag, float Duration)
{
#if !UE_BUILD_SHIPPING
	if (!GetWorld() || GetWorld()->WorldType != EWorldType::PIE || !GetOwningPlayerController())
	{
		return;
	}
	FTerScreenEffectRequest Request;
	Request.EntryTag = FGameplayTag::RequestGameplayTag(FName(*Tag), false);
	Request.Target = GetOwningPlayerController()->GetPawn();
	Request.Instigator = Request.Target;
	Request.PlaybackDuration = Duration;
	const FTerScreenEffectHandle Handle = PlayScreenEffect(Request);
	UE_LOG(LogTemp, Display, TEXT("ScreenEffectPlay %s -> handle %d (0 = rejected; check library preload, target and tag)."), *Tag, Handle.Id);
#endif
}

void ATerPlayerCameraManager::ScreenEffectStop(FString Tag)
{
#if !UE_BUILD_SHIPPING
	if (GetWorld() && GetWorld()->WorldType == EWorldType::PIE && ScreenEffectModifier)
	{
		ScreenEffectModifier->StopTag(FGameplayTag::RequestGameplayTag(FName(*Tag), false));
	}
#endif
}

void ATerPlayerCameraManager::BeginPlay()
{
	Super::BeginPlay();
	ScreenEffectModifier = Cast<UTerCameraModifier_ScreenEffect>(AddNewCameraModifier(UTerCameraModifier_ScreenEffect::StaticClass()));
}

void ATerPlayerCameraManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetScreenEffectLibraries();
	StopAllCameraShakes(true);
	CinematicEffectBlockers.Reset();

	Super::EndPlay(EndPlayReason);
}

void ATerPlayerCameraManager::SetCinematicEffectBlocked(UObject* Source, const bool bBlocked)
{
	if (!Source)
	{
		return;
	}

	PruneCinematicEffectBlockers();
	const TWeakObjectPtr<UObject> WeakSource(Source);
	if (bBlocked)
	{
		CinematicEffectBlockers.Add(WeakSource);
	}
	else
	{
		CinematicEffectBlockers.Remove(WeakSource);
	}
	UpdateCinematicEffectBlockState();
}

void ATerPlayerCameraManager::PruneCinematicEffectBlockers()
{
	for (auto It = CinematicEffectBlockers.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
	UpdateCinematicEffectBlockState();
}

void ATerPlayerCameraManager::UpdateCinematicEffectBlockState()
{
	const bool bShouldBlock = !CinematicEffectBlockers.IsEmpty();
	if (bCinematicEffectsBlocked == bShouldBlock)
	{
		return;
	}

	bCinematicEffectsBlocked = bShouldBlock;
	if (ScreenEffectModifier)
	{
		ScreenEffectModifier->SetCinematicBlocked(bCinematicEffectsBlocked);
	}
	if (bCinematicEffectsBlocked)
	{
		StopAllCameraShakes(true);
	}
}

void ATerPlayerCameraManager::DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos)
{
	check(Canvas);

	FDisplayDebugManager& DisplayDebugManager = Canvas->DisplayDebugManager;
	DisplayDebugManager.SetFont(GEngine->GetSmallFont());
	DisplayDebugManager.SetDrawColor(FColor::Yellow);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("TerPlayerCameraManager: %s"), *GetNameSafe(this)));

	Super::DisplayDebug(Canvas, DebugDisplay, YL, YPos);

	const APawn* Pawn = PCOwner ? PCOwner->GetPawn() : nullptr;
	if (const UTerCameraComponent* CameraComponent = UTerCameraComponent::FindCameraComponent(Pawn))
	{
		CameraComponent->DrawDebug(Canvas);
	}
}
