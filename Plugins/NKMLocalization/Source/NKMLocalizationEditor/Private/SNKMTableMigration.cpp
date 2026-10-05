#include "SNKMTextAuthoring.h"
#include "NKMTableMigration.h"
#include "Framework/Application/SlateApplication.h"
#include "Internationalization/StringTable.h"
#include "Misc/MessageDialog.h"
#include "PropertyCustomizationHelpers.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SWindow.h"

class SNKMTableMigration : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SNKMTableMigration) {} SLATE_END_ARGS()
	void Construct(const FArguments& Args)
	{
		for (const FString ModeLabel : {TEXT("Standalone → JSON-owned"), TEXT("JSON-owned → standalone"), TEXT("Binding key migration")}) { Modes.Add(MakeShared<FString>(ModeLabel)); }
		for (const auto& Profile : GetDefault<UNKMLocalizationSettings>()->TextBindingProfiles) { Profiles.Add(MakeShared<FString>(Profile.ProfileName.ToString())); }
		auto Panel = SNew(SVerticalBox);
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(STextBlock).Text(FText::FromString(TEXT("Preview first. Existing table paths and legacy keys stay intact. Save/check out affected files; Build All rebuilds PO/LocRes after applying. JSON ownership changes do not reconfigure external generators."))).AutoWrapText(true)];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(SComboBox<TSharedPtr<FString>>).OptionsSource(&Modes)
			.OnGenerateWidget_Lambda([](auto Item) { return SNew(STextBlock).Text(FText::FromString(*Item)); })
			.OnSelectionChanged_Lambda([this](auto Item, ESelectInfo::Type) { Mode = Modes.IndexOfByKey(Item); Plan.bReady = false; })
			[SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(*Modes[FMath::Max(0, Mode)]); })]];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(STextBlock).Text(FText::FromString(TEXT("Existing String Table (ownership modes)")))];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(SObjectPropertyEntryBox).AllowedClass(UStringTable::StaticClass())
			.ObjectPath_Lambda([this]() { return Table.ToString(); }).OnObjectChanged_Lambda([this](const FAssetData& Data) { Table = Data.GetSoftObjectPath(); Plan.bReady = false; })];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(STextBlock).Text(FText::FromString(TEXT("New source JSON, relative to Authoring Source Root (adoption only)")))];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(SEditableTextBox).Text(FText::FromString(Source))
			.OnTextChanged_Lambda([this](const FText& T) { Source = T.ToString().TrimStartAndEnd(); Plan.bReady = false; })];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(STextBlock).Text(FText::FromString(TEXT("Binding Profile (key migration only)")))];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(SComboBox<TSharedPtr<FString>>).OptionsSource(&Profiles)
			.OnGenerateWidget_Lambda([](auto Item) { return SNew(STextBlock).Text(FText::FromString(*Item)); })
			.OnSelectionChanged_Lambda([this](auto Item, ESelectInfo::Type)
			{
				ProfileName = Item ? FName(**Item) : NAME_None; Plan.bReady = false;
				if (const auto* P = GetDefault<UNKMLocalizationSettings>()->FindTextBindingProfile(ProfileName)) { Pattern = P->KeyPattern; bEncode = P->bEncodeRecordIds; }
			})[SNew(STextBlock).Text_Lambda([this]() { return FText::FromName(ProfileName); })]];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(STextBlock).Text(FText::FromString(TEXT("New key pattern (must include {Id} and {Field})")))];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(SEditableTextBox).Text_Lambda([this]() { return FText::FromString(Pattern); })
			.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { Pattern = T.ToString().TrimStartAndEnd(); Plan.bReady = false; })];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(SCheckBox).IsChecked_Lambda([this]() { return bEncode ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bEncode = State == ECheckBoxState::Checked; Plan.bReady = false; })
			[SNew(STextBlock).Text(FText::FromString(TEXT("Encode IDs as safe ASCII segments (R_/H_)")))]];
		Panel->AddSlot().AutoHeight().Padding(6)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("Preview"))).OnClicked_Lambda([this]()
			{
				FNKMLocalizationResult R;
				const bool bOk = Mode == 2 ? FNKMTableMigration::PlanKeys(ProfileName, Pattern, bEncode, Plan, R)
					: FNKMTableMigration::PlanOwnership(Table.GetLongPackageName(), Mode == 0, Source, Plan, R);
				Report.Reset(); for (const auto& D : R.Diagnostics) { Report += D.ToString() + TEXT("\n"); }
				if (bOk) { Report = Plan.Summary + Report; } else { Plan.bReady = false; }
				return FReply::Handled();
			})]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[SNew(SButton).Text(FText::FromString(TEXT("Apply Migration"))).IsEnabled_Lambda([this]() { return Plan.bReady; })
				.OnClicked_Lambda([this]()
				{
					if (FMessageDialog::Open(EAppMsgType::YesNo, FText::FromString(Plan.Summary + TEXT("\nApply and save these files? Originals will be backed up."))) != EAppReturnType::Yes) { return FReply::Handled(); }
					FNKMLocalizationResult R; FString Backup;
					const bool bOk = FNKMTableMigration::Apply(Plan, Backup, R);
					Plan.bReady = false; Report = bOk ? TEXT("Migration completed. Refresh Overview and run Build All Localization.\nBackups: ") + Backup : FString();
					for (const auto& D : R.Diagnostics) { Report += D.ToString() + TEXT("\n"); } return FReply::Handled();
				})]];
		Panel->AddSlot().FillHeight(1).Padding(6)[SNew(SScrollBox) + SScrollBox::Slot()[SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(Report); }).AutoWrapText(true)]];
		ChildSlot[Panel];
	}
private:
	TArray<TSharedPtr<FString>> Modes, Profiles;
	FSoftObjectPath Table;
	FName ProfileName;
	FString Source = TEXT("MigratedTable.json"), Pattern = TEXT("{Id}.{Field}"), Report;
	int32 Mode = 0;
	bool bEncode = true;
	FNKMTableMigrationPlan Plan;
};

void OpenNKMTableMigration()
{
	FSlateApplication::Get().AddWindow(SNew(SWindow).Title(FText::FromString(TEXT("String Table Ownership / Binding Key Migration")))
		.ClientSize(FVector2D(900, 760))[SNew(SNKMTableMigration)]);
}
