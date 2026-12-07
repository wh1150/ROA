#include "Boss/Projectile/TerMissileImpactIndicator.h"
#include "Boss/TerBossGameplayTags.h"

#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "Engine/World.h"
#include "Sound/TerSoundSubsystem.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

ATerMissileImpactIndicator::ATerMissileImpactIndicator()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    SetActorEnableCollision(false);
    WarningSoundTag = BossGameplayTags::Sound_Crunch_Missile_Warning;
}

void ATerMissileImpactIndicator::Initialize(const float Radius, const FVector& GroundNormal, const float Duration)
{
    Visuals.Reset();
    WarningTexts.Reset();
    RotatingComponents.Reset();
    LastProgress = -1.0f;
    LastGridProgress = -1.0f;
    ExitElapsed = 0.0f;
    bExiting = false;
    SetActorTickEnabled(false);
    SetActorHiddenInGame(false);
    NiagaraVisual = FindComponentByClass<UNiagaraComponent>();
    if (UNiagaraComponent* Effect = NiagaraVisual.Get(); Effect && Effect->GetAsset())
    {
        // Only launch data is supplied here; Niagara owns reveal, rotation and blink timing.
        SetActorScale3D(FVector::OneVector);
        Effect->SetVariableFloat(TEXT("User.Radius"), FMath::Max(1.0f, Radius));
        Effect->SetVariableFloat(TEXT("User.Duration"), FMath::Max(UE_SMALL_NUMBER, Duration));
        Effect->SetVariableFloat(TEXT("User.ImpactTime"), -1.0f);
        const FRotator GroundRotation = FRotationMatrix::MakeFromZ(
            GroundNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).Rotator();
        Effect->SetVariableVec3(TEXT("User.GroundRotation"), GroundRotation.Euler());
        NiagaraStartTime = GetWorld()->GetTimeSeconds();
        Effect->Activate(true);
        if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this))
        {
            Sound->PlayAtLocation(WarningSoundTag, GetActorLocation());
        }
        return;
    }
    NiagaraVisual.Reset();
    const float Scale = FMath::Max(1.0f, Radius) / FMath::Max(1.0f, ReferenceRadius);
    SetActorScale3D(FVector(Scale, Scale, 1.0));
    static const FName GroundTag(TEXT("MissileIndicator.Ground"));
    static const FName GridTag(TEXT("MissileIndicator.Grid"));
    static const FName TextTag(TEXT("MissileIndicator.WarningText"));
    static const FName RotationTag(TEXT("MissileIndicator.Rotate"));
    TInlineComponentArray<USceneComponent*, 12> Components(this);
    for (USceneComponent* Component : Components)
    {
        if (Component->ComponentHasTag(RotationTag))
        {
            RotatingComponents.Add(Component);
        }
        if (Component->ComponentHasTag(GroundTag))
        {
            // 바닥 그룹의 각도만 맞춘다. 공중 요소와 고정 문구는 BP의 월드 Z 배치를 유지한다.
            const FQuat Rotation = FRotationMatrix::MakeFromZ(GroundNormal.GetSafeNormal(
                UE_SMALL_NUMBER, FVector::UpVector)).ToQuat();
            Component->SetRelativeRotation(Rotation * Component->GetRelativeRotation().Quaternion());
        }
        if (UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Component))
        {
            if (UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(0))
            {
                const float Start = Material->K2_GetScalarParameterValue(TEXT("RevealStart"));
                const float Width = Material->K2_GetScalarParameterValue(TEXT("RevealWidth"));
                Visuals.Add({Mesh, Material, Start, Start + FMath::Max(0.0f, Width),
                    Mesh->ComponentHasTag(GridTag)});
            }
        }
        if (UTextRenderComponent* Text = Cast<UTextRenderComponent>(Component);
            Text && Text->ComponentHasTag(TextTag))
        {
            WarningTexts.Add(Text);
        }
    }
    SetFlightProgress(0.0f);
    SetActorTickEnabled(!RotatingComponents.IsEmpty() && !FMath::IsNearlyZero(RotationSpeed));
}

