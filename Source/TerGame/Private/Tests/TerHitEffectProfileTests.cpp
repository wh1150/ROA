#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/Data/TerHitEffectProfile.h"
#include "Misc/AutomationTest.h"
#include "NiagaraSystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerHitEffectProfileTest,
	"Ter.Combat.HitEffectProfile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerHitEffectProfileTest::RunTest(const FString& Parameters)
{
	UTerHitEffectProfile* Metal = NewObject<UTerHitEffectProfile>();
	UTerHitEffectProfile* OtherTarget = NewObject<UTerHitEffectProfile>();
	const FGameplayTag EffectTag = TerCombatGameplayTags::VFX_Hit_Default;
	TestNull(TEXT("An empty profile has no effect"), Metal->FindEffect(EffectTag));
	Metal->DefaultEffect.System = NewObject<UNiagaraSystem>();
	TestTrue(TEXT("An unmapped effect tag selects the target default"),
		Metal->FindEffect(EffectTag) == &Metal->DefaultEffect);
	FTerHitVFXSettings ReceivedEffect;
	ReceivedEffect.System = NewObject<UNiagaraSystem>();
	Metal->Effects.Add(EffectTag, ReceivedEffect);
	TestTrue(TEXT("Exact effect tag takes priority over target default"),
		Metal->FindEffect(EffectTag) == Metal->Effects.Find(EffectTag));
	TestTrue(TEXT("Parent tags are not matched to child entries"),
		Metal->FindEffect(EffectTag.RequestDirectParent()) == &Metal->DefaultEffect);
	Metal->Effects[EffectTag] = FTerHitVFXSettings();
	TestTrue(TEXT("An empty exact entry suppresses the default"),
		Metal->FindEffect(EffectTag) && !Metal->FindEffect(EffectTag)->System);
	TestNull(TEXT("Another target retains its independent tag settings"), OtherTarget->FindEffect(EffectTag));
	Metal->Effects.Add(TerCombatGameplayTags::VFX_Hit_None, ReceivedEffect);
	const FTerHitVFXSettings* Suppressed = Metal->FindEffect(TerCombatGameplayTags::VFX_Hit_None);
	TestTrue(TEXT("None suppresses explicit entries and the target default"),
		Suppressed && !Suppressed->System);
	return true;
}

#endif
