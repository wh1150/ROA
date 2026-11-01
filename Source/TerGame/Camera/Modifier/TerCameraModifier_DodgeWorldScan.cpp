#include "Camera/Modifier/TerCameraModifier_DodgeWorldScan.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/MeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Component/TerLockOnTarget.h"
#include "Player/TerPlayerController.h"
#include "Suget/TerSuget.h"
#include "UObject/UObjectIterator.h"

const FName UTerCameraModifier_DodgeWorldScan::ExclusionTag(TEXT("DodgeWorldScan.Exclude"));

UTerCameraModifier_DodgeWorldScan::UTerCameraModifier_DodgeWorldScan()
{
    Priority = 112;
    DisableModifier(true);
}

void UTerCameraModifier_DodgeWorldScan::Play(
    APawn* Pawn, const FTerDodgeWorldScanSettings& InSettings)
{
    if (!InSettings.bEnabled || !Pawn || !GetWorld() || !InSettings.Material
        || !InSettings.Material->IsPostProcessMaterial() || InSettings.GetDuration() <= 0.0f)
    {
        Stop();
        return;
    }
    if (PlayerPawn.Get() != Pawn || !Material || Material->Parent != InSettings.Material)
    {
        Stop();
        PlayerPawn = Pawn;
        if (!InitializeMask())
        {
            Stop();
            return;
        }
        const TObjectPtr<UMaterialInstanceDynamic>* Cached = MaterialCache.FindByPredicate(
            [&InSettings](const UMaterialInstanceDynamic* Candidate)
            {
                return Candidate && Candidate->Parent == InSettings.Material;
            });
        Material = Cached ? Cached->Get() : UMaterialInstanceDynamic::Create(InSettings.Material, this);
        if (!Cached)
        {
            MaterialCache.Add(Material);
        }
        PostProcess.WeightedBlendables.Array.Emplace(1.0f, Material);
        SpawnHandle = GetWorld()->AddOnActorSpawnedHandler(
            FOnActorSpawned::FDelegate::CreateUObject(this, &ThisClass::OnActorSpawned));
    }
    Settings = InSettings;
    ++ScreenEffectSerial;
    bScreenEffectDriven = false;
    ScreenEffectWeight = 1.0f;
    ScreenEffectAge = 0.0f;
    StartTime = GetWorld()->GetTimeSeconds();
    LastProgress = -1.0f;
    LastOpacity = -1.0f;
    // 확산 중심은 성공 순간의 위치다. 이후 카메라/플레이어 이동으로 바꾸지 않는다.
    Material->SetVectorParameterValue(TEXT("WaveOriginWorld"),
        FLinearColor(Pawn->GetActorLocation()));
    Material->SetScalarParameterValue(TEXT("WaveRadiusWorld"),
        FMath::Max(0.1f, Settings.RadiusMeters) * 100.0f);
    Material->SetScalarParameterValue(TEXT("BodyStencil"), MaskStencil);
    Material->SetVectorParameterValue(TEXT("CenterColor"), Settings.CenterColor);
    Material->SetVectorParameterValue(TEXT("FrontColor"), Settings.FrontColor);
    Material->SetScalarParameterValue(TEXT("Progress"), 0.0f);
    Material->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
    EnableModifier();
}

bool UTerCameraModifier_DodgeWorldScan::InitializeMask()
{
    // 인벤토리와 동일하게 사용 중인 스텐실을 피한다. 전체 메시 수집은 효과 최초 진입 시 한 번만 수행한다.
    bool Used[256] = {};
    TArray<UPrimitiveComponent*, TInlineAllocator<8>> TaggedPrimitives;
    for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
    {
        if (It->GetWorld() != GetWorld())
        {
            continue;
        }
        if (It->bRenderCustomDepth)
        {
            Used[FMath::Clamp(It->CustomDepthStencilValue, 0, 255)] = true;
        }
        if (It->ComponentHasTag(ExclusionTag)
            || (It->GetOwner() && It->GetOwner()->ActorHasTag(ExclusionTag)))
        {
            TaggedPrimitives.Add(*It);
        }
    }
    for (int32 Index = 254; Index > 0; --Index)
    {
        if (!Used[Index])
        {
            MaskStencil = Index;
            break;
        }
    }
    if (!MaskStencil)
    {
        UE_LOG(LogTemp, Warning, TEXT("Dodge World Scan skipped: no free Custom Depth stencil."));
        return false;
    }
    for (UPrimitiveComponent* Mesh : TaggedPrimitives)
    {
        if (Mesh->GetOwner() && Mesh->GetOwner()->ActorHasTag(ExclusionTag))
        {
            MaskActor(Mesh->GetOwner());
        }
        else
        {
            MaskPrimitive(Mesh);
        }
    }
    MaskActor(PlayerPawn.Get());
    const ATerPlayerController* Player = Cast<ATerPlayerController>(PlayerPawn->GetController());
    if (Player)
    {
        MaskActor(Player->GetActiveSuget());
    }
    for (TActorIterator<APawn> It(GetWorld()); It; ++It)
    {
        if (IsMaskActor(*It))
        {
            MaskActor(*It);
        }
    }
    return true;
}

bool UTerCameraModifier_DodgeWorldScan::IsMaskActor(const AActor* Actor) const
{
    if (!IsValid(Actor))
    {
        return false;
    }
    // 획득 가능한 적만 거르지 않는다. 락온 불가/사망 상태의 적도 본래 색을 유지해야 한다.
    if (Actor->ActorHasTag(ExclusionTag) || Actor == PlayerPawn.Get() || Actor->IsA<ATerSuget>()
        || Actor->Implements<UTerLockOnTarget>())
    {
        return true;
    }
    AActor* Parent = Actor->GetAttachParentActor();
    return (Parent && MaskedActors.Contains(TWeakObjectPtr<AActor>(Parent)))
        || (Actor->GetOwner() && MaskedActors.Contains(TWeakObjectPtr<AActor>(Actor->GetOwner())));
}

