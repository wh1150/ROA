#include "Player/Animation/TerAnimNotify_CameraDistortion.h"

#include "Camera/TerPlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void UTerAnimNotify_CameraDistortion::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	const APawn* Pawn = MeshComp ? Cast<APawn>(MeshComp->GetOwner()) : nullptr;
	const UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
	const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!World || !World->IsGameWorld() || !Controller || !Controller->IsLocalController())
	{
		return;
	}
	if (ATerPlayerCameraManager* CameraManager = Cast<ATerPlayerCameraManager>(Controller->PlayerCameraManager))
	{
		CameraManager->PlayCameraDistortion(Material, Duration, Strength, StrengthCurve, StrengthParameterName);
		if (bEnableChromaticAberration)
		{
			CameraManager->PlayChromaticAberration(ChromaticAberrationDuration,
				ChromaticAberrationIntensity, ChromaticAberrationCurve);
		}
	}
}
