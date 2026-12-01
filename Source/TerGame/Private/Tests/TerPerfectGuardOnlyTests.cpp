#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/TargetPoint.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Serialization/BitReader.h"
#include "Serialization/BitWriter.h"

namespace TerPerfectGuardOnlyTest
{
	/** Runs the guard checks on the PIE player. Check(Label, bPassed) receives every expectation. */
	bool Run(UWorld* World, const TFunctionRef<void(const TCHAR*, bool)> Check)
	{
		{
			FTerCombatHitData Out;
			Out.SetPerfectGuardOnly(true);
			Out.SetUseAttackDirectionForGuard(true);
			Out.SetReactionStage(TerCombatGameplayTags::Reaction_Falldown_GuardKnockback_Forced);
			FBitWriter Writer(0, true);
			bool bSuccess = false;
			Out.NetSerialize(Writer, nullptr, bSuccess);
			FBitReader Reader(Writer.GetData(), Writer.GetNumBits());
			FTerCombatHitData In;
			In.NetSerialize(Reader, nullptr, bSuccess);
			Check(TEXT("Perfect-guard-only survives NetSerialize"), In.IsPerfectGuardOnly());
			Check(TEXT("Directional guarding survives NetSerialize"), In.UsesAttackDirectionForGuard());
			Check(TEXT("Forced guard knockback survives normalization and NetSerialize"),
				In.GetReactionStage() == TerCombatGameplayTags::Reaction_Falldown_GuardKnockback_Forced);
		}
		if (!World) return true;
		auto* Player = World ?Cast<ATerCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
		auto* ASC = Player ? Player->GetTerAbilitySystemComponent() : nullptr;
		auto* Combat = Player ? Player->FindComponentByClass<UTerPlayerCombatComponent>() : nullptr;
		// The guard ability normally provides this while guarding; the check drives the guard tags directly.
		UAnimMontage* HeavyMontage = LoadObject<UAnimMontage>(nullptr,
			TEXT("/Game/Ter/Player/TestAnims/GuardKnockback/AM_Guard_Knockback.AM_Guard_Knockback"));
		Check(TEXT("PIE player with ability system and combat"), ASC && Combat);
		Check(TEXT("Heavy guard montage asset"), HeavyMontage != nullptr);
		if (!ASC || !Combat || !HeavyMontage) return false;
		Combat->SetHeavyGuardHitMontage(HeavyMontage);
		const float OldHealth = ASC->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
		const float OldArmor = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		ON_SCOPE_EXIT
		{
			Combat->SetHeavyGuardHitMontage(nullptr);
			ASC->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), OldHealth);
			ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), OldArmor);
		};
		FActorSpawnParameters Spawn; Spawn.ObjectFlags |= RF_Transient;
		auto* Source = World->SpawnActor<ATargetPoint>(Spawn);
		ON_SCOPE_EXIT { Source->Destroy(); };
		auto* SourceASC = NewObject<UAbilitySystemComponent>(Source);
		Source->AddInstanceComponent(SourceASC); SourceASC->RegisterComponent(); SourceASC->InitAbilityActorInfo(Source, Source);
		Source->SetActorLocation(Player->GetActorLocation() + Player->GetActorForwardVector() * 300);

		// Health lost to one GuardKnockback hit of 10 while DefenseTag is held; reports whether the heavy guard state was entered
		// and which montage the player is playing afterwards.
		UAnimInstance* AnimInstance = Player->GetMesh() ? Player->GetMesh()->GetAnimInstance() : nullptr;
		Check(TEXT("PIE player has an anim instance"), AnimInstance != nullptr);
		if (!AnimInstance) return false;
		const UAnimMontage* PlayedMontage = nullptr;
		auto Hit = [&](const FGameplayTag DefenseTag, const bool bPerfectGuardOnly, bool& bOutHeavy, const bool bForced = false)
		{
			AnimInstance->Montage_Stop(0.0f);
			ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 0);
			ASC->SetNumericAttributeBase(UTerCharacterAttributeSet::GetHealthAttribute(), 100);
			ASC->AddLooseGameplayTag(DefenseTag);
			FTerCombatHitDispatchParams Request;
			Request.SourceAbilitySystem = SourceASC; Request.Target = Player;
			Request.HitId = TEXT("PerfectGuardOnlyTest");
			Request.FixedDamage = 10; Request.bCanBeGuarded = true; Request.bPerfectGuardOnly = bPerfectGuardOnly;
			Request.ReactionStage = bForced ? TerCombatGameplayTags::Reaction_Falldown_GuardKnockback_Forced.GetTag()
				: TerCombatGameplayTags::Reaction_Falldown_GuardKnockback.GetTag();
			Request.AttackDirection = -Player->GetActorForwardVector();
			Request.HitResult.bBlockingHit = true;
			Request.HitResult.ImpactPoint = Player->GetActorLocation() + Player->GetActorForwardVector() * 40;
			Check(TEXT("Hit dispatched"), FTerCombatHitDispatcher::Dispatch(Request));
			bOutHeavy = ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_HeavyGuard);
			PlayedMontage = AnimInstance->GetCurrentActiveMontage();
			ASC->RemoveLooseGameplayTag(DefenseTag);
			return 100.0f - ASC->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute());
		};

		bool bHeavy = false;
		float Lost = Hit(TerCombatGameplayTags::State_PerfectGuard, false, bHeavy);
		Check(TEXT("A perfect guard blocks a normal GuardKnockback hit"), Lost == 0.0f);
		Check(TEXT("A normal perfect guard keeps its own motion"), !bHeavy && PlayedMontage != HeavyMontage);
		Lost = Hit(TerCombatGameplayTags::State_PerfectGuard, false, bHeavy, true);
		Check(TEXT("A perfect guard blocks a forced knockback hit without damage"), Lost == 0.0f);
		Check(TEXT("Forced knockback plays the heavy guard montage on a perfect guard"), bHeavy && PlayedMontage == HeavyMontage);
		Lost = Hit(TerCombatGameplayTags::State_PerfectGuard, true, bHeavy);
		Check(TEXT("A perfect guard blocks a perfect-guard-only hit"), Lost == 0.0f);
		Check(TEXT("Parrying a perfect-guard-only hit plays the heavy guard motion"), bHeavy);
		Check(*FString::Printf(TEXT("Parrying a perfect-guard-only hit plays the heavy guard montage (playing %s)"),
			*GetNameSafe(PlayedMontage)), PlayedMontage == HeavyMontage);
		Lost = Hit(TerCombatGameplayTags::State_Guarding, false, bHeavy);
		Check(TEXT("A normal guard still reduces a normal hit"), Lost > 0.0f && Lost < 10.0f);
		Lost = Hit(TerCombatGameplayTags::State_Guarding, false, bHeavy, true);
		Check(TEXT("A normal guard reduces a forced knockback hit and plays the heavy guard montage"),
			Lost > 0.0f && Lost < 10.0f && bHeavy && PlayedMontage == HeavyMontage);
		Lost = Hit(TerCombatGameplayTags::State_Guarding, true, bHeavy);
		Check(TEXT("A normal guard does not block a perfect-guard-only hit"), FMath::IsNearlyEqual(Lost, 10.0f));
		return true;
	}

	UWorld* FindPIEWorld()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
			if (Context.WorldType == EWorldType::PIE) return Context.World();
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPerfectGuardOnlyTest,
	"Ter.Combat.PerfectGuardOnly", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerPerfectGuardOnlyTest::RunTest(const FString& Parameters)
{
	// Needs a running PIE player; the automation controller stops PIE, so use Ter.Test.PerfectGuardOnly inside PIE instead.
	UWorld* World = TerPerfectGuardOnlyTest::FindPIEWorld();
	if (!World)
	{
		AddWarning(TEXT("No PIE world: run the console command Ter.Test.PerfectGuardOnly during PIE for the player-side checks."));
	}
	return TerPerfectGuardOnlyTest::Run(World, [this](const TCHAR* Label, const bool bPassed) { TestTrue(Label, bPassed); });
}

static FAutoConsoleCommandWithWorld GPerfectGuardOnlyPIE(
	TEXT("Ter.Test.PerfectGuardOnly"), TEXT("Run the perfect-guard-only checks on the PIE player and log PASS/FAIL per expectation."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
	if (!World || World->WorldType != EWorldType::PIE) return;
	int32 Failed = 0;
	TerPerfectGuardOnlyTest::Run(World, [&Failed](const TCHAR* Label, const bool bPassed)
	{
		Failed += bPassed ? 0 : 1;
		UE_LOG(LogTemp, Display, TEXT("Ter.Test.PerfectGuardOnly %s: %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), Label);
	});
	UE_LOG(LogTemp, Display, TEXT("Ter.Test.PerfectGuardOnly done: %d failed"), Failed);
}));
#endif
