#include "Camera/TerPlayerCameraManager.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

ATerPlayerCameraManager::ATerPlayerCameraManager(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultFOV = TER_CAMERA_DEFAULT_FOV;
	ViewPitchMin = TER_CAMERA_DEFAULT_PITCH_MIN;
	ViewPitchMax = TER_CAMERA_DEFAULT_PITCH_MAX;
}

void ATerPlayerCameraManager::DisplayDebug(UCanvas* Canvas, const FDebugDisplayInfo& DebugDisplay, float& YL, float& YPos)
{
	check(Canvas);

	FDisplayDebugManager& DisplayDebugManager = Canvas->DisplayDebugManager;
	DisplayDebugManager.SetFont(GEngine->GetSmallFont());
	DisplayDebugManager.SetDrawColor(FColor::Yellow);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("TerPlayerCameraManager: %s"), *GetNameSafe(this)));

	Super::DisplayDebug(Canvas, DebugDisplay, YL, YPos);

	const APawn* Pawn = PCOwner ? PCOwner->GetPawn() : nullptr;
	if (const UTerCameraComponent* CameraComponent = UTerCameraComponent::FindCameraComponent(Pawn))
	{
		CameraComponent->DrawDebug(Canvas);
	}
}
