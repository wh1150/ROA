#include "TerDialoguePathSettings.h"
#include "NKMLocalizationPublishTransaction.h"
#include "TerDialogueProjectPaths.h"

#include "Dom/JsonObject.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/MessageDialog.h"
#include "NKMLocalizationSettings.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

namespace TerDialoguePathSettings
{
	static FString Resolve(const FString& Path)
	{
		return TerDialogueProjectPaths::Resolve(Path);
	}

	bool ValidateRelocation(const FTerDialogueRule& Before, const FTerDialogueRule& After, FString& OutError)
	{
		const FString Root = Resolve(After.SourceRoot);
		const FString Localization = Resolve(After.LocalizationSourcePath);
		if (!FPaths::IsUnderDirectory(Root, Resolve(TEXT("")))
			|| !FPaths::IsUnderDirectory(Localization, Resolve(TEXT(""))))
		{
			OutError = TEXT("Source and localization paths must be inside the project.");
			return false;
		}
		if (!After.OutputAssetRoot.StartsWith(TEXT("/Game/"))
			|| !After.SpeakerAssetRoot.StartsWith(TEXT("/Game/"))
			|| !FPackageName::IsValidLongPackageName(After.OutputAssetRoot)
			|| !FPackageName::IsValidLongPackageName(After.SpeakerAssetRoot)
			|| !Localization.EndsWith(TEXT(".json")))
		{
			OutError = TEXT("Asset roots must be valid /Game paths; localization source must be a JSON file.");
			return false;
		}
		if (IFileManager::Get().FileExists(*Root) || IFileManager::Get().DirectoryExists(*Localization))
		{
			OutError = TEXT("Source root must be a folder; localization source must be a file path.");
			return false;
		}
		// Compare the entire JSON inventory, including graph layout sidecars, before changing the rule.
		TArray<FString> OldFiles;
		const FString OldRoot = Resolve(Before.SourceRoot);
		IFileManager::Get().FindFilesRecursive(OldFiles, *OldRoot, TEXT("*.json"), true, false);
		for (const FString& OldFile : OldFiles)
		{
			FString Relative = OldFile;
			FPaths::MakePathRelativeTo(Relative, *(OldRoot / TEXT("")));
			const FString NewFile = Root / Relative;
			if (!IFileManager::Get().FileExists(*NewFile))
			{
				OutError = FString::Printf(TEXT("Migration blocked: missing original or layout '%s'. Copy it before Apply."), *NewFile);
				return false;
			}
		}
		if (IFileManager::Get().FileExists(*Resolve(Before.LocalizationSourcePath))
			&& !IFileManager::Get().FileExists(*Localization))
		{
			OutError = FString::Printf(TEXT("Migration blocked: missing localization source '%s'."), *Localization);
			return false;
		}
		return true;
	}

