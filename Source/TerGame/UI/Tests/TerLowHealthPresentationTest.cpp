#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UI/HUD/TerLowHealthWidget.h"
#include "Components/Image.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLowHealthPresentationTest, "Ter.UI.LowHealth.Thresholds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerLowHealthPresentationTest::RunTest(const FString& Parameters)
{
	auto* Widget = NewObject<UTerLowHealthWidget>();
	Widget->SetHealthRatio(1.0f);
	TestTrue(TEXT("Healthy state has no warning or desaturation"), Widget->TargetStrength.IsNearlyZero());
	Widget->SetHealthRatio(0.3f);
	TestTrue(TEXT("Warning starts at its threshold without a jump"), Widget->TargetStrength.IsNearlyZero());
	Widget->SetHealthRatio(0.2f);
	TestTrue(TEXT("20 percent health shows red warning"), Widget->TargetStrength.X > 0.0f);
	TestTrue(TEXT("Warning entry activates shared presentation"), Widget->bWarningActive);
	Widget->EffectTime = 0.25f;
	Widget->SetHealthRatio(0.1f);
	TestEqual(TEXT("Additional damage does not restart the entry effects"), Widget->EffectTime, 0.25f);
	Widget->SetHealthRatio(0.2f);
	TestEqual(TEXT("20 percent health keeps world color"), Widget->TargetStrength.Y, 0.0);
	Widget->SetHealthRatio(0.15f);
	TestEqual(TEXT("Desaturation begins at 15 percent"), Widget->TargetStrength.Y, 0.0);
	Widget->SetHealthRatio(0.05f);
	TestTrue(TEXT("Critical health increases both effects"), Widget->TargetStrength.X > 0.5f && Widget->TargetStrength.Y > 0.5f);
	Widget->CurrentStrength = Widget->TargetStrength;
	const FVector2D BeforeHeal = Widget->CurrentStrength;
	Widget->SetHealthRatio(1.0f);
	TestTrue(TEXT("Healing starts dismissal and targets restored world color"),
		Widget->bDismissing && Widget->TargetStrength.Y == 0.0f);
	TestTrue(TEXT("Healing blends from current display"), Widget->StartStrength == BeforeHeal);
	Widget->DismissElapsed = 0.05f;
	Widget->SetHealthRatio(1.0f);
	TestEqual(TEXT("Repeated healing does not restart dismissal"), Widget->DismissElapsed, 0.05f);
	Widget->WarningThreshold = 0.5f;
	Widget->DesaturationThreshold = 0.25f;
	Widget->SetHealthRatio(0.2f);
	TestFalse(TEXT("Renewed low health cancels dismissal"), Widget->bDismissing);
	TestTrue(TEXT("BP thresholds control both effects"), Widget->TargetStrength.X > 0.0f && Widget->TargetStrength.Y > 0.0f);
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
	auto& FirstAppearance = Widget->AppearanceStates.AddDefaulted_GetRef();
	FirstAppearance.Widget = FirstGroup;
	FirstAppearance.BaseOpacity = 0.8f;
	auto& SecondAppearance = Widget->AppearanceStates.AddDefaulted_GetRef();
	SecondAppearance.Widget = SecondGroup;
	SecondAppearance.BaseOpacity = 0.6f;
	Widget->BeginAppearance();
	TestTrue(TEXT("Appearance starts hidden without changing BP opacity"),
		FirstGroup->GetRenderOpacity() == 0.0f && SecondGroup->GetRenderOpacity() == 0.0f);
	TestTrue(TEXT("Shuffled groups have distinct staggered start times"),
		Widget->AppearanceStates[0].Delay != Widget->AppearanceStates[1].Delay);
	Widget->EffectTime = Widget->AppearMaxDelay + Widget->AppearBlinkDuration;
	Widget->UpdateAppearance();
	TestFalse(TEXT("Completed appearance stops recurring group updates"), Widget->bAppearancePlaying);
	TestTrue(TEXT("Completed appearance restores authored group opacities"),
		FirstGroup->GetRenderOpacity() == 0.8f && SecondGroup->GetRenderOpacity() == 0.6f);
	Widget->BeginAppearance();
	Widget->ResetEffect();
	TestTrue(TEXT("Cancelling appearance also restores authored opacities"),
		FirstGroup->GetRenderOpacity() == 0.8f && SecondGroup->GetRenderOpacity() == 0.6f);
	UImage* Ambient = NewObject<UImage>(Widget);
	auto& AmbientAppearance = Widget->AppearanceStates.AddDefaulted_GetRef();
	AmbientAppearance.Widget = Ambient;
	AmbientAppearance.BaseOpacity = 0.5f;
	AmbientAppearance.bFadeIn = true;
	Widget->BeginAppearance();
	TestEqual(TEXT("Ambient has no shuffled start delay"), Widget->AppearanceStates.Last().Delay, 0.0f);
	Widget->EffectTime = Widget->AmbientFadeInDuration * 0.5f;
	Widget->UpdateAppearance();
	TestTrue(TEXT("Ambient fades continuously instead of blinking"),
		FMath::IsNearlyEqual(Ambient->GetRenderOpacity(), 0.25f, UE_KINDA_SMALL_NUMBER));
	TestTrue(TEXT("Element animation starts after its entry blink"),
		FMath::IsNearlyEqual(Widget->GetAnimationStartTime(FirstGroup),
			Widget->AppearanceStates[0].Delay + Widget->AppearBlinkDuration, UE_KINDA_SMALL_NUMBER));
	Widget->ResetEffect();
	Widget->CurrentStrength = FVector2D(0.5f, 0.0f);
	Widget->bWarningActive = true;
	Widget->SetHealthRatio(1.0f);
	TestTrue(TEXT("Dismissal reverses the entry order"),
		Widget->AppearanceStates[0].Delay < Widget->AppearanceStates[1].Delay
			? Widget->AppearanceStates[0].DismissDelay > Widget->AppearanceStates[1].DismissDelay
			: Widget->AppearanceStates[0].DismissDelay < Widget->AppearanceStates[1].DismissDelay);
	Widget->UpdateDismissal(Widget->AmbientFadeOutDuration * 0.5f);
	TestTrue(TEXT("Ambient fades out smoothly without sharing the indicator blink"),
		FMath::IsNearlyEqual(Ambient->GetRenderOpacity(), 0.25f, UE_KINDA_SMALL_NUMBER));
	Widget->UpdateDismissal(Widget->AppearMaxDelay
		+ FMath::Max(Widget->DismissBlinkDuration, Widget->AmbientFadeOutDuration));
	TestTrue(TEXT("UI hides only when recovery blink finishes"),
		!Widget->bDismissing && Widget->GetVisibility() == ESlateVisibility::Hidden
		&& Widget->CurrentStrength.IsNearlyZero());
	return true;
}
#endif