void ATerMissileImpactIndicator::SetFlightProgress(const float Progress)
{
    if (bExiting || NiagaraVisual.IsValid())
    {
        return;
    }
    const float Value = FMath::Clamp(Progress, 0.0f, 1.0f);
    if (Value == LastProgress)
    {
        return;
    }
    static const FName ProgressName(TEXT("Progress"));
    static const FName GridProgressName(TEXT("GridProgress"));
    const float GridValue = GridIntensityCurve
        ? FMath::Clamp(GridIntensityCurve->GetFloatValue(Value), 0.0f, 1.0f) : Value;
    for (const FVisual& Visual : Visuals)
    {
        UStaticMeshComponent* Mesh = Visual.Mesh.Get();
        UMaterialInstanceDynamic* Material = Visual.Material.Get();
        if (!Mesh || !Material)
        {
            continue;
        }
        const bool bShow = Value >= Visual.RevealStart;
        if (Mesh->IsVisible() != bShow)
        {
            Mesh->SetVisibility(bShow);
        }
        // 진입이 끝난 고정 요소는 반복 갱신하지 않는다. 그리드만 비행 내내 강도를 갱신한다.
        if (bShow && (LastProgress < Visual.RevealEnd || Value < Visual.RevealEnd || LastProgress < 0.0f))
        {
            Material->SetScalarParameterValue(ProgressName, Value);
        }
        if (Visual.bGrid && GridValue != LastGridProgress)
        {
            Material->SetScalarParameterValue(GridProgressName, GridValue);
        }
    }
    for (const TWeakObjectPtr<UTextRenderComponent>& Entry : WarningTexts)
    {
        if (UTextRenderComponent* Text = Entry.Get(); Text && Text->IsVisible() != (Value >= TextRevealStart))
        {
            Text->SetVisibility(Value >= TextRevealStart);
        }
    }
    LastProgress = Value;
    LastGridProgress = GridValue;
}

void ATerMissileImpactIndicator::BeginImpact()
{
    if (bExiting)
    {
        return;
    }
    if (UNiagaraComponent* Effect = NiagaraVisual.Get())
    {
        bExiting = true;
        Effect->SetVariableFloat(TEXT("User.ImpactTime"), GetWorld()->GetTimeSeconds() - NiagaraStartTime);
        bool bValid = false;
        const float NiagaraBlinkDuration = Effect->GetVariableFloat(TEXT("User.BlinkDuration"), bValid);
        if (bValid && NiagaraBlinkDuration > 0.0f)
        {
            SetLifeSpan(NiagaraBlinkDuration);
        }
        else
        {
            Destroy();
        }
        return;
    }
    SetFlightProgress(1.0f);
    bExiting = true;
    ExitElapsed = 0.0f;
    SetActorHiddenInGame(false);
    if (BlinkDuration <= 0.0f)
    {
        Destroy();
        return;
    }
    SetActorTickEnabled(true);
}

void ATerMissileImpactIndicator::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (DeltaSeconds <= 0.0f)
    {
        return;
    }
    if (!FMath::IsNearlyZero(RotationSpeed))
    {
        // 구성은 BP 태그로 지정한다. 바닥과 문구는 건드리지 않고 월드 시간으로 회전한다.
        const FRotator DeltaRotation(0.0f, RotationSpeed * DeltaSeconds, 0.0f);
        for (const TWeakObjectPtr<USceneComponent>& Entry : RotatingComponents)
        {
            if (USceneComponent* Component = Entry.Get())
            {
                Component->AddWorldRotation(DeltaRotation);
            }
        }
    }
    if (!bExiting)
    {
        return;
    }
    ExitElapsed += DeltaSeconds;
    if (ExitElapsed >= BlinkDuration)
    {
        Destroy();
        return;
    }
    const bool bVisible = UTerUIEffectLibrary::GetToggleBlink(
        ExitElapsed / FMath::Max(BlinkDuration, UE_SMALL_NUMBER), BlinkCount) > 0.0f;
    if (IsHidden() == bVisible)
    {
        SetActorHiddenInGame(!bVisible);
    }
}
