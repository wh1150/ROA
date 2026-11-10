#include "TerAnimNotifyState_Afterimage.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "VFX/TerPlayerAfterimageComponent.h"

UTerAnimNotifyState_Afterimage::UTerAnimNotifyState_Afterimage()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = true;
#endif
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotifyState_Afterimage::NotifyBegin(USkeletalMeshComponent* MeshComp,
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
		Afterimages->BeginAfterimageWindow(this, SpawnInterval, Lifetime, MaterialOverride.Get());
	}
}

#if WITH_EDITOR
void UTerAnimNotifyState_Afterimage::NotifyTick(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	UpdatePreview(MeshComp);
}

void UTerAnimNotifyState_Afterimage::UpdatePreview(USkeletalMeshComponent* MeshComp)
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
	Afterimages->UpdatePreviewWindow(MeshComp, this, SpawnInterval, Lifetime, MaterialOverride.Get());
}
#endif

void UTerAnimNotifyState_Afterimage::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerPlayerAfterimageComponent* Afterimages = Owner ? Owner->FindComponentByClass<UTerPlayerAfterimageComponent>() : nullptr)
	{
		Afterimages->EndAfterimageWindow(this);
	}
}
