#include "UI/TargetInfo/TerTargetInfoComponent.h"

#include "Components/MeshComponent.h"

UTerTargetInfoComponent::UTerTargetInfoComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UTerTargetInfoComponent::SetDisplayName(const FText& NewName)
{
    DisplayName = NewName;
    OnInfoChanged.Broadcast();
}

void UTerTargetInfoComponent::SetHealth(float NewHealth, float NewMaxHealth)
{
    MaxHealth = FMath::Max(1.0f, NewMaxHealth);
    Health = FMath::Clamp(NewHealth, 0.0f, MaxHealth);
    OnInfoChanged.Broadcast();
}

TArray<UMeshComponent*> UTerTargetInfoComponent::GetTrackedMeshes() const
{
    TArray<UMeshComponent*> Meshes;
    for (const FComponentReference& Reference : TrackedMeshes)
    {
        UMeshComponent* Mesh = Cast<UMeshComponent>(Reference.GetComponent(GetOwner()));
        if (IsValid(Mesh) && Mesh->GetOwner() == GetOwner())
        {
            Meshes.AddUnique(Mesh);
        }
    }
    return Meshes;
}
