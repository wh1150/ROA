#include "Character/Suget/TerSugetFaceComponent.h"

#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UnrealType.h"

namespace
{
    bool AreEyesEqual(const FTerSugetEyeSettings& A, const FTerSugetEyeSettings& B)
    {
        return A.Center == B.Center && A.HalfSize == B.HalfSize && A.Rotation == B.Rotation
            && A.CornerRadius == B.CornerRadius && A.Color == B.Color && A.Emission == B.Emission;
    }

    FTerSugetEyeSettings BlendEye(const FTerSugetEyeSettings& Start,
        const FTerSugetEyeSettings& Target, float Alpha)
    {
        FTerSugetEyeSettings Result;
        Result.Center = FMath::Lerp(Start.Center, Target.Center, Alpha);
        Result.HalfSize = FMath::Lerp(Start.HalfSize, Target.HalfSize, Alpha);
        Result.Rotation = Start.Rotation
            + FMath::FindDeltaAngleDegrees(Start.Rotation, Target.Rotation) * Alpha;
        Result.CornerRadius = FMath::Lerp(Start.CornerRadius, Target.CornerRadius, Alpha);
        Result.Color = FMath::Lerp(Start.Color, Target.Color, Alpha);
        Result.Emission = FMath::Lerp(Start.Emission, Target.Emission, Alpha);
        return Result;
    }
}

UTerSugetFaceComponent::UTerSugetFaceComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    RightEye.Center.X = 0.71875;
}

void UTerSugetFaceComponent::BeginPlay()
{
    Super::BeginPlay();
    InitializeFace();
}

void UTerSugetFaceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    SetComponentTickEnabled(false);
    DynamicMaterial = nullptr;
    Super::EndPlay(EndPlayReason);
}

bool UTerSugetFaceComponent::InitializeFace()
{
    if (DynamicMaterial)
    {
        return true;
    }
    if (!FaceMaterial || !GetOwner())
    {
        UE_LOG(LogTemp, Warning, TEXT("Suget SDF Face: assign a Face Material on %s"),
            *GetNameSafe(GetOwner()));
        return false;
    }
    if (!FaceMesh)
    {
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
    const int32 Slot = FaceMesh ? FaceMesh->GetMaterialIndex(MaterialSlot) : INDEX_NONE;
    if (Slot == INDEX_NONE)
    {
        UE_LOG(LogTemp, Warning, TEXT("Suget SDF Face: %s has no visor slot %s"),
            *GetNameSafe(GetOwner()), *MaterialSlot.ToString());
        return false;
    }
    DynamicMaterial = FaceMesh->CreateDynamicMaterialInstance(Slot, FaceMaterial);
    if (!DynamicMaterial)
    {
        return false;
    }
    AppliedEyes[0] = LeftEye;
    AppliedEyes[1] = RightEye;
    TargetEyes[0] = LeftEye;
    TargetEyes[1] = RightEye;
    EyeDuration[0] = EyeDuration[1] = 0.0f;
    SetComponentTickEnabled(false);
    WriteEyeParameters();
    return true;
}

void UTerSugetFaceComponent::SetEyeSettings(ETerSugetFaceEye Eye,
    const FTerSugetEyeSettings& Settings, bool bInterpolate)
{
    const int32 First = Eye == ETerSugetFaceEye::Right ? 1 : 0;
    const int32 Last = Eye == ETerSugetFaceEye::Left ? 0 : 1;
    for (int32 Index = First; Index <= Last; ++Index)
    {
        // 같은 목표의 반복 요청은 보간 시간을 다시 시작하지 않는다.
        if (DynamicMaterial && bInterpolate && AreEyesEqual(TargetEyes[Index], Settings))
        {
            continue;
        }
        FTerSugetEyeSettings& Target = Index == 0 ? LeftEye : RightEye;
        Target = Settings;
        TargetEyes[Index] = Settings;
        StartEyes[Index] = AppliedEyes[Index];
        EyeElapsed[Index] = 0.0f;
        EyeDuration[Index] = bInterpolate ? FMath::Max(0.0f, InterpolationDuration) : 0.0f;
        if (EyeDuration[Index] == 0.0f)
        {
            AppliedEyes[Index] = Target;
        }
    }
    if (DynamicMaterial)
    {
        WriteEyeParameters();
        SetComponentTickEnabled(EyeDuration[0] > 0.0f || EyeDuration[1] > 0.0f);
    }
}

void UTerSugetFaceComponent::SetLeftEye(FTerSugetEyeSettings Settings)
{
    SetEyeSettings(ETerSugetFaceEye::Left, Settings);
}

void UTerSugetFaceComponent::SetRightEye(FTerSugetEyeSettings Settings)
{
    SetEyeSettings(ETerSugetFaceEye::Right, Settings);
}

void UTerSugetFaceComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    bool bMoving = false;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        if (EyeDuration[Index] <= 0.0f)
        {
            continue;
        }
        EyeElapsed[Index] += DeltaTime;
        const float Progress = FMath::Clamp(EyeElapsed[Index] / EyeDuration[Index], 0.0f, 1.0f);
        const FTerSugetEyeSettings& Target = TargetEyes[Index];
        // Smoothstep로 시작과 끝을 완화하고, 종료 프레임에는 목표값을 정확히 적용한다.
        const float Alpha = Progress * Progress * (3.0f - 2.0f * Progress);
        AppliedEyes[Index] = Progress >= 1.0f ? Target : BlendEye(StartEyes[Index], Target, Alpha);
        if (Progress >= 1.0f)
        {
            EyeDuration[Index] = 0.0f;
        }
        else
        {
            bMoving = true;
        }
    }
    WriteEyeParameters();
    SetComponentTickEnabled(bMoving);
}

