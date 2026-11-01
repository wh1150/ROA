#include "Camera/ScreenEffect/TerScreenEffectChannel_DodgeWorldScan.h"

#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/ScreenEffect/TerScreenEffectSpecialized.h"
#include "Components/MeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Component/TerLockOnTarget.h"
#include "Suget/TerSuget.h"
#include "UObject/UObjectIterator.h"

const FName UTerScreenEffectChannel_DodgeWorldScan::ExclusionTag(TEXT("DodgeWorldScan.Exclude"));

FTerDodgeWorldScanSettings UTerScreenEffectChannel_DodgeWorldScan::ResolveTiming(
    const FTerDodgeWorldScanSettings& InSettings, float InTotalDuration)
{
    FTerDodgeWorldScanSettings Result = InSettings;
    const double Total = FMath::IsFinite(InTotalDuration) ? FMath::Max(0.0, double(InTotalDuration)) : 0.0;
    double Expand = FMath::IsFinite(InSettings.ExpandDuration) ? FMath::Max(0.0, double(InSettings.ExpandDuration)) : 0.0;
    double Fade = FMath::IsFinite(InSettings.FadeOutDuration) ? FMath::Max(0.0, double(InSettings.FadeOutDuration)) : 0.0;
    const double Transitions = Expand + Fade;
    double Hold = 0.0;
    if (Transitions > Total)
    {
        const double Scale = Total / Transitions;
        Expand *= Scale;
        Fade *= Scale;
    }
    else
    {
        Hold = Total - Transitions;
    }

    Result.ExpandDuration = float(Expand);
    Result.FadeOutDuration = float(Fade);
    Result.HoldDuration = float(Hold);
    return Result;
}

bool UTerScreenEffectChannel_DodgeWorldScan::Start(const FTerScreenEffectContext& Context,
    const FTerScreenEffectState& State)
{
    const UTerScreenEffectDodgeWorldScan* Definition = CastChecked<UTerScreenEffectDodgeWorldScan>(State.Definition);
    const FTerDodgeWorldScanSettings& Incoming = Definition->Settings;
    APawn* Pawn = Context.GetTargetPawn();
    UWorld* World = Context.GetEffectWorld();
    const float Duration = Definition->ResolveDuration(State.EffectiveRequestDuration);
    if (!Incoming.bEnabled || !IsValid(Pawn) || !World || !IsValid(Incoming.Material)
        || !Incoming.Material->IsPostProcessMaterial() || !FMath::IsFinite(Duration) || Duration <= 0.0f
        || Definition->GetLengthMode() == ETerScreenEffectLength::Persistent)
    {
        Stop();
        return false;
    }

    const bool bSameSession = PlayerPawn.Get() == Pawn && SessionWorld.Get() == World
        && Materials.IsValidIndex(MaterialIndex) && Materials[MaterialIndex].MID
        && Materials[MaterialIndex].MID->Parent == Incoming.Material;
    if (!bSameSession)
    {
        Stop();
        const int32 CachedIndex = Materials.IndexOfByPredicate([&Incoming](const FTerDodgeWorldScanMaterialCache& Entry)
        {
            return Entry.MID && Entry.MID->Parent == Incoming.Material;
        });
        int32 NextMaterialIndex = CachedIndex;
        if (NextMaterialIndex == INDEX_NONE)
        {
            UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Incoming.Material, this);
            if (!MID)
            {
                return false;
            }
            NextMaterialIndex = Materials.AddDefaulted();
            Materials[NextMaterialIndex].MID = MID;
        }

        PlayerPawn = Pawn;
        SessionWorld = World;
        if (!InitializeMask(Context))
        {
            Stop();
            return false;
        }
        MaterialIndex = NextMaterialIndex;
        PostProcess.WeightedBlendables.Array.Emplace(1.0f, Materials[MaterialIndex].MID);
        SpawnHandle = World->AddOnActorSpawnedHandler(
            FOnActorSpawned::FDelegate::CreateUObject(this, &ThisClass::OnActorSpawned));
    }

    // Capture presentation constants at activation; replay refreshes the origin.
    Origin = Pawn->GetActorLocation();
    Radius = FMath::Max(0.1f, Incoming.RadiusMeters) * 100.0f;
    CenterColor = Incoming.CenterColor;
    FrontColor = Incoming.FrontColor;
    Settings = ResolveTiming(Incoming, Duration);
    TotalDuration = Duration;
    Age = 0.0f;
    Weight = Definition->GetOutputWeight(Context, State);
    return true;
}

void UTerScreenEffectChannel_DodgeWorldScan::Update(const FTerScreenEffectContext& Context,
    const FTerScreenEffectState& State)
{
    if (MaterialIndex == INDEX_NONE)
    {
        return;
    }

    const UTerScreenEffectDodgeWorldScan* Definition = CastChecked<UTerScreenEffectDodgeWorldScan>(State.Definition);
    TotalDuration = Definition->ResolveDuration(State.EffectiveRequestDuration);
    if (Definition->GetLengthMode() == ETerScreenEffectLength::Persistent
        || !FMath::IsFinite(TotalDuration) || TotalDuration <= 0.0f)
    {
        Stop();
        return;
    }
    Settings = ResolveTiming(Definition->Settings, TotalDuration);
    Age = State.Sample * TotalDuration;
    Weight = Definition->GetOutputWeight(Context, State);
}

int32 UTerScreenEffectChannel_DodgeWorldScan::GetSubmissionOrder() const
{
    return 112;
}

