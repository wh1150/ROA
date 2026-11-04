#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UI/HUD/TerLowHealthWidget.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Components/Image.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLowHealthPresentationTest, "Ter.UI.LowHealth.Thresholds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerLowHealthPresentationTest::RunTest(const FString& Parameters)
{
	auto* Widget = NewObject<UTerLowHealthWidget>();
	// 임계값은 전투 컴포넌트 판정이 소유한다. 기본값은 이전 위젯 기본값(30/15/15%)과 같다.
	float WarningThreshold = 0.3f;
	float DesaturationThreshold = 0.15f;
	const float CriticalThreshold = 0.15f;
	auto SetRatio = [&](const float Ratio)
	{
		const FTerLowHealthEvaluation Evaluation = UTerPlayerCombatComponent::EvaluateLowHealth(
			Ratio, WarningThreshold, CriticalThreshold, DesaturationThreshold);
		Widget->SetLowHealthState(Evaluation.Stage, Evaluation.Desaturation);
	};
	const FTerLowHealthEvaluation AtWarning = UTerPlayerCombatComponent::EvaluateLowHealth(0.3f, 0.3f, 0.15f, 0.15f);
	TestTrue(TEXT("Warning threshold is inclusive with the slowest heartbeat"),
		AtWarning.Stage == ETerLowHealthStage::Warning && AtWarning.Severity == 0.0f);
	TestTrue(TEXT("Above warning is not low health"),
		UTerPlayerCombatComponent::EvaluateLowHealth(0.31f, 0.3f, 0.15f, 0.15f).Stage == ETerLowHealthStage::None);
	const FTerLowHealthEvaluation AtZero = UTerPlayerCombatComponent::EvaluateLowHealth(0.0f, 0.3f, 0.15f, 0.15f);
	TestTrue(TEXT("Near zero health is critical with full severity and desaturation"),
		AtZero.Stage == ETerLowHealthStage::Critical && AtZero.Severity == 1.0f && AtZero.Desaturation == 1.0f);
	TestTrue(TEXT("Severity grows continuously between warning and zero"),
		FMath::IsNearlyEqual(UTerPlayerCombatComponent::EvaluateLowHealth(0.15f, 0.3f, 0.15f, 0.15f).Severity, 0.5f));
	SetRatio(1.0f);
	TestTrue(TEXT("Healthy state has no warning or desaturation"), Widget->TargetStrength.IsNearlyZero());
	SetRatio(0.3f);
	TestEqual(TEXT("30 percent health targets full warning opacity"), Widget->TargetStrength.X, 1.0);
	TestFalse(TEXT("30 percent health keeps danger hidden"), Widget->bCriticalActive);
	SetRatio(0.2f);
	TestTrue(TEXT("20 percent health shows red warning"), Widget->TargetStrength.X > 0.0f);
	TestTrue(TEXT("Warning entry activates shared presentation"), Widget->bWarningActive);
	Widget->EffectTime = 0.25f;
	SetRatio(0.1f);
	TestEqual(TEXT("Additional damage does not restart the entry effects"), Widget->EffectTime, 0.25f);
	SetRatio(0.2f);
	TestEqual(TEXT("20 percent health keeps world color"), Widget->TargetStrength.Y, 0.0);
	TestFalse(TEXT("Recovery above 15 percent hides danger"), Widget->bCriticalActive);
	SetRatio(0.15f);
	TestTrue(TEXT("15 percent health activates danger"), Widget->bCriticalActive);
	TestEqual(TEXT("Desaturation begins at 15 percent"), Widget->TargetStrength.Y, 0.0);
	SetRatio(0.05f);
	TestTrue(TEXT("Critical health increases only world desaturation"),
		Widget->TargetStrength.X == 1.0 && Widget->TargetStrength.Y > 0.5);
	Widget->CurrentStrength = Widget->TargetStrength;
	const FVector2D BeforeHeal = Widget->CurrentStrength;
	SetRatio(1.0f);
	TestTrue(TEXT("Healing starts dismissal and targets restored world color"),
		Widget->bDismissing && Widget->TargetStrength.Y == 0.0f);
	TestTrue(TEXT("Healing blends from current display"), Widget->StartStrength == BeforeHeal);
	Widget->DismissElapsed = 0.05f;
	SetRatio(1.0f);
	TestEqual(TEXT("Repeated healing does not restart dismissal"), Widget->DismissElapsed, 0.05f);
	WarningThreshold = 0.5f;
	DesaturationThreshold = 0.25f;
	SetRatio(0.2f);
	TestFalse(TEXT("Renewed low health cancels dismissal"), Widget->bDismissing);
	TestTrue(TEXT("Combat thresholds control both effects"), Widget->TargetStrength.X > 0.0f && Widget->TargetStrength.Y > 0.0f);
	UImage* ErrorIcon = NewObject<UImage>(Widget);
	Widget->ErrorIcons.Add(ErrorIcon);
	Widget->ErrorIconOpacities.Add(0.8f);
	Widget->EffectTime = 0.0f;
	Widget->UpdateErrorBlink();
	TestEqual(TEXT("Error pulse preserves BP opacity at maximum"), ErrorIcon->GetRenderOpacity(), 0.8f);
	Widget->EffectTime = Widget->ErrorBlinkPeriod * 0.5f;
	Widget->UpdateErrorBlink();
	TestTrue(TEXT("Error pulse reaches the configured minimum"),
		FMath::IsNearlyEqual(ErrorIcon->GetRenderOpacity(), 0.24f, UE_KINDA_SMALL_NUMBER));
	Widget->ResetEffect();
	TestEqual(TEXT("Reset restores the BP icon opacity"), ErrorIcon->GetRenderOpacity(), 0.8f);
	TestFalse(TEXT("Reset allows the next warning to replay its entry"), Widget->bWarningActive);
	TestTrue(TEXT("Death or pawn replacement clears all presentation"), Widget->CurrentStrength.IsNearlyZero() && Widget->TargetStrength.IsNearlyZero());
	TestTrue(TEXT("Idle effect does not keep drawing"), Widget->GetVisibility() == ESlateVisibility::Hidden);
	Widget->IndicatorDialSensitivity = 0.03f;
	Widget->AccumulateIndicatorYaw(179.0f);
	TestEqual(TEXT("First camera sample cannot move the UI"), Widget->DialTargetOffset, 0.0f);
	Widget->AccumulateIndicatorYaw(-179.0f);
	TestTrue(TEXT("Yaw wrap keeps a small clockwise movement"),
		FMath::IsNearlyEqual(Widget->DialTargetOffset, 0.06f, UE_KINDA_SMALL_NUMBER));
	Widget->AccumulateIndicatorYaw(-179.0f);
	TestTrue(TEXT("Stopped camera preserves the accumulated position"),
		FMath::IsNearlyEqual(Widget->DialTargetOffset, 0.06f, UE_KINDA_SMALL_NUMBER));
	Widget->AccumulateIndicatorYaw(179.0f);
	TestTrue(TEXT("Turning left reverses the accumulated movement"),
		FMath::IsNearlyZero(Widget->DialTargetOffset, UE_KINDA_SMALL_NUMBER));
	Widget->IndicatorDialMaxTravel = 0.1f;
	Widget->AccumulateIndicatorYaw(-90.0f);
	TestEqual(TEXT("Dial remains within the configured bound"), Widget->DialTargetOffset, 0.1f);
	Widget->ResetEffect();
	TestTrue(TEXT("Warning reset clears dial offset and camera history"),
		Widget->DialTargetOffset == 0.0f && !Widget->bHasCameraYaw);
	UImage* FirstGroup = NewObject<UImage>(Widget);
	UImage* SecondGroup = NewObject<UImage>(Widget);
	FirstGroup->SetRenderOpacity(0.8f);
	SecondGroup->SetRenderOpacity(0.6f);
	auto& FirstAppearance = Widget->PresentationStates.AddDefaulted_GetRef();
	FirstAppearance.Widget = FirstGroup;
	FirstAppearance.BaseOpacity = 0.8f;
	FirstAppearance.bCritical = true;
	auto& SecondAppearance = Widget->PresentationStates.AddDefaulted_GetRef();
	SecondAppearance.Widget = SecondGroup;
	SecondAppearance.BaseOpacity = 0.6f;
	SecondAppearance.bCritical = true;
	Widget->BeginAppearance(true);
	TestTrue(TEXT("Appearance starts hidden without changing BP opacity"),
		FirstGroup->GetRenderOpacity() == 0.0f && SecondGroup->GetRenderOpacity() == 0.0f);
	TestTrue(TEXT("Shuffled groups have distinct staggered start times"),
		Widget->PresentationStates[0].AppearDelay != Widget->PresentationStates[1].AppearDelay);
	Widget->EffectTime = Widget->AppearMaxDelay + Widget->AppearBlinkDuration;
	Widget->UpdateAppearance();
	TestFalse(TEXT("Completed appearance stops recurring group updates"), Widget->bAppearancePlaying);
	TestTrue(TEXT("Completed appearance restores authored group opacities"),
		FirstGroup->GetRenderOpacity() == 0.8f && SecondGroup->GetRenderOpacity() == 0.6f);
	Widget->BeginAppearance(true);
	Widget->ResetEffect();
	TestTrue(TEXT("Reset keeps groups hidden while retaining authored opacity settings"),
		FirstGroup->GetRenderOpacity() == 0.0f && SecondGroup->GetRenderOpacity() == 0.0f
		&& Widget->PresentationStates[0].BaseOpacity == 0.8f
		&& Widget->PresentationStates[1].BaseOpacity == 0.6f);
	UImage* Ambient = NewObject<UImage>(Widget);
	auto& AmbientAppearance = Widget->PresentationStates.AddDefaulted_GetRef();
	AmbientAppearance.Widget = Ambient;
	AmbientAppearance.BaseOpacity = 0.5f;
	AmbientAppearance.bAmbient = true;
	Widget->BeginAppearance();
	TestEqual(TEXT("Ambient has no shuffled start delay"), Widget->PresentationStates.Last().AppearDelay, 0.0f);
	TestEqual(TEXT("Ambient uses the shared warning fade"), Ambient->GetRenderOpacity(), 0.5f);
	TestTrue(TEXT("Element animation starts after its entry blink"),
		FMath::IsNearlyEqual(Widget->GetAnimationStartTime(FirstGroup),
			Widget->PresentationStates[0].AppearDelay + Widget->AppearBlinkDuration, UE_KINDA_SMALL_NUMBER));
	Widget->ResetEffect();
	Widget->ResetPresentation(true);
	Widget->CurrentStrength = FVector2D(0.5f, 0.0f);
	Widget->bWarningActive = true;
	Widget->AmbientMaterial = UMaterialInstanceDynamic::Create(UMaterial::GetDefaultMaterial(MD_UI), Widget);
	SetRatio(1.0f);
	TestTrue(TEXT("Dismissal reverses the entry order"),
		Widget->PresentationStates[0].AppearDelay < Widget->PresentationStates[1].AppearDelay
			? Widget->PresentationStates[0].DismissDelay > Widget->PresentationStates[1].DismissDelay
			: Widget->PresentationStates[0].DismissDelay < Widget->PresentationStates[1].DismissDelay);
	TestTrue(TEXT("Dismissal has its own stagger span"),
		FMath::IsNearlyEqual(FMath::Abs(Widget->PresentationStates[0].DismissDelay
			- Widget->PresentationStates[1].DismissDelay), Widget->DismissStaggerDuration));
	Widget->UpdateDismissal(Widget->AmbientRecoveryColorDuration * 0.5f);
	TestEqual(TEXT("Recovery sweep reaches halfway"), Widget->AmbientRecoveryProgress, 0.5f);
	Widget->UpdateDismissal(Widget->AmbientRecoveryColorDuration * 0.5f);
	TestEqual(TEXT("Recovery sweep reaches the top"), Widget->AmbientRecoveryProgress, 1.0f);
	TestTrue(TEXT("Ambient remains visible until recovery color is complete"),
		FMath::IsNearlyEqual(Ambient->GetRenderOpacity(), 0.5f, UE_KINDA_SMALL_NUMBER));
	const float AmbientFadeStart = Widget->PresentationStates.Last().DismissDelay;
	TestTrue(TEXT("Ambient fade waits for every staggered indicator blink"),
		AmbientFadeStart >= FMath::Max(Widget->PresentationStates[0].DismissDelay,
			Widget->PresentationStates[1].DismissDelay) + Widget->DismissBlinkDuration);
	Widget->UpdateDismissal(AmbientFadeStart - Widget->DismissElapsed);
	TestTrue(TEXT("Other elements are gone while ambient remains fully visible"),
		FirstGroup->GetRenderOpacity() == 0.0f && SecondGroup->GetRenderOpacity() == 0.0f
		&& FMath::IsNearlyEqual(Ambient->GetRenderOpacity(), 0.5f, UE_KINDA_SMALL_NUMBER)
		&& Widget->bDismissing);
	Widget->UpdateDismissal(Widget->AmbientFadeOutDuration * 0.5f);
	TestTrue(TEXT("Ambient fades out smoothly without sharing the indicator blink"),
		FMath::IsNearlyEqual(Ambient->GetRenderOpacity(), 0.25f, UE_KINDA_SMALL_NUMBER));
	Widget->UpdateDismissal(Widget->AppearMaxDelay
		+ Widget->AmbientRecoveryColorDuration
		+ FMath::Max(Widget->DismissBlinkDuration, Widget->AmbientFadeOutDuration));
	TestTrue(TEXT("UI hides only when recovery blink finishes"),
		!Widget->bDismissing && Widget->GetVisibility() == ESlateVisibility::Hidden
		&& Widget->CurrentStrength.IsNearlyZero());
	TestTrue(TEXT("Dismissal reset restores authored red for the next warning"),
		Widget->AmbientRecoveryProgress == 0.0f);
	SetRatio(0.1f);
	Widget->CurrentStrength = Widget->TargetStrength;
	SetRatio(1.0f);
	Widget->UpdateDismissal(Widget->AmbientRecoveryColorDuration * 0.5f);
	SetRatio(0.1f);
	TestTrue(TEXT("Renewed damage cancels recovery color and restores warning"),
		!Widget->bDismissing && Widget->AmbientRecoveryProgress == 0.0f);
	Widget->EffectTime = Widget->AppearMaxDelay + Widget->AppearBlinkDuration;
	Widget->UpdateAppearance();
	Widget->PresentationStates[0].AppearDelay = Widget->PresentationStates[1].AppearDelay = 0.0f;
	SetRatio(1.0f);
	TestTrue(TEXT("Zero entry delay does not collapse dismissal staggering"),
		FMath::IsNearlyEqual(FMath::Abs(Widget->PresentationStates[0].DismissDelay
			- Widget->PresentationStates[1].DismissDelay), Widget->DismissStaggerDuration));
	Widget->ResetEffect();
	Widget->ResetPresentation(true);
	Widget->DismissStaggerDuration = 0.0f;
	Widget->DismissBlinkDuration = 0.25f;
	Widget->DismissBlinkCount = 3;
	Widget->AmbientRecoveryColorDuration = 0.0f;
	Widget->AmbientFadeOutDuration = 1.0f;
	Widget->CurrentStrength = FVector2D(0.5f, 0.0f);
	Widget->bWarningActive = true;
	SetRatio(1.0f);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const float Period = Widget->DismissBlinkDuration / Widget->DismissBlinkCount;
		Widget->UpdateDismissal((Index + 0.2f) * Period - Widget->DismissElapsed);
		TestTrue(TEXT("Each requested blink has one visible phase"), FirstGroup->GetRenderOpacity() > 0.0f);
		Widget->UpdateDismissal((Index + 0.75f) * Period - Widget->DismissElapsed);
		TestEqual(TEXT("Each requested blink has one hidden phase"), FirstGroup->GetRenderOpacity(), 0.0f);
	}
	TestEqual(TEXT("Final blink off phase hides the group"), FirstGroup->GetRenderOpacity(), 0.0f);
	Widget->UpdateDismissal(0.02f);
	TestEqual(TEXT("Final off phase does not flash on again"),
		FirstGroup->GetRenderOpacity(), 0.0f);
	Widget->UpdateDismissal(0.02f);
	Widget->UpdateDismissal(0.3f);
	TestTrue(TEXT("Completed groups remain hidden throughout ambient fade"),
		FirstGroup->GetRenderOpacity() == 0.0f && SecondGroup->GetRenderOpacity() == 0.0f);
	Widget->UpdateDismissal(1.0f);
	TestTrue(TEXT("Reset hides the parent before restoring child defaults"),
		Widget->GetVisibility() == ESlateVisibility::Hidden && Widget->GetRenderOpacity() == 0.0f);
	TestTrue(TEXT("Completed dismissal never restores child opacity on its final frame"),
		FirstGroup->GetRenderOpacity() == 0.0f && SecondGroup->GetRenderOpacity() == 0.0f
		&& Ambient->GetRenderOpacity() == 0.0f);
	SetRatio(0.1f);
	Widget->EffectTime = Widget->AppearMaxDelay + Widget->AppearBlinkDuration;
	Widget->UpdateAppearance();
	TestTrue(TEXT("Next appearance reuses authored opacity after a fully hidden dismissal"),
		FirstGroup->GetRenderOpacity() == 0.8f && SecondGroup->GetRenderOpacity() == 0.6f
		&& Ambient->GetRenderOpacity() == 0.5f);
	return true;
}
#endif
