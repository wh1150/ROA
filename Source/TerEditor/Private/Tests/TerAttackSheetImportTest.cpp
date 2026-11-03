#if WITH_DEV_AUTOMATION_TESTS

#include "../../Player/Combat/Data/TerAttackChargeTable.h"
#include "../../Player/Combat/Data/TerAttackFollowUpTable.h"
#include "../../Player/Combat/Data/TerAttackMotionTable.h"
#include "../../Player/Combat/Data/TerChargeMotionTable.h"
#include "Animation/AnimMontage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/DataTable.h"
#include "Misc/AutomationTest.h"
#include "Player/Combat/Data/TerAttackChargeData.h"
#include "Player/Combat/Data/TerAttackChargeTableRow.h"
#include "Player/Combat/Data/TerAttackFollowUpData.h"
#include "Player/Combat/Data/TerAttackFollowUpTableRow.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Combat/Data/TerAttackMotionTableRow.h"
#include "Player/Combat/Data/TerChargeMotionData.h"
#include "Player/Combat/Data/TerChargeMotionTableRow.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerAttackSheetImportTest,
	"Ter.Combat.AttackSheets.ImportAndReimport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerAttackSheetImportTest::RunTest(const FString& Parameters)
{
	const FString Folder = TEXT("/Game/__TerAttackSheetTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	UDataTable* Table = NewObject<UDataTable>();
	Table->RowStruct = FTerAttackMotionTableRow::StaticStruct();
	UTerAttackMotionTable* Root = NewObject<UTerAttackMotionTable>();
	FindFProperty<FObjectPropertyBase>(Root->GetClass(), TEXT("TargetTable"))->SetObjectPropertyValue_InContainer(Root, Table);
	FindFProperty<FStructProperty>(Root->GetClass(), TEXT("DataAssetDirectory"))->ContainerPtrToValuePtr<FDirectoryPath>(Root)->Path = Folder + TEXT("/Attacks");
	const FString RootJson = TEXT(R"({"headers":["RowName","DisplayName","Description","DamageMultiplier","PoiseMultiplier","PoiseDamageMultiplier","AttackTag","Montage","AttackType","ActionSocketName","BurstType","ReactionStage"],"rows":[["Charge","Charge","","1","1","1","Ter.Item.Equipment.GreatSword.Burst","","Burst","Hand","Charge","Light"],["Follow","Follow","","1","1","1","Ter.Item.Equipment.Katana.Burst","","Burst","Hand","FollowUp","Middle"],["A","A","","1","1","1","Ter.Item.Equipment.Katana.Burst","","Burst","Hand","","Heavy"],["B","B","","1","1","1","Ter.Item.Equipment.Katana.Burst","","Burst","Hand","Normal","None"]]})");
	FString Error;
	if (!TestTrue(TEXT("Root accepts shared classification tags without AttackIndex or ChargeDuration"), Root->Parse(RootJson, Error)))
	{
		AddError(Error);
		return false;
	}
	UTerAttackMotionData* ChargeAttack = Table->FindRow<FTerAttackMotionTableRow>(TEXT("Charge"), TEXT("Test"))->DataAsset;
	UTerAttackMotionData* FollowAttack = Table->FindRow<FTerAttackMotionTableRow>(TEXT("Follow"), TEXT("Test"))->DataAsset;
	UTerAttackMotionData* First = Table->FindRow<FTerAttackMotionTableRow>(TEXT("A"), TEXT("Test"))->DataAsset;
	UTerAttackMotionData* Second = Table->FindRow<FTerAttackMotionTableRow>(TEXT("B"), TEXT("Test"))->DataAsset;
	TestTrue(TEXT("Blank mode defaults to Normal"), First->BurstType == ETerBurstType::Normal);
	TestTrue(TEXT("Light reaction imported"), ChargeAttack->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_Light);
	TestTrue(TEXT("Middle maps to Medium"), FollowAttack->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_Medium);
	TestTrue(TEXT("Legacy Heavy maps to Falldown"), First->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_Falldown);
	TestTrue(TEXT("Explicit None is preserved"), Second->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_None);
	TestFalse(TEXT("Unknown reaction rejects the import"), Root->Parse(RootJson.Replace(TEXT("Heavy"), TEXT("InvalidStage")), Error));
	TestTrue(TEXT("Invalid reaction preserves previous data"), First->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_Falldown);
	First->DamageSettings.ReactionStage = TerCombatGameplayTags::Reaction_None;

	UTerAttackFollowUpTable* Follow = NewObject<UTerAttackFollowUpTable>();
	Follow->TargetTable = NewObject<UDataTable>();
	Follow->TargetTable->RowStruct = FTerAttackFollowUpTableRow::StaticStruct();
	Follow->AttackTable = Table;
	Follow->DataAssetDirectory.Path = Folder + TEXT("/FollowUps");
	const FString FollowJson = TEXT(R"({"headers":["RowName","FollowUpList"],"rows":[["Follow","B, A, B"]]})");
	if (!TestTrue(TEXT("Follow-up resolves comma-separated IDs"), Follow->Parse(FollowJson, Error)))
	{
		AddError(Error);
		return false;
	}
	const TArray<TObjectPtr<UTerAttackMotionData>>& List = FollowAttack->FollowUpData->FollowUpList;
	if (TestEqual(TEXT("Follow-up preserves repeated entries"), List.Num(), 3))
	{
		TestTrue(TEXT("Follow-up preserves order and trims spaces"), List[0] == Second && List[1] == First && List[2] == Second);
	}
	UTerAttackFollowUpData* Settings = FollowAttack->FollowUpData;
	TestTrue(TEXT("Follow-up table exposes its DA"),
		Follow->TargetTable->FindRow<FTerAttackFollowUpTableRow>(TEXT("Follow"), TEXT("Test"))->DataAsset == Settings);
	TestFalse(TEXT("Missing follow-up rejects the import"), Follow->Parse(
		TEXT(R"({"headers":["RowName","FollowUpList"],"rows":[["Follow","Missing"]]})"), Error));
	TestTrue(TEXT("Rejected import preserves settings"), FollowAttack->FollowUpData == Settings && Settings->FollowUpList.Num() == 3);
	TestEqual(TEXT("Rejected import preserves output table"), Follow->TargetTable->GetRowNames().Num(), 1);

	UTerAttackChargeTable* Charge = NewObject<UTerAttackChargeTable>();
	Charge->TargetTable = NewObject<UDataTable>();
	Charge->TargetTable->RowStruct = FTerAttackChargeTableRow::StaticStruct();
	Charge->AttackTable = Table;
	Charge->DataAssetDirectory.Path = Folder + TEXT("/Charges");
	Charge->ChargeMotionDirectory.Path = Folder + TEXT("/ChargeMotions");
	const FString ChargeJson = TEXT(R"({"headers":["RowName","ChargeDuration","ChargeMotion","ChargeAttack"],"rows":[["Charge","1.5","Hold","A"]]})");
	TestFalse(TEXT("Charge requires the motion sheet first"), Charge->Parse(ChargeJson, Error));
	TestNull(TEXT("Failed charge import leaves root unlinked"), ChargeAttack->ChargeData.Get());

	UTerChargeMotionTable* Motion = NewObject<UTerChargeMotionTable>();
	Motion->TargetTable = NewObject<UDataTable>();
	Motion->TargetTable->RowStruct = FTerChargeMotionTableRow::StaticStruct();
	Motion->DataAssetDirectory.Path = Charge->ChargeMotionDirectory.Path;
	Motion->MontageDirectory.Path = Folder + TEXT("/Montages");
	NewObject<UAnimMontage>(CreatePackage(*(Motion->MontageDirectory.Path + TEXT("/Start"))), TEXT("Start"), RF_Public | RF_Standalone);
	NewObject<UAnimMontage>(CreatePackage(*(Motion->MontageDirectory.Path + TEXT("/Loop"))), TEXT("Loop"), RF_Public | RF_Standalone);
	if (!TestTrue(TEXT("Charge motions import independently"), Motion->Parse(
		TEXT(R"({"headers":["RowName","SocketName","StartMotion","LoopMotion"],"rows":[["Hold","ChargeHand","Start","Loop"]]})"), Error)) ||
		!TestTrue(TEXT("Charge links existing root and motion assets"), Charge->Parse(ChargeJson, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Charge duration comes from its sheet"), ChargeAttack->ChargeData->ChargeDuration, 1.5f);
	TestTrue(TEXT("Charged attack resolves through the root table"), ChargeAttack->ChargeData->ChargeAttack == First);
	TestEqual(TEXT("Charge socket comes from its motion sheet"), ChargeAttack->ChargeData->ChargeMotion->SocketName, FName(TEXT("ChargeHand")));
	UTerAttackChargeData* ChargeSettings = ChargeAttack->ChargeData;
	TestTrue(TEXT("Charge table exposes its DA"),
		Charge->TargetTable->FindRow<FTerAttackChargeTableRow>(TEXT("Charge"), TEXT("Test"))->DataAsset == ChargeSettings);
	TestTrue(TEXT("Charge motion table exposes its DA"),
		Motion->TargetTable->FindRow<FTerChargeMotionTableRow>(TEXT("Hold"), TEXT("Test"))->DataAsset == ChargeSettings->ChargeMotion);
	if (!TestTrue(TEXT("Root can be reimported after dependent sheets"), Root->Parse(RootJson, Error)))
	{
		AddError(Error);
		return false;
	}
	TestTrue(TEXT("Root reimport preserves same-mode links"), ChargeAttack->ChargeData == ChargeSettings && FollowAttack->FollowUpData == Settings);
	TestTrue(TEXT("Root reimport updates ReactionStage from the sheet"), First->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_Falldown);
	TestTrue(TEXT("Empty follow-up sheet imports"), Follow->Parse(TEXT(R"({"headers":["RowName","FollowUpList"],"rows":[]})"), Error));
	TestNull(TEXT("Removed follow-up rows clear links"), FollowAttack->FollowUpData.Get());
	TestTrue(TEXT("Removed follow-up rows leave the table"), Follow->TargetTable->GetRowNames().IsEmpty());
	TestTrue(TEXT("Empty charge sheet imports"), Charge->Parse(TEXT(R"({"headers":["RowName","ChargeDuration","ChargeMotion","ChargeAttack"],"rows":[]})"), Error));
	TestNull(TEXT("Removed charge rows clear links"), ChargeAttack->ChargeData.Get());
	TestTrue(TEXT("Removed charge rows leave the table"), Charge->TargetTable->GetRowNames().IsEmpty());
	TestTrue(TEXT("Large reaction imports"), Root->Parse(RootJson.Replace(TEXT("Heavy"), TEXT("Large")), Error));
	TestTrue(TEXT("Large stays separate from Falldown"), First->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_Large);
	TestTrue(TEXT("Falldown reaction imports"), Root->Parse(RootJson.Replace(TEXT("Heavy"), TEXT("Falldown")), Error));
	TestTrue(TEXT("Falldown is preserved"), First->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_Falldown);
	TestTrue(TEXT("Guard knockback variant imports"), Root->Parse(RootJson.Replace(TEXT("Heavy"), TEXT("Falldown.GuardKnockback")), Error));
	TestTrue(TEXT("Guard knockback stays distinct"), First->DamageSettings.ReactionStage == TerCombatGameplayTags::Reaction_Falldown_GuardKnockback);
	return true;
}

#endif
