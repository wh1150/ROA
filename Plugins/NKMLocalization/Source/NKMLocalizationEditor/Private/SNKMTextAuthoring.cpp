#include "SNKMTextAuthoring.h"

#include "NKMTextAuthoring.h"
#include "NKMLocalizationValidator.h"
#include "NKMLocalizationPathConfigurator.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/DataTable.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"
#include "PropertyCustomizationHelpers.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SWindow.h"

namespace
{
	FString TextAuthoringDiagnostics(const FNKMLocalizationResult& Result)
	{
		FString Text;
		for (const auto& D : Result.Diagnostics) { Text += D.ToString() + TEXT("\n"); }
		return Text;
	}

	void OpenProfileWizard(TFunction<void()> OnCreated)
	{
		struct FInput
		{
			FString Name, Fields = TEXT("DisplayName,Description?,HelpText?");
			FSoftObjectPath Table;
			FName IdProperty;
			TArray<TSharedPtr<FString>> IdFields;
			TWeakPtr<SComboBox<TSharedPtr<FString>>> IdCombo;
		};
		auto Input = MakeShared<FInput>();
		TSharedPtr<SComboBox<TSharedPtr<FString>>> IdCombo;
		Input->IdFields.Add(MakeShared<FString>(TEXT("RowName (default)")));
		auto Report = MakeShared<FString>();
		auto Window = SNew(SWindow).Title(FText::FromString(TEXT("New Binding Profile"))).ClientSize(FVector2D(650, 480));
		TWeakPtr<SWindow> WeakWindow = Window;
		Window->SetContent(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(STextBlock).Text(FText::FromString(TEXT("1. Profile name (e.g. Items). JSON path, table alias and safe ID keys are derived automatically."))).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(SEditableTextBox).OnTextChanged_Lambda([Input](const FText& T) { Input->Name = T.ToString().TrimStartAndEnd(); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(STextBlock).Text(FText::FromString(TEXT("2. Saved DataTable (GoogleSheetLoader output) and stable ID field.")))]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(SObjectPropertyEntryBox).AllowedClass(UDataTable::StaticClass())
				.ObjectPath_Lambda([Input]() { return Input->Table.ToString(); })
				.OnObjectChanged_Lambda([Input](const FAssetData& Data)
				{
					Input->Table = Data.GetSoftObjectPath();
					Input->IdProperty = NAME_None;
					Input->IdFields.SetNum(1);
					if (auto* Table = Cast<UDataTable>(Data.GetAsset()); Table && Table->GetRowStruct())
					{
						for (TFieldIterator<FProperty> It(Table->GetRowStruct()); It; ++It)
						{
							const auto* Numeric = CastField<FNumericProperty>(*It);
							if (CastField<FNameProperty>(*It) || CastField<FStrProperty>(*It) || (Numeric && Numeric->IsInteger()))
							{ Input->IdFields.Add(MakeShared<FString>(It->GetName())); }
						}
					}
					if (auto Combo = Input->IdCombo.Pin()) { Combo->ClearSelection(); Combo->RefreshOptions(); }
				})]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SAssignNew(IdCombo, SComboBox<TSharedPtr<FString>>).OptionsSource(&Input->IdFields)
				.OnGenerateWidget_Lambda([](auto Item) { return SNew(STextBlock).Text(FText::FromString(*Item)); })
				.OnSelectionChanged_Lambda([Input](auto Item, ESelectInfo::Type)
				{ Input->IdProperty = Item && Item != Input->IdFields[0] ? FName(**Item) : NAME_None; })
				[SNew(STextBlock).Text_Lambda([Input]() { return FText::FromString(Input->IdProperty.IsNone() ? TEXT("RowName (default)") : Input->IdProperty.ToString()); })]]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(STextBlock).Text(FText::FromString(TEXT("3. Field names, comma-separated. Add ? for optional fields (e.g. Description?).")))]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(SEditableTextBox).Text(FText::FromString(Input->Fields))
				.OnTextChanged_Lambda([Input](const FText& T) { Input->Fields = T.ToString(); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(STextBlock).Text_Lambda([Input]()
			{
				const auto* S = GetDefault<UNKMLocalizationSettings>();
				const FString Alias = S->TableIdPrefix.IsEmpty() ? Input->Name : S->TableIdPrefix + TEXT(".") + Input->Name;
				return FText::FromString(TEXT("4. Output: ") + (S->GetNormalizedAuthoringSourceRoot() / (Input->Name + TEXT(".json")))
					+ TEXT("\nTable: ") + S->MakeConventionalTablePackagePath(FName(*Alias)) + TEXT("\nKey example: ") + Input->Name + TEXT(".R_1001.DisplayName"));
			}).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(SButton).Text(FText::FromString(TEXT("Create Profile")))
				.OnClicked_Lambda([Input, Report, WeakWindow, OnCreated]()
				{
					auto* Settings = GetMutableDefault<UNKMLocalizationSettings>();
					if (!FNKMLocalizationValidator::IsValidTextKey(Input->Name) || Input->Name.Contains(TEXT("."))
						|| Input->Table.IsNull() || Settings->FindTextBindingProfile(FName(*Input->Name)))
					{ *Report = TEXT("Use a unique ASCII identifier and choose a saved DataTable."); return FReply::Handled(); }
					FNKMTextBindingProfile Profile;
					Profile.ProfileName = *Input->Name;
					Profile.TableId = *(Settings->TableIdPrefix.IsEmpty() ? Input->Name : Settings->TableIdPrefix + TEXT(".") + Input->Name);
					Profile.KeyPattern = Input->Name + TEXT(".{Id}.{Field}");
					Profile.bEncodeRecordIds = true;
					Profile.AuthoringSourceFile = Input->Name + TEXT(".json");
					Profile.bAllowUnpublishedSource = true;
					Profile.RecordDataTable = Input->Table;
					Profile.RecordIdProperty = Input->IdProperty;
					if (FPackageName::DoesPackageExist(Settings->MakeConventionalTablePackagePath(Profile.TableId))
						|| Settings->TextBindingProfiles.ContainsByPredicate([&](const auto& Existing)
						{ return Existing.TableId == Profile.TableId || FPaths::IsSamePath(Existing.AuthoringSourceFile, Profile.AuthoringSourceFile); })
						|| FPaths::FileExists(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedAuthoringSourceRoot() / Profile.AuthoringSourceFile)))
					{ *Report = TEXT("Output JSON/table is already in use. Choose another profile name."); return FReply::Handled(); }
					TArray<FString> Fields;
					Input->Fields.ParseIntoArray(Fields, TEXT(","), true);
					TSet<FName> Names;
					for (FString Name : Fields)
					{
						Name.TrimStartAndEndInline();
						FNKMTextBindingField Field;
						Field.bRequired = !Name.EndsWith(TEXT("?"));
						if (!Field.bRequired) { Name.LeftChopInline(1); }
						if (!FNKMLocalizationValidator::IsValidTextKey(Name) || Names.Contains(FName(*Name)))
						{ *Report = TEXT("Fields must be unique ASCII identifiers."); return FReply::Handled(); }
						Field.FieldName = *Name;
						Field.DisplayLabel = FText::FromString(Name);
						Names.Add(Field.FieldName);
						Profile.Fields.Add(Field);
					}
					if (Profile.Fields.IsEmpty()) { *Report = TEXT("Add at least one field."); return FReply::Handled(); }
					FNKMLocalizationResult Result;
					auto Provider = FNKMLocalizationRecordProviderFactory::Create(Profile, {}, Result);
					TArray<FNKMLocalizationRecord> Records;
					if (!Provider || !Provider->EnumerateRecords(Records, Result)) { *Report = TextAuthoringDiagnostics(Result); return FReply::Handled(); }
					Settings->TextBindingProfiles.Add(Profile);
					if (!FNKMLocalizationPathConfigurator::ValidateSettings(*Settings, Result))
					{ Settings->TextBindingProfiles.Pop(); *Report = TextAuthoringDiagnostics(Result); return FReply::Handled(); }
					if (!Settings->TryUpdateDefaultConfigFile())
					{ Settings->TextBindingProfiles.Pop(); *Report = TEXT("Could not save profile configuration; no JSON was created."); return FReply::Handled(); }
					OnCreated();
					if (auto W = WeakWindow.Pin()) { W->RequestDestroyWindow(); }
					return FReply::Handled();
				})]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[SNew(STextBlock).Text_Lambda([Report]() { return FText::FromString(*Report); }).AutoWrapText(true)]);
		Input->IdCombo = IdCombo;
		FSlateApplication::Get().AddWindow(Window);
	}
}

