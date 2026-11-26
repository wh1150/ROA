#include "TerAnimNotifyState_PlayerAfterimage.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NiagaraSystem.h"
#include "VFX/TerAfterimagePreset.h"
#include "VFX/TerPlayerAfterimageComponent.h"

UTerAnimNotifyState_PlayerAfterimage::UTerAnimNotifyState_PlayerAfterimage()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = true;
#endif
	bIsNativeBranchingPoint = true;
}

FTerAfterimageSettings UTerAnimNotifyState_PlayerAfterimage::GetSettings() const
{
	if (Preset)
	{
		return Preset->Settings;
	}
	FTerAfterimageSettings Settings;
	Settings.Type = Type;
	Settings.SpawnTiming = SpawnTiming;
	Settings.LifetimeTiming = LifetimeTiming;
	Settings.MaterialOverride = MaterialOverride;
	Settings.NiagaraOverride = NiagaraOverride;
	Settings.DissolveNiagara = DissolveNiagara;
	Settings.DissolveStartTime = DissolveStartTime;
	return Settings;
}

void UTerAnimNotifyState_PlayerAfterimage::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
#if WITH_EDITOR
	if (MeshComp && MeshComp->GetWorld() && MeshComp->GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		UpdatePreview(MeshComp);
		return;
	}
#endif
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerPlayerAfterimageComponent* Afterimages = Owner ? Owner->FindComponentByClass<UTerPlayerAfterimageComponent>() : nullptr)
	{
		Afterimages->BeginSettingsWindow(this, GetSettings());
	}
}

#if WITH_EDITOR
void UTerAnimNotifyState_PlayerAfterimage::NotifyTick(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	UpdatePreview(MeshComp);
}

void UTerAnimNotifyState_PlayerAfterimage::UpdatePreview(USkeletalMeshComponent* MeshComp)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (!Owner || !MeshComp->GetWorld() || MeshComp->GetWorld()->WorldType != EWorldType::EditorPreview)
	{
		return;
	}
	UTerPlayerAfterimageComponent* Afterimages = Owner->FindComponentByClass<UTerPlayerAfterimageComponent>();
	if (!Afterimages)
	{
		Afterimages = NewObject<UTerPlayerAfterimageComponent>(Owner, NAME_None, RF_Transient);
		Afterimages->RegisterComponent();
	}
	Afterimages->UpdatePreviewWindow(MeshComp, this, GetSettings());
}
#endif

void UTerAnimNotifyState_PlayerAfterimage::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerPlayerAfterimageComponent* Afterimages = Owner ? Owner->FindComponentByClass<UTerPlayerAfterimageComponent>() : nullptr)
	{
		Afterimages->EndAfterimageWindow(this);
	}
}
