#include "Camera/TerPlayerCameraManager.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/Effect/TerCameraEffect.h"
#include "Camera/TerCameraMessages.h"
#include "Camera/Modifier/TerCameraModifier_Effects.h"
#include "Camera/Modifier/TerCameraModifier_DashScreen.h"
#include "Camera/Modifier/TerCameraModifier_DodgeWorldScan.h"
#include "Combat/TerCombatDefenseMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Camera/TerCameraTags.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Camera/CameraShakeBase.h"
#include "Engine/Canvas.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"

ATerPlayerCameraManager::ATerPlayerCameraManager(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultFOV = TER_CAMERA_DEFAULT_FOV;
	ViewPitchMin = TER_CAMERA_DEFAULT_PITCH_MIN;
	ViewPitchMax = TER_CAMERA_DEFAULT_PITCH_MAX;
	EffectModifierClass = UTerCameraModifier_Effects::StaticClass();
	DefaultModifiers.Add(EffectModifierClass);
}

FTerScreenEffectHandle ATerPlayerCameraManager::PlayScreenEffect(const FTerScreenEffectRequest& Request)
{
	return PlayScreenEffectRequest(Request, 1.0f);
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
		|| bCinematicEffectsBlocked || !ScreenEffectModifier || IsActorBeingDestroyed())
	{
		return Handle;
	}

	// Experience preload owns residency. Never synchronously load on a presentation request.
	UTerScreenEffectLibrary* Library = GetDefault<UTerCameraSettings>()->ScreenEffectLibrary.Get();
	Handle.Id = ScreenEffectModifier->Play(Library, Request, RadiusAttenuation);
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

void ATerPlayerCameraManager::DrawScreenEffectDebug(UCanvas* Canvas) const
{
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

	UCameraModifier* ConfiguredEffectModifier = nullptr;
	TArray<UCameraModifier*, TInlineAllocator<2>> EffectModifiersToRemove;
	for (UCameraModifier* Modifier : ModifierList)
	{
		if (!Modifier || !Modifier->IsA<UTerCameraModifier_Effects>())
		{
			continue;
		}

		if (!ConfiguredEffectModifier && EffectModifierClass && Modifier->GetClass() == EffectModifierClass)
		{
			ConfiguredEffectModifier = Modifier;
		}
		else
		{
			EffectModifiersToRemove.Add(Modifier);
		}
	}
	for (UCameraModifier* Modifier : EffectModifiersToRemove)
	{
		RemoveCameraModifier(Modifier);
	}
	if (!ConfiguredEffectModifier && EffectModifierClass)
	{
		ConfiguredEffectModifier = AddNewCameraModifier(EffectModifierClass);
	}
	EffectModifier = Cast<UTerCameraModifier_Effects>(ConfiguredEffectModifier);
	EffectSet = GetDefault<UTerCameraSettings>()->EffectSet.Get();
	if (EffectSet && !EffectSet->Distortion.Material.IsNull())
	{
		// 전투 Notify에서는 로드하지 않고 이미 준비된 머티리얼만 사용한다.
		DistortionLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			EffectSet->Distortion.Material.ToSoftObjectPath());
	}

	if (EffectModifier)
	{
		EffectModifier->SetEffectSet(EffectSet);
		EffectModifier->SetCinematicBlocked(bCinematicEffectsBlocked);
	}

	if (!EffectSet && !GetDefault<UTerCameraSettings>()->EffectSet.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("Ter camera effect set could not be loaded: %s"),
			*GetDefault<UTerCameraSettings>()->EffectSet.ToString());
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		ScreenNoiseListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerCameraTags::Message_Effect_ScreenNoise, this, &ThisClass::OnScreenNoiseMessage);
		FGameplayMessageListenerParams<FTerCameraPlayEffectMessage> Params;
		Params.MatchType = EGameplayMessageMatch::ExactMatch;
		Params.SetMessageReceivedCallback(this, &ThisClass::OnPlayEffectMessage);
		PlayEffectListener = UGameplayMessageSubsystem::Get(this).RegisterListener(TerCameraTags::Message_Effect_Play, Params);
		FGameplayMessageListenerParams<FTerCameraStopEffectMessage> StopParams;
		StopParams.MatchType = EGameplayMessageMatch::ExactMatch;
		StopParams.SetMessageReceivedCallback(this, &ThisClass::OnStopEffectMessage);
		StopEffectListener = UGameplayMessageSubsystem::Get(this).RegisterListener(TerCameraTags::Message_Effect_Stop, StopParams);
		DashStateListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_Player_ActionStateChanged, this, &ThisClass::OnDashStateMessage);
		DefenseListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerCombatGameplayTags::Message_Defense, this, &ThisClass::OnDefenseMessage);
	}
}

void ATerPlayerCameraManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ScreenEffectModifier)
	{
		ScreenEffectModifier->Clear();
	}
	ScreenNoiseListener.Unregister();
	PlayEffectListener.Unregister();
	StopEffectListener.Unregister();
	DashStateListener.Unregister();
	DefenseListener.Unregister();
	if (DodgeWorldScanModifier)
	{
		DodgeWorldScanModifier->Stop();
	}
	if (DashScreenModifier)
	{
		DashScreenModifier->Stop();
	}
	if (EffectModifier)
	{
		EffectModifier->ClearEffects();
	}
	DistortionLoadHandle.Reset();
	StopAllCameraShakes(true);
	ActiveEffectShakes.Reset();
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

void ATerPlayerCameraManager::OnPlayEffectMessage(
	FGameplayTag,
	const FTerCameraPlayEffectMessage& Message)
{
	ensure(IsInGameThread());
	if (Message.EffectTag == TerCameraTags::Effect_FOV_Player_Slow
		&& PCOwner && Message.Instigator == PCOwner->GetPawn())
	{
		PlayDashScreenEffect(true);
	}
	if (!Message.EffectTag.IsValid() || !EffectSet)
	{
		return;
	}

	PruneCinematicEffectBlockers();
	if (bCinematicEffectsBlocked)
	{
		return;
	}

	if (Message.EffectTag.MatchesTag(TerCameraTags::Effect_Shake))
	{
		const FTerCameraShakeEffect* ShakeEffect = EffectSet->FindShakeEffect(Message.EffectTag);
		if (!ShakeEffect)
		{
			UE_LOG(LogTemp, Warning, TEXT("Camera shake tag '%s' is not present in the configured effect set."),
				*Message.EffectTag.ToString());
			return;
		}

		if (TWeakObjectPtr<UCameraShakeBase>* ExistingShake = ActiveEffectShakes.Find(Message.EffectTag))
		{
			StopCameraShake(ExistingShake->Get(), true);
		}

		UCameraShakeBase* Shake = StartCameraShake(ShakeEffect->ShakeClass, ShakeEffect->Scale);
		if (Shake)
		{
			for (auto It = ActiveEffectShakes.CreateIterator(); It; ++It)
			{
				if (It.Key() != Message.EffectTag && It.Value().Get() == Shake)
				{
					It.RemoveCurrent();
				}
			}
			ActiveEffectShakes.FindOrAdd(Message.EffectTag) = Shake;
		}
		else
		{
			ActiveEffectShakes.Remove(Message.EffectTag);
		}
		return;
	}

	if (!EffectModifier || !EffectModifier->PlayEffect(Message.EffectTag, Message.Instigator, Message.PostProcessDuration))
	{
		UE_LOG(LogTemp, Warning, TEXT("Camera effect tag '%s' could not be played."), *Message.EffectTag.ToString());
	}
}

void ATerPlayerCameraManager::OnStopEffectMessage(
	FGameplayTag,
	const FTerCameraStopEffectMessage& Message)
{
	ensure(IsInGameThread());
	if (!Message.EffectTag.IsValid())
	{
		return;
	}
	if (Message.EffectTag.MatchesTag(TerCameraTags::Effect_Shake))
	{
		if (const TWeakObjectPtr<UCameraShakeBase>* ExistingShake = ActiveEffectShakes.Find(Message.EffectTag))
		{
			StopCameraShake(ExistingShake->Get(), false);
			ActiveEffectShakes.Remove(Message.EffectTag);
		}
		return;
	}
	if (EffectModifier)
	{
		EffectModifier->StopEffect(Message.EffectTag);
	}
}

void ATerPlayerCameraManager::OnDashStateMessage(FGameplayTag, const FTerPlayerActionStateMessage& Message)
{
	if (PCOwner && Message.Character == PCOwner->GetPawn() && Message.State == TerPlayerTags::State_Action_Dash)
	{
		PlayDashScreenEffect(false);
	}
}

