#include "VFX/Hit/TerHitColorTestActor.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"

TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<ATerHitColorTestActor>> ATerHitColorTestActor::ActiveTests;

ATerHitColorTestActor::ATerHitColorTestActor()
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

void ATerHitColorTestActor::BeginPlay()
{
	Super::BeginPlay();
	// This proof uses authored render targets. Reject additional worlds/views rather than sharing buffers.
	if (!bEnableExperiment || !OriginalSystem || !CaptureSystem || !CompositeMaterial
		|| !DepthTarget || !ColorTarget || GetNetMode() == NM_DedicatedServer
		|| !GetGameInstance() || GetGameInstance()->GetLocalPlayers().Num() != 1)
	{
		return;
	}
	for (const auto& Entry : ActiveTests)
	{
		if (Entry.Value.IsValid()) return;
	}
	DepthCapture->TextureTarget = DepthTarget;
	ColorCapture->TextureTarget = ColorTarget;
	CompositeInstance = UMaterialInstanceDynamic::Create(CompositeMaterial, this);
	CompositeInstance->SetTextureParameterValue(TEXT("SmallColor"), ColorTarget);
	Composite->AddOrUpdateBlendable(CompositeInstance, 1.f);
	ActiveTests.Add(GetWorld(), this);
}

ATerHitColorTestActor* ATerHitColorTestActor::FindForSystem(UWorld* World, const UNiagaraSystem* System)
{
	const TWeakObjectPtr<ATerHitColorTestActor>* Entry = ActiveTests.Find(World);
	ATerHitColorTestActor* Test = Entry ? Entry->Get() : nullptr;
	return Test && Test->bEnableExperiment && Test->OriginalSystem == System ? Test : nullptr;
}

void ATerHitColorTestActor::RegisterEffect(UNiagaraComponent* Component)
{
	if (!Component) return;
	Component->SetVisibleInSceneCaptureOnly(true);
	ColorCapture->ShowOnlyComponent(Component);
	Effects.Add(Component);
	SetActorTickEnabled(true);
}

void ATerHitColorTestActor::Tick(float DeltaSeconds)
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

void ATerHitColorTestActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const auto* Entry = ActiveTests.Find(GetWorld()); Entry && Entry->Get() == this)
	{
		ActiveTests.Remove(GetWorld());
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
