#include "Camera/TerCameraVolume.h"

#include "Camera/CameraComponent.h"
#include "Camera/Mode/TerCameraMode_Focus.h"
#include "Camera/TerCameraMessages.h"
#include "Camera/TerCameraTags.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/Pawn.h"
#include "Physics/TerPhysics.h"

ATerCameraVolume::ATerCameraVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	PreviewCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("PreviewCamera"));
	PreviewCamera->SetupAttachment(SceneRoot);
	PreviewCamera->SetAutoActivate(false);
	PreviewCamera->SetFieldOfView(TER_CAMERA_DEFAULT_FOV);

	TriggerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerVolume"));
	TriggerVolume->SetupAttachment(SceneRoot);
	TriggerVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerVolume->SetCollisionObjectType(ECC_WorldDynamic);
	TriggerVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerVolume->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	TriggerVolume->SetGenerateOverlapEvents(true);
	TriggerVolume->SetCanEverAffectNavigation(false);
	TriggerVolume->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleBeginOverlap);
	TriggerVolume->OnComponentEndOverlap.AddDynamic(this, &ThisClass::HandleEndOverlap);
	ModeClass = UTerCameraMode_Focus::StaticClass();
}

void ATerCameraVolume::GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	OutLocation = PreviewCamera->GetComponentLocation();
	OutRotation = PreviewCamera->GetComponentRotation();
}

void ATerCameraVolume::HandleBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (Pawn && Pawn->IsPlayerControlled() && Pawn->IsLocallyControlled())
	{
		PushRequest(Pawn);
	}
}

void ATerCameraVolume::HandleEndOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (Pawn && Pawn->IsPlayerControlled() && Pawn->IsLocallyControlled() && !TriggerVolume->IsOverlappingActor(Pawn))
	{
		RemoveRequest(Pawn);
	}
}

void ATerCameraVolume::PushRequest(APawn* Pawn)
{
	if (!Pawn || !ModeClass || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	FTerCameraPushRequestMessage Message;
	Message.CameraOwner = Pawn;
	Message.Requester = this;
	Message.ModeClass = ModeClass;
	Message.ProfileTag = ProfileTag;
	Message.Priority = ETerCameraRequestPriority::Fixed;
	Message.TargetActor = Pawn;
	Message.AnchorActor = this;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCameraTags::Message_Request_Push, Message);
}

void ATerCameraVolume::RemoveRequest(APawn* Pawn)
{
	if (!Pawn || !ModeClass || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	FTerCameraRemoveRequestMessage Message;
	Message.CameraOwner = Pawn;
	Message.Requester = this;
	Message.ModeClass = ModeClass;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCameraTags::Message_Request_Remove, Message);
}