void ATerPlayerCameraManager::PlayDashScreenEffect(const bool bPerfect)
{
	PruneCinematicEffectBlockers();
	APawn* Pawn = PCOwner ? PCOwner->GetPawn() : nullptr;
	const UTerCharacterMovementComponent* Movement = Pawn
		? Cast<UTerCharacterMovementComponent>(Pawn->GetMovementComponent()) : nullptr;
	const UTerCharacterMovementProfile* Profile = Movement ? Movement->GetLocomotionData() : nullptr;
	if (bCinematicEffectsBlocked || !Profile || !Profile->DashScreenMaterial)
	{
		return;
	}
	if (!DashScreenModifier)
	{
		DashScreenModifier = Cast<UTerCameraModifier_DashScreen>(
			AddNewCameraModifier(UTerCameraModifier_DashScreen::StaticClass()));
	}
	if (DashScreenModifier)
	{
		DashScreenModifier->Play(Pawn, Profile->DashScreenMaterial, Movement->GetDashWorldDirection(),
			Profile->HorizontalDashEllipse, Profile->VerticalDashEllipse,
			bPerfect ? Profile->PerfectDodgeScreenEffect : Profile->DashScreenEffect, bPerfect);
	}
}

void ATerPlayerCameraManager::OnDefenseMessage(FGameplayTag, const FTerCombatDefenseMessage& Message)
{
	if (!PCOwner || !Message.Defender || Message.Defender != PCOwner->GetPawn()
		|| Message.DefenseResult != ETerDamageDefenseResult::Dodged)
	{
		return;
	}
	PruneCinematicEffectBlockers();
	APawn* Pawn = PCOwner->GetPawn();
	const UTerCharacterMovementComponent* Movement = Cast<UTerCharacterMovementComponent>(Pawn->GetMovementComponent());
	const UTerCharacterMovementProfile* Profile = Movement ? Movement->GetLocomotionData() : nullptr;
	if (bCinematicEffectsBlocked || !Profile || !Profile->DodgeWorldScan.bEnabled || !Profile->DodgeWorldScan.Material)
	{
		if (DodgeWorldScanModifier)
		{
			DodgeWorldScanModifier->Stop();
		}
		return;
	}
	if (!DodgeWorldScanModifier)
	{
		DodgeWorldScanModifier = Cast<UTerCameraModifier_DodgeWorldScan>(
			AddNewCameraModifier(UTerCameraModifier_DodgeWorldScan::StaticClass()));
	}
	if (DodgeWorldScanModifier)
	{
		DodgeWorldScanModifier->Play(Pawn, Profile->DodgeWorldScan);
	}
}

void ATerPlayerCameraManager::PlayCameraDistortion()
{
	PruneCinematicEffectBlockers();
	if (bCinematicEffectsBlocked || !EffectModifier || !EffectSet)
	{
		return;
	}

	const FTerCameraDistortionSettings& Settings = EffectSet->Distortion;
	EffectModifier->PlayDistortion(Settings.Material.Get(), Settings.Duration, Settings.Strength,
		Settings.StrengthCurve, Settings.StrengthParameterName);
	if (Settings.bEnableChromaticAberration)
	{
		PlayChromaticAberration(Settings.ChromaticAberrationDuration,
			Settings.ChromaticAberrationIntensity, Settings.ChromaticAberrationCurve);
	}
}

void ATerPlayerCameraManager::PlayChromaticAberration(const float Duration, const float Intensity,
	UCurveFloat* IntensityCurve)
{
	PruneCinematicEffectBlockers();
	if (!bCinematicEffectsBlocked && EffectModifier)
	{
		EffectModifier->PlayChromaticAberration(Duration, Intensity, IntensityCurve);
	}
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
	if (bCinematicEffectsBlocked && ScreenEffectModifier)
	{
		ScreenEffectModifier->Clear();
	}
	if (EffectModifier)
	{
		EffectModifier->SetCinematicBlocked(bCinematicEffectsBlocked);
	}
	if (bCinematicEffectsBlocked)
	{
		if (DodgeWorldScanModifier)
		{
			DodgeWorldScanModifier->Stop();
		}
		if (DashScreenModifier)
		{
			DashScreenModifier->Stop();
		}
		StopAllCameraShakes(true);
		ActiveEffectShakes.Reset();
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

void ATerPlayerCameraManager::OnScreenNoiseMessage(FGameplayTag,
	const FTerCameraScreenNoiseMessage& Message)
{
	if (Message.PlayerController != PCOwner || !Message.Source || !EffectModifier) return;
	if (Message.bStop) EffectModifier->StopScreenNoise(Message.Source);
	else EffectModifier->PlayScreenNoise(Message.Source, Message.Settings);
}
