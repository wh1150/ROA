#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Dialogue/NKMDialogueGameplayTags.h"
#include "Dialogue/NKMDialogueScriptDataAsset.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NKMDialogueCompiler.h"
#include "NKMDialogueGraphEditorTypes.h"
#include "NKMDialogueTranslationStatus.h"
#include "NKMLocalizationSourceReader.h"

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
		TEXT("Content/Dialogue/Source/Chapter01/Intro.dialogue.json"),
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
	TestEqual(TEXT("All discovered Dialogue sources validate as schema v4"),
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
	UNKMDialogueEdGraphNode* ChoiceNode = NewObject<UNKMDialogueEdGraphNode>();
	ChoiceNode->NodeType = ENKMDialogueNodeType::Choice;
	FNKMDialogueEditorChoice& First = ChoiceNode->Choices.AddDefaulted_GetRef();
	First.ChoiceId = TEXT("Option.Accept");
	First.TextId = TEXT("Choice.Accept");
	First.SourceText = TEXT("수락한다");
	FNKMDialogueEditorChoice& Second = ChoiceNode->Choices.AddDefaulted_GetRef();
	Second.ChoiceId = TEXT("Option.Decline");
	Second.TextId = TEXT("Choice.Decline");
	Second.SourceText = TEXT("거절한다");
	ChoiceNode->AllocateDefaultPins();

	TestNotNull(TEXT("First choice has a stable output pin"),
		ChoiceNode->GetOutputPin(UNKMDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Accept"))));
	TestNotNull(TEXT("Second choice has a stable output pin"),
		ChoiceNode->GetOutputPin(UNKMDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Decline"))));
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
	Rule.SourceRoot = TEXT("Content/Dialogue/Source");
	Rule.OutputAssetRoot = TEXT("/Game/Generated/Dialogue");
	Rule.AssetNamePrefix = TEXT("DA_");
	Rule.SchemaPath = TEXT("Config/Dialogue/NKMDialogue.schema.json");
	Rule.LocalizationDomain = TEXT("NKM.Dialogue");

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
	TestEqual(TEXT("Compiled schema version"), Asset->SchemaVersion, 4);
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

#endif // WITH_DEV_AUTOMATION_TESTS
