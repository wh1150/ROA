#if WITH_DEV_AUTOMATION_TESTS

#include "TerBossBalanceDataParser.h"
#include "Boss/Data/TerBossBalanceData.h"
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "Boss/TerBossArmorComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossArmorBalanceParserTest, "Ter.Boss.ArmorSheetImport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossArmorBalanceParserTest::RunTest(const FString& Parameters)
{
	UPackage* Package = CreatePackage(TEXT("/Temp/BossArmorSheetImportTest"));
	UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(ACrunchBossCharacter::StaticClass(), Package,
		MakeUniqueObjectName(Package, UBlueprint::StaticClass(), TEXT("ArmorBoss")), BPTYPE_Normal,
		UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	TStrongObjectPtr<UBlueprint> BlueprintGuard(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	UBossArmorComponent* Armor = Blueprint->GeneratedClass->GetDefaultObject<ABossBaseCharacter>()->Armor;
	FBossArmorEntryDefinition Arm;
	Arm.EntryId = TEXT("Left_Arm");
	Arm.DisplayName = FText::FromString(TEXT("Left arm"));
	Arm.MaxArmor = 10.0f;
	Arm.HurtBoxes.Add(TEXT("Hurtbox_UpperArm_L"));
	Armor->ArmorEntries.Add(Arm);
	FBossArmorEntryDefinition Leg;
	Leg.EntryId = TEXT("Left_Leg");
	Leg.MaxArmor = 20.0f;
	Armor->ArmorEntries.Add(Leg);
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ABossBaseCharacter* FollowerBoss = World->SpawnActor<ABossBaseCharacter>(Blueprint->GeneratedClass);
	ABossBaseCharacter* OverrideBoss = World->SpawnActor<ABossBaseCharacter>(Blueprint->GeneratedClass);
	if (!TestNotNull(TEXT("Follower spawned"), FollowerBoss) || !TestNotNull(TEXT("Override spawned"), OverrideBoss)) { return false; }
	UBossArmorComponent* Follower = FollowerBoss->Armor;
	UBossArmorComponent* Override = OverrideBoss->Armor;
	Override->ArmorEntries[0].MaxArmor = 777.0f;
	Override->ArmorEntries[0].HurtBoxes = {TEXT("CustomHurtbox")};
	Override->ArmorEntries[1].MaxArmor = 888.0f;
	Override->ArmorEntries.Swap(0, 1);
	UDataTable* Table = NewObject<UDataTable>(Package, NAME_None, RF_Transactional);
	Table->RowStruct = FBossArmorBalanceTableRow::StaticStruct();
	UBossArmorBalanceDataParser* Parser = NewObject<UBossArmorBalanceDataParser>();
	TStrongObjectPtr<UBossArmorBalanceDataParser> ParserGuard(Parser);
	Parser->TargetTable = Table;
	Parser->TargetBosses.Add(TEXT("Crunch"), Blueprint->GeneratedClass.Get());
	const FString Header = TEXT("{\"headers\":[\"RowName\",\"BossID\",\"EntryId\",\"MaxArmor\",\"MaxDamageReduction\",\"DestroyedDamageMultiplier\"],\"rows\":[");
	const FString Row = TEXT("[\"Crunch_Left_Arm\",\"Crunch\",\"Left_Arm\",\"300\",\"0.8\",\"1.2\"]");
	FString Result;
	TestTrue(TEXT("Imports DT and existing armor entry"), Parser->Parse(Header + Row + TEXT("]}"), Result));
	TestEqual(TEXT("Max armor updated"), Armor->ArmorEntries[0].MaxArmor, 300.0f);
	TestEqual(TEXT("Reduction updated"), Armor->ArmorEntries[0].MaxDamageReduction, 0.8f);
	TestEqual(TEXT("Destroyed multiplier updated"), Armor->ArmorEntries[0].DestroyedDamageMultiplier, 1.2f);
	TestEqual(TEXT("Hurtbox link preserved"), Armor->ArmorEntries[0].HurtBoxes[0], FName(TEXT("Hurtbox_UpperArm_L")));
	TestEqual(TEXT("Display label preserved"), Armor->ArmorEntries[0].DisplayName.ToString(), FString(TEXT("Left arm")));
	TestEqual(TEXT("Unlisted entry preserved"), Armor->ArmorEntries[1].MaxArmor, 20.0f);
	TestEqual(TEXT("Existing instance follows max armor"), Follower->ArmorEntries[0].MaxArmor, 300.0f);
	TestEqual(TEXT("Existing instance follows reduction"), Follower->ArmorEntries[0].MaxDamageReduction, 0.8f);
	TestEqual(TEXT("Existing instance follows destroyed multiplier"), Follower->ArmorEntries[0].DestroyedDamageMultiplier, 1.2f);
	TestEqual(TEXT("Unlisted instance entry preserved"), Follower->ArmorEntries[1].MaxArmor, 20.0f);
	TestEqual(TEXT("Instance numeric override preserved"), Override->ArmorEntries[1].MaxArmor, 777.0f);
	TestEqual(TEXT("Reordered instance follows entry ID"), Override->ArmorEntries[1].MaxDamageReduction, 0.8f);
	TestEqual(TEXT("Instance hurtbox override preserved"), Override->ArmorEntries[1].HurtBoxes[0], FName(TEXT("CustomHurtbox")));
	TestEqual(TEXT("Unlisted instance override preserved"), Override->ArmorEntries[0].MaxArmor, 888.0f);
	const FBossArmorBalanceTableRow* Imported = Table->FindRow<FBossArmorBalanceTableRow>(TEXT("Crunch_Left_Arm"), TEXT("Test"));
	if (!TestNotNull(TEXT("DT row added"), Imported)) { return false; }
	TestEqual(TEXT("DT has same armor"), Imported->MaxArmor, 300.0f);
	FString MissingEntry = Row;
	MissingEntry.ReplaceInline(TEXT("Crunch_Left_Arm"), TEXT("Crunch_Tail"));
	MissingEntry.ReplaceInline(TEXT("Left_Arm"), TEXT("Tail"));
	FString ChangedRow = Row;
	ChangedRow.ReplaceInline(TEXT("300"), TEXT("900"));
	TestFalse(TEXT("Unknown entry rejects whole import"), Parser->Parse(Header + ChangedRow + TEXT(",") + MissingEntry + TEXT("]}"), Result));
	TestEqual(TEXT("Failed import preserves DT"), Table->GetRowNames().Num(), 1);
	TestEqual(TEXT("Later invalid entry preserves earlier BP values"), Armor->ArmorEntries[0].MaxArmor, 300.0f);
	TestEqual(TEXT("Later invalid entry preserves earlier DT values"), Imported->MaxArmor, 300.0f);
	FString Duplicate = Row;
	Duplicate.ReplaceInline(TEXT("Crunch_Left_Arm"), TEXT("AnotherRow"));
	TestFalse(TEXT("Duplicate boss/entry pair rejected"), Parser->Parse(Header + Row + TEXT(",") + Duplicate + TEXT("]}"), Result));
	FString BadValue = Row;
	BadValue.ReplaceInline(TEXT("0.8"), TEXT("80"));
	AddExpectedError(TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Percent instead of ratio rejected"), Parser->Parse(Header + BadValue + TEXT("]}"), Result));
	TestEqual(TEXT("Invalid import preserves armor"), Armor->ArmorEntries[0].MaxDamageReduction, 0.8f);
	FString UnknownBoss = Row;
	UnknownBoss.ReplaceInline(TEXT("\"Crunch\""), TEXT("\"OtherBoss\""));
	TestFalse(TEXT("Unmapped boss rejected"), Parser->Parse(Header + UnknownBoss + TEXT("]}"), Result));
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	Armor = Blueprint->GeneratedClass->GetDefaultObject<ABossBaseCharacter>()->Armor;
	if (!TestEqual(TEXT("Entries survive blueprint compile"), Armor->ArmorEntries.Num(), 2)) { return false; }
	TestEqual(TEXT("Imported armor survives blueprint compile"), Armor->ArmorEntries[0].MaxArmor, 300.0f);
	return true;
}

#endif