void UTerCameraModifier_DodgeWorldScan::MaskActor(AActor* Actor)
{
    if (!IsValid(Actor) || MaskedActors.Contains(Actor))
    {
        return;
    }
    TArray<AActor*> Actors;
    Actors.Add(Actor);
    Actor->GetAttachedActors(Actors, false, true);
    for (AActor* Item : Actors)
    {
        if (!IsValid(Item))
        {
            continue;
        }
        MaskedActors.Add(Item);
        TInlineComponentArray<UPrimitiveComponent*, 4> Meshes(Item);
        for (UPrimitiveComponent* Mesh : Meshes)
        {
            MaskPrimitive(Mesh);
        }
    }
}

void UTerCameraModifier_DodgeWorldScan::MaskPrimitive(UPrimitiveComponent* Mesh)
{
    if (!IsValid(Mesh) || (!Mesh->IsA<UMeshComponent>() && !Mesh->IsA<UTextRenderComponent>())
        || !Mesh->bRenderInMainPass || MaskedPrimitives.Contains(Mesh))
    {
        return;
    }
    PrimitiveMasks.Add({Mesh, Mesh->bRenderCustomDepth != 0, Mesh->CustomDepthStencilValue,
        Mesh->CustomDepthStencilWriteMask});
    MaskedPrimitives.Add(Mesh);
    Mesh->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_Default);
    Mesh->SetCustomDepthStencilValue(MaskStencil);
    Mesh->SetRenderCustomDepth(true);
}

void UTerCameraModifier_DodgeWorldScan::OnActorSpawned(AActor* Actor)
{
    // Spawn 중에는 무기 부착/컴포넌트 구성이 끝나지 않을 수 있어 다음 카메라 갱신에서 처리한다.
    PendingActors.Add(Actor);
}

void UTerCameraModifier_DodgeWorldScan::UpdatePendingMasks()
{
    for (const TWeakObjectPtr<AActor>& Actor : PendingActors)
    {
        if (IsMaskActor(Actor.Get()))
        {
            MaskActor(Actor.Get());
        }
        else if (Actor.IsValid())
        {
            TInlineComponentArray<UPrimitiveComponent*, 4> Meshes(Actor.Get());
            for (UPrimitiveComponent* Mesh : Meshes)
            {
                if (Mesh->ComponentHasTag(ExclusionTag))
                {
                    MaskPrimitive(Mesh);
                }
            }
        }
    }
    PendingActors.Reset();
}

bool UTerCameraModifier_DodgeWorldScan::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
    const APlayerController* Player = CameraOwner
        ? CameraOwner->GetOwningPlayerController() : nullptr;
    if (!GetWorld() || !Material || !PlayerPawn.IsValid() || !Player
        || Player->GetPawn() != PlayerPawn.Get())
    {
        Stop();
        return false;
    }
    const float Age = bScreenEffectDriven ? ScreenEffectAge : GetWorld()->GetTimeSeconds() - StartTime;
    if (!bScreenEffectDriven && Age >= Settings.GetDuration())
    {
        Stop();
        return false;
    }
    UpdatePendingMasks();
    const float Progress = Settings.GetProgress(Age);
    const float Opacity = Settings.GetOpacity(Age) * ScreenEffectWeight;
    if (LastProgress != Progress)
    {
        static const FName ProgressName(TEXT("Progress"));
        Material->SetScalarParameterValue(ProgressName, Progress);
        LastProgress = Progress;
    }
    if (LastOpacity != Opacity)
    {
        static const FName OpacityName(TEXT("Opacity"));
        Material->SetScalarParameterValue(OpacityName, Opacity);
        LastOpacity = Opacity;
    }
    if (Progress > 0.0f && Opacity > 0.0f)
    {
        CameraOwner->AddCachedPPBlend(PostProcess, 1.0f);
    }
    return false;
}

void UTerCameraModifier_DodgeWorldScan::Stop()
{
    ++ScreenEffectSerial;
    bScreenEffectDriven = false;
    ScreenEffectWeight = 1.0f;
    if (GetWorld() && SpawnHandle.IsValid())
    {
        GetWorld()->RemoveOnActorSpawnedHandler(SpawnHandle);
    }
    SpawnHandle.Reset();
    for (const FPrimitiveMask& State : PrimitiveMasks)
    {
        if (UPrimitiveComponent* Mesh = State.Component.Get();
            Mesh && Mesh->CustomDepthStencilValue == MaskStencil)
        {
            // 다른 효과가 이후에 소유권을 바꾼 메시의 상태를 강제로 덮어쓰지 않는다.
            Mesh->SetCustomDepthStencilValue(State.Stencil);
            Mesh->SetCustomDepthStencilWriteMask(State.WriteMask);
            Mesh->SetRenderCustomDepth(State.bCustomDepth);
        }
    }
    PrimitiveMasks.Reset();
    MaskedActors.Reset();
    MaskedPrimitives.Reset();
    PendingActors.Reset();
    MaskStencil = 0;
    Material = nullptr;
    Settings = FTerDodgeWorldScanSettings();
    PostProcess.WeightedBlendables.Array.Reset();
    PlayerPawn.Reset();
    DisableModifier(true);
}
