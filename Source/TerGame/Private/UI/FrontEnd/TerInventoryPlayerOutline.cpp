#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectIterator.h"

// --- 몸체 실루엣 마스크와 아웃라인 -----------------------------

void UTerInventoryPlayerWidget::BeginBodyOutline()
{
    EndBodyOutline();
    APlayerController* Player = GetOwningPlayer();
    APawn* Pawn = Player ? Player->GetPawn() : nullptr;
    if (!bShowBodyLeaders || !Pawn || !BodyLeaderMaterial)
    {
        return;
    }
    TInlineComponentArray<UCameraComponent*> Cameras(Player->GetViewTarget());
    for (UCameraComponent* Camera : Cameras)
    {
        if (Camera->IsActive())
        {
            BodyOutlineCamera = Camera;
            break;
        }
    }
    if (!BodyOutlineCamera.IsValid())
    {
        return;
    }

    // 스캔 등 다른 효과가 사용하는 스텐실 번호를 피하고 원래 메시 설정은 보관한다.
    TSet<int32> UsedStencils;
    for (TObjectIterator<UMeshComponent> It; It; ++It)
    {
        if (It->GetWorld() == GetWorld() && It->bRenderCustomDepth)
        {
            UsedStencils.Add(It->CustomDepthStencilValue);
        }
    }
    for (int32 Stencil = 1; Stencil < 255; ++Stencil)
    {
        if (!UsedStencils.Contains(Stencil))
        {
            BodyStencil = Stencil;
            break;
        }
    }
    if (BodyStencil == 0)
    {
        return;
    }
    TInlineComponentArray<USkeletalMeshComponent*> Meshes(Pawn);
    for (USkeletalMeshComponent* Mesh : Meshes)
    {
        if (!Mesh->IsVisible() || Mesh->bHiddenInGame || !Mesh->bRenderInMainPass
            || !Mesh->GetSkeletalMeshAsset())
        {
            continue;
        }
        FTerInventoryOutlineMeshState& State = OutlineMeshes.AddDefaulted_GetRef();
        State.Mesh = Mesh;
        State.bPreviousCustomDepth = Mesh->bRenderCustomDepth;
        State.PreviousStencil = Mesh->CustomDepthStencilValue;
        Mesh->SetRenderCustomDepth(true);
        Mesh->SetCustomDepthStencilValue(BodyStencil);
    }
    if (OutlineMeshes.IsEmpty())
    {
        EndBodyOutline();
        return;
    }
    BodyOutlinePawn = Pawn;
    BodyOutlineMID = UMaterialInstanceDynamic::Create(BodyLeaderMaterial, this);
    BodyOutlineMID->SetScalarParameterValue(TEXT("BodyStencil"), BodyStencil);
    // 기존 머티리얼에 남아 있는 이전 컬렉션 선은 초기화할 때 한 번 비활성화한다.
    BodyOutlineMID->SetScalarParameterValue(TEXT("LeaderCount"), 0.0f);
    PreviousPostProcessWeight = BodyOutlineCamera->PostProcessBlendWeight;
    BodyOutlineCamera->AddOrUpdateBlendable(BodyOutlineMID, 1.0f);
    BodyOutlineCamera->SetPostProcessBlendWeight(1.0f);
    UpdateBodyOutline();
}

void UTerInventoryPlayerWidget::EndBodyOutline()
{
    if (BodyOutlineCamera.IsValid() && BodyOutlineMID)
    {
        BodyOutlineCamera->RemoveBlendable(BodyOutlineMID);
        BodyOutlineCamera->SetPostProcessBlendWeight(PreviousPostProcessWeight);
    }
    for (const FTerInventoryOutlineMeshState& State : OutlineMeshes)
    {
        if (USkeletalMeshComponent* Mesh = State.Mesh.Get())
        {
            Mesh->SetRenderCustomDepth(State.bPreviousCustomDepth);
            Mesh->SetCustomDepthStencilValue(State.PreviousStencil);
        }
    }
    OutlineMeshes.Reset();
    BodyOutlineMID = nullptr;
    bOutlineParametersApplied = false;
    BodyOutlineCamera.Reset();
    BodyOutlinePawn.Reset();
    BodyStencil = 0;
}

void UTerInventoryPlayerWidget::UpdateBodyOutline()
{
    if (!BodyOutlineMID)
    {
        return;
    }
    if (!bOutlineParametersApplied || AppliedOutlineColor != OutlineColor)
    {
        BodyOutlineMID->SetVectorParameterValue(TEXT("OutlineColor"), OutlineColor);
        AppliedOutlineColor = OutlineColor;
    }
    if (!bOutlineParametersApplied || AppliedOutlineThickness != OutlineThickness)
    {
        BodyOutlineMID->SetScalarParameterValue(TEXT("OutlineThickness"), OutlineThickness);
        AppliedOutlineThickness = OutlineThickness;
    }
    bOutlineParametersApplied = true;
}
