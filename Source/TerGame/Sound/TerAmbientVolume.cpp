#include "Sound/TerAmbientVolume.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Physics/TerPhysics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/TerAmbientManager.h"
#include "TimerManager.h"

ATerAmbientVolume::ATerAmbientVolume()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
	for (UShapeComponent* Trigger : {static_cast<UShapeComponent*>(Box), static_cast<UShapeComponent*>(Sphere)})
	{
		Trigger->SetupAttachment(GetRootComponent());
		Trigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
		Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		Trigger->SetGenerateOverlapEvents(true);
		Trigger->SetCanEverAffectNavigation(false);
		Trigger->ShapeColor = FColor(69, 180, 225);
	}

	Audio = CreateDefaultSubobject<UAudioComponent>(TEXT("Audio"));
	Audio->SetupAttachment(GetRootComponent());
	Audio->bAutoActivate = false;
	Audio->bAllowSpatialization = true;
}

void ATerAmbientVolume::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (!HasActorBegunPlay())
	{
		UpdateShape(0.0f, false);
	}
}

void ATerAmbientVolume::BeginPlay()
{
	Super::BeginPlay();
	UShapeComponent* Trigger = Shape == ETerAmbientVolumeShape::Box
		? static_cast<UShapeComponent*>(Box) : static_cast<UShapeComponent*>(Sphere);
	Trigger->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::OnListenerBeginOverlap);
	Trigger->OnComponentEndOverlap.AddUniqueDynamic(this, &ThisClass::OnListenerEndOverlap);
	Audio->OnAudioFinished.AddUniqueDynamic(this, &ThisClass::OnAudioFinished);
	Manager = Cast<ATerAmbientManager>(UGameplayStatics::GetActorOfClass(this, ATerAmbientManager::StaticClass()));
	if (ATerAmbientManager* AmbientManager = Manager.Get())
	{
		AmbientManager->RegisterVolume(*this);
	}
}

void ATerAmbientVolume::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ATerAmbientManager* AmbientManager = Manager.Get())
	{
		AmbientManager->UnregisterVolume(*this);
	}
	Manager.Reset();
	StopPlayback();
	Super::EndPlay(Reason);
}

void ATerAmbientVolume::ConfigureSound(const FTerAmbientSoundGroup& Group)
{
	FadeInTime = FMath::Max(0.0f, Group.FadeInTime);
	FadeOutTime = FMath::Max(0.0f, Group.FadeOutTime);
	const float Falloff = FMath::Max(0.0f, Group.FalloffDistance);
	UpdateShape(Falloff + FMath::Max(0.0f, Manager->ActivationPadding), true);

	FSoundAttenuationSettings Attenuation;
	Attenuation.bAttenuate = true;
	Attenuation.bSpatialize = true;
	Attenuation.FalloffDistance = Falloff;
	if (Shape == ETerAmbientVolumeShape::Box)
	{
		Attenuation.AttenuationShape = EAttenuationShape::Box;
		Attenuation.AttenuationShapeExtents = BoxExtent.GetAbs().ComponentMax(FVector(1.0)) * Box->GetComponentScale().GetAbs();
	}
	else
	{
		Attenuation.AttenuationShape = EAttenuationShape::Sphere;
		Attenuation.AttenuationShapeExtents = FVector(FMath::Max(1.0f, SphereRadius) * Sphere->GetShapeScale(), 0.0, 0.0);
	}
	Audio->AdjustAttenuation(Attenuation);
	Audio->SoundClassOverride = Manager->SoundClass;
	Audio->SetVolumeMultiplier(FMath::Clamp(Group.Volume, 0.0f, 2.0f));
	Audio->SetSound(Group.Sound);
}

void ATerAmbientVolume::UpdateShape(float FalloffAndPadding, bool bEnableTrigger)
{
	const bool bBox = Shape == ETerAmbientVolumeShape::Box;
	Box->SetVisibility(bBox);
	Sphere->SetVisibility(!bBox);
	Box->SetBoxExtent(BoxExtent.GetAbs().ComponentMax(FVector(1.0))
		+ FVector(FalloffAndPadding) / Box->GetComponentScale().GetAbs().ComponentMax(FVector(UE_KINDA_SMALL_NUMBER)), false);
	Sphere->SetSphereRadius(FMath::Max(1.0f, SphereRadius)
		+ FalloffAndPadding / FMath::Max(Sphere->GetShapeScale(), UE_KINDA_SMALL_NUMBER), false);
	if (bEnableTrigger)
	{
		UShapeComponent* Trigger = bBox ? static_cast<UShapeComponent*>(Box) : static_cast<UShapeComponent*>(Sphere);
		Trigger->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	}
	Box->SetCollisionEnabled(bEnableTrigger && bBox ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	Sphere->SetCollisionEnabled(bEnableTrigger && !bBox ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

bool ATerAmbientVolume::ContainsListener(const APawn& Pawn) const
{
	if (Shape == ETerAmbientVolumeShape::Box)
	{
		const FVector LocalLocation = Box->GetComponentTransform().InverseTransformPosition(Pawn.GetActorLocation()).GetAbs();
		const FVector Extent = Box->GetUnscaledBoxExtent();
		return (LocalLocation.X <= Extent.X && LocalLocation.Y <= Extent.Y && LocalLocation.Z <= Extent.Z)
			|| Box->IsOverlappingActor(&Pawn);
	}
	return FVector::DistSquared(Sphere->GetComponentLocation(), Pawn.GetActorLocation()) <= FMath::Square(Sphere->GetScaledSphereRadius())
		|| Sphere->IsOverlappingActor(&Pawn);
}

void ATerAmbientVolume::OnListenerBeginOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32,
	bool, const FHitResult&)
{
	if (ATerAmbientManager* AmbientManager = Manager.Get())
	{
		AmbientManager->OnVolumeOverlapChanged(*this, OtherActor);
	}
}

void ATerAmbientVolume::OnListenerEndOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32)
{
	if (ATerAmbientManager* AmbientManager = Manager.Get())
	{
		AmbientManager->OnVolumeOverlapChanged(*this, OtherActor);
	}
}

void ATerAmbientVolume::OnAudioFinished()
{
	// StopPlayback and fade-out clear bPlaybackRequested before stopping, so only natural ends reach the restart.
	// Restart on the next tick: a play that fails immediately would otherwise re-enter this callback recursively.
	if (bPlaybackRequested && !IsActorBeingDestroyed())
	{
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (bPlaybackRequested && !Audio->IsPlaying())
			{
				Audio->Play();
			}
		}));
	}
}

void ATerAmbientVolume::SetPlaybackRequested(bool bRequested)
{
	if (bPlaybackRequested == bRequested)
	{
		return;
	}

	bPlaybackRequested = bRequested;
	FTimerManager& Timers = GetWorldTimerManager();
	if (bRequested)
	{
		Timers.ClearTimer(StopTimer);
		if (Audio->IsPlaying())
		{
			Audio->AdjustVolume(FadeInTime, 1.0f);
		}
		else
		{
			Audio->FadeIn(FadeInTime);
		}
	}
	else if (FadeOutTime > 0.0f && Audio->IsPlaying())
	{
		// Leave the instance alive during the fade so a quick re-entry can reverse it.
		Audio->AdjustVolume(FadeOutTime, 0.0f);
		Timers.SetTimer(StopTimer, this, &ThisClass::StopPlayback, FadeOutTime, false);
	}
	else
	{
		StopPlayback();
	}
}

void ATerAmbientVolume::StopPlayback()
{
	GetWorldTimerManager().ClearTimer(StopTimer);
	bPlaybackRequested = false;
	Audio->Stop();
}
