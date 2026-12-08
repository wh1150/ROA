#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "EditorViewportClient.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "TerHitColorPass.h"
#include "VFX/Hit/TerHitColorActor.h"
#include "VFX/Hit/TerHitColorProfile.h"

namespace TerHitSmallPreview
{
	TWeakObjectPtr<AActor> Actor;
	TSharedPtr<FTerHitColorPass, ESPMode::ThreadSafe> Pass;
	TWeakObjectPtr<UTerHitColorProfile> Profile;

	void Run(const TArray<FString>& Args)
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!World || GEditor->PlayWorld) return;
		if (Pass) Pass->Update({}, nullptr);
		Pass.Reset();
		if (Actor.IsValid()) World->DestroyActor(Actor.Get());
		if (Profile.IsValid()) World->GetParameterCollectionInstance(Profile->CaptureSettings)->SetScalarParameterValue(TEXT("CaptureActive"), 0);
		if (Args.IsEmpty() || Args[0] == TEXT("off")) return;
		const bool bNew = Args[0] == TEXT("new");
		auto* Viewport = GEditor->GetActiveViewport();
		if (!Viewport) return;
		auto* Client = static_cast<FEditorViewportClient*>(Viewport->GetClient());
		Profile = LoadObject<UTerHitColorProfile>(nullptr, TEXT("/Game/Ter/VFX/HitColor/DA_HitColorPreservation.DA_HitColorPreservation"));
		const FString SystemName = Args.Num() > 1 ? Args[1] : TEXT("NS_TerHit_Unarmored_Small_Color");
		const FString SystemPath = FString::Printf(TEXT("/Game/Ter/VFX/HitColor/Systems/%s.%s"), *SystemName, *SystemName);
		auto* System = LoadObject<UNiagaraSystem>(nullptr, *SystemPath);
		if (!Profile.IsValid() || !System) return;
		FActorSpawnParameters Spawn; Spawn.ObjectFlags |= RF_Transient;
		AActor* A = World->SpawnActor<AActor>(Spawn); Actor = A;
		const FRotator Rotation = Client->GetViewRotation();
		const FVector Origin = Client->GetViewLocation();
		auto* Effect = NewObject<UNiagaraComponent>(A);
		Effect->SetAsset(System); Effect->RegisterComponentWithWorld(World);
		Effect->SetWorldLocation(Origin + Rotation.Vector() * 300);
		Effect->Activate(true); Effect->AdvanceSimulation(8, 1.f / 60.f); Effect->SetPaused(true);
		Effect->SetVisibleInSceneCaptureOnly(!bNew);
		Effect->SetRenderInMainPass(!bNew);
		World->GetParameterCollectionInstance(Profile->CaptureSettings)->SetScalarParameterValue(TEXT("CaptureActive"), bNew ? 0 : 1);
		if (bNew)
		{
			Pass = FSceneViewExtensions::NewExtension<FTerHitColorPass>(World);
			Pass->Update({ Effect->GetPrimitiveSceneId() }, Profile->ColorTarget);
		}
		else
		{
			TArray<USceneCaptureComponent2D*> Templates;
			GetMutableDefault<ATerHitColorActor>()->GetComponents(Templates);
			for (auto* Template : Templates)
			{
				auto* Capture = NewObject<USceneCaptureComponent2D>(A, NAME_None, RF_Transient, Template);
				Capture->SetupAttachment(nullptr);
				Capture->ShowFlags = Template->ShowFlags;
				Capture->RegisterComponentWithWorld(World);
				Capture->SetWorldLocationAndRotation(Origin, Rotation); Capture->FOVAngle = Client->ViewFOV;
				const bool bDepth = Capture->CaptureSource == SCS_SceneDepth;
				Capture->TextureTarget = bDepth ? Profile->DepthTarget : Profile->ColorTarget;
				if (!bDepth)
				{
					Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
					Capture->ShowOnlyComponent(Effect);
				}
				Capture->bCaptureEveryFrame = true;
			}
		}
		auto* Composite = NewObject<UPostProcessComponent>(A);
		Composite->bUnbound = true; Composite->Priority = 999; Composite->BlendWeight = 1;
		auto* Material = UMaterialInstanceDynamic::Create(Profile->CompositeMaterial, A);
		Material->SetTextureParameterValue(TEXT("SmallColor"), Profile->ColorTarget);
		Composite->AddOrUpdateBlendable(Material, 1); Composite->RegisterComponentWithWorld(World);
		Client->SetRealtime(true);
		UE_LOG(LogTemp, Display, TEXT("TerHit Small preview: %s, system=%s"), *Args[0], *System->GetPathName());
	}
	FAutoConsoleCommand Command(TEXT("Ter.HitColor.Preview"), TEXT("Transient editor comparison: legacy/new/off. No assets are saved."), FConsoleCommandWithArgsDelegate::CreateStatic(&Run));
}
#endif
