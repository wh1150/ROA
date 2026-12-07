#include "SGraphPinNKMTextRef.h"

#include "EdGraphSchema_K2.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMTextRef.h"
#include "SGraphPin.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SSearchableComboBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SGraphPinNKMTextRef"

namespace NKMTextRefPin
{
	struct FTableKeys
	{
		TArray<TSharedPtr<FString>> Keys;
		TMap<FString, FString> SourceByKey;
	};

	/** Tables and keys of the authoring sources (Localization/Source/*.json, *.csv), reloaded each time a dropdown opens. */
	struct FCatalog
	{
		TArray<TSharedPtr<FString>> Tables;
		TMap<FString, FTableKeys> KeysByTable;
	};

	FCatalog& Get(bool bReload)
	{
		static FCatalog Catalog;
		static bool bLoaded = false;
		if (bLoaded && !bReload)
		{
			return Catalog;
		}
		bLoaded = true;
		Catalog = FCatalog();

		// A source that fails validation (or an unrelated profile error) must not empty the dropdowns: list what loaded.
		TArray<FNKMLocalizationIndexedDocument> Documents;
		FNKMLocalizationResult Ignored;
		FNKMLocalizationTextIndexBuilder::LoadSourceDocuments(Documents, Ignored);
		for (const FNKMLocalizationIndexedDocument& Document : Documents)
		{
			for (const FNKMLocalizationTable& Table : Document.Document.Tables)
			{
				FTableKeys& Keys = Catalog.KeysByTable.FindOrAdd(Table.Id);
				for (const FNKMLocalizationEntry& Entry : Table.Entries)
				{
					if (!Keys.SourceByKey.Contains(Entry.Key))
					{
						Keys.SourceByKey.Add(Entry.Key, Entry.SourceString);
						Keys.Keys.Add(MakeShared<FString>(Entry.Key));
					}
				}
			}
		}
		Catalog.KeysByTable.KeySort(TLess<FString>());
		for (TPair<FString, FTableKeys>& Pair : Catalog.KeysByTable)
		{
			Catalog.Tables.Add(MakeShared<FString>(Pair.Key));
			Pair.Value.Keys.Sort([](const TSharedPtr<FString>& A, const TSharedPtr<FString>& B) { return *A < *B; });
		}
		return Catalog;
	}
}

class SGraphPinNKMTextRef : public SGraphPin
{
public:
	SLATE_BEGIN_ARGS(SGraphPinNKMTextRef) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UEdGraphPin* InPin)
	{
		SGraphPin::Construct(SGraphPin::FArguments(), InPin);
	}

protected:
	virtual TSharedRef<SWidget> GetDefaultValueWidget() override
	{
		ReadPin();
		TableOptions = NKMTextRefPin::Get(false).Tables;
		RebuildKeyOptions(false);

		return SNew(SHorizontalBox)
			.Visibility(this, &SGraphPin::GetDefaultValueVisibility)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 2, 0)
			[
				SNew(SBox).MinDesiredWidth(110.f)
				[
					SAssignNew(TableCombo, SSearchableComboBox)
					.IsEnabled(this, &SGraphPin::GetDefaultValueIsEditable)
					.OptionsSource(&TableOptions)
					.OnComboBoxOpening(this, &SGraphPinNKMTextRef::RefreshTables)
					.OnGenerateWidget(this, &SGraphPinNKMTextRef::MakeTableRow)
					.OnSelectionChanged(this, &SGraphPinNKMTextRef::OnTableChosen)
					[
						SNew(STextBlock)
						.Text_Lambda([this] { return Table.IsEmpty() ? LOCTEXT("NoTable", "Table") : FText::FromString(Table); })
						.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).MinDesiredWidth(140.f)
				[
					SAssignNew(KeyCombo, SSearchableComboBox)
					.IsEnabled_Lambda([this] { return GetDefaultValueIsEditable() && !Table.IsEmpty(); })
					.OptionsSource(&KeyOptions)
					.OnComboBoxOpening_Lambda([this] { RebuildKeyOptions(true); })
					.OnGenerateWidget(this, &SGraphPinNKMTextRef::MakeKeyRow)
					.OnSelectionChanged(this, &SGraphPinNKMTextRef::OnKeyChosen)
					.ToolTipText_Lambda([this] { return FText::FromString(SourceOf(Key)); })
					[
						SNew(STextBlock)
						.Text_Lambda([this] { return Key.IsEmpty() ? LOCTEXT("NoKey", "Key") : FText::FromString(Key); })
						.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					]
				]
			];
	}

