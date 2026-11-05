#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "NiagaraSystem.h"
#include "VFX/Hit/TerHitVFXComponent.h"
#include "VFX/Hit/TerAttackVFXProfile.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerHitVFXSelectionTest,
	"Ter.VFX.Hit.Selection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerHitVFXSelectionTest::RunTest(const FString& Parameters)
{
	UTerHitVFXComponent* Component = NewObject<UTerHitVFXComponent>();
	TestFalse(TEXT("Unconfigured component preserves legacy routing"), Component->IsConfigured());
	FTerHitVFXRequest Request;
	UTerAttackVFXProfile* Default = NewObject<UTerAttackVFXProfile>();
	UTerAttackVFXProfile* Override = NewObject<UTerAttackVFXProfile>();
	Request.DefaultProfile = Default;
	TestFalse(TEXT("Empty DA preserves legacy routing"), Component->IsConfigured(Request));

	Default->DefaultEffect.ReceiveEffect.System = NewObject<UNiagaraSystem>();
	FTerHitVFXEntry Entry;
	Entry.AttackEffect.System = NewObject<UNiagaraSystem>();
	Entry.ReceiveEffect.System = NewObject<UNiagaraSystem>();
	Entry.ReceiveEffect.Offset.SetTranslation(FVector(1.0, 2.0, 3.0));
	Entry.ReceiveEffect.bAttachToHitComponent = true;
	Entry.ScratchSystem = NewObject<UNiagaraSystem>();
	Entry.ScratchDirection = FVector::RightVector;
	Default->Effects.Add(Request.EffectTag, Entry);
	TestTrue(TEXT("Without override the player tag is selected"),
		UTerAttackVFXProfile::ResolveEffect(Request.EffectTag, Default) == Default->Effects.Find(Request.EffectTag));
	const FTerHitVFXSettings Selected = Component->ResolveEffect(Request);
	TestEqual(TEXT("Receiver uses the receive effect"), Selected.System.Get(), Entry.ReceiveEffect.System.Get());
	TestTrue(TEXT("Selected effect retains its placement"), Selected.Offset.Equals(Entry.ReceiveEffect.Offset));
	TestTrue(TEXT("Selected effect retains attachment"), Selected.bAttachToHitComponent);
	Component->Role = ETerHitVFXRole::Attack;
	TestEqual(TEXT("Attacker uses the attack effect"),
		Component->ResolveEffect(Request).System.Get(), Entry.AttackEffect.System.Get());

	Request.OverrideProfile = Override;
	TestTrue(TEXT("Weapon Default ignores an assigned override DA"),
		Request.ResolveEffect() == Default->Effects.Find(Request.EffectTag));
	Request.Mode = ETerHitVFXMode::Preset;
	TestTrue(TEXT("Empty override falls back to player default, never player tag"),
		UTerAttackVFXProfile::ResolveEffect(Request.EffectTag, Default, Override) == &Default->DefaultEffect);
	Override->DefaultEffect.ScratchSystem = NewObject<UNiagaraSystem>();
	TestTrue(TEXT("Override default precedes player default"),
		UTerAttackVFXProfile::ResolveEffect(Request.EffectTag, Default, Override) == &Override->DefaultEffect);
	TestNull(TEXT("Fields are not merged from the player DA"), Component->ResolveEffect(Request).System.Get());
	Override->Effects.Add(Request.EffectTag, Entry);
	const FTerHitVFXEntry* Resolved = UTerAttackVFXProfile::ResolveEffect(Request.EffectTag, Default, Override);
	TestTrue(TEXT("Override tag takes priority"), Resolved == Override->Effects.Find(Request.EffectTag));
	if (Resolved)
	{
		TestEqual(TEXT("Scratch belongs to the same selected entry"), Resolved->ScratchSystem.Get(), Entry.ScratchSystem.Get());
		TestTrue(TEXT("Scratch direction belongs to the same entry"), Resolved->ScratchDirection.Equals(Entry.ScratchDirection));
	}

	Override->Effects[Request.EffectTag] = FTerHitVFXEntry();
	TestTrue(TEXT("An explicit empty tag suppresses effects"), Component->IsConfigured(Request));
	TestNull(TEXT("An empty tag does not inherit an individual system"), Component->ResolveEffect(Request).System.Get());
	Override->Effects.Reset();
	Override->Effects.Add(Request.EffectTag.RequestDirectParent(), Entry);
	TestTrue(TEXT("Parent tag does not match an exact lookup"),
		UTerAttackVFXProfile::ResolveEffect(Request.EffectTag, Default, Override) == &Override->DefaultEffect);
	Override->DefaultEffect = FTerHitVFXEntry();
	TestNull(TEXT("Missing player DA and override default select nothing"),
		UTerAttackVFXProfile::ResolveEffect(Request.EffectTag, nullptr, Override));
	TestTrue(TEXT("Override works without a player DA"),
		UTerAttackVFXProfile::ResolveEffect(Request.EffectTag.RequestDirectParent(), nullptr, Override) ==
		Override->Effects.Find(Request.EffectTag.RequestDirectParent()));

	Request.OverrideProfile = nullptr;
	Default->Effects.Reset();
	TestTrue(TEXT("Missing player tag selects its own default"),
		UTerAttackVFXProfile::ResolveEffect(Request.EffectTag, Default) == &Default->DefaultEffect);
	Request.DefaultProfile = nullptr;
	Component->Profile = Default;
	TestTrue(TEXT("Non-player requests may use the component DA"), Component->IsConfigured(Request));

	Request.Mode = ETerHitVFXMode::InlineOverride;
	Request.OverrideProfile = Override;
	TestTrue(TEXT("Empty inline override is an explicit effect suppression"), Component->IsConfigured(Request));
	TestTrue(TEXT("Inline ignores preset, tag and component fallback"), Request.ResolveEffect(Default) == &Request.InlineEffect);
	TestNull(TEXT("Empty inline does not inherit attack effects"), Component->ResolveEffect(Request).System.Get());
	Component->Role = ETerHitVFXRole::Receive;
	TestNull(TEXT("Empty inline does not inherit receive effects"), Component->ResolveEffect(Request).System.Get());
	Request.InlineEffect = Entry;
	TestEqual(TEXT("Inline receive effect retains its authored system"),
		Component->ResolveEffect(Request).System.Get(), Entry.ReceiveEffect.System.Get());
	Component->Role = ETerHitVFXRole::Attack;
	TestEqual(TEXT("Inline attack effect retains its authored system"),
		Component->ResolveEffect(Request).System.Get(), Entry.AttackEffect.System.Get());
	TestEqual(TEXT("Inline scratch comes from the same entry"),
		Request.ResolveEffect()->ScratchSystem.Get(), Entry.ScratchSystem.Get());
	TestTrue(TEXT("Inline scratch direction is preserved"),
		Request.ResolveEffect()->ScratchDirection.Equals(Entry.ScratchDirection));
	Request.EffectTag = TerCombatGameplayTags::VFX_Hit_None;
	TestTrue(TEXT("None explicitly handles the request without fallback"), Component->IsConfigured(Request));
	TestFalse(TEXT("None suppresses populated inline attack, receive and scratch effects"),
		Request.ResolveEffect(Default)->HasEffects());
	Request.Mode = ETerHitVFXMode::WeaponDefault;
	TestFalse(TEXT("None suppresses the component's default profile"), Request.ResolveEffect(Default)->HasEffects());
	return true;
}

#endif
