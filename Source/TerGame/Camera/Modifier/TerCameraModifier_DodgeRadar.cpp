#include "Camera/Modifier/TerCameraModifier_DodgeRadar.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Component/TerLockOnTarget.h"
#include "Physics/TerPhysics.h"
#include "VFX/TerDodgeRadarLabelActor.h"

UTerCameraModifier_DodgeRadar::UTerCameraModifier_DodgeRadar()
{
    Priority = 111;
    DisableModifier(true);
}

FVector UTerCameraModifier_DodgeRadar::GetFeetLocation(const AActor* Actor)
{
    if (const ACharacter* Character = Cast<ACharacter>(Actor))
    {
        FVector Feet = Character->GetCapsuleComponent()->GetComponentLocation();
        Feet.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
        if (Movement && Movement->CurrentFloor.IsWalkableFloor())
        {
            Feet.Z = Movement->CurrentFloor.HitResult.ImpactPoint.Z;
        }
        return Feet;
    }
    return Actor->GetActorLocation();
}

void UTerCameraModifier_DodgeRadar::Play(
    APawn* Pawn, const FTerDodgeRadarSettings& InSettings, AActor* DodgeTarget)
{
    if (!InSettings.bEnabled)
    {
        Stop();
        return;
    }
    if (!Pawn || !InSettings.Material || !InSettings.Material->IsPostProcessMaterial() || !GetWorld())
    {
        return;
    }
    const float Now = GetWorld()->GetTimeSeconds();
    const bool bContinuing = Material && PlayerPawn.Get() == Pawn;
    const float ContinuingAge = bContinuing
        ? FMath::Min(Now - StartTime, RadarSettings.GetRevealEnd()) : 0.0f;
    RadarSettings = InSettings;
    PlayerPawn = Pawn;
    LastDodgeTarget = DodgeTarget;
    if (!bContinuing)
    {
        LabelDirection = Pawn->GetActorForwardVector().GetSafeNormal2D();
    }
    StartTime = Now - FMath::Min(ContinuingAge, RadarSettings.GetRevealEnd());
    if (!Material || Material->Parent != RadarSettings.Material)
    {
        Material = UMaterialInstanceDynamic::Create(RadarSettings.Material, this);
        PostProcess.WeightedBlendables.Array.Reset(1);
        PostProcess.WeightedBlendables.Array.Emplace(1.0f, Material);
    }
    TextureOrigin = GetFeetLocation(Pawn);
    LastPlayerCenter = FVector(UE_BIG_NUMBER);
    LastRingProgress = FVector(-1.0);
    LastOpacity = -1.0f;
    LastTargetCount = INDEX_NONE;
    TargetPixels.Reset();
    ConfigureMaterial();
    InitializeDistanceLabels();
    RefreshTargets(TextureOrigin);
    NextSearchTime = Now + FMath::Max(0.05f, RadarSettings.SearchInterval);
    EnableModifier();
}

void UTerCameraModifier_DodgeRadar::InitializeDistanceLabels()
{
    if (!RadarSettings.DistanceLabelClass)
    {
        DestroyDistanceLabels();
        return;
    }
    bool bReuse = DistanceLabels.Num() == 6;
    for (const FDistanceLabel& Label : DistanceLabels)
    {
        bReuse &= Label.Actor.IsValid() && Label.Actor->GetClass() == RadarSettings.DistanceLabelClass;
    }
    if (!bReuse)
    {
        DestroyDistanceLabels();
        FActorSpawnParameters Spawn;
        Spawn.Owner = PlayerPawn.Get();
        Spawn.ObjectFlags |= RF_Transient;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        DistanceLabels.Reserve(6);
        for (int32 Index = 0; Index < 6; ++Index)
        {
            ATerDodgeRadarLabelActor* Actor = GetWorld()->SpawnActor<ATerDodgeRadarLabelActor>(
                RadarSettings.DistanceLabelClass, TextureOrigin, FRotator::ZeroRotator, Spawn);
            FDistanceLabel& Label = DistanceLabels.AddDefaulted_GetRef();
            Label.Actor = Actor;
            if (Actor)
            {
                // BP의 배치/각도를 생성 시 한 번 보존하고, 표시 면의 카메라 회전만 별도로 적용한다.
                TInlineComponentArray<UPrimitiveComponent*, 4> Components(Actor);
                for (UPrimitiveComponent* Component : Components)
                {
                    if (Component->IsA<UTextRenderComponent>() || Component->IsA<UStaticMeshComponent>())
                    {
                        Label.Visuals.Add({Component,
                            Actor->GetActorQuat().Inverse() * Component->GetComponentQuat()});
                    }
                }
            }
        }
    }
    FNumberFormattingOptions Format;
    Format.SetUseGrouping(false).SetMaximumFractionalDigits(1);
    for (int32 Ring = 0; Ring < 3; ++Ring)
    {
        const FText Text = FText::Format(NSLOCTEXT("DodgeRadar", "DistanceMeters", "{0}m"),
            FText::AsNumber(RadarSettings.RingRadiiMeters[Ring], &Format));
        for (int32 Side = 0; Side < 2; ++Side)
        {
            FDistanceLabel& Label = DistanceLabels[Ring * 2 + Side];
            Label.GroundProbe = FVector(UE_BIG_NUMBER);
            Label.NextGroundProbeTime = 0.0f;
            Label.bHasGround = false;
            if (Label.Actor.IsValid())
            {
                Label.Actor->SetDistanceText(Text);
                Label.Actor->SetActorHiddenInGame(true);
            }
        }
    }
}

