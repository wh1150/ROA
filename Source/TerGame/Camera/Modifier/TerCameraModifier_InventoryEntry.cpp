#include "Camera/Modifier/TerCameraModifier_InventoryEntry.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/TerPlayerController.h"
#include "Suget/TerSuget.h"
#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "UObject/UObjectIterator.h"
#include "TimerManager.h"

void UTerCameraModifier_InventoryEntry::Initialize(
    UMaterialInstanceDynamic* Material, UTerInventoryPlayerWidget* PlayerPanel,
    APawn* Pawn, float Duration)
{
    EntryMaterial = Material;
    StartTime = GetWorld()->GetTimeSeconds();
    TimelineDuration = Duration;
    PostProcessSettings.WeightedBlendables.Array.Reset(1);
    PostProcessSettings.WeightedBlendables.Array.Emplace(1.0f, Material);
    Panel = PlayerPanel;
    LastStencil = INDEX_NONE;
    if (!Pawn) return;
    OwnedStencil = Panel.IsValid() ? Panel->GetBodyStencil() : 0;

    // 기존 몸체 효과가 없어도 조종 캐릭터를 제외한다. 다른 효과의 사용 중인 번호는 피한다.
    if (!OwnedStencil)
    {
        TSet<int32> UsedStencils;
        for (TObjectIterator<UMeshComponent> It; It; ++It)
        {
            if (It->GetWorld() == Pawn->GetWorld() && It->bRenderCustomDepth)
            {
                UsedStencils.Add(It->CustomDepthStencilValue);
            }
        }
        for (int32 Stencil = 1; Stencil < 256; ++Stencil)
        {
            if (!UsedStencils.Contains(Stencil))
            {
                OwnedStencil = Stencil;
                break;
            }
        }
    }
    if (!OwnedStencil) return;

    MaskPawn = Pawn;
    ActorSpawnedHandle = Pawn->GetWorld()->AddOnActorSpawnedHandler(
        FOnActorSpawned::FDelegate::CreateUObject(this, &ThisClass::HandleActorSpawned));

    // 무기 PresentationActor는 Pawn에 부착된다. 활성 스겟도 같은 마스크에 포함한다.
    TArray<AActor*> Actors;
    Actors.Add(Pawn);
    Pawn->GetAttachedActors(Actors, false, true);
    const ATerPlayerController* Player = Cast<ATerPlayerController>(Pawn->GetController());
    if (ATerSuget* Suget = Player ? Player->GetActiveSuget() : nullptr; IsValid(Suget))
    {
        Actors.Add(Suget);
        Suget->GetAttachedActors(Actors, false, true);
    }
    // --- 이기어검 비트처럼 부착 없이 소유 관계로만 연결된 플레이어 장비도 포함한다.
    // 진입 시 한 번만 수집하며, 다른 플레이어나 적의 장비는 제외한다.
    for (TActorIterator<AActor> It(Pawn->GetWorld()); It; ++It)
    {
        if (It->IsOwnedBy(Pawn))
        {
            Actors.Add(*It);
        }
    }
    TSet<AActor*> VisitedActors;
    for (AActor* Actor : Actors)
    {
        if (!IsValid(Actor) || VisitedActors.Contains(Actor)) continue;
        VisitedActors.Add(Actor);
        MaskActor(Actor);
    }
}

void UTerCameraModifier_InventoryEntry::MaskActor(AActor* Actor)
{
    TInlineComponentArray<UMeshComponent*> Meshes(Actor);
    for (UMeshComponent* Mesh : Meshes)
    {
        if (!Mesh->IsVisible() || Mesh->bHiddenInGame || !Mesh->bRenderInMainPass) continue;
        FMeshMaskState& State = MeshMasks.AddDefaulted_GetRef();
        State.Mesh = Mesh;
        State.bRenderCustomDepth = Mesh->bRenderCustomDepth;
        State.Stencil = Mesh->CustomDepthStencilValue;
        Mesh->SetRenderCustomDepth(true);
        Mesh->SetCustomDepthStencilValue(OwnedStencil);
    }
}

void UTerCameraModifier_InventoryEntry::HandleActorSpawned(AActor* Actor)
{
    if (OwnedStencil && MaskPawn.IsValid() && IsValid(Actor) && Actor->IsOwnedBy(MaskPawn.Get()))
    {
        MaskActor(Actor);
    }
}

void UTerCameraModifier_InventoryEntry::UnbindActorSpawned()
{
    if (UWorld* World = GetWorld(); World && ActorSpawnedHandle.IsValid())
    {
        World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
    }
    ActorSpawnedHandle.Reset();
    MaskPawn.Reset();
}

void UTerCameraModifier_InventoryEntry::BeginDestroy()
{
    UnbindActorSpawned();
    Super::BeginDestroy();
}

void UTerCameraModifier_InventoryEntry::BeginExit()
{
    if (!EntryMaterial || !GetWorld() || GetWorld()->GetTimerManager().IsTimerActive(ExitTimer)) return;
    const float Now = GetWorld()->GetTimeSeconds();
    const float Age = FMath::Clamp(Now - StartTime, 0.0f, TimelineDuration);
    if (Age <= 0.0f)
    {
        FinishEffect();
        return;
    }
    EntryMaterial->SetScalarParameterValue(TEXT("ExitStartTime"), Now);
    EntryMaterial->SetScalarParameterValue(TEXT("ExitStartAge"), Age);
    EntryMaterial->SetScalarParameterValue(TEXT("IsExiting"), 1.0f);
    // 패널 종료가 공유 마스크를 복원한 뒤에도 역재생 동안에는 동일한 제외 대상을 유지한다.
    Panel.Reset();
    for (const FMeshMaskState& State : MeshMasks)
    {
        if (UMeshComponent* Mesh = State.Mesh.Get())
        {
            Mesh->SetRenderCustomDepth(true);
            Mesh->SetCustomDepthStencilValue(OwnedStencil);
        }
    }
    GetWorld()->GetTimerManager().SetTimer(ExitTimer, this, &ThisClass::FinishEffect, Age);
}

void UTerCameraModifier_InventoryEntry::FinishEffect()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ExitTimer);
    ReleaseBodyMask();
    if (CameraOwner) CameraOwner->RemoveCameraModifier(this);
    EntryMaterial = nullptr;
    PostProcessSettings.WeightedBlendables.Array.Reset();
}

void UTerCameraModifier_InventoryEntry::ReleaseBodyMask()
{
    UnbindActorSpawned();
    for (const FMeshMaskState& State : MeshMasks)
    {
        if (UMeshComponent* Mesh = State.Mesh.Get(); Mesh && Mesh->CustomDepthStencilValue == OwnedStencil)
        {
            Mesh->SetRenderCustomDepth(State.bRenderCustomDepth);
            Mesh->SetCustomDepthStencilValue(State.Stencil);
        }
    }
    MeshMasks.Reset();
    OwnedStencil = 0;
}

bool UTerCameraModifier_InventoryEntry::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
    if (EntryMaterial && CameraOwner)
    {
        const int32 SharedStencil = Panel.IsValid() ? Panel->GetBodyStencil() : 0;
        const int32 Stencil = SharedStencil > 0 ? SharedStencil : OwnedStencil;
        if (LastStencil != Stencil)
        {
            EntryMaterial->SetScalarParameterValue(TEXT("BodyStencil"), Stencil);
            LastStencil = Stencil;
        }
        // 카메라가 바뀌어도 최종 뷰에만 적용한다. 시간 진행은 셰이더가 담당한다.
        CameraOwner->AddCachedPPBlend(PostProcessSettings, 1.0f);
    }
    return false;
}