private:
	void ReadPin()
	{
		Table.Reset();
		Key.Reset();
		const FString Value = GraphPinObj ? GraphPinObj->GetDefaultAsString() : FString();
		if (!Value.Split(TEXT("::"), &Table, &Key))
		{
			Table.Reset();
		}
	}

	void WritePin(const FString& NewValue)
	{
		if (!GraphPinObj || GraphPinObj->GetDefaultAsString() == NewValue)
		{
			return;
		}
		const FScopedTransaction Transaction(LOCTEXT("ChangeTextRef", "Change Text Reference"));
		GraphPinObj->Modify();
		GraphPinObj->GetSchema()->TrySetDefaultValue(*GraphPinObj, NewValue);
	}

	void RefreshTables()
	{
		TableOptions = NKMTextRefPin::Get(true).Tables;
		TableCombo->RefreshOptions();
	}

	void RebuildKeyOptions(bool bReload)
	{
		const NKMTextRefPin::FTableKeys* Keys = NKMTextRefPin::Get(bReload).KeysByTable.Find(Table);
		KeyOptions = Keys ? Keys->Keys : TArray<TSharedPtr<FString>>();
		if (KeyCombo)
		{
			KeyCombo->RefreshOptions();
		}
	}

	FString SourceOf(const FString& InKey) const
	{
		const NKMTextRefPin::FTableKeys* Keys = NKMTextRefPin::Get(false).KeysByTable.Find(Table);
		const FString* Source = Keys ? Keys->SourceByKey.Find(InKey) : nullptr;
		return Source ? *Source : FString();
	}

	TSharedRef<SWidget> MakeTableRow(TSharedPtr<FString> Item) const
	{
		return SNew(STextBlock).Text(FText::FromString(Item ? *Item : FString()));
	}

	TSharedRef<SWidget> MakeKeyRow(TSharedPtr<FString> Item) const
	{
		const FString ItemKey = Item ? *Item : FString();
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[SNew(STextBlock).Text(FText::FromString(ItemKey))]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(SourceOf(ItemKey))).ColorAndOpacity(FSlateColor::UseSubduedForeground())];
	}

	void OnTableChosen(TSharedPtr<FString> Item, ESelectInfo::Type SelectInfo)
	{
		if (!Item || SelectInfo == ESelectInfo::Direct || *Item == Table)
		{
			return;
		}
		Table = *Item;
		RebuildKeyOptions(false);
		// Keep the key when the new table has it; otherwise the reference stays unset until a key is picked.
		if (!KeyOptions.ContainsByPredicate([this](const TSharedPtr<FString>& K) { return *K == Key; }))
		{
			Key.Reset();
		}
		WritePin(Key.IsEmpty() ? FString() : Table + TEXT("::") + Key);
	}

	void OnKeyChosen(TSharedPtr<FString> Item, ESelectInfo::Type SelectInfo)
	{
		if (!Item || SelectInfo == ESelectInfo::Direct || Table.IsEmpty())
		{
			return;
		}
		Key = *Item;
		WritePin(Table + TEXT("::") + Key);
	}

	FString Table;
	FString Key;
	TArray<TSharedPtr<FString>> TableOptions;
	TArray<TSharedPtr<FString>> KeyOptions;
	TSharedPtr<SSearchableComboBox> TableCombo;
	TSharedPtr<SSearchableComboBox> KeyCombo;
};

TSharedPtr<SGraphPin> FNKMTextRefPinFactory::CreatePin(UEdGraphPin* Pin) const
{
	if (Pin && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct && !Pin->PinType.IsContainer()
		&& Pin->PinType.PinSubCategoryObject == FNKMTextRef::StaticStruct())
	{
		return SNew(SGraphPinNKMTextRef, Pin);
	}
	return nullptr;
}

#undef LOCTEXT_NAMESPACE
