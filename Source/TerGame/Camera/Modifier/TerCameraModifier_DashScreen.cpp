#include "Camera/Modifier/TerCameraModifier_DashScreen.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneView.h"
#include "UnrealClient.h"

UTerCameraModifier_DashScreen::UTerCameraModifier_DashScreen()
{
    Priority = 110;
    DisableModifier(true);
}

FVector2D UTerCameraModifier_DashScreen::GetDirectionAxis(
    const FVector& Direction, const FRotator& CameraRotation)
{
    const FRotationMatrix Basis(FRotator(0.0f, CameraRotation.Yaw, 0.0f));
    const float Forward = FVector::DotProduct(Direction, Basis.GetUnitAxis(EAxis::X));
    const float Right = FVector::DotProduct(Direction, Basis.GetUnitAxis(EAxis::Y));
    return FMath::Abs(Right) >= FMath::Abs(Forward)
        ? FVector2D(Right >= 0.0f ? 1.0 : -1.0, 0.0)
        : FVector2D(0.0, Forward >= 0.0f ? -1.0 : 1.0);
}

FVector2D UTerCameraModifier_DashScreen::GetEllipseCenter(const FVector2D& PlayerCenter,
    const FVector2D& Axis, const float Offset, const float AspectRatio)
{
    return PlayerCenter - Axis * FVector2D(Offset / AspectRatio, Offset);
}

void UTerCameraModifier_DashScreen::Play(APawn* Pawn, UMaterialInterface* Parent,
    const FVector& Direction, const FTerDashEllipseSettings& Horizontal,
    const FTerDashEllipseSettings& Vertical, const FTerDashScreenProfile& Profile, const bool bPerfect)
{
    if (!Pawn || !Parent || !Parent->IsPostProcessMaterial() || !CameraOwner || !GetWorld())
    {
        return;
    }
    const float Now = GetWorld()->GetTimeSeconds();
    const float PreviousAge = bScreenEffectDriven ? ScreenEffectAge : Now - StartTime;
    const bool bContinuing = Material && PlayerPawn.Get() == Pawn
        && PreviousAge < FMath::Max(ActiveProfile.Blur.Duration, ActiveProfile.Chromatic.Duration);
    if (bContinuing && bPerfectActive && !bPerfect)
    {
        return;
    }
    InitialBlur = bContinuing ? ActiveProfile.Blur.Evaluate(PreviousAge, InitialBlur) * ScreenEffectWeight : 0.0f;
    InitialChromatic = bContinuing
        ? ActiveProfile.Chromatic.Evaluate(PreviousAge, InitialChromatic) * ScreenEffectWeight : 0.0f;
    if (!Material || Material->Parent != Parent)
    {
        const TObjectPtr<UMaterialInstanceDynamic>* Cached = MaterialCache.FindByPredicate(
            [Parent](const UMaterialInstanceDynamic* Candidate)
            {
                return Candidate && Candidate->Parent == Parent;
            });
        Material = Cached ? Cached->Get() : UMaterialInstanceDynamic::Create(Parent, this);
        if (!Cached)
        {
            MaterialCache.Add(Material);
        }
        Settings.WeightedBlendables.Array.Reset(1);
        Settings.WeightedBlendables.Array.Emplace(1.0f, Material);
    }
    PlayerPawn = Pawn;
    DirectionAxis = GetDirectionAxis(Direction, CameraOwner->GetCameraRotation());
    Ellipse = DirectionAxis.X != 0.0 ? Horizontal : Vertical;
    // 과도한 오프셋으로 플레이어 중심이 선명 영역 밖으로 나가지 않도록 제한한다.
    const double Radius = (DirectionAxis.X != 0.0 ? Ellipse.Size.X : Ellipse.Size.Y) * 0.5;
    Ellipse.PlayerOffset = FMath::Clamp(Ellipse.PlayerOffset, 0.0f, float(FMath::Max(0.0, Radius * 0.95)));
    ActiveProfile = Profile;
    StartTime = Now;
    ++ScreenEffectSerial;
    bScreenEffectDriven = false;
    ScreenEffectAge = 0.0f;
    ScreenEffectWeight = 1.0f;
    bPerfectActive = bPerfect;
    LastCenter = FVector2D(-1.0, -1.0);
    LastAspectRatio = -1.0f;
    Material->SetVectorParameterValue(TEXT("EllipseRadii"), FLinearColor(
        FMath::Max(0.005, Ellipse.Size.X * 0.5), FMath::Max(0.005, Ellipse.Size.Y * 0.5), 0.0f));
    Material->SetScalarParameterValue(TEXT("Feather"), FMath::Max(0.01f, Ellipse.Feather));
    LastBlur = -1.0f;
    LastChromatic = -1.0f;
    SetStrengths(InitialBlur, InitialChromatic);
    EnableModifier();
}

