#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Crunch/CrunchBossCharacter.h"
#include "Boss/BossAIController.h"
#include "Boss/Data/BossBalanceData.h"
#include "Boss/BossArmorComponent.h"
#include "Boss/BossAttributeSet.h"
#include "Boss/BossPatternSelectorComponent.h"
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
	Values.SpecialArmor = 1;
	Values.ArmorDamageReduction = 40.0f;
	Balance->AddRow(TEXT("Crunch"), Values);
	Boss->BalanceRow.DataTable = Balance;
	Boss->BalanceRow.RowName = TEXT("Crunch");
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	if (!Boss->HasActorBegunPlay()) { Boss->DispatchBeginPlay(); }
	if (!OtherBoss->HasActorBegunPlay()) { OtherBoss->DispatchBeginPlay(); }
	TestEqual(TEXT("DT row initializes health"), Boss->Attributes->GetHealth(), 2500.0f);
	TestEqual(TEXT("DT row initializes poise"), Boss->Attributes->GetPoise(), 150.0f);
	TestEqual(TEXT("DT row initializes walk speed"), Boss->GetCharacterMovement()->MaxWalkSpeed, 500.0f);
	TestEqual(TEXT("DT row initializes rotation speed"), Boss->GetCharacterMovement()->RotationRate.Yaw, 240.0);
	TestEqual(TEXT("DT row initializes selection history"), Boss->PatternSelector->RecentHistorySize, 2);
	TestEqual(TEXT("Unassigned boss keeps old health"), OtherBoss->Attributes->GetHealth(), 1000.0f);
	TestEqual(TEXT("DT row initializes weak armor"), Boss->Armor->GetArmor(EBossArmorType::Weak), 3);
	TestEqual(TEXT("DT row initializes special armor"), Boss->Armor->GetArmor(EBossArmorType::Special), 1);
	TestEqual(TEXT("DT row initializes armor reduction"), Boss->Armor->GetDamageReduction(), 0.4f);
	TestEqual(TEXT("Unassigned boss has no armor reduction"), OtherBoss->Armor->GetDamageReduction(), 0.0f);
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
