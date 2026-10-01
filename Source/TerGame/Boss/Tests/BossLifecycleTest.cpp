#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Crunch/CrunchBossCharacter.h"
#include "Boss/BossAttributeSet.h"
#include "Boss/BossGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameplayEffect.h"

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
	auto ApplyDelta = [ASC](FGameplayAttribute Attribute, float Delta)
	{
		UGameplayEffect* Effect = NewObject<UGameplayEffect>();
		Effect->DurationPolicy = EGameplayEffectDurationType::Instant;
		FGameplayModifierInfo& Modifier = Effect->Modifiers.AddDefaulted_GetRef();
		Modifier.Attribute = Attribute;
		Modifier.ModifierOp = EGameplayModOp::Additive;
		Modifier.ModifierMagnitude = FScalableFloat(Delta);
		ASC->ApplyGameplayEffectToSelf(Effect, 1.0f, ASC->MakeEffectContext());
	};

	TestEqual(TEXT("Initial health"), Boss->Attributes->GetHealth(), 1000.0f);
	TestEqual(TEXT("Initial poise"), Boss->Attributes->GetPoise(), 100.0f);
	ApplyDelta(UBossAttributeSet::GetHealthAttribute(), -100.0f);
	TestEqual(TEXT("Ordinary hit changes health"), Boss->Attributes->GetHealth(), 900.0f);
	TestFalse(TEXT("Ordinary hit does not stagger"), Boss->IsStaggered());

	ApplyDelta(UBossAttributeSet::GetPoiseAttribute(), -200.0f);
	TestTrue(TEXT("Poise break staggers"), Boss->IsStaggered());
	TestEqual(TEXT("Poise cannot go below zero"), Boss->Attributes->GetPoise(), 0.0f);
	TestTrue(TEXT("Stagger tag present"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Staggered));
	Boss->FinishStagger();
	TestFalse(TEXT("Stagger ends"), Boss->IsStaggered());
	TestEqual(TEXT("Stagger restores poise"), Boss->Attributes->GetPoise(), 100.0f);
	TestFalse(TEXT("Stagger tag removed"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Staggered));

	ApplyDelta(UBossAttributeSet::GetPoiseAttribute(), -100.0f);
	TestTrue(TEXT("Second poise break staggers"), Boss->IsStaggered());
	ApplyDelta(UBossAttributeSet::GetHealthAttribute(), -2000.0f);
	TestTrue(TEXT("Lethal damage kills"), Boss->IsDead());
	TestEqual(TEXT("Health cannot go below zero"), Boss->Attributes->GetHealth(), 0.0f);
	TestTrue(TEXT("Dead tag present"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Dead));
	TestFalse(TEXT("Death clears stagger state"), Boss->IsStaggered());
	TestFalse(TEXT("Death clears stagger tag"), ASC->HasMatchingGameplayTag(BossGameplayTags::State_Staggered));
	ApplyDelta(UBossAttributeSet::GetPoiseAttribute(), -200.0f);
	Boss->FinishStagger();
	TestFalse(TEXT("Dead boss cannot enter stagger again"), Boss->IsStaggered());

	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
