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
#include "Engine/Engine.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "VFX/TerPlayerShieldVFXComponent.h"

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
	if (!TestNotNull(TEXT("Native shield component exists"), VFX) || !TestNotNull(TEXT("Player ASC exists"), ASC)) return false;
	VFX->TickComponent(10.0f, LEVELTICK_All, nullptr);
	const float OldHealth = ASC->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
	const float OldArmor = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const float Maximum = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), Maximum);
	TestEqual(TEXT("Initial full shield stays hidden"), VFX->GetActiveShieldEffectCount(), 0);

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
		[&](const FTerGameplayEffectContext& Context, const FTerCombatHitData& Data, const FTerDamageResolution& Result)
		{
			LastResolution = Result;
			if (Result.bHadRegenerativeArmor)
			{
				const FVector Center = Player->GetActorTransform().TransformPositionNoScale(VFX->CenterOffset);
				TestTrue(TEXT("Shield contact is outside the body hit point"),
					FVector::Distance(Center, VFX->GetImpactTransform(Context, Data).GetLocation()) > 100.0f);
			}
		});
	ON_SCOPE_EXIT { Receiver->OnCombatResolved.Remove(ResolutionHandle); };
	auto Hit = [&](float Damage)
	{
		FTerCombatHitDispatchParams Request;
		Request.SourceAbilitySystem = SourceASC;
		Request.Target = Player;
		Request.HitId = TEXT("ShieldVFXIntegration");
		Request.AttackDirection = -Player->GetActorForwardVector();
		Request.HitResult.bBlockingHit = true;
		Request.HitResult.ImpactPoint = Player->GetActorLocation() + Player->GetActorForwardVector() * 40.0f + FVector(0,0,25);
		Request.FixedDamage = Damage;
		Request.bCanBeGuarded = false;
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
	TestEqual(TEXT("Infinite shield still spawns a hit visual"), VFX->GetActiveShieldEffectCount(), 1);
	Controller->ConsoleCommand(TEXT("TerPlayerInfiniteShield 0"), false);
	TestFalse(TEXT("Console command disables infinite shield"), Combat->HasInfiniteShield());
	Combat->SetCheatMode(OldCheatMode);
	VFX->TickComponent(10.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Real combat dispatcher accepts shielded hit"), Hit(10.0f));
	TestTrue(TEXT("Shield presence is captured before damage"), LastResolution.bHadRegenerativeArmor);
	TestEqual(TEXT("Shield damage spawns local impact"), VFX->GetActiveShieldEffectCount(), 1);
	TestTrue(TEXT("Armor decreased"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()) < Maximum);
	TestTrue(TEXT("Real combat dispatcher accepts breaking hit"), Hit(Maximum * 2.0f));
	TestTrue(TEXT("Breaking hit retains shield contact"), LastResolution.bHadRegenerativeArmor);
	TestEqual(TEXT("Shield exhausted"), ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()), 0.0f);
	TestEqual(TEXT("Breaking hit replaces old impacts with a local shell and shatter"), VFX->GetActiveShieldEffectCount(), 2);
	TestTrue(TEXT("Armorless hit still resolves"), Hit(1.0f));
	TestFalse(TEXT("Armorless hit cannot spawn a shield wave"), LastResolution.bHadRegenerativeArmor);
	TestEqual(TEXT("Armorless hit adds no shield visual"), VFX->GetActiveShieldEffectCount(), 2);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), Maximum * 0.25f);
	TestEqual(TEXT("Partial regeneration adds no full restore"), VFX->GetActiveShieldEffectCount(), 2);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), Maximum);
	TestEqual(TEXT("Full regeneration adds exactly one restore"), VFX->GetActiveShieldEffectCount(), 3);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), Maximum);
	TestEqual(TEXT("Repeated full value adds no duplicate restore"), VFX->GetActiveShieldEffectCount(), 3);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), Maximum * 0.8f);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), Maximum);
	TestEqual(TEXT("Ordinary top-up adds no break restoration"), VFX->GetActiveShieldEffectCount(), 3);
	for (int32 Index = 0; Index < 8; ++Index) VFX->PreviewShieldEffect(ETerShieldVisualEvent::Impact, FVector::ForwardVector);
	TestEqual(TEXT("Rapid overlapping hits remain bounded"), VFX->GetActiveShieldEffectCount(), 6);
	VFX->TickComponent(10.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Completed effects release every component"), VFX->GetActiveShieldEffectCount(), 0);
	TestFalse(TEXT("Idle shield stops ticking"), VFX->IsComponentTickEnabled());
	ASC->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), OldHealth);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), OldArmor);
	Source->Destroy();
	return true;
}

#endif
