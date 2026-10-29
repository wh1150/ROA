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
	return true;
}

#endif