void UTerSugetFaceComponent::WriteEyeParameters()
{
    if (!DynamicMaterial)
    {
        return;
    }
    DynamicMaterial->SetScalarParameterValue(TEXT("UVAspectRatio"),
        FMath::Max(0.0001f, UVAspectRatio));
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const FString Prefix = Index == 0 ? TEXT("LeftEye") : TEXT("RightEye");
        const FTerSugetEyeSettings& Eye = AppliedEyes[Index];
        DynamicMaterial->SetVectorParameterValue(FName(Prefix + TEXT("Center")),
            FLinearColor(Eye.Center.X, Eye.Center.Y, 0.0f, 0.0f));
        DynamicMaterial->SetVectorParameterValue(FName(Prefix + TEXT("HalfSize")),
            FLinearColor(FMath::Max(0.0001, Eye.HalfSize.X),
                FMath::Max(0.0001, Eye.HalfSize.Y), 0.0f, 0.0f));
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("Rotation")), Eye.Rotation);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("CornerRadius")),
            FMath::Max(0.0f, Eye.CornerRadius));
        DynamicMaterial->SetVectorParameterValue(FName(Prefix + TEXT("Color")), Eye.Color);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("Emission")),
            FMath::Max(0.0f, Eye.Emission));
    }
}

#if WITH_EDITOR
void UTerSugetFaceComponent::PreEditChange(FProperty* PropertyAboutToChange)
{
    // PIE 눈 설정 편집으로 컴포넌트가 재생성되어 MID가 유실되지 않게 한다.
    if (HasBegunPlay() && PropertyAboutToChange)
    {
        const FName Name = PropertyAboutToChange->GetFName();
        if (PropertyAboutToChange->GetOwnerStruct() == FTerSugetEyeSettings::StaticStruct()
            || PropertyAboutToChange->GetOwnerStruct() == TBaseStructure<FVector2D>::Get()
            || PropertyAboutToChange->GetOwnerStruct() == TBaseStructure<FLinearColor>::Get()
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, LeftEye)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, RightEye)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, UVAspectRatio)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, InterpolationDuration))
        {
            return;
        }
    }
    Super::PreEditChange(PropertyAboutToChange);
}

void UTerSugetFaceComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    const FName Name = PropertyChangedEvent.MemberProperty
        ? PropertyChangedEvent.MemberProperty->GetFName() : PropertyChangedEvent.GetPropertyName();
    if (HasBegunPlay())
    {
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, LeftEye))
        {
            SetLeftEye(LeftEye);
            return;
        }
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, RightEye))
        {
            SetRightEye(RightEye);
            return;
        }
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, UVAspectRatio)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, InterpolationDuration))
        {
            WriteEyeParameters();
            return;
        }
    }
    Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif
