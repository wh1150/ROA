#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"

#include "Camera/TerPlayerCameraManager.h"
#include "Player/TerPlayerController.h"
#include "Suget/TerSuget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "SceneView.h"
#include "UnrealClient.h"

UWorld* FTerScreenEffectContext::GetEffectWorld() const
{
	return Runtime ? Runtime->GetWorld() : nullptr;
}

APawn* FTerScreenEffectContext::GetTargetPawn() const
{
	return Playback ? Playback->Target.Get() : nullptr;
}

bool FTerScreenEffectContext::GetFocusLocation(ETerScreenEffectFocusSource Source, FVector& OutLocation) const
{
	if (!Playback)
	{
		return false;
	}
	if (Source == ETerScreenEffectFocusSource::ImpactPoint)
	{
		if (!Playback->bHasImpactPoint)
		{
			return false;
		}
		OutLocation = Playback->ImpactPoint;
		return true;
	}
	if (!Playback->bHasFocus)
	{
		return false;
	}
	OutLocation = Playback->FocusLocation;
	return true;
}

bool FTerScreenEffectContext::GetTargetBounds(APawn* Target, FBox& Bounds) const
{
	const ACharacter* Character = Cast<ACharacter>(Target);
	const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh)
	{
		return false;
	}
	Bounds = Mesh->Bounds.GetBox();
	return true;
}

bool FTerScreenEffectContext::GetProjection(FMatrix& ViewProjection, FIntRect& ViewRect) const
{
	const ULocalPlayer* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
	if (!POV || !LocalPlayer || !LocalPlayer->ViewportClient || !LocalPlayer->ViewportClient->Viewport)
	{
		return false;
	}

	FSceneViewProjectionData Projection;
	FViewport* Viewport = LocalPlayer->ViewportClient->Viewport;
	const FIntPoint ViewportSize = Viewport->GetSizeXY();
	const FIntRect Rect(
		FIntPoint(LocalPlayer->Origin.X * ViewportSize.X, LocalPlayer->Origin.Y * ViewportSize.Y),
		FIntPoint((LocalPlayer->Origin.X + LocalPlayer->Size.X) * ViewportSize.X,
			(LocalPlayer->Origin.Y + LocalPlayer->Size.Y) * ViewportSize.Y));
	if (Rect.Width() <= 0 || Rect.Height() <= 0)
	{
		return false;
	}

	Projection.SetViewRectangle(Rect);
	FMinimalViewInfo View = *POV;
	FMinimalViewInfo::CalculateProjectionMatrixGivenView(View,
		LocalPlayer->AspectRatioAxisConstraint, Viewport, Projection);
	FMatrix ViewMatrix;
	FMatrix ProjectionMatrix;
	UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View,
		TOptional<FMatrix>(Projection.ProjectionMatrix), ViewMatrix, ProjectionMatrix, ViewProjection);
	ViewRect = Projection.GetConstrainedViewRect();
	return ViewRect.Width() > 0 && ViewRect.Height() > 0;
}

FRotator FTerScreenEffectContext::GetCameraRotation() const
{
	return Camera ? Camera->GetCameraRotation() : FRotator::ZeroRotator;
}

void FTerScreenEffectContext::SubmitPostProcess(FPostProcessSettings& Settings, float Weight) const
{
	if (Camera)
	{
		Camera->AddCachedPPBlend(Settings, Weight);
	}
}

AActor* FTerScreenEffectContext::GetActiveSuget() const
{
	const APawn* Pawn = GetTargetPawn();
	const ATerPlayerController* Player = Pawn ? Cast<ATerPlayerController>(Pawn->GetController()) : nullptr;
	return Player ? Player->GetActiveSuget() : nullptr;
}