void UTerCameraModifier_DodgeRadar::UpdateDistanceLabels(
    const FVector& Center, const FVector& Progress, const FVector& CameraLocation, const bool bVisible)
{
    if (DistanceLabels.IsEmpty())
    {
        return;
    }
    if (bVisible && LastDodgeTarget.IsValid())
    {
        const FVector TowardTarget = (LastDodgeTarget->GetActorLocation() - Center).GetSafeNormal2D();
        if (!TowardTarget.IsNearlyZero())
        {
            LabelDirection = TowardTarget;
        }
    }
    const FQuat LayoutRotation = LabelDirection.Rotation().Quaternion();
    FCollisionObjectQueryParams GroundObjects;
    GroundObjects.AddObjectTypesToQuery(ECC_WorldStatic);
    GroundObjects.AddObjectTypesToQuery(ECC_WorldDynamic);
    GroundObjects.AddObjectTypesToQuery(TerObjectType::Obstacle);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(DodgeRadarLabelGround), false, PlayerPawn.Get());
    const float Now = GetWorld()->GetTimeSeconds();
    for (int32 Index = 0; Index < DistanceLabels.Num(); ++Index)
    {
        FDistanceLabel& Label = DistanceLabels[Index];
        ATerDodgeRadarLabelActor* Actor = Label.Actor.Get();
        if (!Actor)
        {
            continue;
        }
        bool bShow = bVisible && Progress[Index / 2] >= 1.0;
        if (bShow)
        {
            const double Radius = RadarSettings.RingRadiiMeters[Index / 2] * 100.0;
            FVector Location = Center + LabelDirection * (Index % 2 == 0 ? Radius : -Radius);
            if (Location != Label.GroundProbe || Now >= Label.NextGroundProbeTime)
            {
                // 이동 시 즉시, 정지 중에는 낮은 빈도로 바닥 높이를 확인해 동적 지형도 반영한다.
                const float Height = FMath::Max(1.0f, RadarSettings.GroundHeightTolerance) + 50.0f;
                FHitResult Ground;
                Label.bHasGround = GetWorld()->LineTraceSingleByObjectType(Ground,
                    Location + FVector(0.0, 0.0, Height), Location - FVector(0.0, 0.0, Height), GroundObjects, Query);
                Label.GroundZ = Ground.ImpactPoint.Z;
                Label.GroundProbe = Location;
                Label.NextGroundProbeTime = Now + 0.2f;
            }
            bShow = Label.bHasGround;
            if (bShow)
            {
                Location.Z = Label.GroundZ + RadarSettings.DistanceLabelHeight;
                // BP 로컬 오프셋은 대상 방향의 기준선에 적용하고, 표시 면만 카메라를 향하게 한다.
                if (!Actor->GetActorLocation().Equals(Location, 0.01)
                    || !Actor->GetActorQuat().Equals(LayoutRotation, 0.00001))
                {
                    Actor->SetActorLocationAndRotation(Location, LayoutRotation);
                }
                for (const FLabelVisual& Visual : Label.Visuals)
                {
                    UPrimitiveComponent* Component = Visual.Component.Get();
                    if (!Component)
                    {
                        continue;
                    }
                    const FVector TowardCamera = (CameraLocation - Component->GetComponentLocation()).GetSafeNormal2D();
                    if (!TowardCamera.IsNearlyZero())
                    {
                        const FQuat Facing = TowardCamera.Rotation().Quaternion() * Visual.AuthoredRotation;
                        if (!Component->GetComponentQuat().Equals(Facing, 0.00001))
                        {
                            Component->SetWorldRotation(Facing);
                        }
                    }
                }
            }
        }
        if (Actor->IsHidden() == bShow)
        {
            Actor->SetActorHiddenInGame(!bShow);
        }
    }
}