bool UTerCameraModifier_DashScreen::GetPlayerCenter(
    const FMinimalViewInfo& POV, FVector2D& Center, float& AspectRatio) const
{
    const ACharacter* Character = Cast<ACharacter>(PlayerPawn.Get());
    const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
    const APlayerController* Player = CameraOwner->GetOwningPlayerController();
    const ULocalPlayer* LocalPlayer = Player ? Player->GetLocalPlayer() : nullptr;
    if (!Mesh || !LocalPlayer || !LocalPlayer->ViewportClient || !LocalPlayer->ViewportClient->Viewport)
    {
        return false;
    }
    FSceneViewProjectionData Projection;
    const FIntPoint ViewportSize = LocalPlayer->ViewportClient->Viewport->GetSizeXY();
    const FIntRect ViewRect(
        FIntPoint(LocalPlayer->Origin.X * ViewportSize.X, LocalPlayer->Origin.Y * ViewportSize.Y),
        FIntPoint((LocalPlayer->Origin.X + LocalPlayer->Size.X) * ViewportSize.X,
            (LocalPlayer->Origin.Y + LocalPlayer->Size.Y) * ViewportSize.Y));
    if (ViewRect.Width() <= 0 || ViewRect.Height() <= 0)
    {
        return false;
    }
    Projection.SetViewRectangle(ViewRect);
    // 현재 Modifier까지 적용된 POV로 투영해 이전 프레임 카메라 캐시와의 오차를 피한다.
    FMinimalViewInfo View = POV;
    FMinimalViewInfo::CalculateProjectionMatrixGivenView(View,
        LocalPlayer->AspectRatioAxisConstraint, LocalPlayer->ViewportClient->Viewport, Projection);
    FMatrix ViewMatrix;
    FMatrix ProjectionMatrix;
    FMatrix ViewProjectionMatrix;
    UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View,
        TOptional<FMatrix>(Projection.ProjectionMatrix),
        ViewMatrix, ProjectionMatrix, ViewProjectionMatrix);
    const FIntRect Rect = Projection.GetConstrainedViewRect();
    if (Rect.Width() <= 0 || Rect.Height() <= 0)
    {
        return false;
    }
    FBox2D Bounds(ForceInit);
    const FBox MeshBounds = Mesh->Bounds.GetBox();
    for (int32 Corner = 0; Corner < 8; ++Corner)
    {
        const FVector Point((Corner & 1) ? MeshBounds.Max.X : MeshBounds.Min.X,
            (Corner & 2) ? MeshBounds.Max.Y : MeshBounds.Min.Y,
            (Corner & 4) ? MeshBounds.Max.Z : MeshBounds.Min.Z);
        FVector2D Screen;
        if (!FSceneView::ProjectWorldToScreen(Point, Rect, ViewProjectionMatrix, Screen))
        {
            return false;
        }
        Bounds += Screen;
    }
    Center = (Bounds.GetCenter() - FVector2D(Rect.Min)) / FVector2D(Rect.Size());
    AspectRatio = float(Rect.Width()) / Rect.Height();
    return true;
}

void UTerCameraModifier_DashScreen::SetStrengths(const float Blur, const float Chromatic)
{
    static const FName BlurName(TEXT("BlurPixels"));
    static const FName ChromaticName(TEXT("ChromaticPixels"));
    if (LastBlur != Blur)
    {
        Material->SetScalarParameterValue(BlurName, Blur);
        LastBlur = Blur;
    }
    if (LastChromatic != Chromatic)
    {
        Material->SetScalarParameterValue(ChromaticName, Chromatic);
        LastChromatic = Chromatic;
    }
}

bool UTerCameraModifier_DashScreen::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
    const UWorld* World = GetWorld();
    if (!World || !Material || !CameraOwner || !PlayerPawn.IsValid())
    {
        Stop();
        return false;
    }
    const APlayerController* Player = CameraOwner->GetOwningPlayerController();
    const float Age = bScreenEffectDriven ? ScreenEffectAge : World->GetTimeSeconds() - StartTime;
    if (!Player || Player->GetPawn() != PlayerPawn.Get()
        || (!bScreenEffectDriven && Age >= FMath::Max(ActiveProfile.Blur.Duration, ActiveProfile.Chromatic.Duration)))
    {
        Stop();
        return false;
    }
    const float Blur = ActiveProfile.Blur.Evaluate(Age, InitialBlur);
    const float Chromatic = ActiveProfile.Chromatic.Evaluate(Age, InitialChromatic);
    SetStrengths(Blur * ScreenEffectWeight, Chromatic * ScreenEffectWeight);
    if (Blur <= 0.0f && Chromatic <= 0.0f)
    {
        return false;
    }
    FVector2D PlayerCenter;
    float AspectRatio;
    if (!GetPlayerCenter(InOutPOV, PlayerCenter, AspectRatio))
    {
        return false;
    }
    const FVector2D Center = GetEllipseCenter(PlayerCenter, DirectionAxis, Ellipse.PlayerOffset, AspectRatio);
    if (Center != LastCenter)
    {
        static const FName CenterName(TEXT("EllipseCenter"));
        Material->SetVectorParameterValue(CenterName, FLinearColor(Center.X, Center.Y, 0.0f));
        LastCenter = Center;
    }
    if (AspectRatio != LastAspectRatio)
    {
        static const FName AspectName(TEXT("ViewportAspect"));
        Material->SetScalarParameterValue(AspectName, AspectRatio);
        LastAspectRatio = AspectRatio;
    }
    CameraOwner->AddCachedPPBlend(Settings, 1.0f);
    return false;
}

void UTerCameraModifier_DashScreen::Stop()
{
    ++ScreenEffectSerial;
    bScreenEffectDriven = false;
    ScreenEffectWeight = 1.0f;
    Material = nullptr;
    Settings.WeightedBlendables.Array.Reset();
    ActiveProfile = FTerDashScreenProfile();
    PlayerPawn.Reset();
    bPerfectActive = false;
    DisableModifier(true);
}
