#include "Character/Suget/TerSugetFaceComponent.h"
#include "Character/Suget/TerSugetFaceLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetExpressionTest, "Ter.SugetFace.ExpressionTransition",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetExpressionTest::RunTest(const FString& Parameters)
{
    // BP Details는 작성 도구를 노출하지 않고 런타임 제어와 이전 저장 데이터는 유지한다.
    UClass* FaceClass = UTerSugetFaceComponent::StaticClass();
    for (const TCHAR* Name : {TEXT("LeftEye"), TEXT("RightEye"), TEXT("ExpressionPresets")})
    {
        FProperty* Property = FaceClass->FindPropertyByName(Name);
        TestNotNull(Name, Property);
        if (Property) TestFalse(Name, Property->HasAnyPropertyFlags(CPF_Edit));
    }
    TestNull(TEXT("Creation name removed"), FaceClass->FindPropertyByName(TEXT("NewPresetName")));
    TestNull(TEXT("Creation API removed"), FaceClass->FindFunctionByName(TEXT("SaveExpressionPreset")));
    TestNull(TEXT("Save button removed"),
        FaceClass->FindFunctionByName(TEXT("SaveCurrentExpressionPreset")));
    TestFalse(TEXT("Old shape controls are not editable"),
        FTerSugetEyeSettings::StaticStruct()->FindPropertyByName(TEXT("TopTaper"))
            ->HasAnyPropertyFlags(CPF_Edit | CPF_BlueprintVisible));
    TestEqual(TEXT("Default eyes have eight contour points"),
        FTerSugetEyeSettings().ContourPoints.Num(), 8);
    TestNotNull(TEXT("Runtime eye setter preserved"),
        FaceClass->FindFunctionByName(TEXT("SetEyeSettings")));

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* Actor = World->SpawnActor<AActor>();
    UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Actor);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Actor->AddInstanceComponent(Mesh);
    Actor->SetRootComponent(Mesh);
    Mesh->RegisterComponent();
    UTerSugetFaceComponent* Face = NewObject<UTerSugetFaceComponent>(Actor);
    Actor->AddInstanceComponent(Face);
    Face->FaceMesh = Mesh;
    Face->MaterialSlot = Mesh->GetMaterialSlotNames()[0];
    Face->FaceMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Ter/Character/Suget/Face/Contour/M_SugetFaceContours"));
    if (!TestNotNull(TEXT("Numeric and contour surface material"),
        Face->FaceMaterial.Get())) return false;
    Face->InterpolationDuration = 0.2f;
    Face->ExpressionBlinkInterval = 10;
    Face->bAutoBlinkEnabled = false;
    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>(Face);
    FTerSugetFacePreset Open;
    Open.LeftEye = Face->LeftEye;
    Open.RightEye = Face->RightEye;
    static const TCHAR* BlinkNames[] = {TEXT("Blink_Basic_1"), TEXT("Blink_ClosingDrop_2"), TEXT("Blink_Closed_3"),
        TEXT("Blink_OpeningMound_4"), TEXT("Blink_OpeningDrop_5"), TEXT("Blink_Oval_6")};
    for (const TCHAR* Name : BlinkNames) Library->Poses.Add(Name, Open);
    FTerSugetFacePreset Happy = Open;
    Happy.LeftEye.HalfSize.Y = 0.04;
    Happy.RightEye.Rotation = 0.7f;
    FTerSugetFacePreset Sad = Open;
    Sad.LeftEye.HalfSize.Y = 0.02;
    Library->Poses.Add(TEXT("Happy"), Happy);
    Library->Poses.Add(TEXT("Sad"), Sad);
    Face->PoseLibrary = Library;
    Face->PresetName = TEXT("Blink_Basic_1");
    Face->RegisterComponent();
    Face->RegisterAllComponentTickFunctions(true);
    Face->BeginPlay();
    // 실제 BP 델리게이트를 다른 컴포넌트의 이름 Setter에 연결해 완료 통지를 관찰한다.
    UTerSugetFaceComponent* Observer = NewObject<UTerSugetFaceComponent>();
    Observer->PoseLibrary = Library;
    Face->OnExpressionApplied.AddDynamic(Observer, &UTerSugetFaceComponent::SetPresetName);

    TestTrue(TEXT("First request accepted"), Face->SetExpressionByName(TEXT("Happy")));
    TestTrue(TEXT("First request starts blink"), Face->IsBlinking());
    Face->TickComponent(0.1f, LEVELTICK_All, nullptr);
    const float BlinkTime = Face->BlinkElapsed;
    Face->SetExpressionByName(TEXT("Happy"));
    TestEqual(TEXT("Repeated target does not restart"), Face->BlinkElapsed, BlinkTime);
    Face->SetExpressionByName(TEXT("Sad"));
    TestEqual(TEXT("New target preserves blink progress"), Face->BlinkElapsed, BlinkTime);
    TestEqual(TEXT("Old face remains during blink"), Face->AppliedEyes[0].HalfSize, Open.LeftEye.HalfSize);
    // 다시 뜨는 마지막 포즈부터 최신 표정이어야 하며 종료 후 이전 표정이 재등장하지 않는다.
    Face->BlinkElapsed = Face->ActiveBlinkDuration * 6.0f / 8.0f;
    TestEqual(TEXT("Right eye opens into latest expression"),
        Face->EvaluateBlinkEye(1).HalfSize, Sad.RightEye.HalfSize);
    Face->BlinkElapsed = Face->ActiveBlinkDuration * 7.0f / 8.0f;
    TestEqual(TEXT("Left eye opens into latest expression"),
        Face->EvaluateBlinkEye(0).HalfSize, Sad.LeftEye.HalfSize);
    TestTrue(TEXT("No premature completion"), Observer->PresetName.IsNone());
    Face->TickComponent(0.025f, LEVELTICK_All, nullptr);
    TestFalse(TEXT("Blink finished"), Face->IsBlinking());
    TestEqual(TEXT("Blink boundary never restores old face"), Face->AppliedEyes[0].HalfSize,
        Sad.LeftEye.HalfSize);
    TestEqual(TEXT("Only latest request completes"), Observer->PresetName, FName(TEXT("Sad")));
    TestFalse(TEXT("Transition ends"), Face->IsExpressionTransitioning());
    TestFalse(TEXT("Idle tick stops"), Face->IsComponentTickEnabled());
    Observer->PresetName = NAME_None;
    Face->SetExpressionByName(TEXT("Sad"));
    TestTrue(TEXT("Repeated applied target does not notify"), Observer->PresetName.IsNone());

    Face->SetExpressionByName(TEXT("Happy"));
    TestFalse(TEXT("Cooldown goes directly to interpolation"), Face->IsBlinking());
    Face->TickComponent(0.05f, LEVELTICK_All, nullptr);
    const FTerSugetEyeSettings Visible = Face->AppliedEyes[0];
    Face->SetExpressionByName(TEXT("Sad"));
    TestEqual(TEXT("Interrupted blend starts from current face"), Face->StartEyes[0].HalfSize,
        Visible.HalfSize);
    Face->TickComponent(1.0f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Long frame completes latest target"), Observer->PresetName, FName(TEXT("Sad")));
    Face->LastExpressionBlinkEnd = -20;
    Face->SetExpressionByName(TEXT("Happy"));
    TestTrue(TEXT("Expired interval permits blink"), Face->IsBlinking());
    Face->SetExpressionByName(TEXT("Sad"), false);
    TestFalse(TEXT("Immediate request skips active blink"), Face->IsBlinking());
    TestEqual(TEXT("Immediate request notifies"), Observer->PresetName, FName(TEXT("Sad")));
    TestFalse(TEXT("Missing name leaves face intact"), Face->SetExpressionByName(TEXT("Missing")));

    Face->bHasExpressionBlinkEnded = false;
    TestTrue(TEXT("Manual blink starts"), Face->Blink());
    Face->SetExpressionByName(TEXT("Happy"));
    Face->TickComponent(1.0f, LEVELTICK_All, nullptr);
    TestFalse(TEXT("Manual blink does not set expression cooldown"), Face->bHasExpressionBlinkEnded);
    TestEqual(TEXT("Request during manual blink completes"), Observer->PresetName, FName(TEXT("Happy")));
    Face->SetExpressionByName(TEXT("Sad"), true, false);
    TestFalse(TEXT("Per-request blink bypass"), Face->IsBlinking());
    Face->SetEyeSettings(ETerSugetFaceEye::Left, Open.LeftEye, false);
    TestFalse(TEXT("Direct eye edit cancels pending expression"), Face->IsExpressionTransitioning());

    UTerSugetFaceAnimation* Animation = NewObject<UTerSugetFaceAnimation>(Face);
    Animation->Library = Library;
    Animation->Duration = 1;
    FTerSugetFaceKey Key;
    Key.PoseName = TEXT("Happy");
    Animation->LeftKeys.Add(Key);
    TestTrue(TEXT("Manual acting animation remains available"), Face->PlayFaceAnimation(Animation));
    const FTerSugetFacePreset Acting = Face->GetDisplayedPose();
    Face->SetExpressionByName(TEXT("Sad"), true, false);
    TestEqual(TEXT("Request during acting starts from displayed pose"),
        Face->StartEyes[0].HalfSize, Acting.LeftEye.HalfSize);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    // 애니메이션 교체 후 저장된 이름을 다시 요청해도 화면에서 표정 전환을 시작해야 한다.
    UTerSugetFaceAnimation* Replacement = NewObject<UTerSugetFaceAnimation>(Face);
    Replacement->Library = Library;
    Replacement->Duration = 1;
    Replacement->LeftKeys.Add(Key);
    Replacement->RightKeys.Add(Key);
    TestTrue(TEXT("First acting animation starts"), Face->PlayFaceAnimation(Animation));
    TestTrue(TEXT("Acting animation can be replaced"), Face->PlayFaceAnimation(Replacement));
    const FTerSugetFacePreset ReplacedPose = Face->GetDisplayedPose();
    Observer->PresetName = NAME_None;
    TestTrue(TEXT("Stored expression request accepted during acting"),
        Face->SetExpressionByName(TEXT("Sad"), true, false));
    TestNull(TEXT("Same-name request cancels acting"), Face->PlayingAnimation.Get());
    TestTrue(TEXT("Same-name request begins actual transition"), Face->IsExpressionTransitioning());
    TestEqual(TEXT("Same-name transition starts at displayed animation"),
        Face->StartEyes[0].HalfSize, ReplacedPose.LeftEye.HalfSize);
    Face->TickComponent(0.05f, LEVELTICK_All, nullptr);
    const float SameNameElapsed = Face->EyeElapsed[0];
    Face->SetExpressionByName(TEXT("Sad"), true, false);
    TestEqual(TEXT("Repeated request still does not restart interpolation"),
        Face->EyeElapsed[0], SameNameElapsed);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Stored expression completes after animation replacement"),
        Face->AppliedEyes[0].HalfSize, Sad.LeftEye.HalfSize);
    TestEqual(TEXT("Same-name transition completion notified"),
        Observer->PresetName, FName(TEXT("Sad")));
    Face->PlayFaceAnimation(Replacement);
    Face->SetPresetName(TEXT("Sad"));
    TestNull(TEXT("BP preset setter also cancels same-name acting"), Face->PlayingAnimation.Get());
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    // Construction Script 재실행은 BeginPlay 뒤 PresetName만 복원할 수 있다.
    Face->SetExpressionByName(TEXT("Blink_Basic_1"), false);
    Face->PresetName = TEXT("Happy");
    // 캐시는 표정뿐 아니라 BeginPlay에서 사용한 기본 머티리얼도 나중에 교체한다.
    UMaterialInstanceDynamic* TemplateMID = Face->GetFaceMaterial();
    Face->FaceMaterial = NewObject<UMaterial>(GetTransientPackage());
    Observer->PresetName = NAME_None;
    Face->PostApplyToComponent();
    TestNotEqual(TEXT("Late restored material replaces template MID"),
        Face->GetFaceMaterial(), TemplateMID);
    TestEqual(TEXT("Restored MID uses selected shader parent"),
        Face->GetFaceMaterial()->Parent.Get(), Face->FaceMaterial.Get());
    TestEqual(TEXT("Restored preset synchronizes active name"),
        Face->ActivePresetName, FName(TEXT("Happy")));
    TestEqual(TEXT("Restored preset replaces template eye goal"),
        Face->LeftEye.HalfSize, Happy.LeftEye.HalfSize);
    TestEqual(TEXT("Restored preset replaces displayed basic face"),
        Face->AppliedEyes[0].HalfSize, Happy.LeftEye.HalfSize);
    TestTrue(TEXT("Reconstruction does not emit expression completion"),
        Observer->PresetName.IsNone());
    Face->SetExpressionByName(TEXT("Sad"), true, false);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Expression changes still work after reconstruction"),
        Face->AppliedEyes[0].HalfSize, Sad.LeftEye.HalfSize);
    Face->AutoBlinkMinInterval = 5;
    Face->AutoBlinkMaxInterval = 2;
    Face->SetAutoBlinkEnabled(true);
    FTimerManager& Timers = World->GetTimerManager();
    const float FirstDelay = Timers.GetTimerRemaining(Face->AutoBlinkTimer);
    bool bDifferentDelay = false;
    for (int32 Index = 0; Index < 16; ++Index)
    {
        Face->ScheduleAutoBlink();
        const float Delay = Timers.GetTimerRemaining(Face->AutoBlinkTimer);
        TestTrue(TEXT("Random delay respects reversed range"), Delay >= 2 && Delay <= 5);
        bDifferentDelay |= Delay != FirstDelay;
    }
    TestTrue(TEXT("Each reservation chooses a fresh delay"), bDifferentDelay);
    TestFalse(TEXT("Waiting timer does not enable face tick"), Face->IsComponentTickEnabled());
    Face->PlayFaceAnimation(Animation);
    Face->TryAutoBlink();
    TestFalse(TEXT("Auto blink does not interrupt acting"), Face->IsBlinking());
    TestTrue(TEXT("Busy auto blink schedules another attempt"),
        Timers.TimerExists(Face->AutoBlinkTimer));
    Face->StopFaceAnimation();
    Face->SetExpressionByName(TEXT("Happy"), true, false);
    Face->TryAutoBlink();
    TestFalse(TEXT("Auto blink does not interrupt expression interpolation"), Face->IsBlinking());
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    const FTerSugetFacePreset BeforeAutoBlink = Face->GetDisplayedPose();
    const double PreviousExpressionBlinkEnd = Face->LastExpressionBlinkEnd;
    Face->TryAutoBlink();
    TestTrue(TEXT("Idle auto blink starts"), Face->IsBlinking());
    TestFalse(TEXT("Blink cancels waiting timer"), Timers.TimerExists(Face->AutoBlinkTimer));
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Auto blink restores current expression"), Face->AppliedEyes[0].HalfSize,
        BeforeAutoBlink.LeftEye.HalfSize);
    TestEqual(TEXT("Auto blink leaves emotion cooldown unchanged"), Face->LastExpressionBlinkEnd,
        PreviousExpressionBlinkEnd);
    TestTrue(TEXT("Completed blink reserves next random blink"),
        Timers.TimerExists(Face->AutoBlinkTimer));
    Face->Blink();
    Face->SetAutoBlinkEnabled(false);
    TestTrue(TEXT("Disabling auto blink preserves active blink"), Face->IsBlinking());
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestFalse(TEXT("Disabled auto blink has no timer"), Timers.TimerExists(Face->AutoBlinkTimer));
    // 컨투어 포즈도 기존 이름 Setter/MID/깜빡임 경로를 사용하며 같은 이름의 점 변경을 읽는다.
    UTerSugetEyeContour* Contour = NewObject<UTerSugetEyeContour>();
    FTerSugetFacePreset ContourPose = Open;
    ContourPose.LeftEye.ContourPoints = Contour->Points;
    ContourPose.RightEye.ContourPoints = Contour->Points;
    Library->Poses.Add(TEXT("Contour"), ContourPose);
    Face->SetExpressionByName(TEXT("Contour"), false);
    const FTerSugetContourPoint& Point = Contour->Points[2];
    TestTrue(TEXT("Contour point and incoming handle reach MID"),
        Face->DynamicMaterial->K2_GetVectorParameterValue(TEXT("LeftEyePoint2"))
            .Equals(FLinearColor(Point.Position.X, Point.Position.Y,
                Point.Incoming.X, Point.Incoming.Y)));
    Library->Poses[TEXT("Contour")].LeftEye.ContourPoints[2].Position.X += 0.08;
    Face->SetExpressionByName(TEXT("Contour"), true, false);
    Face->TickComponent(0.1f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Same-name contour edit interpolates matching anchors"),
        FMath::IsNearlyEqual(Face->AppliedEyes[0].ContourPoints[2].Position.X,
            Point.Position.X + 0.04, 0.0001));
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    for (const TCHAR* Name : BlinkNames) Library->Poses[Name] = ContourPose;
    TestTrue(TEXT("Contour library supports blink"), Face->Blink());
    Face->TickComponent(0.1f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Blink retains eight contour anchors"),
        Face->GetDisplayedPose().LeftEye.ContourPoints.Num(), 8);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Contour blink restores requested shape"),
        Face->AppliedEyes[0].ContourPoints[2].Position.X, Point.Position.X + 0.08);
    Face->SetExpressionByName(TEXT("Happy"), false);
    // 표정별 진입 연출, 재요청 생략, 현재 표시에서의 연속 보간을 실제 컴포넌트로 확인한다.
    UTerSugetFaceAnimation* HappyEntry = NewObject<UTerSugetFaceAnimation>(Library);
    HappyEntry->Library = Library;
    HappyEntry->Duration = 0.4f;
    FTerSugetFaceKey End;
    End.Time = 0.4f;
    End.PoseName = TEXT("Sad");
    HappyEntry->LeftKeys = {FTerSugetFaceKey(), End};
    HappyEntry->RightKeys = HappyEntry->LeftKeys;
    UTerSugetFaceAnimation* SadEntry = DuplicateObject<UTerSugetFaceAnimation>(HappyEntry, Library);
    FTerSugetFaceExpression HappyDefinition;
    HappyDefinition.FinalPose = TEXT("Happy");
    HappyDefinition.EntryAnimation = HappyEntry;
    Library->Expressions.Add(TEXT("Smile"), HappyDefinition);
    FTerSugetFaceExpression SadDefinition;
    SadDefinition.FinalPose = TEXT("Sad");
    SadDefinition.EntryAnimation = SadEntry;
    Library->Expressions.Add(TEXT("SadExpression"), SadDefinition);
    TestTrue(TEXT("Mapped first expression request succeeds"),
        Face->SetExpressionByName(TEXT("Smile")));
    TestTrue(TEXT("First expression uses its own entry"), Face->PlayingAnimation == HappyEntry);
    Face->TickComponent(0.1f, LEVELTICK_All, nullptr);
    Face->SetExpressionByName(TEXT("Smile"));
    TestEqual(TEXT("Repeated expression preserves entry time"), Face->AnimationElapsed, 0.1f);
    const FTerSugetFacePreset EntryVisible = Face->GetCurrentPose();
    Face->SetExpressionByName(TEXT("SadExpression"));
    TestNull(TEXT("New request during entry skips animation"), Face->PlayingAnimation.Get());
    TestTrue(TEXT("Interruption begins from visible pose"),
        Face->StartEyes[0].HalfSize.Equals(EntryVisible.LeftEye.HalfSize));
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Interrupted entry reaches latest final pose"),
        Face->AppliedEyes[0].HalfSize, Sad.LeftEye.HalfSize);
    Face->SetExpressionByName(TEXT("Smile"));
    TestNull(TEXT("Rapid request skips entry"), Face->PlayingAnimation.Get());
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    Face->LastExpressionRequestTime -= Library->EntryAnimationInterval + 1;
    Face->SetExpressionByName(TEXT("SadExpression"));
    TestTrue(TEXT("Spaced request uses different entry"), Face->PlayingAnimation == SadEntry);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Entry ends at selected final pose"),
        Face->AppliedEyes[0].HalfSize, Sad.LeftEye.HalfSize);
    Face->LastExpressionRequestTime -= Library->EntryAnimationInterval + 1;
    Face->SetExpressionByName(TEXT("Smile"));
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Entry's last intermediate is replaced by final goal"),
        Face->AppliedEyes[0].HalfSize, Happy.LeftEye.HalfSize);
    TestFalse(TEXT("Expression completes after final interpolation"),
        Face->IsExpressionTransitioning());
    TestFalse(TEXT("BP expression dropdown excludes intermediate poses"),
        Face->GetExpressionPresetNames().Contains(TEXT("Blink_ClosingDrop_2")));
    Face->SetAutoBlinkEnabled(true);
    Library->Expressions.FindChecked(TEXT("Smile")).bAllowAutoBlink = false;
    const FTerSugetFacePreset BeforeBlockedBlink = Face->GetCurrentPose();
    Face->TryAutoBlink();
    TestFalse(TEXT("Expression disables automatic blink"), Face->bBlinking);
    TestTrue(TEXT("Blocked auto blink preserves the visible expression"),
        Face->GetCurrentPose().LeftEye.ContourPoints[0].Position.Equals(
            BeforeBlockedBlink.LeftEye.ContourPoints[0].Position));
    TestTrue(TEXT("Blocked auto blink still observes later library edits"),
        Timers.TimerExists(Face->AutoBlinkTimer));
    TestTrue(TEXT("Manual blink ignores expression auto permission"), Face->Blink());
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    Library->Expressions.FindChecked(TEXT("Smile")).bAllowAutoBlink = true;
    Face->TryAutoBlink();
    TestTrue(TEXT("Re-enabled expression permits automatic blink"), Face->bBlinking);
    Face->TickComponent(1, LEVELTICK_All, nullptr);
    Face->SetAutoBlinkEnabled(false);
    Library->Expressions.FindChecked(TEXT("Smile")).LoopAnimation = HappyEntry;
    Face->SetExpressionByName(TEXT("SadExpression"), false);
    Face->LastExpressionRequestTime -= Library->EntryAnimationInterval + 1;
    Face->SetExpressionByName(TEXT("Smile"));
    TestTrue(TEXT("Entry precedes loop"), Face->bPlayingExpressionEntry);
    Face->TickComponent(0.4f, LEVELTICK_All, nullptr);
    TestFalse(TEXT("Loop waits for final interpolation"), Face->bPlayingExpressionLoop);
    Face->TickComponent(0.2f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Final expression starts loop"), Face->bPlayingExpressionLoop);
    TestFalse(TEXT("Loop is not an unfinished transition"), Face->IsExpressionTransitioning());
    Face->TickComponent(1.05f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Long frame wraps loop time"),
        FMath::IsNearlyEqual(Face->AnimationElapsed, 0.25f, 0.0001f));
    TestEqual(TEXT("Loop None reference stays at final pose"),
        Face->EntryStartPose.LeftEye.HalfSize, Happy.LeftEye.HalfSize);
    Face->SetExpressionByName(TEXT("Smile"));
    TestTrue(TEXT("Repeated expression preserves loop time"),
        FMath::IsNearlyEqual(Face->AnimationElapsed, 0.25f, 0.0001f));
    Face->SetAutoBlinkEnabled(true);
    Face->TryAutoBlink();
    TestTrue(TEXT("Auto blink can interrupt expression loop"), Face->IsBlinking());
    Face->TickComponent(0.01f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Loop pauses during blink"),
        FMath::IsNearlyEqual(Face->AnimationElapsed, 0.25f, 0.0001f));
    Face->TickComponent(0.3f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Loop remains after blink"), Face->bPlayingExpressionLoop);
    Face->StopFaceAnimation();
    TestFalse(TEXT("Explicit stop clears loop"), Face->bPlayingExpressionLoop);
    TestEqual(TEXT("Explicit stop restores final pose"),
        Face->GetDisplayedPose().LeftEye.HalfSize, Happy.LeftEye.HalfSize);
    Face->SetExpressionByName(TEXT("SadExpression"), false);
    TestNull(TEXT("Expression without loop holds final pose"), Face->PlayingAnimation.Get());
    Face->SetExpressionByName(TEXT("Smile"), false);
    TestTrue(TEXT("Immediate expression also starts its loop"), Face->bPlayingExpressionLoop);
    Face->StopFaceAnimation();
    Face->SetExpressionByName(TEXT("Smile"), false);
    TestTrue(TEXT("Saved expression starts loop even when final pose is unchanged"),
        Face->bPlayingExpressionLoop);
    Face->PlayFaceAnimation(Replacement);
    TestFalse(TEXT("Manual animation replaces loop"), Face->bPlayingExpressionLoop);
    Face->SetExpressionByName(TEXT("SadExpression"), false);
    // 아틀라스 프레임 번호는 다음 키에서만 교체하며 값 사이를 순회하지 않는다.
    Library->bUseTextureAtlas = true;
    FTerSugetEyeSettings AtlasStart = Open.LeftEye;
    FTerSugetEyeSettings AtlasEnd = Open.LeftEye;
    AtlasStart.AtlasFrame = 1;
    AtlasEnd.AtlasFrame = 7;
    TestEqual(TEXT("Atlas frame does not blend intermediate indices"),
        UTerSugetFaceAnimation::BlendEyes(AtlasStart, AtlasEnd, 0.5f).AtlasFrame, 1);
    TestEqual(TEXT("Atlas target frame is exact at key"),
        UTerSugetFaceAnimation::BlendEyes(AtlasStart, AtlasEnd, 1).AtlasFrame, 7);
    Library->bUseTextureAtlas = false;
    Face->EndPlay(EEndPlayReason::Destroyed);
    TestFalse(TEXT("EndPlay clears auto timer"), Timers.TimerExists(Face->AutoBlinkTimer));
    World->GetOutermost()->SetDirtyFlag(false);
    World->DestroyWorld(false);
    return true;
}
#endif
