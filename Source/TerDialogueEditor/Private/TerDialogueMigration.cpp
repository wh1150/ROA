#include "TerDialogueMigration.h"

#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "NKMLocalizationPublishTransaction.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/StrongObjectPtr.h"

bool TerDialogueMigration::UpgradeSource(const FString& Json, const FTerDialogueRule& Rule, FString& Upgraded, int32& BeforeVersion, FString& Error)
{
	Upgraded.Reset(); BeforeVersion = 0;
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Before(NewObject<UTerDialogueScriptDataAsset>()), After(NewObject<UTerDialogueScriptDataAsset>());
	TArray<FName> BeforeSpeakers, AfterSpeakers;
	TArray<FTerDialogueLocalizationSourceRecord> BeforeTexts, AfterTexts;
	if (!FTerDialogueCompiler::ParseSource(Json, Rule, *Before, BeforeSpeakers, BeforeTexts, Error)) { return false; }
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid()) { Error = TEXT("Invalid migration JSON."); return false; }
	BeforeVersion = Root->GetIntegerField(TEXT("schemaVersion"));
	if (BeforeVersion == UTerDialogueScriptDataAsset::SupportedSchemaVersion) { Upgraded = Json; return true; }
	Root->SetNumberField(TEXT("schemaVersion"), UTerDialogueScriptDataAsset::SupportedSchemaVersion);
	if (!FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Upgraded))
		|| !FTerDialogueCompiler::ParseSource(Upgraded, Rule, *After, AfterSpeakers, AfterTexts, Error)) { return false; }
	bool bSame = Before->DialogueId == After->DialogueId && Before->EntryNodeId == After->EntryNodeId
		&& Before->ExecutionMode == After->ExecutionMode && BeforeSpeakers == AfterSpeakers && Before->Nodes.Num() == After->Nodes.Num()
		&& BeforeTexts.Num() == AfterTexts.Num()
		&& FTerDialoguePresentation::StaticStruct()->CompareScriptStruct(&Before->Presentation, &After->Presentation, 0);
	for (int32 Index = 0; bSame && Index < Before->Nodes.Num(); ++Index)
	{ bSame = FTerDialogueNodeData::StaticStruct()->CompareScriptStruct(&Before->Nodes[Index], &After->Nodes[Index], 0); }
	for (int32 Index = 0; bSame && Index < BeforeTexts.Num(); ++Index)
	{
		const auto& A = BeforeTexts[Index]; const auto& B = AfterTexts[Index];
		bSame = A.Domain == B.Domain && A.TextId == B.TextId && A.Source == B.Source && A.NodeId == B.NodeId && A.SpeakerId == B.SpeakerId
			&& A.DialogueId == B.DialogueId && A.bSpeakerDisplayName == B.bSpeakerDisplayName
			&& A.ChoiceId == B.ChoiceId && FNKMTextFormatValidator::WriteArgumentTypes(A.ArgumentTypes) == FNKMTextFormatValidator::WriteArgumentTypes(B.ArgumentTypes);
	}
	if (!bSame) { Upgraded.Reset(); Error = TEXT("Migration would change runtime flow or localization identities. Explicit manual migration is required."); return false; }
	return true;
}

bool TerDialogueMigration::Plan(const FTerDialogueRuleSet& Rules, TArray<FTerDialogueMigrationSource>& Sources, FString& Error)
{
	Sources.Reset();
	TSet<FName> Ids; TSet<FString> Assets, Keys;
	for (int32 RuleIndex = 0; RuleIndex < Rules.Rules.Num(); ++RuleIndex)
	{
		const auto& Rule = Rules.Rules[RuleIndex]; TArray<FString> Paths;
		if (!FTerDialogueCompiler::DiscoverSources(Rule, Paths, Error)) { return false; }
		for (const FString& Path : Paths)
		{
			FTerDialogueMigrationSource Source; Source.Path = Path; Source.RuleIndex = RuleIndex;
			FString Json;
			if (!FFileHelper::LoadFileToString(Json, *Path)) { Error = TEXT("Cannot read migration source: ") + Path; return false; }
			Source.BeforeHash = FTerDialogueCompiler::ComputeSourceHash(Json);
			if (!UpgradeSource(Json, Rule, Source.UpgradedJson, Source.BeforeVersion, Error)
				|| !FTerDialogueCompiler::BuildOutputAssetPath(Rule, Path, Source.AssetPath, Error)) { Error = Path + TEXT(": ") + Error; return false; }
			TStrongObjectPtr<UTerDialogueScriptDataAsset> Parsed(NewObject<UTerDialogueScriptDataAsset>());
			TArray<FName> Speakers; TArray<FTerDialogueLocalizationSourceRecord> Texts;
			if (!FTerDialogueCompiler::ParseSource(Json, Rule, *Parsed, Speakers, Texts, Error)) { return false; }
			Source.DialogueId = Parsed->DialogueId;
			if (Ids.Contains(Source.DialogueId) || Assets.Contains(Source.AssetPath.ToLower())) { Error = TEXT("Migration has duplicate DialogueId or output asset: ") + Path; return false; }
			Ids.Add(Source.DialogueId); Assets.Add(Source.AssetPath.ToLower());
			for (const auto& Text : Texts)
			{
				const FString Key = Text.Domain.ToString() + TEXT("::") + Text.TextId.ToString();
				if (Keys.Contains(Key)) { Error = TEXT("Migration has duplicate localization identity: ") + Key; return false; }
				Keys.Add(Key);
			}
			Sources.Add(MoveTemp(Source));
		}
	}
	if (Sources.IsEmpty()) { Error = TEXT("Migration found no registered Dialogue originals."); return false; }
	return true;
}

bool TerDialogueMigration::Apply(const TArray<FTerDialogueMigrationSource>& Sources, FNKMLocalizationPublishTransaction& Publication, FString& Error)
{
	if (!Publication.Begin(Error)) { return false; }
	// Guard every input before the first write, not just the files that need upgrading.
	for (const auto& Source : Sources)
	{
		FString Current;
		if (!FFileHelper::LoadFileToString(Current, *Source.Path) || FTerDialogueCompiler::ComputeSourceHash(Current) != Source.BeforeHash)
		{ Error = TEXT("Source changed after migration planning: ") + Source.Path; return false; }
		if (!Publication.CaptureFile(Source.Path, Error, true)) { return false; }
	}
	for (const auto& Source : Sources)
	{
		if (Source.BeforeVersion == UTerDialogueScriptDataAsset::SupportedSchemaVersion) { continue; }
		if (!FFileHelper::SaveStringToFile(Source.UpgradedJson, *Source.Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{ Error = TEXT("Could not save migration source: ") + Source.Path; return false; }
		if (!Publication.RecordFileWrite(Source.Path, Error)) { return false; }
	}
	return true;
}
