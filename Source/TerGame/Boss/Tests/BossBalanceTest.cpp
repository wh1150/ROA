#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Crunch/CrunchBossCharacter.h"
#include "Boss/BossAIController.h"
#include "Boss/Data/BossBalanceData.h"
#include "Boss/BossArmorComponent.h"
#include "Boss/BossAttributeSet.h"
#include "Boss/BossPatternSelectorComponent.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "UI/TargetInfo/TerTargetInfoComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossBalanceTest, "Ter.Boss.BalanceRuntime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossBalanceTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>();
	ACrunchBossCharacter* OtherBoss = World->SpawnActor<ACrunchBossCharacter>();
	UDataTable* Balance = NewObject<UDataTable>(Boss);
	Balance->RowStruct = FBossBalanceTableRow::StaticStruct();
	FBossBalanceTableRow Values;
	Values.MaxHealth = 2500.0f;
	Values.MaxPoise = 150.0f;
	Values.MoveSpeed = 500.0f;
	Values.MoveRotationSpeed = 240.0f;
	Values.TurnToTargetSpeed = 360.0f;
	Values.RecentHistorySize = 2;
	Values.WeakArmor = 3;
	Values.StrongArmor = 2;
	Values.SpecialArmor = 1;
	Values.ArmorDamageReduction = 40.0f;
	Balance->AddRow(TEXT("Crunch"), Values);
	Boss->BalanceRow.DataTable = Balance;
	Boss->BalanceRow.RowName = TEXT("Crunch");
	OtherBoss->ArmorHUDBindingIndex = 1;
	OtherBoss->TargetInfo->ArmorBindings.SetNum(2);
	OtherBoss->TargetInfo->ArmorBindings[0].Shields = {
		{ ETerArmorShieldType::WeakShield, 9 } };
	OtherBoss->TargetInfo->ArmorBindings[1].Shields = {
		{ ETerArmorShieldType::WeakShield, 8 } };
	OtherBoss->Armor->InitArmor(2, 0, 0, 0.0f);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	if (!Boss->HasActorBegunPlay()) { Boss->DispatchBeginPlay(); }
	if (!OtherBoss->HasActorBegunPlay()) { OtherBoss->DispatchBeginPlay(); }
	const auto GetShieldValue = [](const FTerTargetArmorBinding& Binding,
		const ETerArmorShieldType ShieldType)
	{
		const FTerArmorShieldValue* Shield = Binding.Shields.FindByPredicate(
			[ShieldType](const FTerArmorShieldValue& Value)
			{
				return Value.ArmorType == ShieldType;
			});
		return Shield ? Shield->ShieldValue : INDEX_NONE;
	};
	FVector TargetMin;
	FVector TargetMax;
	FVector ArmorMin;
	FVector ArmorMax;
	const bool bHasTargetBounds = Boss->TargetInfo->GetWorldBounds(TargetMin, TargetMax);
	const bool bHasArmorBounds = Boss->TargetInfo->GetArmorWorldBounds(0, ArmorMin, ArmorMax);
	TestEqual(TEXT("DT row initializes health"), Boss->Attributes->GetHealth(), 2500.0f);
	TestEqual(TEXT("TargetInfo initializes health"), Boss->TargetInfo->Health, 2500.0f);
	TestEqual(TEXT("TargetInfo initializes maximum health"), Boss->TargetInfo->MaxHealth, 2500.0f);
	Boss->AbilitySystemComponent->SetNumericAttributeBase(UBossAttributeSet::GetHealthAttribute(), 1750.0f);
	TestEqual(TEXT("TargetInfo follows runtime health changes"), Boss->TargetInfo->Health, 1750.0f);
	TestEqual(TEXT("DT row initializes poise"), Boss->Attributes->GetPoise(), 150.0f);
	TestEqual(TEXT("DT row initializes walk speed"), Boss->GetCharacterMovement()->MaxWalkSpeed, 500.0f);
	TestEqual(TEXT("DT row initializes rotation speed"), Boss->GetCharacterMovement()->RotationRate.Yaw, 240.0);
	TestEqual(TEXT("DT row initializes selection history"), Boss->PatternSelector->RecentHistorySize, 2);
	TestEqual(TEXT("Unassigned boss keeps old health"), OtherBoss->Attributes->GetHealth(), 1000.0f);
	TestEqual(TEXT("DT row initializes weak armor"), Boss->Armor->GetArmor(EBossArmorType::Weak), 3);
	TestEqual(TEXT("DT row initializes strong armor"), Boss->Armor->GetArmor(EBossArmorType::Strong), 2);
	TestEqual(TEXT("DT row initializes special armor"), Boss->Armor->GetArmor(EBossArmorType::Special), 1);
	TestEqual(TEXT("DT row initializes armor reduction"), Boss->Armor->GetDamageReduction(), 0.4f);
	TestEqual(TEXT("Unassigned boss has no armor reduction"), OtherBoss->Armor->GetDamageReduction(), 0.0f);
	TestNotNull(TEXT("Boss creates native TargetInfo"), Boss->TargetInfo.Get());
	TestEqual(TEXT("Unconfigured boss creates one armor binding"), Boss->TargetInfo->ArmorBindings.Num(), 1);
	TestTrue(TEXT("Empty tracked mesh list falls back to the character mesh"),
		Boss->TargetInfo->GetTrackedMeshes().Contains(Boss->GetMesh()));
	TestEqual(TEXT("Empty armor sockets use whole-target bounds"), bHasArmorBounds, bHasTargetBounds);
	if (bHasTargetBounds)
	{
		TestEqual(TEXT("Empty armor sockets preserve whole-target bounds minimum"), ArmorMin, TargetMin);
		TestEqual(TEXT("Empty armor sockets preserve whole-target bounds maximum"), ArmorMax, TargetMax);
	}
	TestEqual(TEXT("Weak armor initializes WeakShield"), GetShieldValue(
		Boss->TargetInfo->ArmorBindings[0], ETerArmorShieldType::WeakShield), 3);
	TestEqual(TEXT("Strong armor initializes HardShield"), GetShieldValue(
		Boss->TargetInfo->ArmorBindings[0], ETerArmorShieldType::HardShield), 2);
	TestEqual(TEXT("Special armor initializes SkillShield"), GetShieldValue(
		Boss->TargetInfo->ArmorBindings[0], ETerArmorShieldType::SkillShield), 1);
	Boss->Armor->ApplyArmorDamage(1, 1, 1);
	TestEqual(TEXT("Armor damage updates WeakShield"), GetShieldValue(
		Boss->TargetInfo->ArmorBindings[0], ETerArmorShieldType::WeakShield), 2);
	TestEqual(TEXT("Armor damage updates HardShield"), GetShieldValue(
		Boss->TargetInfo->ArmorBindings[0], ETerArmorShieldType::HardShield), 1);
	TestEqual(TEXT("Armor damage updates SkillShield"), GetShieldValue(
		Boss->TargetInfo->ArmorBindings[0], ETerArmorShieldType::SkillShield), 0);
	TestEqual(TEXT("Explicit armor bindings are preserved"), OtherBoss->TargetInfo->ArmorBindings.Num(), 2);
	OtherBoss->Armor->ApplyArmorDamage(1, 0, 0);
	TestEqual(TEXT("Explicit binding index receives armor sync"),
		GetShieldValue(OtherBoss->TargetInfo->ArmorBindings[1], ETerArmorShieldType::WeakShield), 1);
	TestEqual(TEXT("Unselected explicit binding is unchanged"),
		GetShieldValue(OtherBoss->TargetInfo->ArmorBindings[0], ETerArmorShieldType::WeakShield), 9);
	ABossAIController* Controller = World->SpawnActor<ABossAIController>();
	const float DefaultTurnSpeed = Controller->GetClass()->GetDefaultObject<ABossAIController>()->TurnToTargetSpeed;
	Controller->Possess(Boss);
	Controller->StartCombat(OtherBoss);
	TestEqual(TEXT("StartCombat applies DT turn speed to the controller instance"), Controller->TurnToTargetSpeed, 360.0f);
	TestEqual(TEXT("Runtime balance does not overwrite class defaults"),
		Controller->GetClass()->GetDefaultObject<ABossAIController>()->TurnToTargetSpeed, DefaultTurnSpeed);

	UBossPatternData* Pattern = NewObject<UBossPatternData>(Boss);
	Pattern->CooldownTime = 0.1f;
	TestTrue(TEXT("Pattern initially ready"), Boss->PatternSelector->IsPatternCooldownReady(Pattern));
	Boss->PatternSelector->RecordPattern(Pattern);
	TestFalse(TEXT("Successful record starts DA cooldown"), Boss->PatternSelector->IsPatternCooldownReady(Pattern));
	TestTrue(TEXT("Shared DA has separate cooldown on another boss"), OtherBoss->PatternSelector->IsPatternCooldownReady(Pattern));
	// 임시 월드의 MaxDeltaTime 제한보다 작은 간격으로 시간 만료를 검증한다.
	World->Tick(LEVELTICK_All, 0.2f);
	TestTrue(TEXT("DA cooldown expires"), Boss->PatternSelector->IsPatternCooldownReady(Pattern));
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
#endif
