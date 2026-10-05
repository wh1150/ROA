#include "SNKMUITextMigration.h"

#include "NKMUITextMigration.h"
#include "NKMLocalizationSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/MessageDialog.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SWindow.h"

class SNKMUITextMigration : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SNKMUITextMigration) {} SLATE_END_ARGS()
	void Construct(const FArguments& Args)
	{
		const auto* Settings = GetDefault<UNKMLocalizationSettings>();
		AssetRoot = TEXT("/Game/Ter/UI");
		TableId = Settings->TableIdPrefix.IsEmpty() ? TEXT("UIWidgets") : Settings->TableIdPrefix + TEXT(".UIWidgets");
		TableAssetPath = Settings->MakeConventionalTablePackagePath(FName(*TableId));
		TSharedRef<SVerticalBox> Fields = SNew(SVerticalBox);
		auto AddField = [&](const FString& Label, FString& Value)
		{
			FString* Storage = &Value;
			Fields->AddSlot().AutoHeight().Padding(4)[SNew(STextBlock).Text(FText::FromString(Label))];
			Fields->AddSlot().AutoHeight().Padding(4)[SNew(SEditableTextBox).Text(FText::FromString(Value))
				.OnTextChanged_Lambda([this, Storage](const FText& Text) { *Storage = Text.ToString(); bScanned = false; })];
		};
		AddField(TEXT("Widget Blueprint folder (/Game/..., includes subfolders)"), AssetRoot);
		AddField(TEXT("Table ID (configured prefix; changes require matching asset path)"), TableId);
		AddField(TEXT("String Table asset (/Game/...; naming convention or configured alias required)"), TableAssetPath);
		Fields->AddSlot().AutoHeight().Padding(4)[SNew(STextBlock)
			.Text(FText::FromString(TEXT("Save/compile widgets first. Only authored WidgetTree FText and user-declared FText defaults are migrated. MVVM Blueprints, bindings, graph literals, nested containers and runtime-created text are not rewritten. Existing table references are skipped."))).AutoWrapText(true)];
		Fields->AddSlot().AutoHeight().Padding(4)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("Scan / Preview")))
				.OnClicked_Lambda([this]()
				{
					FString Error;
					bScanned = FNKMUITextMigration::Scan(AssetRoot, SourcePath, TableId, TableAssetPath, Plan, Error);
					Report = bScanned ? Plan.Summary : Error;
					return FReply::Handled();
				})]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[SNew(SButton).Text(FText::FromString(TEXT("Apply Migration")))
				.IsEnabled_Lambda([this]() { return bScanned; })
				.OnClicked_Lambda([this]()
				{
					if (FMessageDialog::Open(EAppMsgType::YesNo, FText::FromString(FString::Printf(
						TEXT("Migrate %d UI text properties/defaults to a standalone String Table and save the Widget Blueprints? No source JSON is created. Translations and assets will be backed up first."), Plan.Entries.Num()))) != EAppReturnType::Yes)
					{ return FReply::Handled(); }
					FString Backup, Error;
					const bool bSucceeded = FNKMUITextMigration::Apply(Plan, Backup, Error);
					Report = bSucceeded ? TEXT("Migration completed. Run Build All Localization to rebuild PO/LocRes.\nBackups: ") + Backup : Error;
					bScanned = false;
					return FReply::Handled();
				})]];
		Fields->AddSlot().FillHeight(1).Padding(4)[SNew(SScrollBox)
			+ SScrollBox::Slot()[SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(Report); }).AutoWrapText(true)]];
		ChildSlot[Fields];
	}

private:
	FString AssetRoot, SourcePath, TableId, TableAssetPath, Report;
	FNKMUITextMigrationPlan Plan;
	bool bScanned = false;
};

void OpenNKMUITextMigration()
{
	FSlateApplication::Get().AddWindow(SNew(SWindow).Title(FText::FromString(TEXT("UI Text Migration")))
		.ClientSize(FVector2D(900, 700))[SNew(SNKMUITextMigration)]);
}
