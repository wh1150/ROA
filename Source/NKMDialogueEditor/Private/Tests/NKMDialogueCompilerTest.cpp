#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Dialogue/NKMDialogueGameplayTags.h"
#include "Dialogue/NKMDialogueScriptDataAsset.h"
#include "EdGraph/EdGraphPin.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NKMDialogueCompiler.h"
#include "NKMDialogueGraphEditorTypes.h"
#include "NKMDialogueProviderDiscovery.h"
#include "NKMDialogueTranslationStatus.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationValidator.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueProviderDiscoveryTest,
	"NetKarma.Dialogue.Editor.DiscoversProviderBlueprints",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueProviderDiscoveryTest::RunTest(const FString& Parameters)
{
	TArray<FNKMDialogueProviderCandidate> Candidates;
	FNKMDialogueProviderDiscovery::GetProviderCandidates(Candidates);
	const FNKMDialogueProviderCandidate* TestProvider = Candidates.FindByPredicate([](
		const FNKMDialogueProviderCandidate& Candidate)
	{
		return Candidate.ProviderClass.ToSoftObjectPath().ToString()
			== TEXT("/Game/NetKarma/BP_TestProvider.BP_TestProvider_C");
	});
	TestNotNull(TEXT("BP_TestProvider is present in the provider dropdown catalog"), TestProvider);
	if (TestProvider)
	{
		TestEqual(TEXT("Unregistered Blueprint receives an asset-name provider ID"),
			TestProvider->ProviderId, FName(TEXT("BP_TestProvider")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueTranslationStatusTest,
	"NetKarma.Dialogue.Localization.ResolvesNodeTranslationStatus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueTranslationStatusTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationTextIndex Index;
	Index.NativeCulture = TEXT("ko");
	FNKMLocalizationIndexedText& Entry = Index.Entries.AddDefaulted_GetRef();
	Entry.Namespace = TEXT("NKM.Dialogue");
	Entry.Key = TEXT("Dialogue.Test.Line");
	Entry.SourceString = TEXT("원문");
	Entry.Translations.Add({TEXT("en"), TEXT("Source"), ENKMLocalizationTranslationState::Translated});

	const FNKMDialogueTranslationStatus Translated = FNKMDialogueTranslationStatusResolver::Resolve(
		Index, TEXT("NKM.Dialogue"), TEXT("Dialogue.Test.Line"), TEXT("원문"), TEXT("en"));
	TestEqual(TEXT("Matching translation is complete"), Translated.State, ENKMDialogueTranslationStatus::Translated);

	const FNKMDialogueTranslationStatus Stale = FNKMDialogueTranslationStatusResolver::Resolve(
		Index, TEXT("NKM.Dialogue"), TEXT("Dialogue.Test.Line"), TEXT("변경된 원문"), TEXT("en"));
	TestEqual(TEXT("Changed graph source is stale before save/compile"), Stale.State, ENKMDialogueTranslationStatus::Stale);

	const FNKMDialogueTranslationStatus NotIndexed = FNKMDialogueTranslationStatusResolver::Resolve(
		Index, TEXT("NKM.Dialogue"), TEXT("Dialogue.Test.Unknown"), TEXT("원문"), TEXT("en"));
	TestEqual(TEXT("Unknown TextId is not indexed"), NotIndexed.State, ENKMDialogueTranslationStatus::NotIndexed);

	const FNKMDialogueTranslationStatus MissingIdentity = FNKMDialogueTranslationStatusResolver::Resolve(
		Index, TEXT("NKM.Dialogue"), NAME_None, TEXT("원문"), TEXT("en"));
	TestEqual(TEXT("Empty TextId is reported separately"), MissingIdentity.State, ENKMDialogueTranslationStatus::MissingIdentity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueRuleSetTest,
	"NetKarma.Dialogue.Compiler.LoadsRuleSetAndBuildsPath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueRuleSetTest::RunTest(const FString& Parameters)
{
	FNKMDialogueRuleSet RuleSet;
	FString Error;
	TestTrue(TEXT("Project RuleSet loads"), FNKMDialogueCompiler::LoadRuleSet(
		TEXT("Config/Dialogue/DialogueRules.json"), RuleSet, Error));
	if (RuleSet.Rules.IsEmpty())
	{
		AddError(FString::Printf(TEXT("RuleSet has no rules: %s"), *Error));
		return true;
	}

	FString AssetPath;
	TestTrue(TEXT("Deterministic output path builds"), FNKMDialogueCompiler::BuildOutputAssetPath(
		RuleSet.Rules[0],
		TEXT("Content/NetKarma/Dialogue/Source/Chapter01/Intro.dialogue.json"),
		AssetPath,
		Error));
	TestEqual(
		TEXT("Project rule flattens source directories and strips .dialogue"),
		AssetPath,
		FString(TEXT("/Game/NetKarma/Data/Dialogue/Scripts/PDA_NKMDialogue_Intro.PDA_NKMDialogue_Intro")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueProjectSourcesTest,
	"NetKarma.Dialogue.Compiler.ValidatesProjectSources",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueProjectSourcesTest::RunTest(const FString& Parameters)
{
	FNKMDialogueRuleSet RuleSet;
	FString Error;
	if (!TestTrue(TEXT("Project RuleSet loads for source validation"),
		FNKMDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), RuleSet, Error)))
	{
		AddError(Error);
		return true;
	}

	int32 ValidatedSourceCount = 0;
	int32 DiscoveredSourceCount = 0;
	for (const FNKMDialogueRule& Rule : RuleSet.Rules)
	{
		TArray<FString> SourcePaths;
		if (!FNKMDialogueCompiler::DiscoverSources(Rule, SourcePaths, Error))
		{
			AddError(Error);
			continue;
		}
		DiscoveredSourceCount += SourcePaths.Num();
		for (const FString& SourcePath : SourcePaths)
		{
			FString SourceText;
			if (!FFileHelper::LoadFileToString(SourceText, *SourcePath))
			{
				AddError(FString::Printf(TEXT("Failed to read Dialogue source '%s'."), *SourcePath));
				continue;
			}
			FString MigratedSourceText;
			FString MigrationError;
			int32 PendingMigrationCount = 0;
			if (!UNKMDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
				SourceText, MigratedSourceText, PendingMigrationCount, MigrationError))
			{
				AddError(FString::Printf(TEXT("%s: migration scan failed: %s"), *SourcePath, *MigrationError));
				continue;
			}
			TestEqual(
				*FString::Printf(TEXT("Project Dialogue source has no pending legacy Choice keys: %s"), *SourcePath),
				PendingMigrationCount,
				0);
			UNKMDialogueScriptDataAsset* Asset = NewObject<UNKMDialogueScriptDataAsset>();
			TArray<FName> SpeakerIds;
			TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
			Error.Reset();
			if (!FNKMDialogueCompiler::ParseSource(
				SourceText, Rule, *Asset, SpeakerIds, LocalizationRecords, Error))
			{
				AddError(FString::Printf(TEXT("%s: %s"), *SourcePath, *Error));
				continue;
			}
			++ValidatedSourceCount;
		}
	}

	TestTrue(TEXT("Project RuleSet discovers Dialogue sources"), DiscoveredSourceCount > 0);
	TestEqual(TEXT("All discovered Dialogue sources validate against the current schema"),
		ValidatedSourceCount, DiscoveredSourceCount);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueProjectLocalizationTest,
	"NetKarma.Dialogue.Localization.ProjectSourcesMatchLocalization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueProjectLocalizationTest::RunTest(const FString& Parameters)
{
	FNKMDialogueRuleSet RuleSet;
	FString Error;
	if (!TestTrue(TEXT("Project RuleSet loads for localization validation"),
		FNKMDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), RuleSet, Error)))
	{
		AddError(Error);
		return true;
	}

	for (const FNKMDialogueRule& Rule : RuleSet.Rules)
	{
		FNKMLocalizationDocument Document;
		FNKMLocalizationResult LocalizationResult;
		const FString LocalizationSourcePath = FPaths::ConvertRelativePathToFull(
			FPaths::ProjectDir(), Rule.LocalizationSourcePath);
		if (!FNKMLocalizationSourceReader::LoadFile(
			LocalizationSourcePath, FNKMLocalizationSourceContext(), Document, LocalizationResult))
		{
			AddError(FString::Printf(TEXT("Failed to load localization source '%s'."), *Rule.LocalizationSourcePath));
			continue;
		}

		const FNKMLocalizationTable* Table = Document.Tables.FindByPredicate(
			[&Rule](const FNKMLocalizationTable& Candidate)
			{
				return Candidate.Id == Rule.LocalizationDomain.ToString();
			});
		if (!TestNotNull(*FString::Printf(TEXT("Localization table exists: %s"), *Rule.LocalizationDomain.ToString()), Table))
		{
			continue;
		}

		TMap<FString, FNKMDialogueLocalizationSourceRecord> ExpectedRecords;
		TSet<FString> DialogueIds;
		TArray<FString> SourcePaths;
		if (!FNKMDialogueCompiler::DiscoverSources(Rule, SourcePaths, Error))
		{
			AddError(Error);
			continue;
		}
		for (const FString& SourcePath : SourcePaths)
		{
			FString SourceText;
			if (!FFileHelper::LoadFileToString(SourceText, *SourcePath))
			{
				AddError(FString::Printf(TEXT("Failed to read Dialogue source '%s'."), *SourcePath));
				continue;
			}

			UNKMDialogueScriptDataAsset* Asset = NewObject<UNKMDialogueScriptDataAsset>();
			TArray<FName> SpeakerIds;
			TArray<FNKMDialogueLocalizationSourceRecord> Records;
			if (!FNKMDialogueCompiler::ParseSource(SourceText, Rule, *Asset, SpeakerIds, Records, Error))
			{
				AddError(FString::Printf(TEXT("%s: %s"), *SourcePath, *Error));
				continue;
			}
			DialogueIds.Add(Asset->DialogueId.ToString());
			for (const FNKMDialogueLocalizationSourceRecord& Record : Records)
			{
				const FString Key = Record.TextId.ToString();
				if (ExpectedRecords.Contains(Key))
				{
					AddError(FString::Printf(TEXT("Duplicate Dialogue localization key '%s'."), *Key));
				}
				ExpectedRecords.Add(Key, Record);
			}
		}

		TSet<FString> ActualKeys;
		for (const FNKMLocalizationEntry& Entry : Table->Entries)
		{
			const FString* DialogueId = Entry.MetaData.Find(TEXT("DialogueId"));
			if (DialogueId && DialogueIds.Contains(*DialogueId))
			{
				ActualKeys.Add(Entry.Key);
			}
		}

		for (const TPair<FString, FNKMDialogueLocalizationSourceRecord>& Pair : ExpectedRecords)
		{
			const FNKMLocalizationEntry* Entry = Table->Entries.FindByPredicate(
				[&Pair](const FNKMLocalizationEntry& Candidate) { return Candidate.Key == Pair.Key; });
			if (!TestNotNull(*FString::Printf(TEXT("Dialogue localization key exists: %s"), *Pair.Key), Entry))
			{
				continue;
			}
			TestEqual(*FString::Printf(TEXT("Dialogue source matches: %s"), *Pair.Key), Entry->SourceString, Pair.Value.Source);
			TestEqual(*FString::Printf(TEXT("DialogueId metadata matches: %s"), *Pair.Key),
				Entry->MetaData.FindRef(TEXT("DialogueId")), Pair.Value.DialogueId.ToString());
			TestEqual(*FString::Printf(TEXT("NodeId metadata matches: %s"), *Pair.Key),
				Entry->MetaData.FindRef(TEXT("NodeId")), Pair.Value.NodeId.ToString());
			TestEqual(*FString::Printf(TEXT("SpeakerId metadata matches: %s"), *Pair.Key),
				Entry->MetaData.FindRef(TEXT("SpeakerId")),
				Pair.Value.SpeakerId.IsNone() ? FString() : Pair.Value.SpeakerId.ToString());
			TestEqual(*FString::Printf(TEXT("ChoiceId metadata matches: %s"), *Pair.Key),
				Entry->MetaData.FindRef(TEXT("ChoiceId")),
				Pair.Value.ChoiceId.IsNone() ? FString() : Pair.Value.ChoiceId.ToString());
		}

		TestEqual(TEXT("No stale localization entries remain for project Dialogues"), ActualKeys.Num(), ExpectedRecords.Num());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueBranchPinTest,
	"NetKarma.Dialogue.Editor.BuildsOrderedBranchPins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueBranchPinTest::RunTest(const FString& Parameters)
{
	UNKMDialogueEdGraphNode* Branch = NewObject<UNKMDialogueEdGraphNode>();
	Branch->NodeType = ENKMDialogueNodeType::Branch;
	Branch->BranchCases.AddDefaulted_GetRef().CaseId = TEXT("Case.First");
	Branch->BranchCases.AddDefaulted_GetRef().CaseId = TEXT("Case.Second");
	Branch->AllocateDefaultPins();

	TestNotNull(TEXT("First ordered case has a stable output pin"),
		Branch->GetOutputPin(UNKMDialogueEdGraphNode::MakeCasePinName(TEXT("Case.First"))));
	TestNotNull(TEXT("Second ordered case has a stable output pin"),
		Branch->GetOutputPin(UNKMDialogueEdGraphNode::MakeCasePinName(TEXT("Case.Second"))));
	TestNotNull(TEXT("Branch has a required default output pin"),
		Branch->GetOutputPin(UNKMDialogueEdGraphNode::DefaultPinName));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueChoicePinTest,
	"NetKarma.Dialogue.Editor.BuildsLocalizedChoicePins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueChoicePinTest::RunTest(const FString& Parameters)
{
	UNKMDialogueEdGraph* Graph = NewObject<UNKMDialogueEdGraph>();
	Graph->Schema = UNKMDialogueEdGraphSchema::StaticClass();
	UNKMDialogueEdGraphNode* ChoiceNode = NewObject<UNKMDialogueEdGraphNode>(Graph);
	ChoiceNode->NodeType = ENKMDialogueNodeType::Choice;
	ChoiceNode->NodeId = TEXT("Node.0123456789ABCDEF0123456789ABCDEF");
	FNKMDialogueEditorChoice& First = ChoiceNode->Choices.AddDefaulted_GetRef();
	First.ChoiceId = TEXT("Option.Accept");
	First.TextId = TEXT("Node.0123456789ABCDEF0123456789ABCDEF.Text.01");
	First.SourceText = TEXT("수락한다");
	FNKMDialogueEditorChoice& Second = ChoiceNode->Choices.AddDefaulted_GetRef();
	Second.ChoiceId = TEXT("Option.Decline");
	Second.TextId = TEXT("Choice.Decline");
	Second.SourceText = TEXT("거절한다");
	Graph->AddNode(ChoiceNode, false, false);
	ChoiceNode->AllocateDefaultPins();

	TestEqual(TEXT("Legacy generated Choice TextId is migrated"),
		ChoiceNode->Choices[0].TextId,
		FName(TEXT("Node._0123456789ABCDEF0123456789ABCDEF.Text_01")));
	TestEqual(TEXT("Custom Choice TextId is preserved"),
		ChoiceNode->Choices[1].TextId,
		FName(TEXT("Choice.Decline")));
	TestEqual(TEXT("Migration is reported once"), ChoiceNode->GetLegacyChoiceTextIdMigrationCount(), 1);
	TestNotNull(TEXT("First choice has a stable output pin"),
		ChoiceNode->GetOutputPin(UNKMDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Accept"))));
	TestNotNull(TEXT("Second choice has a stable output pin"),
		ChoiceNode->GetOutputPin(UNKMDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Decline"))));

	UNKMDialogueEdGraphNode* TargetNode = NewObject<UNKMDialogueEdGraphNode>(Graph);
	TargetNode->NodeType = ENKMDialogueNodeType::End;
	TargetNode->NodeId = TEXT("Node.Target");
	Graph->AddNode(TargetNode, false, false);
	TargetNode->AllocateDefaultPins();
	UEdGraphPin* OriginalAcceptPin = ChoiceNode->GetOutputPin(
		UNKMDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Accept")));
	OriginalAcceptPin->MakeLinkTo(TargetNode->GetInputPin());

	FNKMDialogueEditorChoice& Third = ChoiceNode->Choices.AddDefaulted_GetRef();
	Third.SourceText = TEXT("나중에 결정한다");
	FProperty* ChoicesProperty = FindFProperty<FProperty>(
		UNKMDialogueEdGraphNode::StaticClass(),
		GET_MEMBER_NAME_CHECKED(UNKMDialogueEdGraphNode, Choices));
	FPropertyChangedEvent ChangeEvent(ChoicesProperty, EPropertyChangeType::ArrayAdd);
	ChoiceNode->PostEditChangeProperty(ChangeEvent);

	TestEqual(TEXT("Adding a Choice expands the array"), ChoiceNode->Choices.Num(), 3);
	TestEqual(TEXT("New Choice receives a validator-safe TextId"),
		ChoiceNode->Choices[2].TextId,
		FName(TEXT("Node._0123456789ABCDEF0123456789ABCDEF.Text_03")));
	UEdGraphPin* ReconstructedAcceptPin = ChoiceNode->GetOutputPin(
		UNKMDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Accept")));
	TestNotNull(TEXT("Existing Choice pin survives reconstruction"), ReconstructedAcceptPin);
	TestTrue(TEXT("Existing Choice connection survives reconstruction"),
		ReconstructedAcceptPin && ReconstructedAcceptPin->LinkedTo.Contains(TargetNode->GetInputPin()));
	TestNotNull(TEXT("Added Choice immediately receives an output pin"),
		ChoiceNode->GetOutputPin(UNKMDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.03"))));
	const FString ChoiceNodeSourceText = ChoiceNode->GetNodeSourceText().ToString();
	TestTrue(TEXT("Choice node body shows the first Source Text"), ChoiceNodeSourceText.Contains(ChoiceNode->Choices[0].SourceText));
	TestTrue(TEXT("Choice node body shows the second Source Text"), ChoiceNodeSourceText.Contains(ChoiceNode->Choices[1].SourceText));
	TestTrue(TEXT("Choice node body shows the added Source Text"), ChoiceNodeSourceText.Contains(ChoiceNode->Choices[2].SourceText));

	UNKMDialogueEdGraphNode* LineNode = NewObject<UNKMDialogueEdGraphNode>(Graph);
	LineNode->NodeType = ENKMDialogueNodeType::Line;
	LineNode->SourceText = TEXT("노드 본문에 표시할 대사 원문");
	TestEqual(TEXT("Line node body exposes its Source Text"), LineNode->GetNodeSourceText().ToString(), LineNode->SourceText);

	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	FNKMLocalizationDocument Document;
	Document.Target = Settings->LocalizationTargetName;
	Document.NativeCulture = Settings->NativeCulture;
	FNKMLocalizationTable& Table = Document.Tables.AddDefaulted_GetRef();
	Table.Id = Settings->TableIdPrefix + TEXT(".Dialogue");
	Table.AssetPath = Settings->MakeConventionalTablePackagePath(FName(*Table.Id));
	Table.Entries.Add({ChoiceNode->Choices[2].TextId.ToString(), TEXT("나중에 결정한다"), {}});
	FNKMLocalizationResult ValidationResult;
	TestTrue(TEXT("Generated Choice TextId passes NKM Localization validation"),
		FNKMLocalizationValidator::Validate(Document, ValidationResult));

	const FString LegacyChoiceJson = TEXT(R"JSON({
		"nodes": [{
			"nodeId": "Node.0123456789ABCDEF0123456789ABCDEF",
			"type": "Choice",
			"choices": [
				{"text": {"textId": "Node.0123456789ABCDEF0123456789ABCDEF.Text.01"}},
				{"text": {"textId": "Choice.Custom"}}
			]
		}]
	})JSON");
	FString MigratedJson;
	FString MigrationError;
	int32 MigratedCount = 0;
	TestTrue(TEXT("Legacy Choice JSON migration succeeds"),
		UNKMDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
			LegacyChoiceJson, MigratedJson, MigratedCount, MigrationError));
	TestEqual(TEXT("Exactly one legacy Choice key migrates"), MigratedCount, 1);
	TestTrue(TEXT("Migrated JSON contains validator-safe Choice key"),
		MigratedJson.Contains(TEXT("Node._0123456789ABCDEF0123456789ABCDEF.Text_01")));

	FString RemigratedJson;
	int32 RemigratedCount = 0;
	TestTrue(TEXT("Repeated Choice JSON migration succeeds"),
		UNKMDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
			MigratedJson, RemigratedJson, RemigratedCount, MigrationError));
	TestEqual(TEXT("Repeated Choice JSON migration is a no-op"), RemigratedCount, 0);
	TestEqual(TEXT("No-op migration preserves the source byte-for-byte"), RemigratedJson, MigratedJson);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueCompilerParseTest,
	"NetKarma.Dialogue.Compiler.ParsesSchemaV4",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueCompilerParseTest::RunTest(const FString& Parameters)
{
	FNKMDialogueRule Rule;
	Rule.Id = TEXT("TestRule");
	Rule.SourceRoot = TEXT("Content/NetKarma/Dialogue/Source");
	Rule.OutputAssetRoot = TEXT("/Game/Generated/Dialogue");
	Rule.AssetNamePrefix = TEXT("DA_");
	Rule.SchemaPath = TEXT("Config/Dialogue/NKMDialogue.schema.json");
	Rule.LocalizationDomain = TEXT("NKM.Dialogue");

	FString StarterSource;
	FString StarterError;
	TestTrue(TEXT("Starter Dialogue JSON is generated"), FNKMDialogueCompiler::BuildStarterSource(
		TEXT("Test.NewDialogue"), StarterSource, StarterError));
	UNKMDialogueScriptDataAsset* StarterAsset = NewObject<UNKMDialogueScriptDataAsset>();
	TArray<FName> StarterSpeakerIds;
	TArray<FNKMDialogueLocalizationSourceRecord> StarterLocalizationRecords;
	TestTrue(TEXT("Starter Dialogue JSON passes the project schema"), FNKMDialogueCompiler::ParseSource(
		StarterSource,
		Rule,
		*StarterAsset,
		StarterSpeakerIds,
		StarterLocalizationRecords,
		StarterError));
	TestEqual(TEXT("Starter Dialogue identity is preserved"), StarterAsset->DialogueId, FName(TEXT("Test.NewDialogue")));
	TestEqual(TEXT("Starter Dialogue contains Entry and End nodes"), StarterAsset->Nodes.Num(), 2);
	TestEqual(TEXT("Starter Entry is connected to End"), StarterAsset->Nodes[0].NextNodeId, FName(TEXT("Node.End")));

	const FString Source = TEXT(R"JSON(
{
  "schemaVersion": 4,
  "dialogueId": "Test.Compiler.001",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "NKM.Dialogue.Presentation.Standard",
    "enterCueTag": "NKM.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "NKM.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.Line" },
    {
      "nodeId": "Node.Line",
      "type": "Line",
      "speakerId": "Speaker.Test",
      "text": { "textId": "Text.Stable.001", "source": "테스트 대사" },
      "presentation": { "emotion": "NKM.Dialogue.Emotion.Neutral", "textFormat": "RichText" },
      "next": "Node.End"
    },
    { "nodeId": "Node.End", "type": "End" }
  ]
}
)JSON");

	UNKMDialogueScriptDataAsset* Asset = NewObject<UNKMDialogueScriptDataAsset>();
	TArray<FName> SpeakerIds;
	TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
	FString Error;
	TestTrue(TEXT("schema v4 parses"), FNKMDialogueCompiler::ParseSource(
		Source, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestEqual(TEXT("Legacy schema v4 input is normalized to the current compiled schema version"),
		Asset->SchemaVersion,
		UNKMDialogueScriptDataAsset::SupportedSchemaVersion);
	TestEqual(TEXT("Compiled graph node count"), Asset->Nodes.Num(), 3);
	TestEqual(TEXT("Stable NodeId"), Asset->Nodes[1].NodeId, FName(TEXT("Node.Line")));
	TestEqual(TEXT("Stable TextId"), Asset->Nodes[1].TextId, FName(TEXT("Text.Stable.001")));
	TestEqual(TEXT("Referenced speaker count"), SpeakerIds.Num(), 1);
	TestEqual(TEXT("Typed metadata count"), Asset->Nodes[1].PresentationData.Num(), 1);
	TestEqual(TEXT("Localization record count"), LocalizationRecords.Num(), 1);
	TestEqual(TEXT("Localization source is preserved"),
		LocalizationRecords[0].Source, FString(TEXT("테스트 대사")));

	const FString QueryBranchSource = TEXT(R"JSON(
{
  "schemaVersion": 4,
  "dialogueId": "Test.Compiler.QueryBranch",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "NKM.Dialogue.Presentation.Standard",
    "enterCueTag": "NKM.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "NKM.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.Branch" },
    {
      "nodeId": "Node.Branch",
      "type": "Branch",
      "cases": [
        {
          "caseId": "Case.Query",
          "condition": {
            "source": "TargetPlayerASC",
            "type": "GameplayTagQuery",
            "query": {
              "all": ["NKM.Dialogue.Emotion.Happy"],
              "none": ["NKM.Dialogue.Emotion.Angry"]
            }
          },
          "target": "Node.End"
        }
      ],
      "default": "Node.End"
    },
    { "nodeId": "Node.End", "type": "End" }
  ]
}
)JSON");
	UNKMDialogueScriptDataAsset* QueryAsset = NewObject<UNKMDialogueScriptDataAsset>();
	SpeakerIds.Reset();
	LocalizationRecords.Reset();
	Error.Reset();
	TestTrue(TEXT("schema v4 query Branch parses"), FNKMDialogueCompiler::ParseSource(
		QueryBranchSource, Rule, *QueryAsset, SpeakerIds, LocalizationRecords, Error));
	TestEqual(
		TEXT("GameplayTagQuery retains a distinct runtime type"),
		QueryAsset->Nodes[1].BranchCases[0].Condition.TypeTag,
		NKMDialogueTags::Condition_GameplayTagQuery.GetTag());
	TestTrue(
		TEXT("GameplayTagQuery all tags compile"),
		QueryAsset->Nodes[1].BranchCases[0].Condition.AllTags.HasTagExact(
			NKMDialogueTags::Emotion_Happy.GetTag()));
	TestEqual(
		TEXT("Branch default target compiles"),
		QueryAsset->Nodes[1].DefaultNodeId,
		FName(TEXT("Node.End")));

	const FString ChoiceSource = TEXT(R"JSON(
{
  "schemaVersion": 4,
  "dialogueId": "Test.Compiler.Choice",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "NKM.Dialogue.Presentation.Standard",
    "enterCueTag": "NKM.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "NKM.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.Choice" },
    {
      "nodeId": "Node.Choice",
      "type": "Choice",
      "choices": [
        { "choiceId": "Option.Accept", "text": { "textId": "Choice.Accept", "source": "수락한다" }, "target": "Node.End" },
        { "choiceId": "Option.Decline", "text": { "textId": "Choice.Decline", "source": "거절한다" }, "target": "Node.End" }
      ]
    },
    { "nodeId": "Node.End", "type": "End" }
  ]
}
)JSON");
	UNKMDialogueScriptDataAsset* ChoiceAsset = NewObject<UNKMDialogueScriptDataAsset>();
	SpeakerIds.Reset();
	LocalizationRecords.Reset();
	Error.Reset();
	TestTrue(TEXT("schema v4 player Choice parses"), FNKMDialogueCompiler::ParseSource(
		ChoiceSource, Rule, *ChoiceAsset, SpeakerIds, LocalizationRecords, Error));
	TestEqual(TEXT("Choice node compiles two options"), ChoiceAsset->Nodes[1].Choices.Num(), 2);
	TestEqual(TEXT("Choice option target compiles"),
		ChoiceAsset->Nodes[1].Choices[0].TargetNodeId, FName(TEXT("Node.End")));
	TestEqual(TEXT("Choice option emits localization records"), LocalizationRecords.Num(), 2);
	TestEqual(TEXT("Choice metadata retains option identity"),
		LocalizationRecords[0].ChoiceId, FName(TEXT("Option.Accept")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueCompilerValidationTest,
	"NetKarma.Dialogue.Compiler.RejectsInvalidGraphAndHashesDeterministically",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueCompilerValidationTest::RunTest(const FString& Parameters)
{
	FNKMDialogueRule Rule;
	Rule.Id = TEXT("TestRule");
	Rule.LocalizationDomain = TEXT("NKM.Dialogue");
	Rule.SchemaPath = TEXT("Config/Dialogue/NKMDialogue.schema.json");

	const FString InvalidSource = TEXT(R"JSON(
{
  "schemaVersion": 4,
  "dialogueId": "Test.Invalid",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "NKM.Dialogue.Presentation.Standard",
    "enterCueTag": "NKM.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "NKM.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.Missing" },
    { "nodeId": "Node.End", "type": "End" }
  ]
}
)JSON");

	UNKMDialogueScriptDataAsset* Asset = NewObject<UNKMDialogueScriptDataAsset>();
	TArray<FName> SpeakerIds;
	TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
	FString Error;
	TestFalse(TEXT("Missing graph target is rejected"), FNKMDialogueCompiler::ParseSource(
		InvalidSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestTrue(TEXT("Validation identifies missing target"), Error.Contains(TEXT("missing target")));

	const FString HashA = FNKMDialogueCompiler::ComputeSourceHash(TEXT("same source"));
	const FString HashB = FNKMDialogueCompiler::ComputeSourceHash(TEXT("same source"));
	const FString HashC = FNKMDialogueCompiler::ComputeSourceHash(TEXT("changed source"));
	TestEqual(TEXT("Equal sources have equal hashes"), HashA, HashB);
	TestNotEqual(TEXT("Changed source changes hash"), HashA, HashC);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueExtendedAuthoringTest,
	"NetKarma.Dialogue.Compiler.ExtendedAuthoringAndSemanticValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueExtendedAuthoringTest::RunTest(const FString& Parameters)
{
	FNKMDialogueRule Rule;
	Rule.Id = TEXT("TestRule");
	Rule.LocalizationDomain = TEXT("NKM.Dialogue");
	Rule.SchemaPath = TEXT("Config/Dialogue/NKMDialogue.schema.json");

	const FString ExtendedSource = TEXT(R"JSON(
{
  "schemaVersion": 4,
  "dialogueId": "Test.Extended",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "NKM.Dialogue.Presentation.Standard",
    "enterCueTag": "NKM.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "NKM.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.Line" },
    {
      "nodeId": "Node.Line",
      "type": "Line",
      "speakerId": "Speaker.Test",
      "text": { "textId": "Text.Extended.001", "source": "확장 대사" },
      "presentation": { "emotion": "NKM.Dialogue.Emotion.Neutral" },
      "voiceAsset": "/Game/Audio/VO_Test.VO_Test",
      "minimumDisplaySeconds": 1.5,
      "next": "Node.Action"
    },
    {
      "nodeId": "Node.Action",
      "type": "Action",
      "actionId": "Quest.Accept",
      "parameters": { "QuestId": "Quest.Intro" },
      "next": "Node.SubDialogue"
    },
    {
      "nodeId": "Node.SubDialogue",
      "type": "SubDialogue",
      "asset": "/Game/Dialogue/DA_Sub.DA_Sub",
      "next": "Node.Return"
    },
    { "nodeId": "Node.Return", "type": "Return" }
  ]
}
)JSON");
	UNKMDialogueScriptDataAsset* Asset = NewObject<UNKMDialogueScriptDataAsset>();
	TArray<FName> SpeakerIds;
	TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
	FString Error;
	TestTrue(TEXT("Voice, Action, SubDialogue, and Return parse"), FNKMDialogueCompiler::ParseSource(
		ExtendedSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestEqual(TEXT("Extended graph node count"), Asset->Nodes.Num(), 5);
	TestEqual(TEXT("Voice path compiles"), Asset->Nodes[1].VoiceAsset.ToString(), FString(TEXT("/Game/Audio/VO_Test.VO_Test")));
	TestEqual(TEXT("Voice minimum display duration compiles"), Asset->Nodes[1].MinimumDisplaySeconds, 1.5f);
	TestEqual(TEXT("Action identity compiles"), Asset->Nodes[2].ActionId, FName(TEXT("Quest.Accept")));
	TestEqual(TEXT("Action parameter compiles"), Asset->Nodes[2].ActionData[0].NameValue, FName(TEXT("Quest.Intro")));
	TestEqual(TEXT("SubDialogue asset compiles"), Asset->Nodes[3].SubDialogueAsset.ToString(), FString(TEXT("/Game/Dialogue/DA_Sub.DA_Sub")));
	TestEqual(TEXT("Return node compiles"), Asset->Nodes[4].Type, ENKMDialogueNodeType::Return);

	const FString UnreachableSource = ExtendedSource.Replace(
		TEXT("    { \"nodeId\": \"Node.Return\", \"type\": \"Return\" }"),
		TEXT("    { \"nodeId\": \"Node.Return\", \"type\": \"Return\" },\n    { \"nodeId\": \"Node.Orphan\", \"type\": \"End\" }"));
	Asset = NewObject<UNKMDialogueScriptDataAsset>();
	Error.Reset();
	TestFalse(TEXT("Unreachable node is rejected"), FNKMDialogueCompiler::ParseSource(
		UnreachableSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestTrue(TEXT("Unreachable diagnostic identifies reachability"), Error.Contains(TEXT("cannot be reached")));

	const FString LoopSource = TEXT(R"JSON(
{
  "schemaVersion": 4,
  "dialogueId": "Test.Loop",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "NKM.Dialogue.Presentation.Standard",
    "enterCueTag": "NKM.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "NKM.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.A" },
    { "nodeId": "Node.A", "type": "Jump", "target": "Node.B" },
    { "nodeId": "Node.B", "type": "Jump", "target": "Node.A" }
  ]
}
)JSON");
	Asset = NewObject<UNKMDialogueScriptDataAsset>();
	Error.Reset();
	TestFalse(TEXT("Graph without a terminating route is rejected"), FNKMDialogueCompiler::ParseSource(
		LoopSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestTrue(TEXT("Non-terminating diagnostic identifies missing terminal path"), Error.Contains(TEXT("no path to End or Return")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueFormatBindingCompilerTest,
	"NetKarma.Dialogue.Compiler.ParsesTypedFormatBindings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueFormatBindingCompilerTest::RunTest(const FString& Parameters)
{
	FNKMDialogueRule Rule;
	Rule.Id = TEXT("TestRule");
	Rule.LocalizationDomain = TEXT("NKM.Dialogue");
	Rule.SchemaPath = TEXT("Config/Dialogue/NKMDialogue.schema.json");

	const FString Source = TEXT(R"JSON(
{
  "schemaVersion": 5,
  "dialogueId": "Test.Format",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "NKM.Dialogue.Presentation.Standard",
    "enterCueTag": "NKM.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "NKM.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.Line" },
    {
      "nodeId": "Node.Line",
      "type": "Line",
      "speakerId": "Speaker.Test",
      "text": {
        "textId": "Text.Format.001",
        "source": "Hello {PlayerName}, {Count} {Count}|plural(one=item,other=items)",
        "arguments": [
          { "name": "PlayerName", "type": "FText", "provider": "Player", "key": "DisplayName" },
          { "name": "Count", "type": "int64", "provider": "Dialogue", "key": "ItemCount" }
        ]
      },
      "presentation": { "emotion": "NKM.Dialogue.Emotion.Neutral" },
      "next": "Node.End"
    },
    { "nodeId": "Node.End", "type": "End" }
  ]
}
)JSON");

	UNKMDialogueScriptDataAsset* Asset = NewObject<UNKMDialogueScriptDataAsset>();
	TArray<FName> SpeakerIds;
	TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
	FString Error;
	TestTrue(TEXT("Schema v5 typed format bindings parse"), FNKMDialogueCompiler::ParseSource(
		Source, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestEqual(TEXT("Two format bindings compile"), Asset->Nodes[1].FormatBindings.Num(), 2);
	TestEqual(TEXT("Provider id compiles"), Asset->Nodes[1].FormatBindings[0].ProviderId, FName(TEXT("Player")));
	TestEqual(TEXT("Integer type compiles"), Asset->Nodes[1].FormatBindings[1].ArgumentType,
		ENKMTextFormatArgumentType::Integer);

	const FString MismatchedSource = Source.Replace(TEXT("\"name\": \"Count\""), TEXT("\"name\": \"Other\""));
	Asset = NewObject<UNKMDialogueScriptDataAsset>();
	Error.Reset();
	TestFalse(TEXT("Binding names must match source placeholders"), FNKMDialogueCompiler::ParseSource(
		MismatchedSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestTrue(TEXT("Mismatch diagnostic mentions format arguments"), Error.Contains(TEXT("format arguments"), ESearchCase::IgnoreCase));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
