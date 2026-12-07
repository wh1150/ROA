#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "VFX/TerPlayerShieldVFXComponent.h"
#include "NiagaraComponent.h"
#include "UObject/UObjectIterator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlayerShieldVFXIntegrationTest,
	"Ter.VFX.PlayerShield.GameplayTransitions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerPlayerShieldVFXIntegrationTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::PIE) { World = Context.World(); break; }
	}
	if (!TestNotNull(TEXT("Run in a standalone PIE test map"), World)) return false;
	ATerCharacter* Player = Cast<ATerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!TestNotNull(TEXT("Ter player exists"), Player)) return false;
	UTerPlayerShieldVFXComponent* VFX = Player->FindComponentByClass<UTerPlayerShieldVFXComponent>();
	UTerPlayerAbilitySystemComponent* ASC = Player->GetTerAbilitySystemComponent();
	if (!TestNotNull(TEXT("Player shield VFX component exists"), VFX) || !TestNotNull(TEXT("Player ASC exists"), ASC)) return false;
	const float OldHealth = ASC->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
	const float OldArmor = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const float Maximum = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), Maximum);

	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags |= RF_Transient;
	AActor* Source = World->SpawnActor<ATargetPoint>(Spawn);
	UAbilitySystemComponent* SourceASC = NewObject<UAbilitySystemComponent>(Source);
	Source->AddInstanceComponent(SourceASC); SourceASC->RegisterComponent();
	SourceASC->InitAbilityActorInfo(Source, Source);
	Source->SetActorLocation(Player->GetActorLocation() + Player->GetActorForwardVector() * 300.0f);
	FTerDamageResolution LastResolution;
	UTerDamageReceiverComponent* Receiver = Player->FindComponentByClass<UTerDamageReceiverComponent>();
	const FDelegateHandle ResolutionHandle = Receiver->OnCombatResolved.AddLambda(
		[&](const FTerGameplayEffectContext&, const FTerCombatHitData&, const FTerDamageResolution& Result)
		{
			LastResolution = Result;
		});
	ON_SCOPE_EXIT { Receiver->OnCombatResolved.Remove(ResolutionHandle); };
	auto Hit = [&](float Damage, bool bCanBeGuarded = false)
	{
		FTerCombatHitDispatchParams Request;
		Request.SourceAbilitySystem = SourceASC;
		Request.Target = Player;
		Request.HitId = TEXT("ShieldVFXIntegration");
		Request.AttackDirection = -Player->GetActorForwardVector();
		Request.HitResult.bBlockingHit = true;
		Request.HitResult.ImpactPoint = Player->GetActorLocation() + Player->GetActorForwardVector() * 40.0f + FVector(0,0,25);
		Request.FixedDamage = Damage;
		Request.bCanBeGuarded = bCanBeGuarded;
		return FTerCombatHitDispatcher::Dispatch(Request);
	};
	UTerPlayerCombatComponent* Combat = Player->FindComponentByClass<UTerPlayerCombatComponent>();
	if (!TestNotNull(TEXT("Player combat exists"), Combat)) { Source->Destroy(); return false; }
	APlayerController* Controller = Cast<APlayerController>(Player->GetController());
	if (!TestNotNull(TEXT("Player controller exists"), Controller)) { Source->Destroy(); return false; }
	const int32 OldCheatMode = Combat->GetCheatMode();
	Combat->SetCheatMode(1);
	Controller->ConsoleCommand(TEXT("TerPlayerInfiniteShield 1"), false);
	TestTrue(TEXT("Console command enables infinite shield"), Combat->HasInfiniteShield());
	TestTrue(TEXT("Infinite shield accepts an otherwise breaking hit"), Hit(Maximum * 4.0f));
	TestEqual(TEXT("Infinite shield retains full armor"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()), Maximum);
	Controller->ConsoleCommand(TEXT("TerPlayerInfiniteShield 0"), false);
	TestFalse(TEXT("Console command disables infinite shield"), Combat->HasInfiniteShield());
	Combat->SetCheatMode(OldCheatMode);
	TestTrue(TEXT("Real combat dispatcher accepts shielded hit"), Hit(10.0f));
	TestTrue(TEXT("Shield presence is captured before damage"), LastResolution.bHadRegenerativeArmor);
	TestTrue(TEXT("Armor decreased"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()) < Maximum);
	auto CountShieldChips = [&]()
	{
		int32 Count = 0;
		for (TObjectIterator<UNiagaraComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && It->GetAsset() == VFX->ShockwaveSystem && It->IsActive()) ++Count;
		}
		return Count;
	};
	const int32 ChipsBeforeBreak = CountShieldChips();
	TestTrue(TEXT("Real combat dispatcher accepts breaking hit"), Hit(Maximum * 2.0f));
	TestTrue(TEXT("Breaking hit retains pre-hit armor presence"), LastResolution.bHadRegenerativeArmor);
	TestEqual(TEXT("Shield exhausted"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()), 0.0f);
	TestTrue(TEXT("Shield break spawns the configured Niagara chips in PIE"), CountShieldChips() > ChipsBeforeBreak);
	TestTrue(TEXT("Armorless hit still resolves"), Hit(1.0f));
	TestFalse(TEXT("Armorless hit reports no prior armor"), LastResolution.bHadRegenerativeArmor);

	Combat->SetCheatMode(0);
	ASC->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(),
		ASC->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute()));
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 5.0f);
	const float HealthBeforeGuard = ASC->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
	ASC->AddLooseGameplayTag(TerCombatGameplayTags::State_Guarding);
	TestTrue(TEXT("Guard accepts an armor-breaking hit"), Hit(20.0f, true));
	TestEqual(TEXT("Armor depletion remains a guarded hit"), LastResolution.DefenseResult, ETerDamageDefenseResult::Guarded);
	TestEqual(TEXT("Guarded hit exhausts remaining armor"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()), 0.0f);
	TestEqual(TEXT("Breaking hit does not spill into Health"), ASC->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()), HealthBeforeGuard);
	TestTrue(TEXT("Armorless guard accepts the next hit"), Hit(20.0f, true));
	TestEqual(TEXT("Armorless guard does not break"), LastResolution.DefenseResult, ETerDamageDefenseResult::Guarded);
	TestEqual(TEXT("Armorless guard takes half damage"), LastResolution.HealthDamage, 10.0f);
	ASC->AddLooseGameplayTag(TerCombatGameplayTags::State_PerfectGuard);
	TestTrue(TEXT("Armorless perfect guard accepts a hit"), Hit(20.0f, true));
	TestEqual(TEXT("Armorless perfect guard retains its result"), LastResolution.DefenseResult, ETerDamageDefenseResult::PerfectGuard);
	TestEqual(TEXT("Perfect guard takes no Health damage"), LastResolution.HealthDamage, 0.0f);
	ASC->RemoveLooseGameplayTag(TerCombatGameplayTags::State_PerfectGuard);
	ASC->RemoveLooseGameplayTag(TerCombatGameplayTags::State_Guarding);
	Combat->StopGuardReaction();
	Combat->SetCheatMode(OldCheatMode);

	ASC->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), OldHealth);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), OldArmor);
	Source->Destroy();
	return true;
}

#endif
