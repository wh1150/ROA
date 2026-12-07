#include "VFX/Hit/TerHitColorActor.h"
#include "VFX/Hit/TerHitColorProfile.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"

TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<ATerHitColorActor>> ATerHitColorActor::ActiveCaptures;

ATerHitColorActor::ATerHitColorActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	DepthCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("OccluderDepth"));
	ColorCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("SelectedHitColor"));
	for (USceneCaptureComponent2D* Capture : { DepthCapture.Get(), ColorCapture.Get() })
	{
		Capture->SetupAttachment(RootComponent);
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		// Deferred, event-driven captures still need a view state for temporal AA.
		Capture->bAlwaysPersistRenderingState = true;
		Capture->bMainViewCamera = true;
		Capture->bMainViewResolution = true;
		Capture->ShowFlags.SetPostProcessMaterial(false);
		Capture->ShowFlags.SetAtmosphere(false);
		Capture->ShowFlags.SetFog(false);
		Capture->ShowFlags.SetVolumetricFog(false);
		Capture->ShowFlags.SetCloud(false);
		Capture->ShowFlags.SetMotionBlur(false);
		Capture->ShowFlags.SetLensFlares(false);
	}
	DepthCapture->CaptureSource = SCS_SceneDepth;
	DepthCapture->SetCaptureSortPriority(100);
	ColorCapture->CaptureSource = SCS_FinalColorLDR;
	ColorCapture->SetCaptureSortPriority(50);
	ColorCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	ColorCapture->bInheritMainViewCameraPostProcessSettings = true;
	ColorCapture->PostProcessSettings.bOverride_FilmGrainIntensity = true;
	ColorCapture->PostProcessSettings.FilmGrainIntensity = 0.f;
	ColorCapture->PostProcessSettings.bOverride_BloomDirtMaskIntensity = true;
	ColorCapture->PostProcessSettings.BloomDirtMaskIntensity = 0.f;
	Composite = CreateDefaultSubobject<UPostProcessComponent>(TEXT("HitColorComposite"));
	Composite->SetupAttachment(RootComponent);
	Composite->bUnbound = true;
	Composite->Priority = 999.f;
	Composite->BlendWeight = 0.f;
}

void ATerHitColorActor::Initialize(UTerHitColorProfile* InProfile)
{
	Profile = InProfile;
	DepthCapture->TextureTarget = Profile->DepthTarget;
	ColorCapture->TextureTarget = Profile->ColorTarget;
	CompositeInstance = UMaterialInstanceDynamic::Create(Profile->CompositeMaterial, this);
	CompositeInstance->SetTextureParameterValue(TEXT("SmallColor"), Profile->ColorTarget);
	Composite->AddOrUpdateBlendable(CompositeInstance, 1.f);
	ActiveCaptures.Add(GetWorld(), this);
}

ATerHitColorActor* ATerHitColorActor::GetOrCreate(UWorld* World, UTerHitColorProfile* InProfile)
{
	if (!World || !InProfile || !InProfile->CompositeMaterial || !InProfile->DepthTarget
		|| !InProfile->ColorTarget || World->IsNetMode(NM_DedicatedServer)
		|| !World->GetGameInstance() || World->GetGameInstance()->GetLocalPlayers().Num() != 1) return nullptr;
	if (const auto* Entry = ActiveCaptures.Find(World))
	{
		if (ATerHitColorActor* Existing = Entry->Get())
			return Existing->Profile == InProfile ? Existing : nullptr;
	}
	// Authored masks reference this depth target. Do not share it across simultaneous PIE worlds.
	for (const auto& Entry : ActiveCaptures)
	{
		if (Entry.Value.IsValid() && Entry.Value->Profile
			&& Entry.Value->Profile->DepthTarget == InProfile->DepthTarget) return nullptr;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	ATerHitColorActor* Capture = World->SpawnActor<ATerHitColorActor>(Params);
	if (Capture) Capture->Initialize(InProfile);
	return Capture;
}

void ATerHitColorActor::RegisterEffect(UNiagaraComponent* Component)
{
	if (!Component) return;
	Component->SetVisibleInSceneCaptureOnly(true);
	ColorCapture->ShowOnlyComponent(Component);
	Effects.Add(Component);
	SetActorTickEnabled(true);
}

void ATerHitColorActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (int32 Index = Effects.Num() - 1; Index >= 0; --Index)
	{
		UNiagaraComponent* Effect = Effects[Index].Get();
		if (!Effect || !Effect->IsActive())
		{
			if (Effect) ColorCapture->RemoveShowOnlyComponent(Effect);
			Effects.RemoveAtSwap(Index);
		}
	}
	if (Effects.IsEmpty())
	{
		Composite->BlendWeight = 0.f;
		ColorCapture->ClearShowOnlyComponents();
		SetActorTickEnabled(false);
		return;
	}
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Camera) return;
	SetActorLocationAndRotation(Camera->GetCameraLocation(), Camera->GetCameraRotation());
	DepthCapture->FOVAngle = ColorCapture->FOVAngle = Camera->GetFOVAngle();
	// Deferred captures are sorted depth first, then color, before the main view consumes them.
	DepthCapture->CaptureSceneDeferred();
	ColorCapture->CaptureSceneDeferred();
	Composite->BlendWeight = 1.f;
}

void ATerHitColorActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const auto* Entry = ActiveCaptures.Find(GetWorld()); Entry && Entry->Get() == this)
	{
		ActiveCaptures.Remove(GetWorld());
	}
	for (const auto& Entry : Effects)
	{
		if (UNiagaraComponent* Effect = Entry.Get()) Effect->SetVisibleInSceneCaptureOnly(false);
	}
	Effects.Reset();
	ColorCapture->ClearShowOnlyComponents();
	Composite->BlendWeight = 0.f;
	Super::EndPlay(EndPlayReason);
}
