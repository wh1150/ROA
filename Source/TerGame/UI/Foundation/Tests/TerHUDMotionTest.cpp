#include "UI/Foundation/TerHUDMotionScreen.h"

#include "Curves/CurveFloat.h"
#include "Misc/AutomationTest.h"
#include "Components/RetainerBox.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerTags.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerHUDMotionTest, "Ter.UI.HUDMotion.TEST.DirectionAndTiming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerHUDMotionTest::RunTest(const FString& Parameters)
{
    FTerHUDMotionProfile Profile;
    FWidgetTransform Left;
    FWidgetTransform Right;
    FVector2D PerspectiveLeft = FVector2D::ZeroVector;
    FVector2D PerspectiveRight = FVector2D::ZeroVector;
    UTerHUDMotionScreen::AddProfile(Left, PerspectiveLeft, Profile, FVector2D(-1.0, -1.0), 1.0f, 1.0f);
    UTerHUDMotionScreen::AddProfile(Right, PerspectiveRight, Profile, FVector2D(1.0, -1.0), 1.0f, 1.0f);
    TestTrue(TEXT("Right dash pushes left UI farther"), FMath::Abs(Left.Translation.X) > Right.Translation.X);
    TestTrue(TEXT("Both sides move outward"), Left.Translation.X < 0.0 && Right.Translation.X > 0.0);
    TestTrue(TEXT("Perspective has opposite signs"), PerspectiveLeft.X < 0.0 && PerspectiveRight.X > 0.0);
    TestTrue(TEXT("Corner rotation has opposite signs"), Left.Angle > 0.0f && Right.Angle < 0.0f);

    FWidgetTransform Inward;
    FVector2D Perspective = FVector2D::ZeroVector;
    Profile.Translation *= -1.0;
    UTerHUDMotionScreen::AddProfile(Inward, Perspective, Profile, FVector2D(-1.0, 1.0), 0.0f, 1.0f);
    TestTrue(TEXT("Backward dash gathers UI"), Inward.Translation.X > 0.0 && Inward.Translation.Y < 0.0);

    FTerHUDMotionPulse Pulse;
    FTerHUDMotionTiming Timing;
    Timing.EnterDuration = Timing.HoldDuration = Timing.ReturnDuration = 1.0f;
    Pulse.Play();
    Pulse.Update(0.5f, Timing);
    TestEqual(TEXT("Half entry"), Pulse.Value, 0.5f);
    Pulse.Update(0.0f, Timing);
    TestEqual(TEXT("Paused clock does not advance"), Pulse.Age, 0.5f);
    Pulse.Play();
    Pulse.Update(0.5f, Timing);
    TestEqual(TEXT("Repeated event continues from current output"), Pulse.Value, 0.75f);
    Pulse.Update(1.0f, Timing);
    TestEqual(TEXT("Hold reaches full amount"), Pulse.Value, 1.0f);
    Pulse.Update(1.0f, Timing);
    TestEqual(TEXT("Half return"), Pulse.Value, 0.5f);
    Pulse.Update(0.5f, Timing);
    TestEqual(TEXT("Return restores neutral exactly"), Pulse.Value, 0.0f);
    TestFalse(TEXT("Complete pulse sleeps"), Pulse.bActive);
    Pulse.Update(10.0f, Timing);
    TestEqual(TEXT("Complete pulse does no more work"), Pulse.Age, 3.0f);
    Timing.EnterDuration = Timing.HoldDuration = Timing.ReturnDuration = 0.0f;
    Pulse.Play();
    Pulse.Update(0.0f, Timing);
    TestFalse(TEXT("Zero duration completes without division"), Pulse.bActive);

    Timing.EnterDuration = 1.0f;
    Timing.EnterCurve = NewObject<UCurveFloat>();
    Timing.EnterCurve->FloatCurve.AddKey(0.0f, 0.0f);
    Timing.EnterCurve->FloatCurve.AddKey(0.5f, 0.8f);
    Timing.EnterCurve->FloatCurve.AddKey(1.0f, 1.0f);
    Pulse.Play();
    Pulse.Update(0.5f, Timing);
    TestEqual(TEXT("Designer curve controls entry"), Pulse.Value, 0.8f);

    // 실제 라우터 구독·소유자 필터와 이동 출력까지 검사한다. Slate/월드 Tick은 생성하지 않는다.
    UClass* HUDClass = LoadClass<UTerHUDMotionScreen>(nullptr,
        TEXT("/Game/Ter/UI/Hud/WBP_TerUIHUDScreen.WBP_TerUIHUDScreen_C"));
    if (!TestNotNull(TEXT("HUD motion BP exists"), HUDClass)) return false;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone();
    UWorld* World = Instance->GetWorld();
    APlayerController* Controller = World->SpawnActor<APlayerController>();
    World->AddController(Controller);
    ULocalPlayer* Player = NewObject<ULocalPlayer>(GEngine);
    Controller->SetPlayer(Player);
    APawn* Pawn = World->SpawnActor<APawn>();
    APawn* OtherPawn = World->SpawnActor<APawn>();
    Controller->Possess(Pawn);
    TStrongObjectPtr<UTerHUDMotionScreen> HUD(NewObject<UTerHUDMotionScreen>(Controller, HUDClass));
    HUD->SetOwningPlayer(Controller);
    TestEqual(TEXT("Fixture resolves owning Pawn"), HUD->GetOwningPlayerPawn(), Pawn);
    HUD->SourcePawn = Pawn;
    HUD->AttackTranslation = FVector2D(1.5, 1.0);
    HUD->AttackTiming = FTerHUDMotionTiming();
    HUD->AttackTiming.EnterDuration = 0.02f;
    HUD->AttackTiming.HoldDuration = 0.0f;
    HUD->AttackTiming.ReturnDuration = 0.06f;
    URetainerBox* Retainer = NewObject<URetainerBox>(HUD.Get());
    UTerHUDMotionScreen::FPointState Point;
    Point.Widget = Retainer;
    Point.Direction = FVector2D(-1.0, 1.0);
    Point.Base.Translation = FVector2D(12.0, 15.0);
    Point.Base.Angle = 7.0f;
    Retainer->SetRenderTransform(Point.Base);
    HUD->Points.Add(Point);
    auto& Router = UGameplayMessageSubsystem::Get(Controller);
    FGameplayMessageListenerHandle Listener = Router.RegisterListener(
        TerPlayerTags::Message_Player_AttackStarted, HUD.Get(), &UTerHUDMotionScreen::HandleAttackStarted);
    FTerPlayerAttackStartedMessage Attack;
    Attack.Character = OtherPawn;
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Attack);
    TestFalse(TEXT("Other player's attack is ignored"), HUD->AttackPulse.bActive);
    Attack.Character = Pawn;
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Attack);
    TestTrue(TEXT("Actual attack message starts a pulse"), HUD->AttackPulse.bActive);
    HUD->AttackPulse.Update(HUD->AttackTiming.EnterDuration * 0.5f, HUD->AttackTiming);
    HUD->ApplyMotion();
    TestTrue(TEXT("Attack makes a small outward movement"),
        Retainer->GetRenderTransform().Translation.X < Point.Base.Translation.X
        && Retainer->GetRenderTransform().Translation.Y > Point.Base.Translation.Y);
    TestEqual(TEXT("Attack does not rotate HUD"), Retainer->GetRenderTransform().Angle, Point.Base.Angle);
    TestFalse(TEXT("Attack needs no extra retainer capture"), Retainer->IsRetainRendering());
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Attack);
    TestEqual(TEXT("Every attack restarts the short pulse"), HUD->AttackPulse.Age, 0.0f);
    TestEqual(TEXT("Repeat continues from current output"), HUD->AttackPulse.Start, 0.5f);
    HUD->AttackPulse.Update(1.0f, HUD->AttackTiming);
    HUD->ApplyMotion();
    TestTrue(TEXT("Attack returns exactly to the BP layout"), Retainer->GetRenderTransform() == Point.Base);
    HUD->bDead = true;
    Router.BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Attack);
    TestFalse(TEXT("Death blocks attack motion"), HUD->AttackPulse.bActive);
    Listener.Unregister();
    HUD->ResetMotion();
    HUD.Reset();
    Instance->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