	bool CheckInventory(const FTerDialogueRuleSet& Rules, const FString& RuleSetPath, bool bRecord, FString& OutError)
	{
		const FString File = Resolve(RuleSetPath) + TEXT(".inventory.json");
		TSharedPtr<FJsonObject> Inventory = MakeShared<FJsonObject>();
		FString Text;
		if (IFileManager::Get().FileExists(*File)
			&& (!FFileHelper::LoadFileToString(Text, *File)
				|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Inventory)))
		{
			OutError = TEXT("Cannot read Dialogue path inventory. Restore the inventory before applying paths.");
			return false;
		}
		for (const FTerDialogueRule& Rule : Rules.Rules)
		{
			const FString Root = Resolve(Rule.SourceRoot);
			TArray<TSharedPtr<FJsonValue>> Expected;
			const TArray<TSharedPtr<FJsonValue>>* Existing = nullptr;
			if (Inventory->TryGetArrayField(Rule.Id.ToString(), Existing)) Expected = *Existing;
			for (const TSharedPtr<FJsonValue>& Value : Expected)
			{
				const FString Relative = Value->AsString();
				const FString Path = Relative == TEXT("@localization") ? Resolve(Rule.LocalizationSourcePath) : Root / Relative;
				if (!IFileManager::Get().FileExists(*Path))
				{
					OutError = FString::Printf(TEXT("Inventory check failed: missing '%s'. Restore/copy the original; inventory: %s"), *Path, *File);
					return false;
				}
			}
			if (bRecord)
			{
				TArray<FString> Files;
				IFileManager::Get().FindFilesRecursive(Files, *Root, TEXT("*.json"), true, false);
				TSet<FString> Names;
				for (const auto& Value : Expected) Names.Add(Value->AsString());
				for (FString Path : Files)
				{
					FPaths::MakePathRelativeTo(Path, *(Root / TEXT("")));
					Names.Add(Path);
				}
				if (IFileManager::Get().FileExists(*Resolve(Rule.LocalizationSourcePath))) Names.Add(TEXT("@localization"));
				TArray<FString> Sorted = Names.Array();
				Sorted.Sort();
				Expected.Reset();
				for (const FString& Name : Sorted) Expected.Add(MakeShared<FJsonValueString>(Name));
				Inventory->SetArrayField(Rule.Id.ToString(), Expected);
			}
		}
		// Preserve translation files as well when the Localization target/root is changed separately.
		const FString PoRoot = Resolve(GetDefault<UNKMLocalizationSettings>()->GetNormalizedLocalizationTargetRoot());
		const TArray<TSharedPtr<FJsonValue>>* PreviousPo = nullptr;
		if (Inventory->TryGetArrayField(TEXT("@po"), PreviousPo))
		{
			for (const auto& Value : *PreviousPo)
			{
				const FString Path = PoRoot / Value->AsString();
				if (!IFileManager::Get().FileExists(*Path))
				{
					OutError = FString::Printf(TEXT("Inventory check failed: missing translation PO '%s'. Restore/migrate translations before continuing."), *Path);
					return false;
				}
			}
		}
		if (bRecord)
		{
			TArray<FString> Files;
			IFileManager::Get().FindFilesRecursive(Files, *PoRoot, TEXT("*.po"), true, false);
			Files.Sort();
			TArray<TSharedPtr<FJsonValue>> Values;
			for (FString Path : Files)
			{
				FPaths::MakePathRelativeTo(Path, *(PoRoot / TEXT("")));
				Values.Add(MakeShared<FJsonValueString>(Path));
			}
			Inventory->SetArrayField(TEXT("@po"), Values);
		}
		if (bRecord)
		{
			FString Updated;
			FJsonSerializer::Serialize(Inventory.ToSharedRef(), TJsonWriterFactory<>::Create(&Updated));
			if (Updated != Text && !FFileHelper::SaveStringToFile(Updated, *File))
			{
				OutError = FString::Printf(TEXT("Cannot save Dialogue inventory '%s'. Check source-control/file permissions."), *File);
				return false;
			}
		}
		return true;
	}

	bool ForgetSource(const FTerDialogueRule& Rule, const FString& SourcePath, const FString& RuleSetPath, FString& OutError)
	{
		const FString Root = Resolve(Rule.SourceRoot);
		const FString Source = Resolve(SourcePath);
		if (!FPaths::IsUnderDirectory(Source, Root)) { OutError = TEXT("Cannot forget a source outside its registered root."); return false; }
		const FString File = Resolve(RuleSetPath) + TEXT(".inventory.json");
		if (!IFileManager::Get().FileExists(*File)) { return true; }
		FString Text;
		TSharedPtr<FJsonObject> Inventory;
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Inventory) || !Inventory.IsValid())
		{ OutError = TEXT("Cannot read Dialogue path inventory: ") + File; return false; }
		FString Relative = Source;
		FPaths::MakePathRelativeTo(Relative, *(Root / TEXT("")));
		const TArray<TSharedPtr<FJsonValue>>* Existing = nullptr;
		if (!Inventory->TryGetArrayField(Rule.Id.ToString(), Existing)) { return true; }
		TArray<TSharedPtr<FJsonValue>> Remaining = *Existing;
		Remaining.RemoveAll([&Relative](const auto& Value) { return Value->AsString().Equals(Relative, ESearchCase::IgnoreCase); });
		Inventory->SetArrayField(Rule.Id.ToString(), Remaining);
		FString Updated;
		if (!FJsonSerializer::Serialize(Inventory.ToSharedRef(), TJsonWriterFactory<>::Create(&Updated))
			|| !FFileHelper::SaveStringToFile(Updated, *File))
		{ OutError = TEXT("Cannot save Dialogue path inventory: ") + File; return false; }
		return true;
	}

	void Open(const FString& RuleSetPath,
		TFunction<bool(const FString&, FString&)> PrepareWrite, TFunction<void()> OnApplied)
	{
		const FString File = Resolve(RuleSetPath);
		FString Original;
		TSharedPtr<FJsonObject> Json;
		FTerDialogueRuleSet Before;
		FString Error;
		if (!FFileHelper::LoadFileToString(Original, *File)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Original), Json)
			|| !FTerDialogueCompiler::LoadRuleSet(File, Before, Error))
		{
			FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Error.IsEmpty()
				? TEXT("Cannot read path rules. Check RuleSet File in Project Settings > Game > Ter Dialogue Authoring.") : Error));
			return;
		}

		TSharedRef<SWindow> Window = SNew(SWindow)
			.Title(FText::FromString(TEXT("Dialogue Path Settings"))).ClientSize(FVector2D(760, 540));
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		const TArray<TSharedPtr<FJsonValue>>& Rules = Json->GetArrayField(TEXT("rules"));
		struct FField { TSharedPtr<FJsonObject> Rule; FString Key; TSharedPtr<SEditableTextBox> Edit; };
		TSharedRef<TArray<FField>> Fields = MakeShared<TArray<FField>>();
		for (const TSharedPtr<FJsonValue>& Value : Rules)
		{
			const TSharedPtr<FJsonObject> Rule = Value->AsObject();
			Rows->AddSlot().AutoHeight().Padding(8)[SNew(STextBlock).Text(FText::FromString(Rule->GetStringField(TEXT("id"))))];
			const TCHAR* Keys[] = { TEXT("sourceRoot"), TEXT("outputAssetRoot"), TEXT("speakerAssetRoot"), TEXT("localizationSource") };
			const TCHAR* Labels[] = { TEXT("Source JSON folder (project-relative)"), TEXT("Dialogue assets (/Game/...)"), TEXT("Speaker assets (/Game/...)"), TEXT("Localization JSON file (project-relative)") };
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Keys); ++Index)
			{
				FField Field;
				Field.Rule = Rule;
				Field.Key = Keys[Index];
				Rows->AddSlot().AutoHeight().Padding(8, 2)[SNew(STextBlock).Text(FText::FromString(Labels[Index]))];
				Rows->AddSlot().AutoHeight().Padding(8, 2)
				[SAssignNew(Field.Edit, SEditableTextBox).Text(FText::FromString(Rule->GetStringField(Field.Key)))];
				Fields->Add(MoveTemp(Field));
			}
		}
		TSharedRef<STextBlock> Status = SNew(STextBlock).AutoWrapText(true);
		Window->SetContent(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8)
			[SNew(STextBlock).AutoWrapText(true).Text(FText::FromString(TEXT("New/empty source folders are supported and created on Apply. Existing originals must be copied/moved before changing their paths. No files or assets are moved automatically. PO/LocRes paths remain controlled by NKM Localization.")))]
			+ SVerticalBox::Slot().FillHeight(1)[SNew(SScrollBox) + SScrollBox::Slot()[Rows]]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)[Status]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)
			[SNew(SButton).Text(FText::FromString(TEXT("Validate + Apply")))
			.OnClicked_Lambda([File, Original, Json, Before, Fields, Status, PrepareWrite, OnApplied]()
			{
				FString Error;
				FString Current;
				if (!FFileHelper::LoadFileToString(Current, *File) || Current != Original)
				{
					Status->SetText(FText::FromString(TEXT("Rules changed externally. Close and reopen Path Settings.")));
					return FReply::Handled();
				}
				FTerDialogueRuleSet After = Before;
				for (const FField& Field : *Fields)
				{
					FString Value = Field.Edit->GetText().ToString().TrimStartAndEnd();
					if (Field.Key == TEXT("sourceRoot") || Field.Key == TEXT("localizationSource"))
					{
						Value = Resolve(Value);
						FPaths::MakePathRelativeTo(Value, *(Resolve(TEXT("")) / TEXT("")));
					}
					Field.Rule->SetStringField(Field.Key, Value);
					const FName Id(*Field.Rule->GetStringField(TEXT("id")));
					FTerDialogueRule* Rule = After.Rules.FindByPredicate([Id](const FTerDialogueRule& R) { return R.Id == Id; });
					if (Field.Key == TEXT("sourceRoot")) Rule->SourceRoot = Value;
					if (Field.Key == TEXT("outputAssetRoot")) Rule->OutputAssetRoot = Value;
					if (Field.Key == TEXT("speakerAssetRoot")) Rule->SpeakerAssetRoot = Value;
					if (Field.Key == TEXT("localizationSource")) Rule->LocalizationSourcePath = Value;
				}
				for (int32 Index = 0; Index < Before.Rules.Num(); ++Index)
				{
					if (!ValidateRelocation(Before.Rules[Index], After.Rules[Index], Error))
					{
						Status->SetText(FText::FromString(Error));
						return FReply::Handled();
					}
				}
				if (!CheckInventory(After, File, false, Error))
				{
					Status->SetText(FText::FromString(Error));
					return FReply::Handled();
				}
				FString Updated;
				FJsonSerializer::Serialize(Json.ToSharedRef(), TJsonWriterFactory<>::Create(&Updated));
				const FString Backup = File + TEXT(".bak");
				FNKMLocalizationPublishTransaction Publication;
				if (!Publication.CaptureFile(File, Error) || !Publication.CaptureFile(Backup, Error)
					|| !Publication.CaptureFile(File + TEXT(".inventory.json"), Error))
				{ Status->SetText(FText::FromString(Error)); return FReply::Handled(); }
				if (!PrepareWrite(File, Error) || !PrepareWrite(Backup, Error))
				{
					Status->SetText(FText::FromString(Error.IsEmpty() ? TEXT("Apply cancelled; rules were not saved.") : Error));
					return FReply::Handled();
				}
				for (const FTerDialogueRule& Rule : After.Rules)
				{
					for (const FString& Directory : { Resolve(Rule.SourceRoot), FPaths::GetPath(Resolve(Rule.LocalizationSourcePath)) })
					{
						if (!IFileManager::Get().MakeDirectory(*Directory, true))
						{
							Status->SetText(FText::FromString(FString::Printf(TEXT("Could not create folder '%s'. Rules were not changed."), *Directory)));
							return FReply::Handled();
						}
					}
				}
				if (!FFileHelper::SaveStringToFile(Original, *Backup))
				{
					Status->SetText(FText::FromString(FString::Printf(TEXT("Could not save backup '%s'. Rules were not changed."), *Backup)));
					return FReply::Handled();
				}
				if (!FFileHelper::SaveStringToFile(Updated, *File))
				{
					Status->SetText(FText::FromString(FString::Printf(TEXT("Could not save rules '%s'. Previous rules are backed up at '%s'."), *File, *Backup)));
					return FReply::Handled();
				}
				OnApplied();
				if (!Publication.RecordFileWrite(File, Error) || !Publication.RecordFileWrite(Backup, Error)
					|| !Publication.RecordFileWrite(File + TEXT(".inventory.json"), Error))
				{ Status->SetText(FText::FromString(Error)); return FReply::Handled(); }
				if (!Publication.Commit(&Error)) { Status->SetText(FText::FromString(Error)); return FReply::Handled(); }
				Status->SetText(FText::FromString(TEXT("Applied. Close this window; reopen to edit again. Asset roots affect future compilation, not existing assets.")));
				return FReply::Handled();
			})]);
		FSlateApplication::Get().AddWindow(Window);
	}
}
