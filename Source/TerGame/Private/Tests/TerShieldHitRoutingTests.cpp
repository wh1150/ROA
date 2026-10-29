#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/Component/TerGuardEffectComponent.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Data/TerHitEffectProfile.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/TargetPoint.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "VFX/TerPlayerShieldVFXComponent.h"
#include "UObject/UObjectIterator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerShieldHitRoutingTest,
	"Ter.VFX.PlayerShield.HitRouting", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerShieldHitRoutingTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::PIE) { World = Context.World(); break; }
	if (!TestNotNull(TEXT("Run in standalone PIE"), World)) return false;
	auto* Player = Cast<ATerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!TestNotNull(TEXT("Player"), Player)) return false;
	auto* ASC = Player->GetTerAbilitySystemComponent();
	auto* Shield = Player->FindComponentByClass<UTerPlayerShieldVFXComponent>();
	auto* Receiver = Player->FindComponentByClass<UTerDamageReceiverComponent>();
	auto* Presentation = Player->FindComponentByClass<UTerWeaponPresentationComponent>();
	if (!ASC || !Shield || !Receiver || !Presentation) return false;
	if (!Receiver->HitEffectProfile) return false;
	const FGameplayTag AttackTag = FGameplayTag::RequestGameplayTag(TEXT("Ter.Attack.Crunch.Punch"));
	auto* HitSystem = Receiver->HitEffectProfile->GetTaggedEffect(AttackTag);
	if (!TestNotNull(TEXT("Tagged punch effect"), HitSystem)) return false;
	const FTerEquipmentSlot Slot(TerEquipmentSlotTags::Weapon_Katana);
	if (!TestTrue(TEXT("Equip sword for guard fixture"), Presentation->SetWeaponPresentationState(Slot, ETerWeaponPresentationState::Action))) return false;
	ON_SCOPE_EXIT { Presentation->SetWeaponPresentationState(Slot, ETerWeaponPresentationState::Stowed); };
	auto* Weapon = Presentation->GetActionPresentedActor();
	auto* Guard = Weapon ? Weapon->FindComponentByClass<UTerGuardEffectComponent>() : nullptr;
	if (!TestNotNull(TEXT("Sword guard contact anchor"), Guard)) return false;
	const float OldHealth = ASC->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
	const float OldArmor = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const float MaxArmor = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	ON_SCOPE_EXIT {
		ASC->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), OldHealth);
		ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), OldArmor);
	};
	FActorSpawnParameters Spawn; Spawn.ObjectFlags |= RF_Transient;
	auto* Source = World->SpawnActor<ATargetPoint>(Spawn);
	ON_SCOPE_EXIT { Source->Destroy(); };
	auto* SourceASC = NewObject<UAbilitySystemComponent>(Source);
	Source->AddInstanceComponent(SourceASC); SourceASC->RegisterComponent(); SourceASC->InitAbilityActorInfo(Source, Source);
	Source->SetActorLocation(Player->GetActorLocation() + Player->GetActorForwardVector() * 300);
	for (int32 HasShield = 0; HasShield < 2; ++HasShield)
	for (int32 Defense = 0; Defense < 3; ++Defense)
	{
		ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), HasShield ? MaxArmor : 0);
		const FGameplayTag DefenseTag = Defense == 2 ? TerCombatGameplayTags::State_PerfectGuard.GetTag() : TerCombatGameplayTags::State_Guarding.GetTag();
		if (Defense) ASC->AddLooseGameplayTag(DefenseTag);
		TSet<UNiagaraComponent*> Before;
		for (TObjectIterator<UNiagaraComponent> It; It; ++It)
			if (It->GetWorld() == World && It->IsActive()) Before.Add(*It);
		FTerCombatHitDispatchParams Request;
		Request.SourceAbilitySystem = SourceASC; Request.Target = Player;
		Request.HitId = TEXT("ShieldHitRouting"); Request.AttackTag = AttackTag;
		Request.FixedDamage = 1; Request.bCanBeGuarded = Defense != 0;
		Request.ReactionStage = TerCombatGameplayTags::Reaction_None;
		Request.AttackDirection = -Player->GetActorForwardVector();
		Request.HitResult.bBlockingHit = true;
		Request.HitResult.ImpactPoint = Player->GetActorLocation() + Player->GetActorForwardVector() * 40;
		TestTrue(TEXT("Actual hit dispatched"), FTerCombatHitDispatcher::Dispatch(Request));
		if (Defense) ASC->RemoveLooseGameplayTag(DefenseTag);
		int32 Hits = 0, Waves = 0;
		for (TObjectIterator<UNiagaraComponent> It; It; ++It)
		{
			if (It->GetWorld() != World || !It->IsActive() || Before.Contains(*It)) continue;
			if (It->GetAsset() == HitSystem)
			{
				++Hits;
				const FVector Center = Player->GetActorTransform().TransformPositionNoScale(Shield->CenterOffset);
				const FVector Expected = Defense ? Guard->GetComponentLocation() : HasShield
					? Center + (Request.HitResult.ImpactPoint - Center).GetSafeNormal() * 132
					: Request.HitResult.ImpactPoint + Player->GetActorForwardVector() * 2;
				TestTrue(TEXT("Hit located at sword, shield, or body as resolved"), It->GetComponentLocation().Equals(Expected, 1));
			}
			if (It->GetAsset() == Shield->ShockwaveSystem) ++Waves;
		}
		TestEqual(TEXT("Exactly one tagged impact"), Hits, 1);
		TestEqual(TEXT("Only an assigned shield wave may spawn"), Waves, Shield->ShockwaveSystem ? HasShield : 0);
	}
	return true;
}
#endif
