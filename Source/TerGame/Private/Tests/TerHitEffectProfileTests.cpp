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
	Metal->WeakEffect = NewObject<UNiagaraSystem>();
	Metal->StrongEffect = NewObject<UNiagaraSystem>();
	Metal->BurstEffect = NewObject<UNiagaraSystem>();
	OtherTarget->WeakEffect = NewObject<UNiagaraSystem>();

	TestEqual(TEXT("Existing profiles retain unit scale"), Metal->GetEffectScale(ETerAttackType::Weak), 1.0f);
	Metal->WeakEffectScale = 0.8f;
	Metal->BurstEffectScale = 0.6f;
	TestEqual(TEXT("Weak scale is independently configurable"), Metal->GetEffectScale(ETerAttackType::Weak), 0.8f);
	TestEqual(TEXT("Burst scale is independently configurable"), Metal->GetEffectScale(ETerAttackType::Burst), 0.6f);
	TestEqual(TEXT("Legacy strong effects keep unit scale"), Metal->GetEffectScale(ETerAttackType::Strong), 1.0f);
	TestEqual(TEXT("Other targets retain their scale"), OtherTarget->GetEffectScale(ETerAttackType::Weak), 1.0f);

	TestTrue(TEXT("Weak selects the target's weak effect"), Metal->GetEffect(ETerAttackType::Weak) == Metal->WeakEffect);
	TestTrue(TEXT("Strong selects the target's strong effect"), Metal->GetEffect(ETerAttackType::Strong) == Metal->StrongEffect);
	TestTrue(TEXT("Burst selects the target's burst effect"), Metal->GetEffect(ETerAttackType::Burst) == Metal->BurstEffect);
	TestTrue(TEXT("The same attack can select a different effect on another target"),
		Metal->GetEffect(ETerAttackType::Weak) != OtherTarget->GetEffect(ETerAttackType::Weak));
	TestNull(TEXT("An unassigned tier does not fall back to another attack's effect"), OtherTarget->GetEffect(ETerAttackType::Strong));
	TestNull(TEXT("Unknown attack types play no effect"), Metal->GetEffect(static_cast<ETerAttackType>(255)));

	OtherTarget->WeakEffect = Metal->WeakEffect;
	const FGameplayTag PunchTag = FGameplayTag::RequestGameplayTag(TEXT("Ter.Attack.Crunch.Punch"));
	UNiagaraSystem* PunchImpact = NewObject<UNiagaraSystem>();
	Metal->ByAttackTag.Add(PunchTag, PunchImpact);
	TestEqual(TEXT("Exact attack tag selects its impact"), Metal->GetTaggedEffect(PunchTag), PunchImpact);
	TestNull(TEXT("Empty attack tag does not select an impact"), Metal->GetTaggedEffect(FGameplayTag()));
	TestNull(TEXT("Unmapped tag does not select an impact"), OtherTarget->GetTaggedEffect(PunchTag));
	TestTrue(TEXT("Tag mapping preserves existing weak effects"), Metal->GetEffect(ETerAttackType::Weak) == Metal->WeakEffect);
	TestTrue(TEXT("Targets can reuse the same effect asset"),
		Metal->GetEffect(ETerAttackType::Weak) == OtherTarget->GetEffect(ETerAttackType::Weak));

	const FGameplayTag EffectTag = TerCombatGameplayTags::VFX_Hit_Default;
	TestNull(TEXT("Legacy-only profile does not claim a new effect tag"), Metal->FindEffect(EffectTag));
	Metal->DefaultEffect.System = Metal->WeakEffect;
	TestTrue(TEXT("An unmapped effect tag selects the target default"),
		Metal->FindEffect(EffectTag) == &Metal->DefaultEffect);
	FTerHitVFXSettings ReceivedEffect;
	ReceivedEffect.System = Metal->StrongEffect;
	Metal->Effects.Add(EffectTag, ReceivedEffect);
	TestTrue(TEXT("Exact effect tag takes priority over target default"),
		Metal->FindEffect(EffectTag) == Metal->Effects.Find(EffectTag));
	TestTrue(TEXT("Parent tags are not matched to child entries"),
		Metal->FindEffect(EffectTag.RequestDirectParent()) == &Metal->DefaultEffect);
	Metal->Effects[EffectTag] = FTerHitVFXSettings();
	TestTrue(TEXT("An empty exact entry suppresses default and legacy fallback"),
		Metal->FindEffect(EffectTag) && !Metal->FindEffect(EffectTag)->System);
	TestNull(TEXT("Another target retains its independent tag settings"), OtherTarget->FindEffect(EffectTag));
	Metal->Effects.Add(TerCombatGameplayTags::VFX_Hit_None, ReceivedEffect);
	const FTerHitVFXSettings* Suppressed = Metal->FindEffect(TerCombatGameplayTags::VFX_Hit_None);
	TestTrue(TEXT("None suppresses explicit entries and the target default without legacy fallback"),
		Suppressed && !Suppressed->System);
	return true;
}

#endif
