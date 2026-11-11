#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Combat/Component/TerPlayerDamageReceiverComponent.h"
#include "Combat/Damage/TerDroneParryChain.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/GAS/TerGE_Damage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Player/TerPlayerTags.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneParryTest, "Ter.Drone.ParryChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneParryTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Target = World->SpawnActor<ATargetPoint>();
	AActor* Source = World->SpawnActor<ATargetPoint>();
	Source->SetActorLocation(FVector(300, 0, 0));
	auto* SourceASC = NewObject<UAbilitySystemComponent>(Source);
	Source->AddInstanceComponent(SourceASC);
	SourceASC->RegisterComponent();
	SourceASC->InitAbilityActorInfo(Source, Source);
	auto* ASC = NewObject<UTerPlayerAbilitySystemComponent>(Target);
	Target->AddInstanceComponent(ASC);
	ASC->RegisterComponent();
	ASC->InitAbilityActorInfo(Target, Target);
	ASC->AddAttributeSetSubobject(NewObject<UTerPlayerAttributeSet>(Target));
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxHealthAttribute(), 1000.0f);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetHealthAttribute(), 1000.0f);
	ASC->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), 0.0f);
	auto* Receiver = NewObject<UTerPlayerDamageReceiverComponent>(Target);
	Target->AddInstanceComponent(Receiver);
	Receiver->RegisterComponent();
	Receiver->InitializeWithAbilitySystem(ASC);
	FTerDamageResolution Last;
	Receiver->OnCombatResolved.AddLambda([&](const FTerGameplayEffectContext&, const FTerCombatHitData&,
		const FTerDamageResolution& Result) { Last = Result; });
	constexpr double Interval = 0.07;

	auto Hit = [&](FTerDroneParryAttackState* Attack, double Time, bool bGuardable = true, FName HitId = NAME_None)
	{
		World->TimeSeconds = Time;
		FGameplayEffectContextHandle Context(new FTerGameplayEffectContext());
		Context.AddInstigator(Source, Source);
		FTerCombatHitData Data;
		Data.SetHitId(HitId.IsNone() ? FName(Attack ? TEXT("DroneMinigun") : TEXT("UnrelatedAttack")) : HitId);
		Data.SetCanBeGuarded(bGuardable);
		Data.SetAttackDirection(-FVector::ForwardVector);
		FTerGameplayEffectContext::Extract(Context)->SetCombatHitData(Data);
		FTerCombatHitRequest Request;
		Request.DroneParryAttack = Attack;
		Request.DroneBulletInterval = Interval;
		Request.DamageSpec = SourceASC->MakeOutgoingSpec(UTerGE_Damage::StaticClass(), 1.0f, Context);
		Request.DamageSpec.Data->SetSetByCallerMagnitude(TerCombatGameplayTags::Data_Damage_Fixed, 10.0f);
		Last = {};
		TestTrue(TEXT("Receiver resolves the real GAS damage request"), Receiver->ReceiveCombatHit(Request));
		return Last.DefenseResult;
	};
	auto Seed = [&](FTerDroneParryAttackState& Attack, double Time)
	{
		Receiver->UninitializeFromAbilitySystem();
		Receiver->InitializeWithAbilitySystem(ASC);
		ASC->AbilityInputTagPressed(TerPlayerTags::Input_Guard);
		ASC->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Guarding, 1);
		ASC->SetLooseGameplayTagCount(TerCombatGameplayTags::State_PerfectGuard, 1);
		Attack = {};
		TestEqual(TEXT("A timed initial guard starts the chain"), Hit(&Attack, Time), ETerDamageDefenseResult::PerfectGuard);
		ASC->SetLooseGameplayTagCount(TerCombatGameplayTags::State_PerfectGuard, 0);
	};

	FTerDroneParryAttackState Strafe, Aim;
	Seed(Strafe, 10.0);
	TestEqual(TEXT("Second bullet stays perfect after the original window closes"),
		Hit(&Strafe, 10.0 + Interval), ETerDamageDefenseResult::PerfectGuard);
	TestEqual(TEXT("Third bullet stays perfect even after a long intra-attack gap"),
		Hit(&Strafe, 11.0), ETerDamageDefenseResult::PerfectGuard);
	TestEqual(TEXT("Aimed attack connects at 1.4 bullet intervals"),
		Hit(&Aim, 11.0 + Interval * 1.4), ETerDamageDefenseResult::PerfectGuard);
	TestEqual(TEXT("Connected attack keeps its second parry"),
		Hit(&Aim, 11.0 + Interval * 2.4), ETerDamageDefenseResult::PerfectGuard);
	TestEqual(TEXT("Connected attack keeps its third parry"),
		Hit(&Aim, 11.0 + Interval * 3.4), ETerDamageDefenseResult::PerfectGuard);

	Seed(Strafe, 20.0);
	Aim = {};
	TestEqual(TEXT("Exactly 1.5 intervals ends cross-attack continuity"),
		Hit(&Aim, 20.0 + Interval * 1.5), ETerDamageDefenseResult::Guarded);
	Seed(Strafe, 30.0);
	Aim = {};
	TestEqual(TEXT("A late attack is a normal guard"),
		Hit(&Aim, 30.0 + Interval * 1.6), ETerDamageDefenseResult::Guarded);

	Seed(Strafe, 40.0);
	double Time = 40.0;
	for (int32 Wave = 0; Wave < 20; ++Wave)
	{
		FTerDroneParryAttackState Attack;
		Time += Interval * 1.4;
		for (int32 Bullet = 0; Bullet < 3; ++Bullet)
		{
			TestEqual(TEXT("Successive attacks can continue indefinitely while guard stays held"),
				Hit(&Attack, Time), ETerDamageDefenseResult::PerfectGuard);
			if (Bullet < 2) Time += Interval;
		}
	}
	TestEqual(TEXT("Ordinary enemy attacks do not inherit drone parries"),
		Hit(nullptr, Time + Interval), ETerDamageDefenseResult::Guarded);

	TestEqual(TEXT("Develop Rifle Walker guard remains a perfect guard outside the timed window"),
		Hit(nullptr, Time + Interval * 2.0, true, TEXT("RifleShot")), ETerDamageDefenseResult::PerfectGuard);
	Seed(Strafe, 48.0);
	TestEqual(TEXT("Rifle Walker guard remains independent while a drone chain exists"),
		Hit(nullptr, 48.0 + Interval, true, TEXT("RifleShot")), ETerDamageDefenseResult::PerfectGuard);
	Aim = {};
	TestEqual(TEXT("Rifle Walker parries do not extend the drone continuity window"),
		Hit(&Aim, 48.0 + Interval * 1.5), ETerDamageDefenseResult::Guarded);

	Seed(Strafe, 50.0);
	ASC->AbilityInputTagReleased(TerPlayerTags::Input_Guard);
	ASC->AbilityInputTagPressed(TerPlayerTags::Input_Guard);
	TestEqual(TEXT("Releasing and repressing in the same frame clears the attack guarantee"),
		Hit(&Strafe, 50.0 + Interval), ETerDamageDefenseResult::Guarded);
	Seed(Strafe, 60.0);
	Hit(nullptr, 60.01, false);
	TestTrue(TEXT("An actual unguarded hit applies damage"), Last.HealthDamage > 0.0f);
	TestEqual(TEXT("Taking damage clears even an already-parried attack"),
		Hit(&Strafe, 60.02), ETerDamageDefenseResult::Guarded);
	Seed(Strafe, 70.0);
	Source->SetActorLocation(FVector(-300, 0, 0));
	TestEqual(TEXT("Continuation never bypasses the guard arc"),
		Hit(&Strafe, 70.01), ETerDamageDefenseResult::None);
	Source->SetActorLocation(FVector(300, 0, 0));
	TestEqual(TEXT("A rear hit breaks the parry chain"),
		Hit(&Strafe, 70.02), ETerDamageDefenseResult::Guarded);
	Receiver->UninitializeFromAbilitySystem();
	return true;
}

#endif
