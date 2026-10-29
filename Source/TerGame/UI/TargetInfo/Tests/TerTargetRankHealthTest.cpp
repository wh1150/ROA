#include "Misc/AutomationTest.h"
#include "Combat/TerCombatGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/Image.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTargetRankHealthTest, "Ter.UI.TargetInfo.RankHealth",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTargetRankHealthTest::RunTest(const FString& Parameters)
{
    UTerTargetInfoWidget* HUD = NewObject<UTerArmorInfoWidget>();
    HUD->InfoKind = ETerTargetInfoKind::WholeTarget;
    UTerTargetInfoViewModel* Target = NewObject<UTerTargetInfoViewModel>();
    HUD->TargetViewModel = Target;
    Target->TargetRankTag = TerCombatGameplayTags::Character_Type_Enemy_Normal;
    TestEqual(TEXT("Normal health stays above target"), HUD->GetEffectiveHealthBarPlacement(),
        ETerTargetHealthPlacement::AboveTarget);
    Target->TargetRankTag = TerCombatGameplayTags::Character_Type_Enemy_Elite;
    TestEqual(TEXT("Elite health moves to screen top"), HUD->GetEffectiveHealthBarPlacement(),
        ETerTargetHealthPlacement::ScreenTopCenter);
    HUD->TargetPresentation.DisplayMode = ETerTargetInfoDisplayMode::MarkerBox;
    HUD->MarkerPhase = ETerTargetMarkerPhase::Hold;
    TestFalse(TEXT("Elite waits for scan completion"), HUD->IsHealthInfoFixed());
    HUD->MarkerPhase = ETerTargetMarkerPhase::Shrink;
    TestTrue(TEXT("Elite detaches when scan shrinks"), HUD->IsHealthInfoFixed());
    HUD->BossViewModel = NewObject<UTerTargetInfoViewModel>();
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* Boss = World->SpawnActor<AActor>();
    UAbilitySystemComponent* Source = NewObject<UAbilitySystemComponent>(Boss);
    Source->RegisterComponent();
    Source->InitAbilityActorInfo(Boss, Boss);
    Source->InitStats(UTerCharacterAttributeSet::StaticClass(), nullptr);
    Source->SetNumericAttributeBase(UTerCharacterAttributeSet::GetMaxHealthAttribute(), 100.0f);
    Source->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), 100.0f);
    Source->AddLooseGameplayTag(TerCombatGameplayTags::Character_Type_Enemy_Boss);
    HUD->BossViewModel->Initialize(Boss, nullptr, FText::FromString(TEXT("TEST Boss")), {});
    TestEqual(TEXT("Rank comes from target GAS tags"), HUD->BossViewModel->TargetRankTag,
        TerCombatGameplayTags::Character_Type_Enemy_Boss.GetTag());
    HUD->BossViewModel->OnInfoChanged.AddUniqueDynamic(HUD,
        &UTerTargetInfoWidget::HandleBossHealthChanged);
    TestEqual(TEXT("Elite uses above-target placement while boss is shown"),
        HUD->GetEffectiveHealthBarPlacement(), ETerTargetHealthPlacement::AboveTarget);
    UUserWidget* Panel = NewObject<UTerArmorInfoWidget>(HUD);
    HUD->BindBossHealthPanel(Panel);
    TestEqual(TEXT("Boss panel is independently visible"), Panel->GetVisibility(),
        ESlateVisibility::HitTestInvisible);
    HUD->InfoPanel = NewObject<UImage>(HUD);
    CastChecked<UImage>(HUD->InfoPanel)->SetDesiredSizeOverride(FVector2D(300.0, 40.0));
    const TSharedRef<SWidget> HealthSlate = HUD->InfoPanel->TakeWidget();
    HUD->InfoPanel->ForceLayoutPrepass();
    HUD->TargetViewModel = HUD->BossViewModel;
    HUD->InfoPositionRatio = FVector2D::ZeroVector;
    HUD->HealthDockLift = 100.0f;
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1000.0, 800.0),
        FSlateLayoutTransform(1.0f));
    const FVector2D BossGoal = HUD->GetHealthScreenTopPosition(Geometry);
    TestEqual(TEXT("Boss docking uses top-center goal before BP layout, never stale origin"),
        HUD->GetInfoPanelPosition(Geometry), BossGoal);
    UTerArmorInfoWidget* Row = NewObject<UTerArmorInfoWidget>(HUD);
    Row->InfoPanel = NewObject<UImage>(Row);
    const TSharedRef<SWidget> RowSlate = Row->InfoPanel->TakeWidget();
    const FVector2D DockGoal = HUD->GetArmorDockGoal(Row, Geometry);
    TestEqual(TEXT("Boss armor shares the health panel left edge"), DockGoal.X, BossGoal.X);
    TestTrue(TEXT("Boss armor docks below health instead of top-left"), DockGoal.Y > BossGoal.Y);
    // 보스의 중복 HP가 숨겨져도 리드라인 유지 시간이 진행되어야 합류를 시작할 수 있다.
    HUD->InfoPanel->SetVisibility(ESlateVisibility::Hidden);
    HUD->MarkerPhase = ETerTargetMarkerPhase::Settled;
    Row->ParentHUD = HUD;
    Row->ArmorEndMode = ETerArmorInfoEndMode::DockBelowHealth;
    Row->ArmorLeaderHoldDuration = 0.2f;
    Row->ScreenBounds = FBox2D(FVector2D(100.0, 200.0), FVector2D(200.0, 300.0));
    Row->LeaderAlpha = 1.0f;
    Row->bTextRevealStarted = true;
    Row->InfoRevealPhase = UTerTargetInfoWidget::EInfoRevealPhase::Complete;
    Row->InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
    Row->UpdateArmorDocking(Geometry, 0.1f);
    TestEqual(TEXT("Separate boss HP allows the armor docking hold timer to advance"),
        Row->ArmorLeaderElapsed, 0.1f);
    Row->ArmorLeaderElapsed = 0.0f;
    HUD->BossHealthPanel = nullptr;
    Row->UpdateArmorDocking(Geometry, 0.1f);
    TestEqual(TEXT("Hidden HP without a separate panel still waits"), Row->ArmorLeaderElapsed, 0.0f);
    HUD->BindBossHealthPanel(Panel);
    HUD->ClearLockOnTarget();
    TestNotNull(TEXT("Unlock keeps boss encounter"), HUD->BossViewModel.Get());
    TestEqual(TEXT("Unlock keeps boss panel visible"), Panel->GetVisibility(),
        ESlateVisibility::HitTestInvisible);
    Source->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), 0.0f);
    TestNull(TEXT("Boss death releases encounter"), HUD->BossViewModel.Get());
    TestEqual(TEXT("Boss death collapses independent panel"), Panel->GetVisibility(),
        ESlateVisibility::Collapsed);
    HUD->TargetViewModel = Target;
    TestEqual(TEXT("Elite resumes top placement after boss death"),
        HUD->GetEffectiveHealthBarPlacement(), ETerTargetHealthPlacement::ScreenTopCenter);
    World->DestroyWorld(false);
    return true;
}
#endif
