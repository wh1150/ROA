#include "UI/Foundation/TerHUDMotionScreen.h"

#include "Components/RetainerBox.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerAttackMessage.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

void FTerHUDMotionPulse::Play()
{
    Start = Value;
    Age = 0.0f;
    bActive = true;
}

void FTerHUDMotionPulse::Update(float Seconds, const FTerHUDMotionTiming& Timing)
{
    if (!bActive) return;
    Age += FMath::Max(0.0f, Seconds);
    const float Enter = FMath::Max(0.0f, Timing.EnterDuration);
    const float HoldEnd = Enter + FMath::Max(0.0f, Timing.HoldDuration);
    const float End = HoldEnd + FMath::Max(0.0f, Timing.ReturnDuration);
    if (Age >= End)
    {
        Value = 0.0f;
        bActive = false;
    }
    else if (Age < Enter)
    {
        Value = FMath::Lerp(Start, 1.0f,
            UTerUIEffectLibrary::EvaluateProgress(Timing.EnterCurve, Age / Enter));
    }
    else if (Age < HoldEnd)
    {
        Value = 1.0f;
    }
    else
    {
        Value = 1.0f - UTerUIEffectLibrary::EvaluateProgress(
            Timing.ReturnCurve, (Age - HoldEnd) / FMath::Max(Timing.ReturnDuration, UE_SMALL_NUMBER));
    }
}

UTerHUDMotionScreen::UTerHUDMotionScreen(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    BackwardDash.Translation = -ForwardDash.Translation;
    BackwardDash.Angle = -ForwardDash.Angle;
    BackwardDash.Shear = -ForwardDash.Shear;
    BackwardDash.Perspective = -ForwardDash.Perspective;
    AttackTiming.EnterDuration = 0.025f;
    AttackTiming.HoldDuration = 0.0f;
    AttackTiming.ReturnDuration = 0.07f;
    HitTiming.EnterDuration = 0.015f;
    HitTiming.HoldDuration = 0.02f;
    HitTiming.ReturnDuration = 0.18f;
    HealMotion.Translation = FVector2D(-12.0, -8.0);
    HealMotion.Angle = 0.0f;
    HealMotion.Shear = FVector2D::ZeroVector;
    HealMotion.Perspective = FVector2D::ZeroVector;
    HealMotion.Timing.EnterDuration = 0.1f;
    HealMotion.Timing.ReturnDuration = 0.25f;
}

void UTerHUDMotionScreen::NativeConstruct()
{
    RefreshMotionPoints();
    SourcePawn = GetOwningPlayerPawn();
    if (UGameplayMessageSubsystem::HasInstance(this))
    {
        auto& Router = UGameplayMessageSubsystem::Get(this);
        Listeners.Add(Router.RegisterListener(TerPlayerTags::UI_HUD_Motion, this, &ThisClass::HandleMotion));
        Listeners.Add(Router.RegisterListener(TerPlayerTags::UI_HUD_Noise, this, &ThisClass::HandleHit));
        Listeners.Add(Router.RegisterListener(TerPlayerTags::UI_Health_Changed, this, &ThisClass::HandleHealth));
        Listeners.Add(Router.RegisterListener(
            TerPlayerTags::Message_Player_AttackStarted, this, &ThisClass::HandleAttackStarted));
        RequestSnapshots();
    }
    Super::NativeConstruct();
}

void UTerHUDMotionScreen::NativeDestruct()
{
    for (auto& Listener : Listeners) Listener.Unregister();
    Listeners.Reset();
    ResetMotion();
    Points.Reset();
    Super::NativeDestruct();
}

void UTerHUDMotionScreen::NativeOnDeactivated()
{
    ResetMotion();
    Super::NativeOnDeactivated();
}

void UTerHUDMotionScreen::RefreshMotionPoints()
{
    ResetMotion();
    Points.Reset(MotionPoints.Num());
    for (const FTerHUDMotionPoint& Config : MotionPoints)
    {
        URetainerBox* Widget = Cast<URetainerBox>(GetWidgetFromName(Config.WidgetName));
        if (!Widget) continue;
        FPointState Point;
        Point.Widget = Widget;
        Point.Base = Widget->GetRenderTransform();
        Point.Direction = Config.Direction.ClampAxes(-1.0, 1.0);
        Point.Strength = FMath::Max(0.0f, Config.Strength);
        Points.Add(Point);
    }
}

