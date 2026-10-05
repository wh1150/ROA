#include "Character/Suget/TerSugetFaceBackupComponent.h"

#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

UTerSugetFaceBackupComponent::UTerSugetFaceBackupComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTerSugetFaceBackupComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!FaceMesh)
    {
        // 몸과 바이저가 분리되어 있어도 지정한 얼굴 슬롯으로 메시를 찾는다.
        TArray<UMeshComponent*> Meshes;
        GetOwner()->GetComponents(Meshes);
        for (UMeshComponent* Mesh : Meshes)
        {
            if (Mesh->GetMaterialIndex(MaterialSlot) != INDEX_NONE)
            {
                FaceMesh = Mesh;
                break;
            }
        }
    }
    const int32 SlotIndex = FaceMesh ? FaceMesh->GetMaterialIndex(MaterialSlot) : INDEX_NONE;
    if (SlotIndex == INDEX_NONE)
    {
        UE_LOG(LogTemp, Warning, TEXT("Suget Face: %s has no material slot %s"),
            *GetOwner()->GetName(), *MaterialSlot.ToString());
        return;
    }
    FaceMaterial = FaceMesh->CreateDynamicMaterialInstance(SlotIndex);
    SetEyeExpression(CurrentExpression, false);
}

void UTerSugetFaceBackupComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorld()->GetTimerManager().ClearTimer(BlinkTimer);
    GetWorld()->GetTimerManager().ClearTimer(TransitionTimer);
    Super::EndPlay(EndPlayReason);
}

void UTerSugetFaceBackupComponent::SetEyeExpression(
    ETerSugetEyeExpression Expression, bool bShowTransition)
{
    CurrentExpression = Expression;
    if (!FaceMaterial)
    {
        return;
    }
    // Tick에서 같은 값을 반복 설정해도 전환/깜빡임 타이머를 초기화하지 않는다.
    if (bHasRequestedExpression && PendingExpression == Expression)
    {
        return;
    }
    bHasRequestedExpression = true;
    auto& Timers = GetWorld()->GetTimerManager();
    Timers.ClearTimer(BlinkTimer);
    Timers.ClearTimer(TransitionTimer);
    SetComponentTickEnabled(false);
    FaceMaterial->SetScalarParameterValue(TEXT("BlinkAmount"), 0.0f);
    PendingExpression = Expression;
    if (bShowTransition && TransitionDuration > 0.0f)
    {
        FaceMaterial->SetScalarParameterValue(
            TEXT("EyeIndex"), static_cast<uint8>(TransitionExpression));
        Timers.SetTimer(
            TransitionTimer, this, &ThisClass::ApplyExpression, TransitionDuration, false);
    }
    else
    {
        ApplyExpression();
    }
}

void UTerSugetFaceBackupComponent::ApplyExpression()
{
    FaceMaterial->SetScalarParameterValue(TEXT("EyeIndex"), static_cast<uint8>(PendingExpression));
    ScheduleBlink();
    OnEyeExpressionChanged.Broadcast(PendingExpression);
}

void UTerSugetFaceBackupComponent::SetCurrentExpression(ETerSugetEyeExpression Expression)
{
    SetEyeExpression(Expression);
}

#if WITH_EDITOR
void UTerSugetFaceBackupComponent::PreEditChange(FProperty* PropertyAboutToChange)
{
    // PIE 표정 테스트로 컴포넌트를 재생성하여 MID/델리게이트가 유실되지 않게 한다.
    if (HasBegunPlay() && PropertyAboutToChange && PropertyAboutToChange->GetFName()
        == GET_MEMBER_NAME_CHECKED(UTerSugetFaceBackupComponent, CurrentExpression))
    {
        return;
    }
    Super::PreEditChange(PropertyAboutToChange);
}

void UTerSugetFaceBackupComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    // Details 편집은 BlueprintSetter를 거치지 않으므로 PIE에서는 직접 반영한다.
    if (HasBegunPlay() && PropertyChangedEvent.GetPropertyName()
        == GET_MEMBER_NAME_CHECKED(UTerSugetFaceBackupComponent, CurrentExpression))
    {
        SetCurrentExpression(CurrentExpression);
        return;
    }
    Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif

void UTerSugetFaceBackupComponent::ScheduleBlink()
{
    if (bAutoBlink && PendingExpression != ETerSugetEyeExpression::Closed
        && PendingExpression != ETerSugetEyeExpression::Transition)
    {
        const float Minimum = FMath::Max(0.1f, MinBlinkInterval);
        const float Interval = FMath::FRandRange(Minimum, FMath::Max(Minimum, MaxBlinkInterval));
        GetWorld()->GetTimerManager().SetTimer(
            BlinkTimer, this, &ThisClass::Blink, Interval, false);
    }
}

void UTerSugetFaceBackupComponent::Blink()
{
    if (!FaceMaterial || GetWorld()->GetTimerManager().IsTimerActive(TransitionTimer))
    {
        return;
    }
    GetWorld()->GetTimerManager().ClearTimer(BlinkTimer);
    BlinkElapsed = 0.0f;
    SetComponentTickEnabled(true);
}

void UTerSugetFaceBackupComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    BlinkElapsed += DeltaTime;
    const float Progress = FMath::Clamp(
        BlinkElapsed / FMath::Max(0.02f, BlinkDuration), 0.0f, 1.0f);
    // 닫았다 열고 현재 감정으로 복귀한다. 깜빡이는 동안만 Tick한다.
    FaceMaterial->SetScalarParameterValue(TEXT("BlinkAmount"), FMath::Sin(Progress * PI));
    if (Progress >= 1.0f)
    {
        FaceMaterial->SetScalarParameterValue(TEXT("BlinkAmount"), 0.0f);
        SetComponentTickEnabled(false);
        ScheduleBlink();
    }
}
