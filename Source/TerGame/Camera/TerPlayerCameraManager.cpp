#include "Camera/TerPlayerCameraManager.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraOcclusionSubsystem.h"
#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/TerCameraSettings.h"
#include "Camera/TerCameraTags.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "HAL/IConsoleManager.h"

namespace TerPlayerCameraManagerPrivate
{
	TAutoConsoleVariable<int32> CVarCameraOcclusionEnabled(
		TEXT("Ter.Camera.Occlusion.Enabled"),
		1,
		TEXT("Allow camera modes to hide occluding environmental meshes. 0 restores hidden meshes."));
}

ATerPlayerCameraManager::ATerPlayerCameraManager(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultFOV = TER_CAMERA_DEFAULT_FOV;
	ViewPitchMin = TER_CAMERA_DEFAULT_PITCH_MIN;
	ViewPitchMax = TER_CAMERA_DEFAULT_PITCH_MAX;
}

void ATerPlayerCameraManager::UpdateCamera(float DeltaTime)
{
	Super::UpdateCamera(DeltaTime);

	if (!PCOwner->IsLocalPlayerController())
	{
		return;
	}

	UWorld* World = GetWorld();
	UTerCameraOcclusionSubsystem* Occlusion = World ? World->GetSubsystem<UTerCameraOcclusionSubsystem>() : nullptr;
	if (!Occlusion)
	{
		return;
	}

	FVector PivotLocation = FVector::ZeroVector;
	bool bActive = false;
	const APawn* Pawn = PCOwner->GetPawn();
	if (TerPlayerCameraManagerPrivate::CVarCameraOcclusionEnabled.GetValueOnGameThread() != 0
		&& IsValid(Pawn) && Pawn->GetController() == PCOwner
		&& ViewTarget.Target == Pawn && !PendingViewTarget.Target)
	{
		const UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(Pawn);
		if (Camera && Camera->TryGetOcclusionPivot(PivotLocation))
		{
			if (bCinematicEffectsBlocked)
			{
				PruneCinematicEffectBlockers();
			}

			bActive = !bCinematicEffectsBlocked;
		}
	}

	Occlusion->Update(GetCameraCacheView().Location, PivotLocation, bActive, DeltaTime);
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

FTerScreenEffectHandle ATerPlayerCameraManager::PlayAttackScreenEffect(APawn* InAttacker, FGameplayTag AttackStage,
	const FVector* FocusLocation, const FVector* ImpactPoint)
{
	if (!EnsureScreenEffectLibraries())
	{
		return FTerScreenEffectHandle();
	}

	FTerScreenEffectRequest Request;
	Request.Target = InAttacker;
	Request.Instigator = InAttacker;
	Request.EntryTag = ScreenEffectLibraries.ResolveAttackEntry(AttackStage);
	Request.bHasFocus = FocusLocation != nullptr;
	if (FocusLocation)
	{
		Request.FocusLocation = *FocusLocation;
	}
	Request.bHasImpactPoint = ImpactPoint != nullptr;
	if (ImpactPoint)
	{
		Request.ImpactPoint = *ImpactPoint;
	}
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
	if (!Entry || !Entry->bEnabled || (bCinematicEffectsBlocked && !Entry->bAllowDuringCinematic))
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
	const UTerCameraSettings* Settings = GetDefault<UTerCameraSettings>();
	TArray<FText> Errors;
	if (!Settings->GetLoadedScreenEffectLibraries(Libraries))
	{
		// Both callers wait for Experience preload; missing assets now require fixing settings/restarting PIE.
		bScreenEffectLibrariesInitialized = true;
		for (int32 Index = 0; Index < Settings->ScreenEffectLibraries.Num(); ++Index)
		{
			const TSoftObjectPtr<UTerScreenEffectLibrary>& Library = Settings->ScreenEffectLibraries[Index];
			if (Library.IsNull())
			{
				Errors.Add(FText::FromString(FString::Printf(TEXT("ScreenEffectLibraries[%d] is empty. Fix settings and restart PIE."), Index)));
			}
			else if (!IsValid(Library.Get()))
			{
				Errors.Add(FText::FromString(FString::Printf(TEXT("ScreenEffectLibraries[%d] is not resident after preload: %s. Restart PIE after fixing settings."),
					Index, *Library.ToSoftObjectPath().ToString())));
			}
		}
		StoreScreenEffectLibraryErrors(Errors);
		return;
	}
	bScreenEffectLibrariesValid = ScreenEffectLibraries.Build(Libraries, Errors);
	bScreenEffectLibrariesInitialized = true;
	StoreScreenEffectLibraryErrors(Errors);
}

void ATerPlayerCameraManager::StoreScreenEffectLibraryErrors(const TArray<FText>& Errors)
{
	ScreenEffectLibraryErrorSummary.Reset();
	ScreenEffectLibraryErrorLines.Reset();
	if (!Errors.IsEmpty())
	{
		ScreenEffectLibraryErrorSummary = FString::Printf(TEXT("      %d error(s); first %d shown:"), Errors.Num(), FMath::Min(Errors.Num(), 3));
	}
	for (const FText& Error : Errors)
	{
		FString Line = Error.ToString();
		UE_LOG(LogTemp, Error, TEXT("Ter Camera library index: %s"), *Line);
		if (ScreenEffectLibraryErrorLines.Num() < 3)
		{
			Line.ReplaceInline(TEXT("\r"), TEXT(" "));
			Line.ReplaceInline(TEXT("\n"), TEXT(" "));
			ScreenEffectLibraryErrorLines.Add(TEXT("      ") + Line);
		}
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
	ScreenEffectLibraryErrorSummary.Reset();
	ScreenEffectLibraryErrorLines.Reset();
}

void ATerPlayerCameraManager::DrawScreenEffectDebug(UCanvas* Canvas) const
{
	Canvas->DisplayDebugManager.DrawString(bScreenEffectLibrariesValid
		? TEXT("   Screen-effect libraries: ready (structural edits require PIE restart)")
		: TEXT("   Screen-effect libraries: not ready / invalid"));
	if (!ScreenEffectLibraryErrorSummary.IsEmpty())
	{
		Canvas->DisplayDebugManager.DrawString(ScreenEffectLibraryErrorSummary);
		for (const FString& Line : ScreenEffectLibraryErrorLines)
		{
			Canvas->DisplayDebugManager.DrawString(Line);
		}
	}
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
	const FTerScreenEffectEntry* Entry = FindScreenEffectEntry(Request.EntryTag);
	if (Entry && !Entry->bEnabled)
	{
		UE_LOG(LogTemp, Display, TEXT("ScreenEffectPlay %s -> handle 0 (disabled)."), *Tag);
		return;
	}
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