void UTerHUDMotionScreen::HandleMotion(FGameplayTag, const FTerHUDMotionMessage& Message)
{
    if (Message.Pawn != GetOwningPlayerPawn() || !Message.Pawn) return;
    if (SourcePawn.Get() != Message.Pawn)
    {
        ResetMotion();
        SourcePawn = Message.Pawn;
        RequestSnapshots();
    }
    if (bDead) return;
    if (Message.bDash)
    {
        // 반대 방향 재대쉬도 현재 포인트별 출력에서 새 방향으로 진입한다.
        for (FPointState& Point : Points)
        {
            Point.DashStart = Point.CurrentDash;
            Point.DashStartPerspective = Point.CurrentDashPerspective;
        }
        const FVector2D Direction = Message.Direction;
        DashSide = FMath::Abs(Direction.X) > FMath::Abs(Direction.Y) ? FMath::Sign(Direction.X) : 0.0f;
        ActiveDash = DashSide < 0.0f ? LeftDash : DashSide > 0.0f ? RightDash
            : Direction.Y < 0.0f ? BackwardDash : ForwardDash;
        DashPulse.Value = 0.0f;
        DashPulse.Play();
    }
    else
    {
        MovementTarget = Message.Direction.GetClampedToMaxSize(1.0);
    }
}

void UTerHUDMotionScreen::HandleAttackStarted(FGameplayTag, const FTerPlayerAttackStartedMessage& Message)
{
    if (!Message.Character || Message.Character != GetOwningPlayerPawn()) return;
    if (SourcePawn.Get() != Message.Character)
    {
        ResetMotion();
        SourcePawn = GetOwningPlayerPawn();
        RequestSnapshots();
    }
    if (!bDead) AttackPulse.Play();
}

void UTerHUDMotionScreen::HandleHit(FGameplayTag, const FTerHUDNoiseMessage& Message)
{
    if (!Message.Avatar || Message.Avatar != GetOwningPlayerPawn()) return;
    if (Message.Event == ETerHUDNoiseEvent::Death)
    {
        ResetMotion();
        bDead = true;
    }
    else if (!bDead)
    {
        HitPulse.Play();
    }
}

void UTerHUDMotionScreen::HandleHealth(FGameplayTag, const FTerPlayerUIHealthMessage& Message)
{
    if (!GetOwningPlayer() || Message.PlayerState != GetOwningPlayer()->PlayerState
        || !Message.PlayerState || !FMath::IsFinite(Message.HP)) return;
    if (!bDead && bHasHealth && HealthSource == Message.PlayerState && Message.HP > LastHP)
    {
        HealPulse.Play();
    }
    HealthSource = Message.PlayerState;
    LastHP = Message.HP;
    bHasHealth = true;
}

void UTerHUDMotionScreen::RequestSnapshots()
{
    if (!GetOwningPlayer() || !UGameplayMessageSubsystem::HasInstance(this)) return;
    auto& Router = UGameplayMessageSubsystem::Get(this);
    FTerPlayerUIHealthRequest Request;
    Request.PlayerController = GetOwningPlayer();
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Request, Request);
    FTerPlayerUIDashRequest MotionRequest;
    MotionRequest.PlayerController = GetOwningPlayer();
    Router.BroadcastMessage(TerPlayerTags::UI_HUD_Motion_Request, MotionRequest);
}

void UTerHUDMotionScreen::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    if (SourcePawn.Get() != GetOwningPlayerPawn())
    {
        ResetMotion();
        SourcePawn = GetOwningPlayerPawn();
        RequestSnapshots();
    }
    const float Seconds = UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this);
    if (bDead || Seconds <= 0.0f || (!DashPulse.bActive && !HitPulse.bActive && !HealPulse.bActive && !AttackPulse.bActive
        && MovementCurrent == MovementTarget)) return;
    DashPulse.Update(Seconds, ActiveDash.Timing);
    HitPulse.Update(Seconds, HitTiming);
    HealPulse.Update(Seconds, HealMotion.Timing);
    AttackPulse.Update(Seconds, AttackTiming);
    const float Blend = MovementBlendSpeed > 0.0f ? 1.0f - FMath::Exp(-MovementBlendSpeed * Seconds) : 1.0f;
    MovementCurrent = FMath::Lerp(MovementCurrent, MovementTarget, Blend);
    if (MovementCurrent.Equals(MovementTarget, 0.001)) MovementCurrent = MovementTarget;
    ApplyMotion();
}

