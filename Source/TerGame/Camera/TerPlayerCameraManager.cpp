#include "Camera/TerPlayerCameraManager.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/Effect/TerCameraEffect.h"
#include "Camera/TerCameraMessages.h"
#include "Camera/Modifier/TerCameraModifier_Effects.h"
#include "Camera/TerCameraTags.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Camera/CameraShakeBase.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

ATerPlayerCameraManager::ATerPlayerCameraManager(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultFOV = TER_CAMERA_DEFAULT_FOV;
	ViewPitchMin = TER_CAMERA_DEFAULT_PITCH_MIN;
	ViewPitchMax = TER_CAMERA_DEFAULT_PITCH_MAX;
	EffectModifierClass = UTerCameraModifier_Effects::StaticClass();
	DefaultModifiers.Add(EffectModifierClass);
}

void ATerPlayerCameraManager::BeginPlay()
{
	Super::BeginPlay();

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
	EffectSet = GetDefault<UTerCameraSettings>()->EffectSet.LoadSynchronous();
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
		FGameplayMessageListenerParams<FTerCameraPlayEffectMessage> Params;
		Params.MatchType = EGameplayMessageMatch::ExactMatch;
		Params.SetMessageReceivedCallback(this, &ThisClass::OnPlayEffectMessage);
		PlayEffectListener = UGameplayMessageSubsystem::Get(this).RegisterListener(TerCameraTags::Message_Effect_Play, Params);
	}
}

void ATerPlayerCameraManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	PlayEffectListener.Unregister();
	if (EffectModifier)
	{
		EffectModifier->ClearEffects();
	}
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

void ATerPlayerCameraManager::PlayCameraDistortion(UMaterialInterface* Material, const float Duration,
	const float Strength, UCurveFloat* StrengthCurve, const FName StrengthParameterName)
{
	PruneCinematicEffectBlockers();
	if (!bCinematicEffectsBlocked && EffectModifier)
	{
		EffectModifier->PlayDistortion(Material, Duration, Strength, StrengthCurve, StrengthParameterName);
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
	if (EffectModifier)
	{
		EffectModifier->SetCinematicBlocked(bCinematicEffectsBlocked);
	}
	if (bCinematicEffectsBlocked)
	{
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