void UTerCameraModifier_DodgeRadar::DestroyDistanceLabels()
{
    for (const FDistanceLabel& Label : DistanceLabels)
    {
        if (ATerDodgeRadarLabelActor* Actor = Label.Actor.Get())
        {
            Actor->Destroy();
        }
    }
    DistanceLabels.Reset();
}

void UTerCameraModifier_DodgeRadar::ConfigureMaterial()
{
    Material->SetVectorParameterValue(TEXT("WorldOrigin"), FLinearColor(TextureOrigin));
    Material->SetVectorParameterValue(TEXT("RingRadii"), FLinearColor(RadarSettings.RingRadiiMeters * 100.0));
    Material->SetVectorParameterValue(TEXT("RingBrightness"), FLinearColor(RadarSettings.RingBrightness));
    Material->SetVectorParameterValue(TEXT("RingColor"), RadarSettings.RingColor);
    Material->SetVectorParameterValue(TEXT("IndicatorColor"), RadarSettings.IndicatorColor);
    Material->SetScalarParameterValue(TEXT("RingWidth"), FMath::Max(0.1f, RadarSettings.RingWidth));
    Material->SetScalarParameterValue(TEXT("IndicatorStart"), FMath::Max(0.0f, RadarSettings.IndicatorStart));
    Material->SetScalarParameterValue(TEXT("IndicatorWidth"), FMath::Max(1.0f, RadarSettings.IndicatorWidth));
    Material->SetScalarParameterValue(TEXT("SearchRadius"), RadarSettings.EnemyRadiusMeters * 100.0f);
    Material->SetScalarParameterValue(TEXT("GroundHeight"), FMath::Max(1.0f, RadarSettings.GroundHeightTolerance));
    Material->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
}

void UTerCameraModifier_DodgeRadar::RefreshTargets(const FVector& Center)
{
    OverlapScratch.Reset();
    TargetScratch.Reset();
    Targets.Reset();
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    // 프로젝트의 적 캡슐/피격 영역은 기본 Pawn이 아닌 전용 Enemy 오브젝트 채널을 사용한다.
    Objects.AddObjectTypesToQuery(TerObjectType::Enemy);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(DodgeRadarTargets), false, PlayerPawn.Get());
    GetWorld()->OverlapMultiByObjectType(OverlapScratch, Center, FQuat::Identity, Objects,
        FCollisionShape::MakeSphere(FMath::Max(10.0f, RadarSettings.EnemyRadiusMeters * 100.0f)), Query);
    for (const FOverlapResult& Hit : OverlapScratch)
    {
        APawn* Target = Cast<APawn>(Hit.GetActor());
        const ITerLockOnTarget* LockOn = Cast<ITerLockOnTarget>(Target);
        FVector Location;
        if (Target && Target != PlayerPawn.Get() && LockOn && LockOn->TryGetLockOnLocation(Location)
            && !TargetScratch.Contains(Target))
        {
            Targets.Add({Target, Target->FindComponentByClass<UTerCombatComponent>()});
            TargetScratch.Add(Target);
        }
    }
}