void UTerScreenEffectChannel_DodgeWorldScan::Submit(const FTerScreenEffectContext& Context)
{
    if (MaterialIndex == INDEX_NONE)
    {
        return;
    }
    if (!PlayerPawn.IsValid() || !SessionWorld.IsValid() || SessionWorld.Get() != Context.GetEffectWorld())
    {
        Stop();
        return;
    }

    UpdatePendingMasks();
    FTerDodgeWorldScanMaterialCache& Entry = Materials[MaterialIndex];
    const float Progress = Settings.GetProgress(Age);
    float Opacity = 0.0f;
    if (Age < TotalDuration)
    {
        Opacity = Settings.GetOpacity(Age) * Weight;
    }

    static const FName OriginName(TEXT("WaveOriginWorld"));
    static const FName RadiusName(TEXT("WaveRadiusWorld"));
    static const FName StencilName(TEXT("BodyStencil"));
    static const FName CenterName(TEXT("CenterColor"));
    static const FName FrontName(TEXT("FrontColor"));
    static const FName ProgressName(TEXT("Progress"));
    static const FName OpacityName(TEXT("Opacity"));
    if (!Entry.bInitialized || Entry.Origin != Origin)
    {
        Entry.MID->SetVectorParameterValue(OriginName, FLinearColor(Origin));
        Entry.Origin = Origin;
    }
    if (!Entry.bInitialized || Entry.Radius != Radius)
    {
        Entry.MID->SetScalarParameterValue(RadiusName, Radius);
        Entry.Radius = Radius;
    }
    if (!Entry.bInitialized || Entry.Stencil != MaskStencil)
    {
        Entry.MID->SetScalarParameterValue(StencilName, MaskStencil);
        Entry.Stencil = MaskStencil;
    }
    if (!Entry.bInitialized || Entry.CenterColor != CenterColor)
    {
        Entry.MID->SetVectorParameterValue(CenterName, CenterColor);
        Entry.CenterColor = CenterColor;
    }
    if (!Entry.bInitialized || Entry.FrontColor != FrontColor)
    {
        Entry.MID->SetVectorParameterValue(FrontName, FrontColor);
        Entry.FrontColor = FrontColor;
    }
    if (!Entry.bInitialized || Entry.Progress != Progress)
    {
        Entry.MID->SetScalarParameterValue(ProgressName, Progress);
        Entry.Progress = Progress;
    }
    if (!Entry.bInitialized || Entry.Opacity != Opacity)
    {
        Entry.MID->SetScalarParameterValue(OpacityName, Opacity);
        Entry.Opacity = Opacity;
    }
    Entry.bInitialized = true;
    if (Progress > 0.0f && Opacity > 0.0f)
    {
        Context.SubmitPostProcess(PostProcess, 1.0f);
    }
}

bool UTerScreenEffectChannel_DodgeWorldScan::InitializeMask(const FTerScreenEffectContext& Context)
{
    // 인벤토리와 동일하게 사용 중인 스텐실을 피한다. 전체 메시 수집은 효과 최초 진입 시 한 번만 수행한다.
    bool Used[256] =
    {
    };
    TArray<UPrimitiveComponent*, TInlineAllocator<8>> TaggedPrimitives;
    for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
    {
        if (It->GetWorld() != SessionWorld.Get())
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
    MaskActor(Context.GetActiveSuget());
    for (TActorIterator<APawn> It(SessionWorld.Get()); It; ++It)
    {
        if (IsMaskActor(*It))
        {
            MaskActor(*It);
        }
    }
    return true;
}

bool UTerScreenEffectChannel_DodgeWorldScan::IsMaskActor(const AActor* Actor) const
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

void UTerScreenEffectChannel_DodgeWorldScan::MaskActor(AActor* Actor)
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

void UTerScreenEffectChannel_DodgeWorldScan::MaskPrimitive(UPrimitiveComponent* Mesh)
{
    if (!IsValid(Mesh) || (!Mesh->IsA<UMeshComponent>() && !Mesh->IsA<UTextRenderComponent>())
        || !Mesh->bRenderInMainPass || MaskedPrimitives.Contains(Mesh))
    {
        return;
    }
    PrimitiveMasks.Add(
    {
        Mesh, Mesh->bRenderCustomDepth != 0, Mesh->CustomDepthStencilValue,
        Mesh->CustomDepthStencilWriteMask
    });
    MaskedPrimitives.Add(Mesh);
    Mesh->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_Default);
    Mesh->SetCustomDepthStencilValue(MaskStencil);
    Mesh->SetRenderCustomDepth(true);
}

void UTerScreenEffectChannel_DodgeWorldScan::OnActorSpawned(AActor* Actor)
{
    // Spawn 중에는 무기 부착/컴포넌트 구성이 끝나지 않을 수 있어 다음 카메라 갱신에서 처리한다.
    PendingActors.Add(Actor);
}

void UTerScreenEffectChannel_DodgeWorldScan::UpdatePendingMasks()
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

void UTerScreenEffectChannel_DodgeWorldScan::Stop()
{
    if (UWorld* World = SessionWorld.Get(); World && SpawnHandle.IsValid())
    {
        World->RemoveOnActorSpawnedHandler(SpawnHandle);
    }
    SpawnHandle.Reset();
    for (const FPrimitiveMask& State : PrimitiveMasks)
    {
        if (UPrimitiveComponent* Mesh = State.Component.Get();
            Mesh && Mesh->CustomDepthStencilValue == MaskStencil)
        {
            // Preserve a later stencil owner instead of restoring over it.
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
    MaterialIndex = INDEX_NONE;
    PostProcess.WeightedBlendables.Array.Reset();
    PlayerPawn.Reset();
    SessionWorld.Reset();
    Settings = FTerDodgeWorldScanSettings();
    Age = 0.0f;
    TotalDuration = 0.0f;
    Weight = 0.0f;
}
