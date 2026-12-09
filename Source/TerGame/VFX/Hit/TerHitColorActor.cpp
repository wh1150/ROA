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
#include "Materials/MaterialParameterCollectionInstance.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "TerHitColorPass.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarHitSmallPass(TEXT("r.TerHitColor.SmallPass"), 2,
	TEXT("Main-depth hit pass: 0=capture renderer, 1=unarmored Small only, 2=all color layers registered by the hit preservation profile."));

TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<ATerHitColorActor>> ATerHitColorActor::ActiveCaptures;
TSet<TWeakObjectPtr<UWorld>> ATerHitColorActor::PreservationWorlds;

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
		// Keep exposure history while captures are active, without temporal upscaling.
		Capture->bAlwaysPersistRenderingState = true;
		Capture->bMainViewCamera = true;
		Capture->bMainViewResolution = true;
		Capture->bIgnoreScreenPercentage = true;
		Capture->ShowFlags.SetTemporalAA(false);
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
	// Preserve tonemapping/bloom, but shade only a quarter of the color pixels.
	ColorCapture->MainViewResolutionDivisor = FIntPoint(2, 2);
	ColorCapture->ShowFlags.SetLighting(false);
	ColorCapture->ShowFlags.SetDynamicShadows(false);
	ColorCapture->ShowFlags.SetGlobalIllumination(false);
	ColorCapture->ShowFlags.SetLumenGlobalIllumination(false);
	ColorCapture->ShowFlags.SetLumenReflections(false);
	ColorCapture->ShowFlags.SetScreenSpaceReflections(false);
	ColorCapture->ShowFlags.SetAmbientOcclusion(false);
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
	SetCaptureActive(PreservationWorlds.Contains(GetWorld()));
}

void ATerHitColorActor::SetPreservationActive(UWorld* World, bool bActive)
{
	if (!World || PreservationWorlds.Contains(World) == bActive) return;
	if (bActive) PreservationWorlds.Add(World);
	else PreservationWorlds.Remove(World);
	if (const auto* Entry = ActiveCaptures.Find(World))
	{
		if (ATerHitColorActor* Capture = Entry->Get()) Capture->SetCaptureActive(bActive);
	}
}

void ATerHitColorActor::SetCaptureActive(bool bActive)
{
	bCaptureActive = bActive;
	bExperimentalActive = false;
	if (Profile && Profile->CaptureSettings)
	{
		static const FName ActiveName(TEXT("CaptureActive"));
		GetWorld()->GetParameterCollectionInstance(Profile->CaptureSettings)->SetScalarParameterValue(ActiveName, bActive ? 1.f : 0.f);
	}
	for (const auto& Entry : Effects)
	{
		if (UNiagaraComponent* Effect = Entry.Get())
		{
			Effect->SetRenderInMainPass(true);
			Effect->SetVisibleInSceneCaptureOnly(bActive);
		}
	}
	if (ExperimentalPass) ExperimentalPass->Update({}, nullptr);
	// A fresh deferred capture must be scheduled before compositing on entry.
	Composite->BlendWeight = 0.f;
}

ATerHitColorActor* ATerHitColorActor::GetOrCreate(UWorld* World, UTerHitColorProfile* InProfile)
{
	if (!World || !InProfile || !InProfile->CompositeMaterial || !InProfile->DepthTarget
		|| !InProfile->ColorTarget || !InProfile->CaptureSettings || World->IsNetMode(NM_DedicatedServer)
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
	Component->SetRenderInMainPass(!bExperimentalActive);
	Component->SetVisibleInSceneCaptureOnly(bCaptureActive && !bExperimentalActive);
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
			if (Effect)
			{
				Effect->SetRenderInMainPass(true);
				Effect->SetVisibleInSceneCaptureOnly(false);
				ColorCapture->RemoveShowOnlyComponent(Effect);
			}
			Effects.RemoveAtSwap(Index);
		}
	}
	if (Effects.IsEmpty())
	{
		if (ExperimentalPass) ExperimentalPass->Update({}, nullptr);
		Composite->BlendWeight = 0.f;
		ColorCapture->ClearShowOnlyComponents();
		SetActorTickEnabled(false);
		return;
	}
	if (!bCaptureActive) return;
	const int32 PassMode = CVarHitSmallPass.GetValueOnGameThread();
	bool bUseSmallPass = PassMode == 1 || PassMode == 2;
	// RegisterEffect receives only the profile's ColorSystem layers; opaque debris and
	// lights remain in SceneSystem. Mode 2 also supports overlapping hit sizes/types.
	if (PassMode == 1)
	{
		for (const auto& Entry : Effects)
		{
			const UNiagaraComponent* Effect = Entry.Get();
			bUseSmallPass &= Effect && Effect->GetAsset()
				&& Effect->GetAsset()->GetFName() == TEXT("NS_TerHit_Unarmored_Small_Color");
		}
	}
	TArray<FPrimitiveComponentId> Selected;
	if (bExperimentalActive != bUseSmallPass)
	{
		GetWorld()->GetParameterCollectionInstance(Profile->CaptureSettings)->SetScalarParameterValue(TEXT("CaptureActive"), bUseSmallPass ? 0.f : 1.f);
	}
	for (const auto& Entry : Effects)
	{
		if (UNiagaraComponent* Effect = Entry.Get())
		{
			if (bExperimentalActive != bUseSmallPass)
			{
				Effect->SetVisibleInSceneCaptureOnly(!bUseSmallPass);
				Effect->SetRenderInMainPass(!bUseSmallPass);
			}
			if (bUseSmallPass) Selected.Add(Effect->GetPrimitiveSceneId());
		}
	}
	bExperimentalActive = bUseSmallPass;
	if (bUseSmallPass)
	{
		if (!ExperimentalPass) ExperimentalPass = FSceneViewExtensions::NewExtension<FTerHitColorPass>(GetWorld());
		ExperimentalPass->Update(Selected, Profile->ColorTarget);
		Composite->BlendWeight = 1.f;
		return;
	}
	if (ExperimentalPass) ExperimentalPass->Update({}, nullptr);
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
	SetCaptureActive(false);
	ExperimentalPass.Reset();
	PreservationWorlds.Remove(GetWorld());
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
