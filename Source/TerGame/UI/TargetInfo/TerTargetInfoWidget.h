#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIUserWidget.h"
#include "Styling/SlateBrush.h"
#include "TerTargetInfoWidget.generated.h"

class UTerTargetInfoComponent;
class UBorder;
class UProgressBar;
class UTextBlock;
class UInputAction;
class UEnhancedInputComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UCurveFloat;

UENUM(BlueprintType)
enum class ETerTargetMarkerPhase : uint8
{
    None,
    Dot,
    Circle,
    RoundedSquare,
    Square,
    Hold,
    Shrink,
    Settled
};

/** HUD entry point; target acquisition and camera control belong to the lock-on system. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerTargetInfoWidget : public UTerUIUserWidget
{
    GENERATED_BODY()

public:
    UTerTargetInfoWidget(const FObjectInitializer& ObjectInitializer);

    /** BP: Assign the target's info component; nullptr clears the current target. */
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info")
    void SetLockOnTarget(UTerTargetInfoComponent* NewTarget);

    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info")
    void ClearLockOnTarget();

    UFUNCTION(BlueprintPure, Category = "Ter|Target Info")
    UTerTargetInfoComponent* GetLockOnTarget() const;

    UFUNCTION(BlueprintPure, Category = "Ter|Target Info")
    bool GetTargetScreenBounds(FVector2D& Min, FVector2D& Max) const;

    /** BP: Register an actor's visible mesh bounds. Hidden actors stay registered but are skipped. */
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Avoidance")
    void RegisterAvoidanceActor(AActor* Actor);

    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Avoidance")
    void UnregisterAvoidanceActor(AActor* Actor);

    /** BP: Register the actual panel to avoid, rather than a full-screen WBP root. */
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Avoidance")
    void RegisterAvoidanceWidget(UWidget* Widget);

    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Avoidance")
    void UnregisterAvoidanceWidget(UWidget* Widget);

    /** BP: Clear extra avoidance targets; monster and player protection stays enabled. */
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Avoidance")
    void ClearAvoidanceTargets();

    /** BP: Action already mapped by the player IMC. Started toggles this HUD once per press. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ter|Target Info|Input")
    TObjectPtr<UInputAction> ToggleInputAction;

    /** BP: Start hidden so the first Tab press reveals the HUD. Hiding keeps target/input alive. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info|Input")
    bool bTargetInfoEnabled = false;

    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info")
    void SetTargetInfoEnabled(bool bEnabled);

    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info")
    void ToggleTargetInfo();

    /** BP: Minimum screen pixel clearance from monster, player and registered avoidance bounds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Layout",
        meta = (ClampMin = "0"))
    float InfoGap = 24.0f;

    /** BP: Horizontal screen pixel distance limit. Only the excess is compensated. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Layout",
        meta = (ClampMin = "0"))
    float InfoFollowDistance = 200.0f;

    /** BP: Horizontal correction and height interpolation speed. Zero applies them immediately. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Layout",
        meta = (ClampMin = "0"))
    float InfoFollowSpeed = 10.0f;

    /** BP: Upper screen safety margin; the panel follows the target until this boundary. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Layout",
        meta = (ClampMin = "0", ClampMax = "0.45"))
    float TopExcludedRatio = 0.25f;

    /** BP: Lower screen safety margin; the panel follows the target until this boundary. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Layout",
        meta = (ClampMin = "0", ClampMax = "0.45"))
    float BottomExcludedRatio = 0.25f;

    /** BP: Animated marker and leader line color. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Marker")
    FLinearColor MarkerColor = FLinearColor(0.1f, 0.8f, 1.0f);

    /** BP: Marker line thickness in screen pixels, independent of viewport DPI. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Marker",
        meta = (ClampMin = "1"))
    float MarkerThickness = 2.0f;

    /** BP: UI material using Size, Thickness, Expansion, Shape, Corner and MarkerColor parameters. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ter|Target Info|Marker")
    TObjectPtr<UMaterialInterface> MarkerMaterial;

    /** BP: Seconds per dot/circle/rounded square/square transition; zero skips transitions. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Marker",
        meta = (ClampMin = "0", Units = "s"))
    float MarkerStageDuration = 0.15f;

    /** BP: Seconds to keep the completed square before shrinking. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Marker",
        meta = (ClampMin = "0", Units = "s"))
    float MarkerHoldDuration = 2.0f;

    /** BP: Total seconds for square -> rounded square -> circle -> dot. Info stays visible. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Marker",
        meta = (ClampMin = "0", Units = "s"))
    float MarkerShrinkDuration = 0.25f;

    /** BP: Normalized time/progress (0..1) for each intro transition. Unassigned uses linear time. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Marker")
    TObjectPtr<UCurveFloat> MarkerTransitionCurve;

    /** BP: Normalized time/progress (0..1) for the complete reverse sequence. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Marker")
    TObjectPtr<UCurveFloat> MarkerShrinkCurve;

    /** BP: Seconds for two blinks when showing or hiding the line. Zero switches immediately. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ter|Target Info|Leader",
        meta = (ClampMin = "0", Units = "s"))
    float LeaderBlinkDuration = 0.3f;

    /** BP: UI material for the complete diagonal/elbow/horizontal leader path. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ter|Target Info|Leader")
    TObjectPtr<UMaterialInterface> LeaderMaterial;

    UPROPERTY(Transient, BlueprintReadOnly, Category = "Ter|Target Info|Marker")
    ETerTargetMarkerPhase MarkerPhase = ETerTargetMarkerPhase::None;

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
        const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

    /** BP Designer: A Border directly inside the full-screen Canvas; its content owns layout. */
    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Ter|Target Info")
    TObjectPtr<UBorder> InfoPanel;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Ter|Target Info")
    TObjectPtr<UTextBlock> TargetName;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Ter|Target Info")
    TObjectPtr<UProgressBar> TargetHealth;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Ter|Target Info")
    TObjectPtr<UTextBlock> TargetHealthText;

    /** BP: Refresh the information layout; nullptr means hide/clear all target information. */
    UFUNCTION(BlueprintImplementableEvent, Category = "Ter|Target Info")
    void OnTargetInfoChanged(UTerTargetInfoComponent* Target);

