#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIUserWidget.h"
#include "TerTargetInfoWidget.generated.h"

class UTerTargetInfoComponent;

/** HUD entry point; target acquisition and camera control belong to the lock-on system. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerTargetInfoWidget : public UTerUIUserWidget
{
    GENERATED_BODY()

public:
    /** BP: Assign the target's info component; nullptr clears the current target. */
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info")
    void SetLockOnTarget(UTerTargetInfoComponent* NewTarget);

    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info")
    void ClearLockOnTarget();

    UFUNCTION(BlueprintPure, Category = "Ter|Target Info")
    UTerTargetInfoComponent* GetLockOnTarget() const;

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    /** BP: Refresh the information layout; nullptr means hide/clear all target information. */
    UFUNCTION(BlueprintImplementableEvent, Category = "Ter|Target Info")
    void OnTargetInfoChanged(UTerTargetInfoComponent* Target);

private:
    UFUNCTION()
    void HandleInfoChanged();

    // Weak reference: displaying a target does not keep it alive.
    UPROPERTY(Transient)
    TWeakObjectPtr<UTerTargetInfoComponent> LockOnTarget;
};