void UTerHUDMotionScreen::AddProfile(FWidgetTransform& Transform, FVector2D& Perspective,
    const FTerHUDMotionProfile& Profile, const FVector2D& Direction, float Side, float Weight)
{
    const float Amount = Weight * (1.0f - Direction.X * Side * FMath::Clamp(Profile.SideBias, 0.0f, 1.0f));
    Transform.Translation += Direction * Profile.Translation * Amount;
    Transform.Angle += Profile.Angle * Direction.X * Direction.Y * Amount;
    Transform.Shear += FVector2D(Direction.Y, Direction.X) * Profile.Shear * Amount;
    Perspective += Direction * Profile.Perspective * Amount;
}

void UTerHUDMotionScreen::ApplyMotion()
{
    const FVector2D Shake(FMath::Sin(HitPulse.Age * HitFrequency * 2.0f * PI),
        FMath::Sin(HitPulse.Age * HitFrequency * 2.0f * PI * 1.37f));
    const float PreviousDashWeight = DashPulse.bActive && ActiveDash.Timing.EnterDuration > 0.0f
        ? 1.0f - UTerUIEffectLibrary::EvaluateProgress(ActiveDash.Timing.EnterCurve,
            DashPulse.Age / ActiveDash.Timing.EnterDuration) : 0.0f;
    for (FPointState& Point : Points)
    {
        URetainerBox* Widget = Point.Widget.Get();
        if (!Widget) continue;
        FWidgetTransform Transform = Point.Base;
        FVector2D Perspective = FVector2D::ZeroVector;
        FWidgetTransform Dash;
        AddProfile(Dash, Perspective, ActiveDash, Point.Direction, DashSide, DashPulse.Value * Point.Strength);
        Dash.Translation += Point.DashStart.Translation * PreviousDashWeight;
        Dash.Angle += Point.DashStart.Angle * PreviousDashWeight;
        Dash.Shear += Point.DashStart.Shear * PreviousDashWeight;
        Perspective += Point.DashStartPerspective * PreviousDashWeight;
        Point.CurrentDash = Dash;
        Point.CurrentDashPerspective = Perspective;
        Transform.Translation += Dash.Translation;
        Transform.Angle += Dash.Angle;
        Transform.Shear += Dash.Shear;
        AddProfile(Transform, Perspective, HealMotion, Point.Direction, 0.0f, HealPulse.Value * Point.Strength);
        Transform.Translation += FVector2D(-MovementCurrent.X * MovementTranslation.X,
            Point.Direction.Y * MovementCurrent.Y * MovementTranslation.Y) * Point.Strength;
        Transform.Translation += Shake * HitAmplitude * HitPulse.Value * Point.Strength;
        Transform.Translation += Point.Direction * AttackTranslation * AttackPulse.Value * Point.Strength;
        if (!(Widget->GetRenderTransform() == Transform)) Widget->SetRenderTransform(Transform);
        // 캡처는 원근 변형이 있을 때만 활성화한다. 이동·회전·쉬어에는 RT가 필요 없다.
        const bool bPerspective = !Perspective.IsNearlyZero(0.00001);
        if (Widget->IsRetainRendering() != bPerspective) Widget->SetRetainRendering(bPerspective);
        if (bPerspective)
        {
            if (UMaterialInstanceDynamic* MID = Widget->GetEffectMaterial())
            {
                if (Point.LastMID.Get() != MID || Point.LastPerspective != Perspective)
                {
                    static const FName PerspectiveName(TEXT("Perspective"));
                    MID->SetVectorParameterValue(PerspectiveName,
                        FLinearColor(Perspective.X, Perspective.Y, 0.0f, 0.0f));
                    Point.LastMID = MID;
                }
                Widget->RequestRender();
            }
        }
        Point.LastPerspective = Perspective;
    }
}

void UTerHUDMotionScreen::ResetMotion()
{
    DashPulse = FTerHUDMotionPulse();
    HitPulse = FTerHUDMotionPulse();
    HealPulse = FTerHUDMotionPulse();
    AttackPulse = FTerHUDMotionPulse();
    MovementCurrent = MovementTarget = FVector2D::ZeroVector;
    ActiveDash = FTerHUDMotionProfile();
    bHasHealth = false;
    HealthSource.Reset();
    bDead = false;
    for (FPointState& Point : Points)
    {
        if (URetainerBox* Widget = Point.Widget.Get())
        {
            Widget->SetRenderTransform(Point.Base);
            Widget->SetRetainRendering(false);
        }
        Point.LastPerspective = FVector2D::ZeroVector;
        Point.DashStart = Point.CurrentDash = FWidgetTransform();
        Point.DashStartPerspective = Point.CurrentDashPerspective = FVector2D::ZeroVector;
    }
}