private:
    UFUNCTION()
    void HandleInfoChanged();
    void UpdateScreenBounds(const FGeometry& Geometry);
    void UpdateInfoPlacement(const FGeometry& Geometry, float DeltaTime);
    void UpdateMarker(const FGeometry& Geometry, float DeltaTime);
    void UpdateLeader(const FGeometry& Geometry, float DeltaTime);
    void ResetMarkerAnimation();
    void GetLeaderPoints(const FGeometry& Geometry, FVector2D& Start,
        FVector2D& Elbow, FVector2D& End) const;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> MarkerMID;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> LeaderMID;

    FSlateBrush LeaderBrush;
    FBox2D LeaderBounds = FBox2D(ForceInit);

    FSlateBrush MarkerBrush;
    // Only the first visible target plays the intro during this HUD instance's lifetime.
    bool bHasPlayedIntro = false;
    float MarkerElapsed = 0.0f;
    float MarkerExpansion = 0.0f;
    bool bLeaderVisible = false;
    float LeaderElapsed = 0.0f;
    float LeaderStartAlpha = 0.0f;
    float LeaderAlpha = 0.0f;

    FBox2D ScreenBounds = FBox2D(ForceInit);
    FBox2D PlayerScreenBounds = FBox2D(ForceInit);
    TArray<FBox2D> ExtraAvoidanceBounds;

    // Weak registrations never extend actor/widget lifetime and survive lock-on target changes.
    UPROPERTY(Transient)
    TArray<TWeakObjectPtr<AActor>> AvoidanceActors;

    UPROPERTY(Transient)
    TArray<TWeakObjectPtr<UWidget>> AvoidanceWidgets;

    bool bHasInfoPosition = false;
    FVector2D InfoPositionRatio = FVector2D::ZeroVector;

    // Own input component stays on the local player's stack while the HUD is hidden.
    UPROPERTY(Transient)
    TObjectPtr<UEnhancedInputComponent> ToggleInputComponent;

    TWeakObjectPtr<APlayerController> ToggleInputPlayer;

    // Weak reference: displaying a target does not keep it alive.
    UPROPERTY(Transient)
    TWeakObjectPtr<UTerTargetInfoComponent> LockOnTarget;
};
