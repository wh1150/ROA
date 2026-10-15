#include "VFX/TerFluidSlamTestActor.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "VFX/TerFluidInteractionReceiverComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"

ATerFluidSlamTestActor::ATerFluidSlamTestActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("TerSlamRoot"));
	// Keep the inherited component name for existing test Blueprint serialization.
	PushComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("TerSlamPush"));
	PushComponent->SetupAttachment(RootComponent);
	PushComponent->SetAutoActivate(false);
	FluidReceiver = CreateDefaultSubobject<UTerFluidInteractionReceiverComponent>(TEXT("FluidReceiver"));
}

void ATerFluidSlamTestActor::BeginPlay()
{
	Super::BeginPlay();
	NextSlamTime = InitialDelay;
}

bool ATerFluidSlamTestActor::InitializeFluid()
{
	FluidReceiver->NinjaLiveActor = NinjaLiveActor;
	FluidReceiver->InputChannel = InputChannel;
	FluidReceiver->DensityInputMaterial = DensityInputMaterial;
	return FluidReceiver->InitializeFluid();
}

void ATerFluidSlamTestActor::TriggerSlam()
{
	if (!bInitialized) { return; }
	if (!RuntimeProfile) { RuntimeProfile = NewObject<UTerFluidInteractionProfile>(this); }
	RuntimeProfile->Radius = MaxRadius;
	RuntimeProfile->EdgeWidth = EdgeWidth;
	RuntimeProfile->ExpansionTime = ExpansionTime;
	RuntimeProfile->HoldTime = HoldTime;
	RuntimeProfile->RecoveryTime = RecoveryTime;
	RuntimeProfile->PushSpeed = PushSpeed;
	RuntimeProfile->RecoverySpeed = RecoverySpeed;
	FluidReceiver->StopInteractions();
	if (FluidReceiver->TriggerInteraction(InteractionProfile ? InteractionProfile.Get() : RuntimeProfile.Get(), GetActorTransform()))
	{
		SlamAge = 0;
		const float Duration = InteractionProfile ? InteractionProfile->GetDuration() : RuntimeProfile->GetDuration();
		NextSlamTime = Elapsed + FMath::Max(RepeatInterval, Duration + 1.f);
	}
}

void ATerFluidSlamTestActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;
	if (!bInitialized && Elapsed >= 1.f) { bInitialized = InitializeFluid(); }
	if (!bInitialized) { return; }
	if (auto* PC = UGameplayStatics::GetPlayerController(this, 0)) { if (PC->WasInputKeyJustPressed(EKeys::G)) { TriggerSlam(); } }
	if (bAutoRepeat && Elapsed >= NextSlamTime) { TriggerSlam(); }
	if (SlamAge >= 0)
	{
		SlamAge += DeltaSeconds;
		Suppression = FluidReceiver->GetActiveInteractionCount() > 0 ? 1.f : 0.f;
		if (Suppression == 0) { SlamAge = -1; }
	}
}

void ATerFluidSlamTestActor::EndPlay(const EEndPlayReason::Type Reason)
{
	FluidReceiver->StopInteractions();
	Super::EndPlay(Reason);
}
