#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "TerTargetInfoComponent.generated.h"

class UMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerTargetInfoChanged);

/** Rough target data source. The HUD reads this component without owning gameplay values. */
UCLASS(ClassGroup = (Ter), meta = (BlueprintSpawnableComponent))
class TERGAME_API UTerTargetInfoComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTerTargetInfoComponent();

    /** BP: Name displayed beside the target or at the top of the HUD. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info")
    FText DisplayName;

    /** BP: Initial rough health. Runtime changes should use SetHealth. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info",
        meta = (ClampMin = "0"))
    float Health = 100.0f;

    /** BP: Initial rough maximum health. Runtime changes should use SetHealth. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info",
        meta = (ClampMin = "1"))
    float MaxHealth = 100.0f;

    /** BP: Explicit visible meshes on this actor; weapons and capsules are not auto-included. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info",
        meta = (UseComponentPicker, AllowedClasses = "/Script/Engine.MeshComponent"))
    TArray<FComponentReference> TrackedMeshes;

    UPROPERTY(BlueprintAssignable, Category = "Ter|Target Info")
    FTerTargetInfoChanged OnInfoChanged;

    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info")
    void SetDisplayName(const FText& NewName);

    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info")
    void SetHealth(float NewHealth, float NewMaxHealth);

    UFUNCTION(BlueprintPure, Category = "Ter|Target Info")
    TArray<UMeshComponent*> GetTrackedMeshes() const;
};