class SNKMTextAuthoring : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SNKMTextAuthoring) {} SLATE_END_ARGS()
	void Construct(const FArguments& Args)
	{
		ReloadProfiles();
		for (const FString Value : {TEXT("All"), TEXT("New"), TEXT("Needs text"), TEXT("Complete"), TEXT("Orphans")}) { Filters.Add(MakeShared<FString>(Value)); }
		ChildSlot[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6)[SNew(STextBlock).Text(FText::FromString(TEXT("Data Text Authoring — ") + GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName))]
			+ SVerticalBox::Slot().AutoHeight().Padding(6)[SNew(SButton).Text(FText::FromString(TEXT("Ownership / Binding Key Migration...")))
				.OnClicked_Lambda([this]() { if (ConfirmDiscard()) { OpenNKMTableMigration(); } return FReply::Handled(); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(6)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[SAssignNew(ProfileCombo, SComboBox<TSharedPtr<FString>>).OptionsSource(&Profiles)
					.OnGenerateWidget_Lambda([](auto Item) { return SNew(STextBlock).Text(FText::FromString(*Item)); })
					.OnSelectionChanged_Lambda([this](auto Item, ESelectInfo::Type) { if (Item && ConfirmDiscard()) { OpenProfile(FName(**Item)); } })
					[SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(bOpened ? Session.Profile.ProfileName.ToString() : TEXT("Choose Binding Profile")); })]]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[SNew(SButton).Text(FText::FromString(TEXT("New Profile...")))
					.OnClicked_Lambda([this]() { OpenProfileWizard([WeakThis = TWeakPtr<SNKMTextAuthoring>(SharedThis(this))]() { if (auto Self = WeakThis.Pin()) { Self->ReloadProfiles(); Self->ProfileCombo->RefreshOptions(); } }); return FReply::Handled(); })]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("Refresh IDs"))).IsEnabled_Lambda([this]() { return bOpened; })
					.OnClicked_Lambda([this]() { FNKMLocalizationResult R; if (FNKMTextAuthoring::Reconcile(Session, R)) { RebuildRecords(); bDirty = true; } Report = TextAuthoringDiagnostics(R); return FReply::Handled(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[SNew(SButton).Text(FText::FromString(TEXT("Import Source Columns...")))
					.IsEnabled_Lambda([this]() { return bOpened && !Session.Profile.RecordDataTable.IsNull(); })
					.OnClicked_Lambda([this]() { OpenColumnImport(); return FReply::Handled(); })]]
			+ SVerticalBox::Slot().AutoHeight().Padding(6)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[SNew(SEditableTextBox).HintText(FText::FromString(TEXT("Search ID")))
					.OnTextChanged_Lambda([this](const FText& T) { Search = T.ToString(); RebuildRecords(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[SNew(SComboBox<TSharedPtr<FString>>).OptionsSource(&Filters)
					.OnGenerateWidget_Lambda([](auto Item) { return SNew(STextBlock).Text(FText::FromString(*Item)); })
					.OnSelectionChanged_Lambda([this](auto Item, ESelectInfo::Type) { if (Item) { Filter = *Item; RebuildRecords(); } })
					[SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(Filter); })]]]
			+ SVerticalBox::Slot().FillHeight(1).Padding(6)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(.3f)[SAssignNew(RecordList, SListView<TSharedPtr<FString>>).ListItemsSource(&VisibleRecords)
					.OnGenerateRow_Lambda([this](auto Item, const TSharedRef<STableViewBase>& Owner) { return SNew(STableRow<TSharedPtr<FString>>, Owner)[SNew(STextBlock).Text(FText::FromString(*Item + TEXT("  ") + RecordState(*Item)))]; })
					.OnSelectionChanged_Lambda([this](auto Item, ESelectInfo::Type) { SelectedId = Item ? FName(**Item) : NAME_None; BuildFields(); })]
				+ SHorizontalBox::Slot().FillWidth(.7f).Padding(10, 0)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(FieldsBox, SVerticalBox)]]]
			+ SVerticalBox::Slot().AutoHeight().Padding(6)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("Save Draft"))).IsEnabled_Lambda([this]() { return bOpened; })
					.OnClicked_Lambda([this]() { FNKMLocalizationResult R; const bool Ok = FNKMTextAuthoring::SaveDraft(Session, R); Report = Ok ? TEXT("Draft saved outside gather inputs: ") + FNKMTextAuthoring::DraftPath(Session) : TextAuthoringDiagnostics(R); if (Ok) { bDirty = false; } return FReply::Handled(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[SNew(SButton).Text(FText::FromString(TEXT("Restore Draft"))).IsEnabled_Lambda([this]() { return bOpened; })
					.OnClicked_Lambda([this]() { if (!ConfirmDiscard()) { return FReply::Handled(); } FNKMLocalizationResult R; if (FNKMTextAuthoring::RestoreDraft(Session, R)) { bDirty = true; RebuildRecords(); BuildFields(); } Report = TextAuthoringDiagnostics(R); return FReply::Handled(); })]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(FText::FromString(TEXT("Save JSON + Sync String Table"))).IsEnabled_Lambda([this]() { return bOpened && !Session.bRecoveryRequired; })
					.OnClicked_Lambda([this]()
					{
						if (FMessageDialog::Open(EAppMsgType::YesNo, FText::FromString(TEXT("Validate required fields, save the profile JSON and synchronize its String Table? Existing source is backed up; orphan entries are retained."))) != EAppReturnType::Yes) { return FReply::Handled(); }
						FNKMLocalizationResult R; FString Backup;
						if (FNKMTextAuthoring::Publish(Session, Backup, R)) { bDirty = false; Report = TEXT("Published. Run Build All Localization for PO/LocRes.\nBackup: ") + Backup; RebuildRecords(); BuildFields(); }
						else { Report = TextAuthoringDiagnostics(R); }
						return FReply::Handled();
					})]]
			+ SVerticalBox::Slot().AutoHeight().Padding(6)[SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(Report); }).AutoWrapText(true)]];
	}
	bool ConfirmDiscard()
	{
		if (!bDirty) { return true; }
		const auto Choice = FMessageDialog::Open(EAppMsgType::YesNoCancel, FText::FromString(TEXT("Save current edits as a draft? Yes = save, No = discard, Cancel = stay.")));
		if (Choice == EAppReturnType::Cancel) { return false; }
		if (Choice == EAppReturnType::Yes) { FNKMLocalizationResult R; if (!FNKMTextAuthoring::SaveDraft(Session, R)) { Report = TextAuthoringDiagnostics(R); return false; } }
		bDirty = false;
		return true;
	}

