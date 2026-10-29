#pragma once

#include "UI/TerUIActivatableWidget.h"
#include "UI/Foundation/TerHUDMotionTypes.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/TerPlayerUIMessages.h"
#include "TerHUDMotionScreen.generated.h"

class URetainerBox;
class UMaterialInstanceDynamic;
struct FTerPlayerAttackStartedMessage;

// --- BP가 포인트 계층과 머티리얼을 구성하고, C++은 메시지에 따른 표시 변환만 처리한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerHUDMotionScreen : public UTerUIActivatableWidget
{
    GENERATED_BODY()

public:
    UTerHUDMotionScreen(const FObjectInitializer& ObjectInitializer);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Points")
    TArray<FTerHUDMotionPoint> MotionPoints;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Dash")
    FTerHUDMotionProfile ForwardDash;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Dash")
    FTerHUDMotionProfile BackwardDash;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Dash")
    FTerHUDMotionProfile LeftDash;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Dash")
    FTerHUDMotionProfile RightDash;

    // --- 일반 이동 시 좌우 관성 이동량과 전후 방사 이동량. 쉬어·회전은 적용하지 않는다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Movement")
    FVector2D MovementTranslation = FVector2D(10.0, 6.0);

    // --- 이동 방향 변경을 따라가는 속도(1/초). 0이면 즉시 반영한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Movement", meta=(ClampMin="0"))
    float MovementBlendSpeed = 10.0f;

    // --- 공격이 실제 시작될 때 바깥 방향으로 짧게 튕기는 이동량(Slate 단위). 회전·쉬어는 없다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Attack")
    FVector2D AttackTranslation = FVector2D(1.5, 1.0);

    // --- 공격마다 현재 표시값에서 다시 시작하는 짧은 진입·유지·복귀 시간과 커브.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Attack")
    FTerHUDMotionTiming AttackTiming;

    // --- 실제 피격 시 진동의 가로·세로 진폭(Slate 단위).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Hit")
    FVector2D HitAmplitude = FVector2D(5.0, 3.0);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Hit")
    FTerHUDMotionTiming HitTiming;

    // --- 진동 주파수(Hz). 월드 시간과 함께 정지한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Hit", meta=(ClampMin="0"))
    float HitFrequency = 28.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Motion|Heal")
    FTerHUDMotionProfile HealMotion;

    // --- BP에서 포인트 구성을 변경한 뒤 재호출. 이전 변환 복원 후 이름으로 한 번만 캐시한다.
    UFUNCTION(BlueprintCallable, Category="HUD|Motion")
    void RefreshMotionPoints();

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeOnDeactivated() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

private:
    friend class FTerHUDMotionTest;

    struct FPointState
    {
        TWeakObjectPtr<URetainerBox> Widget;
        FWidgetTransform Base;
        FVector2D Direction;
        float Strength = 1.0f;
        FVector2D LastPerspective = FVector2D::ZeroVector;
        TWeakObjectPtr<UMaterialInstanceDynamic> LastMID;
        FWidgetTransform DashStart;
        FWidgetTransform CurrentDash;
        FVector2D DashStartPerspective = FVector2D::ZeroVector;
        FVector2D CurrentDashPerspective = FVector2D::ZeroVector;
    };

    void HandleMotion(FGameplayTag Channel, const FTerHUDMotionMessage& Message);
    void HandleAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
    void HandleHit(FGameplayTag Channel, const FTerHUDNoiseMessage& Message);
    void HandleHealth(FGameplayTag Channel, const FTerPlayerUIHealthMessage& Message);
    void RequestSnapshots();
    void ResetMotion();
    void ApplyMotion();
    static void AddProfile(FWidgetTransform& Transform, FVector2D& Perspective,
        const FTerHUDMotionProfile& Profile, const FVector2D& Direction, float Side, float Weight);

    UPROPERTY(Transient)
    FTerHUDMotionProfile ActiveDash;

    TArray<FPointState> Points;
    TArray<FGameplayMessageListenerHandle> Listeners;
    TWeakObjectPtr<APawn> SourcePawn;
    TWeakObjectPtr<ATerPlayerState> HealthSource;
    FTerHUDMotionPulse DashPulse;
    FTerHUDMotionPulse HitPulse;
    FTerHUDMotionPulse HealPulse;
    FTerHUDMotionPulse AttackPulse;
    FVector2D MovementTarget = FVector2D::ZeroVector;
    FVector2D MovementCurrent = FVector2D::ZeroVector;
    float DashSide = 0.0f;
    float LastHP = 0.0f;
    bool bHasHealth = false;
    bool bDead = false;
};