void UTerCameraModifier_DodgeRadar::UpdateTargetTexture()
{
    const int32 RequiredWidth = FMath::RoundUpToPowerOfTwo(FMath::Max(1, Targets.Num()));
    bool bChanged = TargetPixels.Num() != TextureWidth;
    if (!TargetTexture || RequiredWidth > TextureWidth)
    {
        TextureWidth = RequiredWidth;
        TargetTexture = UTexture2D::CreateTransient(TextureWidth, 1, PF_A32B32G32R32F);
        TargetTexture->SRGB = false;
        TargetTexture->Filter = TF_Nearest;
        TargetTexture->AddressX = TA_Clamp;
        TargetTexture->AddressY = TA_Clamp;
        TargetTexture->UpdateResource();
        Material->SetTextureParameterValue(TEXT("Targets"), TargetTexture);
        Material->SetScalarParameterValue(TEXT("TextureWidth"), TextureWidth);
        bChanged = true;
    }
    TargetPixels.SetNumZeroed(TextureWidth);
    for (int32 Index = 0; Index < TextureWidth; ++Index)
    {
        const FTrackedTarget* Tracked = Targets.IsValidIndex(Index) ? &Targets[Index] : nullptr;
        const APawn* Target = Tracked ? Tracked->Pawn.Get() : nullptr;
        const UTerCombatComponent* Combat = Tracked ? Tracked->Combat.Get() : nullptr;
        FVector4f Pixel(0.0f, 0.0f, 0.0f, 0.0f);
        if (Target && (!Combat || !Combat->IsDead()))
        {
            const FVector Feet = GetFeetLocation(Target) - TextureOrigin;
            Pixel = FVector4f(Feet.X, Feet.Y, Feet.Z, 1.0f);
        }
        if (TargetPixels[Index] != Pixel)
        {
            TargetPixels[Index] = Pixel;
            bChanged = true;
        }
    }
    if (LastTargetCount != Targets.Num())
    {
        Material->SetScalarParameterValue(TEXT("TargetCount"), Targets.Num());
        LastTargetCount = Targets.Num();
    }
    if (!bChanged)
    {
        return;
    }
    // 비동기 업로드가 끝날 때까지 별도 복사본을 소유한다. 콜백은 UObject에 접근하지 않는다.
    const uint32 RegionBytes = Align(uint32(sizeof(FUpdateTextureRegion2D)), uint32(16));
    const uint32 DataBytes = TextureWidth * sizeof(FVector4f);
    uint8* Upload = static_cast<uint8*>(FMemory::Malloc(RegionBytes + DataBytes));
    FUpdateTextureRegion2D* Region = new (Upload) FUpdateTextureRegion2D(0, 0, 0, 0, TextureWidth, 1);
    uint8* Pixels = Upload + RegionBytes;
    FMemory::Memcpy(Pixels, TargetPixels.GetData(), DataBytes);
    TargetTexture->UpdateTextureRegions(0, 1, Region, DataBytes, sizeof(FVector4f), Pixels,
        [](uint8*, const FUpdateTextureRegion2D* Regions)
        {
            FMemory::Free(const_cast<FUpdateTextureRegion2D*>(Regions));
        });
}

bool UTerCameraModifier_DodgeRadar::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
    const UWorld* World = GetWorld();
    const APlayerController* Player = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
    if (!World || !Material || !PlayerPawn.IsValid() || !Player || Player->GetPawn() != PlayerPawn.Get())
    {
        Stop();
        return false;
    }
    const float Now = World->GetTimeSeconds();
    const float Age = Now - StartTime;
    if (Age >= RadarSettings.GetEndTime())
    {
        Stop();
        return false;
    }
    // 꺼진 블링크 구간은 시간 확인만 유지하고 공간 검색·업로드·PP 패스를 생략한다.
    const float Opacity = RadarSettings.GetOpacity(Age);
    const FVector Center = GetFeetLocation(PlayerPawn.Get());
    const FVector Progress = RadarSettings.GetRingProgress(Age);
    UpdateDistanceLabels(Center, Progress, InOutPOV.Location, Opacity > 0.0f);
    if (Opacity <= 0.0f)
    {
        return false;
    }
    if (Center != LastPlayerCenter)
    {
        static const FName PlayerCenterName(TEXT("PlayerCenter"));
        Material->SetVectorParameterValue(PlayerCenterName, FLinearColor(Center - TextureOrigin));
        LastPlayerCenter = Center;
    }
    if (Now >= NextSearchTime)
    {
        RefreshTargets(Center);
        NextSearchTime = Now + FMath::Max(0.05f, RadarSettings.SearchInterval);
    }
    UpdateTargetTexture();
    if (Progress != LastRingProgress)
    {
        static const FName ProgressName(TEXT("RingProgress"));
        Material->SetVectorParameterValue(ProgressName, FLinearColor(Progress));
        LastRingProgress = Progress;
    }
    if (Opacity != LastOpacity)
    {
        static const FName OpacityName(TEXT("Opacity"));
        Material->SetScalarParameterValue(OpacityName, Opacity);
        LastOpacity = Opacity;
    }
    CameraOwner->AddCachedPPBlend(PostProcess, 1.0f);
    return false;
}

void UTerCameraModifier_DodgeRadar::Stop()
{
    DestroyDistanceLabels();
    Material = nullptr;
    TargetTexture = nullptr;
    RadarSettings = FTerDodgeRadarSettings();
    PostProcess.WeightedBlendables.Array.Reset();
    PlayerPawn.Reset();
    LastDodgeTarget.Reset();
    LabelDirection = FVector::ForwardVector;
    Targets.Reset();
    TargetPixels.Reset();
    TextureWidth = 0;
    DisableModifier(true);
}