private:
	void OpenColumnImport()
	{
		auto* Table = Cast<UDataTable>(Session.Profile.RecordDataTable.TryLoad());
		if (!Table || !Table->GetRowStruct()) { Report = TEXT("Cannot load the profile DataTable."); return; }
		struct FInput
		{
			TArray<TSharedPtr<FString>> Options;
			TMap<FName, FName> Columns;
		};
		auto Input = MakeShared<FInput>();
		Input->Options.Add(MakeShared<FString>(TEXT("(skip)")));
		for (TFieldIterator<FProperty> It(Table->GetRowStruct()); It; ++It)
		{
			if (It->ArrayDim == 1 && (CastField<FStrProperty>(*It) || CastField<FTextProperty>(*It)))
			{ Input->Options.Add(MakeShared<FString>(It->GetName())); }
		}
		auto Panel = SNew(SVerticalBox);
		Panel->AddSlot().AutoHeight().Padding(8)[SNew(STextBlock).Text(FText::FromString(TEXT("Map localized fields to FString/FText columns. FText imports its native source, not its current translation. Nothing is published until Save JSON + Sync."))).AutoWrapText(true)];
		for (const auto& Field : Session.Profile.Fields)
		{
			const FName Name = Field.FieldName;
			if (Input->Options.ContainsByPredicate([&](const auto& Option) { return FName(**Option) == Name; })) { Input->Columns.Add(Name, Name); }
			Panel->AddSlot().AutoHeight().Padding(8)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(FText::FromName(Name))]
				+ SHorizontalBox::Slot().FillWidth(2)[SNew(SComboBox<TSharedPtr<FString>>).OptionsSource(&Input->Options)
					.OnGenerateWidget_Lambda([](auto Item) { return SNew(STextBlock).Text(FText::FromString(*Item)); })
					.OnSelectionChanged_Lambda([Input, Name](auto Item, ESelectInfo::Type)
					{ if (Item && Item != Input->Options[0]) { Input->Columns.Add(Name, FName(**Item)); } else { Input->Columns.Remove(Name); } })
					[SNew(STextBlock).Text_Lambda([Input, Name]() { const auto* Column = Input->Columns.Find(Name); return FText::FromString(Column ? Column->ToString() : TEXT("(skip)")); })]]];
		}
		auto Window = SNew(SWindow).Title(FText::FromString(TEXT("Import DataTable Source Columns"))).ClientSize(FVector2D(650, 460));
		TWeakPtr<SWindow> WeakWindow = Window;
		TWeakPtr<SNKMTextAuthoring> WeakThis = SharedThis(this);
		const FName ProfileName = Session.Profile.ProfileName;
		for (const bool bOverwrite : {false, true})
		{
			Panel->AddSlot().AutoHeight().Padding(8)[SNew(SButton).Text(FText::FromString(bOverwrite ? TEXT("Replace existing text... (empty cells never erase)") : TEXT("Fill empty text only...")))
				.OnClicked_Lambda([Input, WeakThis, WeakWindow, ProfileName, bOverwrite]()
				{
					auto Self = WeakThis.Pin();
					if (!Self || !Self->bOpened || Self->Session.Profile.ProfileName != ProfileName) { return FReply::Handled(); }
					FNKMTextAuthoringSession Candidate = Self->Session;
					FNKMLocalizationResult Result; int32 Changed = 0;
					if (!FNKMTextAuthoring::ImportSourceColumns(Candidate, Input->Columns, bOverwrite, Changed, Result))
					{ Self->Report = TextAuthoringDiagnostics(Result); return FReply::Handled(); }
					if (FMessageDialog::Open(EAppMsgType::YesNo, FText::FromString(FString::Printf(TEXT("%d text entries will change (%s). Apply to the editable document? Orphans are retained; no JSON/table is saved yet."), Changed, bOverwrite ? TEXT("replace") : TEXT("fill empty")))) != EAppReturnType::Yes) { return FReply::Handled(); }
					Self->Session = MoveTemp(Candidate); Self->bDirty = true;
					Self->Report = FString::Printf(TEXT("Imported %d text entries. Review, then Save Draft or Save JSON + Sync String Table."), Changed);
					Self->RebuildRecords(); Self->BuildFields();
					if (auto W = WeakWindow.Pin()) { W->RequestDestroyWindow(); }
					return FReply::Handled();
				})];
		}
		Window->SetContent(SNew(SScrollBox) + SScrollBox::Slot()[Panel]);
		FSlateApplication::Get().AddWindow(Window);
	}
	void ReloadProfiles()
	{
		Profiles.Reset();
		for (const auto& P : GetDefault<UNKMLocalizationSettings>()->TextBindingProfiles) { Profiles.Add(MakeShared<FString>(P.ProfileName.ToString())); }
	}
	void OpenProfile(FName Name)
	{
		FNKMLocalizationResult R;
		bOpened = FNKMTextAuthoring::Open(Name, Session, R);
		bDirty = false;
		SelectedId = NAME_None;
		Report = bOpened ? TEXT("Source: ") + Session.SourcePath + TEXT("\nFill required fields; optional empty fields are not published. Orphans are retained.") : TextAuthoringDiagnostics(R);
		RebuildRecords(); BuildFields();
	}
	FNKMLocalizationEntry* EntryFor(FName ID, FName Field)
	{
		FString Key;
		UNKMLocalizationSettings::TryMakeBindingKey(Session.Profile, ID, Field, Key);
		auto* Table = Session.Document.Tables.FindByPredicate([&](const auto& T) { return T.Id == Session.Profile.TableId.ToString(); });
		return Table ? Table->Entries.FindByPredicate([&](const auto& E) { return E.Key == Key; }) : nullptr;
	}
	FString RecordState(const FString& ID)
	{
		if (!Session.Records.ContainsByPredicate([&](const auto& R) { return R.Id == FName(*ID); })) { return TEXT("[orphan]"); }
		for (const auto& F : Session.Profile.Fields)
		{ const auto* E = EntryFor(FName(*ID), F.FieldName); if (F.bRequired && (!E || E->SourceString.TrimStartAndEnd().IsEmpty())) { return TEXT("[needs text]"); } }
		return TEXT("[complete]");
	}
	bool IsNew(const FString& ID)
	{
		for (const auto& Field : Session.Profile.Fields)
		{
			FString Key;
			UNKMLocalizationSettings::TryMakeBindingKey(Session.Profile, FName(*ID), Field.FieldName, Key);
			if (Session.OriginalJson.Contains(TEXT("\"") + Key + TEXT("\""))) { return false; }
		}
		return true;
	}
	void RebuildRecords()
	{
		VisibleRecords.Reset();
		TSet<FString> IDs;
		if (bOpened)
		{
			for (const auto& R : Session.Records) { IDs.Add(R.Id.ToString()); }
			for (const auto& T : Session.Document.Tables) { for (const auto& E : T.Entries)
			{ if (E.MetaData.FindRef(TEXT("BindingProfile")) == Session.Profile.ProfileName.ToString()) { IDs.Add(E.MetaData.FindRef(TEXT("RecordId"))); } } }
		}
		TArray<FString> Sorted = IDs.Array(); Sorted.Sort();
		for (const auto& ID : Sorted)
		{
			const FString State = RecordState(ID);
			const bool bMatch = Filter == TEXT("All") || (Filter == TEXT("New") && IsNew(ID) && State != TEXT("[orphan]"))
				|| (Filter == TEXT("Needs text") && State == TEXT("[needs text]")) || (Filter == TEXT("Complete") && State == TEXT("[complete]"))
				|| (Filter == TEXT("Orphans") && State == TEXT("[orphan]"));
			if (bMatch && !ID.IsEmpty() && (Search.IsEmpty() || ID.Contains(Search))) { VisibleRecords.Add(MakeShared<FString>(ID)); }
		}
		if (RecordList) { RecordList->RequestListRefresh(); }
	}
	void BuildFields()
	{
		if (!FieldsBox) { return; }
		FieldsBox->ClearChildren();
		if (!bOpened || SelectedId.IsNone()) { return; }
		for (const auto& Field : Session.Profile.Fields)
		{
			const FName Name = Field.FieldName;
			const FName ID = SelectedId;
			const auto* Entry = EntryFor(SelectedId, Name);
			if (!Entry) { continue; }
			FieldsBox->AddSlot().AutoHeight().Padding(4)[SNew(STextBlock).Text(FText::FromString((Field.DisplayLabel.IsEmpty() ? Name.ToString() : Field.DisplayLabel.ToString())
				+ (Field.bRequired ? TEXT(" *") : TEXT(" (optional)")) + TEXT("\n") + Entry->Key))];
			FieldsBox->AddSlot().AutoHeight().Padding(4)[SNew(SMultiLineEditableTextBox).Text(FText::FromString(Entry->SourceString))
				.OnTextChanged_Lambda([this, Name, ID](const FText& T) { if (auto* E = EntryFor(ID, Name)) { E->SourceString = T.ToString(); bDirty = true; RecordList->RequestListRefresh(); } })];
		}
	}
	FNKMTextAuthoringSession Session;
	TArray<TSharedPtr<FString>> Profiles, VisibleRecords, Filters;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> ProfileCombo;
	TSharedPtr<SListView<TSharedPtr<FString>>> RecordList;
	TSharedPtr<SVerticalBox> FieldsBox;
	FString Search, Report, Filter = TEXT("All");
	FName SelectedId;
	bool bOpened = false, bDirty = false;
};

void OpenNKMTextAuthoring()
{
	auto Widget = SNew(SNKMTextAuthoring);
	auto Window = SNew(SWindow).Title(FText::FromString(TEXT("Data Text Authoring"))).ClientSize(FVector2D(1050, 760))[Widget];
	Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride::CreateLambda([WeakWidget = TWeakPtr<SNKMTextAuthoring>(Widget)](const TSharedRef<SWindow>& W)
	{ if (auto Editor = WeakWidget.Pin(); !Editor || Editor->ConfirmDiscard()) { FSlateApplication::Get().RequestDestroyWindow(W); } }));
	FSlateApplication::Get().AddWindow(Window);
}
