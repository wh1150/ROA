#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Animation/AnimMontage.h"
#include "AnimNotify_PlayNiagaraEffect.h"
#include "NiagaraSystem.h"
#include "Sound/TerAnimNotify_Sound.h"
#include "Boss/TerBossGameplayTags.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerBossJumpLandingNotifyTest, "Ter.Boss.JumpLandingNotifies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBossJumpLandingNotifyTest::RunTest(const FString& Parameters)
{
	UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/Ter/Boss/Crunch/Animation/AM_Crunch_JumpAttack.AM_Crunch_JumpAttack"));
	if (!TestNotNull(TEXT("Jump montage exists"), Montage)) { return false; }
	bool bImpact = false, bSound = false, bGroundBreak = false;
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		if (!Event.Notify) { continue; }
		TestFalse(TEXT("Jump no longer dispatches preview cues"), Event.Notify->GetClass()->GetName().Contains(TEXT("GameplayCue")));
		if (const auto* Niagara = Cast<UAnimNotify_PlayNiagaraEffect>(Event.Notify))
		{
			if (Niagara->Template && Niagara->Template->GetName() == TEXT("NS_TerCrunchSlam"))
			{
				bImpact = true;
				TestTrue(TEXT("Landing impact timing remains near two seconds"), FMath::IsNearlyEqual(Event.GetTime(), 1.9945443f, 0.02f));
			}
		}
		if (const auto* Sound = Cast<UTerAnimNotify_Sound>(Event.Notify)) { bSound |= Sound->SoundTag == BossGameplayTags::Sound_Crunch_GroundImpact; }
		bGroundBreak |= Event.Notify->GetClass()->GetName() == TEXT("AN_TerCrunchSlamDecal_C");
	}
	TestTrue(TEXT("Individual impact Niagara notify restored"), bImpact);
	TestTrue(TEXT("Individual ground-impact sound notify restored"), bSound);
	TestTrue(TEXT("Individual ground-break notify restored"), bGroundBreak);
	return true;
}
#endif
