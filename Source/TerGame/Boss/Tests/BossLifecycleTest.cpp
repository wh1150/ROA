#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Crunch/CrunchBossCharacter.h"
#include "Boss/BossAttributeSet.h"
#include "Boss/BossGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/GAS/TerGE_Damage.h"
#include "Combat/GAS/TerGE_PoiseDamage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossLifecycleTest, "Ter.Boss.HealthPoiseLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossLifecycleTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();

	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>();
	if (!TestNotNull(TEXT("Boss spawned"), Boss))
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
	// GameMode 없는 임시 월드는 Actor BeginPlay를 자동 발신하지 않는다.
	if (!Boss->HasActorBegunPlay())
	{
		Boss->DispatchBeginPlay();
	}
	TestTrue(TEXT("Boss lifecycle initialized"), Boss->HasActorBegunPlay());
	auto MakeSpec = [ASC](const TSubclassOf<UGameplayEffect> EffectClass, const FGameplayTag& DataTag, const float Value)
	{
		FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(EffectClass, 1.0f, ASC->MakeEffectContext());
		if (Spec.IsValid())
		{
			Spec.Data->SetSetByCallerMagnitude(DataTag, Value);
		}
		return Spec;
	};
	auto ApplyDamage = [Boss, &MakeSpec](const float HealthDamage, const float PoiseDamage)
	{
		FTerCombatHitRequest HitRequest;
		if (HealthDamage > 0.0f)
		{
			HitRequest.DamageSpec = MakeSpec(
				UTerGE_Damage::StaticClass(), TerCombatGameplayTags::Data_Damage_Fixed, HealthDamage);
		}
		if (PoiseDamage > 0.0f)
		{
			HitRequest.PoiseDamageSpec = MakeSpec(
				UTerGE_PoiseDamage::StaticClass(), TerCombatGameplayTags::Data_PoiseDamage, PoiseDamage);
		}
		return Boss->ReceiveCombatHit(HitRequest);
	};

	TestEqual(TEXT("Initial health"), Boss->Attributes->GetHealth(), 1000.0f);
	TestEqual(TEXT("Initial poise"), Boss->Attributes->GetPoise(), 100.0f);
	TestTrue(TEXT("Ordinary damage request resolves"), ApplyDamage(100.0f, 0.0f));
	TestTrue(TEXT("Ordinary hit changes health"), Boss->Attributes->GetHealth() < 1000.0f);
	TestFalse(TEXT("Ordinary hit does not stagger"), Boss->IsStaggered());

	TestTrue(TEXT("Poise damage request resolves"), ApplyDamage(0.0f, 200.0f));
	TestTrue(TEXT("Poise break staggers"), Boss->IsStaggered());
	TestEqual(TEXT("Poise break immediately restores poise"), Boss->Attributes->GetPoise(), 100.0f);
	TestTrue(TEXT("Stagger tag present"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Staggered));
	Boss->FinishStagger();
	TestFalse(TEXT("Stagger ends"), Boss->IsStaggered());
	TestEqual(TEXT("Finishing stagger does not own poise recovery"), Boss->Attributes->GetPoise(), 100.0f);
	TestFalse(TEXT("Stagger tag removed"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Staggered));

	TestTrue(TEXT("Lethal damage request resolves"), ApplyDamage(10000.0f, 200.0f));
	TestTrue(TEXT("Lethal damage kills"), Boss->IsDead());
	TestEqual(TEXT("Health cannot go below zero"), Boss->Attributes->GetHealth(), 0.0f);
	TestTrue(TEXT("Dead tag present"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Dead));
	TestFalse(TEXT("Death clears stagger state"), Boss->IsStaggered());
	TestFalse(TEXT("Death clears stagger tag"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Staggered));
	TestFalse(TEXT("Dead boss rejects later damage"), ApplyDamage(0.0f, 200.0f));
	Boss->FinishStagger();
	TestFalse(TEXT("Dead boss cannot enter stagger again"), Boss->IsStaggered());

	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
