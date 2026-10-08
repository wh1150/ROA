#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "EdGraph/EdGraphPin.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TerDialogueCompiler.h"
#include "TerDialogueGraphEditorTypes.h"
#include "TerDialogueProviderDiscovery.h"
#include "TerDialogueTranslationStatus.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationValidator.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueProviderDiscoveryTest,
	"Ter.Dialogue.Editor.DiscoversProviderBlueprints",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueProviderDiscoveryTest::RunTest(const FString& Parameters)
{
	TArray<FTerDialogueProviderCandidate> Candidates;
	FTerDialogueProviderDiscovery::GetProviderCandidates(Candidates);
	const FTerDialogueProviderCandidate* TestProvider = Candidates.FindByPredicate([](
		const FTerDialogueProviderCandidate& Candidate)
	{
		return Candidate.ProviderClass.ToSoftObjectPath().ToString()
			== TEXT("/Game/Ter/UI/Dialogue/BP_TestProvider.BP_TestProvider_C");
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
	FTerDialogueTranslationStatusTest,
	"Ter.Dialogue.Localization.ResolvesNodeTranslationStatus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueTranslationStatusTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationTextIndex Index;
	Index.NativeCulture = TEXT("ko");
	FNKMLocalizationIndexedText& Entry = Index.Entries.AddDefaulted_GetRef();
	Entry.Namespace = TEXT("Ter.Dialogue");
	Entry.Key = TEXT("Dialogue.Test.Line");
	Entry.SourceString = TEXT("원문");
	Entry.Translations.Add({TEXT("en"), TEXT("Source"), ENKMLocalizationTranslationState::Translated});

	const FTerDialogueTranslationStatus Translated = FTerDialogueTranslationStatusResolver::Resolve(
		Index, TEXT("Ter.Dialogue"), TEXT("Dialogue.Test.Line"), TEXT("원문"), TEXT("en"));
	TestEqual(TEXT("Matching translation is complete"), Translated.State, ETerDialogueTranslationStatus::Translated);

	const FTerDialogueTranslationStatus Stale = FTerDialogueTranslationStatusResolver::Resolve(
		Index, TEXT("Ter.Dialogue"), TEXT("Dialogue.Test.Line"), TEXT("변경된 원문"), TEXT("en"));
	TestEqual(TEXT("Changed graph source is stale before save/compile"), Stale.State, ETerDialogueTranslationStatus::Stale);

	const FTerDialogueTranslationStatus NotIndexed = FTerDialogueTranslationStatusResolver::Resolve(
		Index, TEXT("Ter.Dialogue"), TEXT("Dialogue.Test.Unknown"), TEXT("원문"), TEXT("en"));
	TestEqual(TEXT("Unknown TextId is not indexed"), NotIndexed.State, ETerDialogueTranslationStatus::NotIndexed);

	const FTerDialogueTranslationStatus MissingIdentity = FTerDialogueTranslationStatusResolver::Resolve(
		Index, TEXT("Ter.Dialogue"), NAME_None, TEXT("원문"), TEXT("en"));
	TestEqual(TEXT("Empty TextId is reported separately"), MissingIdentity.State, ETerDialogueTranslationStatus::MissingIdentity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueRuleSetTest,
	"Ter.Dialogue.Compiler.LoadsRuleSetAndBuildsPath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueRuleSetTest::RunTest(const FString& Parameters)
{
	FTerDialogueRuleSet RuleSet;
	FString Error;
	TestTrue(TEXT("Project RuleSet loads"), FTerDialogueCompiler::LoadRuleSet(
		TEXT("Config/Dialogue/DialogueRules.json"), RuleSet, Error));
	if (RuleSet.Rules.IsEmpty())
	{
		AddError(FString::Printf(TEXT("RuleSet has no rules: %s"), *Error));
		return true;
	}

	FString AssetPath;
	TestTrue(TEXT("Deterministic output path builds"), FTerDialogueCompiler::BuildOutputAssetPath(
		RuleSet.Rules[0],
		RuleSet.Rules[0].SourceRoot / TEXT("Chapter01/Intro.dialogue.json"),
		AssetPath,
		Error));
	TestEqual(
		TEXT("Project rule respects source directory policy and strips .dialogue"),
		AssetPath,
		(RuleSet.Rules[0].bPreserveSourceSubdirectories ? RuleSet.Rules[0].OutputAssetRoot / TEXT("Chapter01") : RuleSet.Rules[0].OutputAssetRoot)
			/ (RuleSet.Rules[0].AssetNamePrefix + TEXT("Intro.") + RuleSet.Rules[0].AssetNamePrefix + TEXT("Intro")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueProjectSourcesTest,
	"Ter.Dialogue.Compiler.ValidatesProjectSources",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueProjectSourcesTest::RunTest(const FString& Parameters)
{
	FTerDialogueRuleSet RuleSet;
	FString Error;
	if (!TestTrue(TEXT("Project RuleSet loads for source validation"),
		FTerDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), RuleSet, Error)))
	{
		AddError(Error);
		return true;
	}

	int32 ValidatedSourceCount = 0;
	int32 DiscoveredSourceCount = 0;
	for (const FTerDialogueRule& Rule : RuleSet.Rules)
	{
		TArray<FString> SourcePaths;
		if (!FTerDialogueCompiler::DiscoverSources(Rule, SourcePaths, Error))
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
			if (!UTerDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
				SourceText, MigratedSourceText, PendingMigrationCount, MigrationError))
			{
				AddError(FString::Printf(TEXT("%s: migration scan failed: %s"), *SourcePath, *MigrationError));
				continue;
			}
			TestEqual(
				*FString::Printf(TEXT("Project Dialogue source has no pending legacy Choice keys: %s"), *SourcePath),
				PendingMigrationCount,
				0);
			UTerDialogueScriptDataAsset* Asset = NewObject<UTerDialogueScriptDataAsset>();
			TArray<FName> SpeakerIds;
			TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
			Error.Reset();
			if (!FTerDialogueCompiler::ParseSource(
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
	FTerDialogueProjectLocalizationTest,
	"Ter.Dialogue.Localization.ProjectSourcesMatchLocalization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueProjectLocalizationTest::RunTest(const FString& Parameters)
{
	FTerDialogueRuleSet RuleSet;
	FString Error;
	if (!TestTrue(TEXT("Project RuleSet loads for localization validation"),
		FTerDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), RuleSet, Error)))
	{
		AddError(Error);
		return true;
	}

	for (const FTerDialogueRule& Rule : RuleSet.Rules)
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

		TMap<FString, FTerDialogueLocalizationSourceRecord> ExpectedRecords;
		TSet<FString> DialogueIds;
		TArray<FString> SourcePaths;
		if (!FTerDialogueCompiler::DiscoverSources(Rule, SourcePaths, Error))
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

			UTerDialogueScriptDataAsset* Asset = NewObject<UTerDialogueScriptDataAsset>();
			TArray<FName> SpeakerIds;
			TArray<FTerDialogueLocalizationSourceRecord> Records;
			if (!FTerDialogueCompiler::ParseSource(SourceText, Rule, *Asset, SpeakerIds, Records, Error))
			{
				AddError(FString::Printf(TEXT("%s: %s"), *SourcePath, *Error));
				continue;
			}
			DialogueIds.Add(Asset->DialogueId.ToString());
			for (const FTerDialogueLocalizationSourceRecord& Record : Records)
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

		for (const TPair<FString, FTerDialogueLocalizationSourceRecord>& Pair : ExpectedRecords)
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
	FTerDialogueBranchPinTest,
	"Ter.Dialogue.Editor.BuildsOrderedBranchPins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueBranchPinTest::RunTest(const FString& Parameters)
{
	UTerDialogueEdGraphNode* Branch = NewObject<UTerDialogueEdGraphNode>();
	Branch->NodeType = ETerDialogueNodeType::Branch;
	Branch->BranchCases.AddDefaulted_GetRef().CaseId = TEXT("Case.First");
	Branch->BranchCases.AddDefaulted_GetRef().CaseId = TEXT("Case.Second");
	Branch->AllocateDefaultPins();

	TestNotNull(TEXT("First ordered case has a stable output pin"),
		Branch->GetOutputPin(UTerDialogueEdGraphNode::MakeCasePinName(TEXT("Case.First"))));
	TestNotNull(TEXT("Second ordered case has a stable output pin"),
		Branch->GetOutputPin(UTerDialogueEdGraphNode::MakeCasePinName(TEXT("Case.Second"))));
	TestNotNull(TEXT("Branch has a required default output pin"),
		Branch->GetOutputPin(UTerDialogueEdGraphNode::DefaultPinName));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueChoicePinTest,
	"Ter.Dialogue.Editor.BuildsLocalizedChoicePins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueChoicePinTest::RunTest(const FString& Parameters)
{
	UTerDialogueEdGraph* Graph = NewObject<UTerDialogueEdGraph>();
	Graph->Schema = UTerDialogueEdGraphSchema::StaticClass();
	UTerDialogueEdGraphNode* ChoiceNode = NewObject<UTerDialogueEdGraphNode>(Graph);
	ChoiceNode->NodeType = ETerDialogueNodeType::Choice;
	ChoiceNode->NodeId = TEXT("Node.0123456789ABCDEF0123456789ABCDEF");
	FTerDialogueEditorChoice& First = ChoiceNode->Choices.AddDefaulted_GetRef();
	First.ChoiceId = TEXT("Option.Accept");
	First.TextId = TEXT("Node.0123456789ABCDEF0123456789ABCDEF.Text.01");
	First.SourceText = TEXT("수락한다");
	FTerDialogueEditorChoice& Second = ChoiceNode->Choices.AddDefaulted_GetRef();
	Second.ChoiceId = TEXT("Option.Decline");
	Second.TextId = TEXT("Choice.Decline");
	Second.SourceText = TEXT("거절한다");
	Graph->AddNode(ChoiceNode, false, false);
	ChoiceNode->AllocateDefaultPins();

	TestEqual(TEXT("Legacy generated Choice TextId is retained until explicit translation-preserving migration"),
		ChoiceNode->Choices[0].TextId,
		FName(TEXT("Node.0123456789ABCDEF0123456789ABCDEF.Text.01")));
	TestEqual(TEXT("Custom Choice TextId is preserved"),
		ChoiceNode->Choices[1].TextId,
		FName(TEXT("Choice.Decline")));
	TestEqual(TEXT("Loading does not silently migrate localization identity"), ChoiceNode->GetLegacyChoiceTextIdMigrationCount(), 0);
	TestNotNull(TEXT("First choice has a stable output pin"),
		ChoiceNode->GetOutputPin(UTerDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Accept"))));
	TestNotNull(TEXT("Second choice has a stable output pin"),
		ChoiceNode->GetOutputPin(UTerDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Decline"))));

	UTerDialogueEdGraphNode* TargetNode = NewObject<UTerDialogueEdGraphNode>(Graph);
	TargetNode->NodeType = ETerDialogueNodeType::End;
	TargetNode->NodeId = TEXT("Node.Target");
	Graph->AddNode(TargetNode, false, false);
	TargetNode->AllocateDefaultPins();
	UEdGraphPin* OriginalAcceptPin = ChoiceNode->GetOutputPin(
		UTerDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Accept")));
	OriginalAcceptPin->MakeLinkTo(TargetNode->GetInputPin());

	FTerDialogueEditorChoice& Third = ChoiceNode->Choices.AddDefaulted_GetRef();
	Third.SourceText = TEXT("나중에 결정한다");
	FProperty* ChoicesProperty = FindFProperty<FProperty>(
		UTerDialogueEdGraphNode::StaticClass(),
		GET_MEMBER_NAME_CHECKED(UTerDialogueEdGraphNode, Choices));
	FPropertyChangedEvent ChangeEvent(ChoicesProperty, EPropertyChangeType::ArrayAdd);
	ChoiceNode->PostEditChangeProperty(ChangeEvent);

	TestEqual(TEXT("Adding a Choice expands the array"), ChoiceNode->Choices.Num(), 3);
	TestEqual(TEXT("New Choice receives a validator-safe TextId"),
		ChoiceNode->Choices[2].TextId,
		FName(TEXT("Node._0123456789ABCDEF0123456789ABCDEF.Text_03")));
	UEdGraphPin* ReconstructedAcceptPin = ChoiceNode->GetOutputPin(
		UTerDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.Accept")));
	TestNotNull(TEXT("Existing Choice pin survives reconstruction"), ReconstructedAcceptPin);
	TestTrue(TEXT("Existing Choice connection survives reconstruction"),
		ReconstructedAcceptPin && ReconstructedAcceptPin->LinkedTo.Contains(TargetNode->GetInputPin()));
	TestNotNull(TEXT("Added Choice immediately receives an output pin"),
		ChoiceNode->GetOutputPin(UTerDialogueEdGraphNode::MakeChoicePinName(TEXT("Option.03"))));
	const FString ChoiceNodeSourceText = ChoiceNode->GetNodeSourceText().ToString();
	TestTrue(TEXT("Choice node body shows the first Source Text"), ChoiceNodeSourceText.Contains(ChoiceNode->Choices[0].SourceText));
	TestTrue(TEXT("Choice node body shows the second Source Text"), ChoiceNodeSourceText.Contains(ChoiceNode->Choices[1].SourceText));
	TestTrue(TEXT("Choice node body shows the added Source Text"), ChoiceNodeSourceText.Contains(ChoiceNode->Choices[2].SourceText));

	UTerDialogueEdGraphNode* LineNode = NewObject<UTerDialogueEdGraphNode>(Graph);
	LineNode->NodeType = ETerDialogueNodeType::Line;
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
		UTerDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
			LegacyChoiceJson, MigratedJson, MigratedCount, MigrationError));
	TestEqual(TEXT("Exactly one legacy Choice key migrates"), MigratedCount, 1);
	TestTrue(TEXT("Migrated JSON contains validator-safe Choice key"),
		MigratedJson.Contains(TEXT("Node._0123456789ABCDEF0123456789ABCDEF.Text_01")));

	FString RemigratedJson;
	int32 RemigratedCount = 0;
	TestTrue(TEXT("Repeated Choice JSON migration succeeds"),
		UTerDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
			MigratedJson, RemigratedJson, RemigratedCount, MigrationError));
	TestEqual(TEXT("Repeated Choice JSON migration is a no-op"), RemigratedCount, 0);
	TestEqual(TEXT("No-op migration preserves the source byte-for-byte"), RemigratedJson, MigratedJson);
	const FString LegacyLine = TEXT(R"JSON({"nodes":[{"type":"Line","text":{"textId":"Text.0123456789ABCDEF0123456789ABCDEF","source":"Hello"}},{"type":"Line","text":{"textId":"Text.Custom","source":"Custom"}}]})JSON");
	TestTrue(TEXT("Numeric GUID Line key migrates"), UTerDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
		LegacyLine, MigratedJson, MigratedCount, MigrationError));
	TestEqual(TEXT("Only auto GUID key migrated"), MigratedCount, 1);
	TestTrue(TEXT("Line GUID segment gets G prefix"), MigratedJson.Contains(TEXT("Text.G0123456789ABCDEF0123456789ABCDEF")));
	TestTrue(TEXT("Custom Line key preserved"), MigratedJson.Contains(TEXT("Text.Custom")));
	for (int32 Index = 0; Index < 64; ++Index)
	{
		UTerDialogueEdGraphNode* Generated = NewObject<UTerDialogueEdGraphNode>(Graph);
		Generated->NodeType = ETerDialogueNodeType::Line;
		Generated->PostPlacedNewNode();
		Table.Entries = {{Generated->TextId.ToString(), TEXT("Hello"), {}}};
		FNKMLocalizationResult GeneratedResult;
		TestTrue(TEXT("Generated Line GUID key always validates"), FNKMLocalizationValidator::Validate(Document, GeneratedResult));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueCompilerParseTest,
	"Ter.Dialogue.Compiler.ParsesSchemaV4",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueExtendedPoliciesTest,
	"Ter.Dialogue.Compiler.ParsesMessageActionsAndTimedPolicy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueExtendedPoliciesTest::RunTest(const FString& Parameters)
{
	FTerDialogueRule Rule;
	Rule.Id = TEXT("PolicyTest");
	Rule.SchemaPath = TEXT("Config/Dialogue/TerDialogue.schema.json");
	Rule.LocalizationDomain = TEXT("Ter.Dialogue");
	const FString Source = TEXT(R"JSON({"schemaVersion":5,"dialogueId":"PolicyTest","entryNodeId":"Entry","nodes":[
		{"nodeId":"Entry","type":"Entry","next":"Branch"},
		{"nodeId":"Branch","type":"Branch","cases":[{"caseId":"HasState","condition":{"source":"DialogueContextTags","type":"GameplayTag","tag":"Ter.Dialogue.Emotion.Happy"},"target":"Line"}],"default":"End"},
		{"nodeId":"Line","type":"Line","speakerId":"Guide","text":{"textId":"Text.G0123456789ABCDEF0123456789ABCDEF","source":"Hello"},"advancePolicy":"Timed","minimumDisplaySeconds":1,"next":"Action"},
		{"nodeId":"Action","type":"Action","actionTag":"Ter.Dialogue.Action.Request","waitPolicy":"WaitForCompletion","timeoutSeconds":3,"next":"End"},
		{"nodeId":"End","type":"End"}]})JSON");
	UTerDialogueScriptDataAsset* Asset = NewObject<UTerDialogueScriptDataAsset>();
	TArray<FName> Speakers;
	TArray<FTerDialogueLocalizationSourceRecord> Records;
	FString Error;
	const bool bParsed = FTerDialogueCompiler::ParseSource(Source, Rule, *Asset, Speakers, Records, Error);
	TestTrue(TEXT("New policies parse"), bParsed);
	if (!bParsed) { AddError(Error); return false; }
	TestEqual(TEXT("Context source persists"), Asset->Nodes[1].BranchCases[0].Condition.Source, ETerDialogueConditionSource::DialogueContextTags);
	TestEqual(TEXT("Timed policy persists"), Asset->Nodes[2].AdvancePolicy, ETerDialogueAdvancePolicy::Timed);
	TestEqual(TEXT("Message tag persists"), Asset->Nodes[3].ActionTag, FGameplayTag(TerDialogueTags::Action_Request));
	TestEqual(TEXT("Wait policy persists"), Asset->Nodes[3].ActionWaitPolicy, ETerDialogueActionWaitPolicy::WaitForCompletion);
	TestEqual(TEXT("Timeout persists"), Asset->Nodes[3].ActionTimeoutSeconds, 3.0f);
	const FString Invalid = Source.Replace(TEXT("\"minimumDisplaySeconds\":1"), TEXT("\"minimumDisplaySeconds\":0"));
	TestFalse(TEXT("Timed zero duration rejected at compilation"), FTerDialogueCompiler::ParseSource(Invalid, Rule, *Asset, Speakers, Records, Error));
	return true;
}

bool FTerDialogueCompilerParseTest::RunTest(const FString& Parameters)
{
	FTerDialogueRule Rule;
	Rule.Id = TEXT("TestRule");
	Rule.SourceRoot = TEXT("Content/Ter/Dialogue/Source");
	Rule.OutputAssetRoot = TEXT("/Game/Generated/Dialogue");
	Rule.AssetNamePrefix = TEXT("DA_");
	Rule.SchemaPath = TEXT("Config/Dialogue/TerDialogue.schema.json");
	Rule.LocalizationDomain = TEXT("Ter.Dialogue");

	FString StarterSource;
	FString StarterError;
	TestTrue(TEXT("Starter Dialogue JSON is generated"), FTerDialogueCompiler::BuildStarterSource(
		TEXT("Test.NewDialogue"), StarterSource, StarterError));
	UTerDialogueScriptDataAsset* StarterAsset = NewObject<UTerDialogueScriptDataAsset>();
	TArray<FName> StarterSpeakerIds;
	TArray<FTerDialogueLocalizationSourceRecord> StarterLocalizationRecords;
	TestTrue(TEXT("Starter Dialogue JSON passes the project schema"), FTerDialogueCompiler::ParseSource(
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
    "styleTag": "Ter.Dialogue.Presentation.Standard",
    "enterCueTag": "Ter.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "Ter.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.Line" },
    {
      "nodeId": "Node.Line",
      "type": "Line",
      "speakerId": "Speaker.Test",
      "text": { "textId": "Text.Stable.001", "source": "테스트 대사" },
      "presentation": { "emotion": "Ter.Dialogue.Emotion.Neutral", "textFormat": "RichText" },
      "next": "Node.End"
    },
    { "nodeId": "Node.End", "type": "End" }
  ]
}
)JSON");

	UTerDialogueScriptDataAsset* Asset = NewObject<UTerDialogueScriptDataAsset>();
	TArray<FName> SpeakerIds;
	TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
	FString Error;
	TestTrue(TEXT("schema v4 parses"), FTerDialogueCompiler::ParseSource(
		Source, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestEqual(TEXT("Legacy schema v4 input is normalized to the current compiled schema version"),
		Asset->SchemaVersion,
		UTerDialogueScriptDataAsset::SupportedSchemaVersion);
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
    "styleTag": "Ter.Dialogue.Presentation.Standard",
    "enterCueTag": "Ter.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "Ter.Dialogue.Presentation.Standard.Exit.Default"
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
              "all": ["Ter.Dialogue.Emotion.Happy"],
              "none": ["Ter.Dialogue.Emotion.Angry"]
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
	UTerDialogueScriptDataAsset* QueryAsset = NewObject<UTerDialogueScriptDataAsset>();
	SpeakerIds.Reset();
	LocalizationRecords.Reset();
	Error.Reset();
	TestTrue(TEXT("schema v4 query Branch parses"), FTerDialogueCompiler::ParseSource(
		QueryBranchSource, Rule, *QueryAsset, SpeakerIds, LocalizationRecords, Error));
	TestEqual(
		TEXT("GameplayTagQuery retains a distinct runtime type"),
		QueryAsset->Nodes[1].BranchCases[0].Condition.TypeTag,
		TerDialogueTags::Condition_GameplayTagQuery.GetTag());
	TestTrue(
		TEXT("GameplayTagQuery all tags compile"),
		QueryAsset->Nodes[1].BranchCases[0].Condition.AllTags.HasTagExact(
			TerDialogueTags::Emotion_Happy.GetTag()));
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
    "styleTag": "Ter.Dialogue.Presentation.Standard",
    "enterCueTag": "Ter.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "Ter.Dialogue.Presentation.Standard.Exit.Default"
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
	UTerDialogueScriptDataAsset* ChoiceAsset = NewObject<UTerDialogueScriptDataAsset>();
	SpeakerIds.Reset();
	LocalizationRecords.Reset();
	Error.Reset();
	TestTrue(TEXT("schema v4 player Choice parses"), FTerDialogueCompiler::ParseSource(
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
	FTerDialogueCompilerValidationTest,
	"Ter.Dialogue.Compiler.RejectsInvalidGraphAndHashesDeterministically",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueCompilerValidationTest::RunTest(const FString& Parameters)
{
	FTerDialogueRule Rule;
	Rule.Id = TEXT("TestRule");
	Rule.LocalizationDomain = TEXT("Ter.Dialogue");
	Rule.SchemaPath = TEXT("Config/Dialogue/TerDialogue.schema.json");

	const FString InvalidSource = TEXT(R"JSON(
{
  "schemaVersion": 4,
  "dialogueId": "Test.Invalid",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "Ter.Dialogue.Presentation.Standard",
    "enterCueTag": "Ter.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "Ter.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.Missing" },
    { "nodeId": "Node.End", "type": "End" }
  ]
}
)JSON");

	UTerDialogueScriptDataAsset* Asset = NewObject<UTerDialogueScriptDataAsset>();
	TArray<FName> SpeakerIds;
	TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
	FString Error;
	TestFalse(TEXT("Missing graph target is rejected"), FTerDialogueCompiler::ParseSource(
		InvalidSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestTrue(TEXT("Validation identifies missing target"), Error.Contains(TEXT("missing target")));

	const FString HashA = FTerDialogueCompiler::ComputeSourceHash(TEXT("same source"));
	const FString HashB = FTerDialogueCompiler::ComputeSourceHash(TEXT("same source"));
	const FString HashC = FTerDialogueCompiler::ComputeSourceHash(TEXT("changed source"));
	TestEqual(TEXT("Equal sources have equal hashes"), HashA, HashB);
	TestNotEqual(TEXT("Changed source changes hash"), HashA, HashC);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueExtendedAuthoringTest,
	"Ter.Dialogue.Compiler.ExtendedAuthoringAndSemanticValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueExtendedAuthoringTest::RunTest(const FString& Parameters)
{
	FTerDialogueRule Rule;
	Rule.Id = TEXT("TestRule");
	Rule.LocalizationDomain = TEXT("Ter.Dialogue");
	Rule.SchemaPath = TEXT("Config/Dialogue/TerDialogue.schema.json");

	const FString ExtendedSource = TEXT(R"JSON(
{
  "schemaVersion": 4,
  "dialogueId": "Test.Extended",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "Ter.Dialogue.Presentation.Standard",
    "enterCueTag": "Ter.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "Ter.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.Line" },
    {
      "nodeId": "Node.Line",
      "type": "Line",
      "speakerId": "Speaker.Test",
      "text": { "textId": "Text.Extended.001", "source": "확장 대사" },
      "presentation": { "emotion": "Ter.Dialogue.Emotion.Neutral" },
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
	UTerDialogueScriptDataAsset* Asset = NewObject<UTerDialogueScriptDataAsset>();
	TArray<FName> SpeakerIds;
	TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
	FString Error;
	TestTrue(TEXT("Voice, Action, SubDialogue, and Return parse"), FTerDialogueCompiler::ParseSource(
		ExtendedSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestEqual(TEXT("Extended graph node count"), Asset->Nodes.Num(), 5);
	TestEqual(TEXT("Voice path compiles"), Asset->Nodes[1].VoiceAsset.ToString(), FString(TEXT("/Game/Audio/VO_Test.VO_Test")));
	TestEqual(TEXT("Voice minimum display duration compiles"), Asset->Nodes[1].MinimumDisplaySeconds, 1.5f);
	TestEqual(TEXT("Action identity compiles"), Asset->Nodes[2].ActionId, FName(TEXT("Quest.Accept")));
	TestEqual(TEXT("Action parameter compiles"), Asset->Nodes[2].ActionData[0].NameValue, FName(TEXT("Quest.Intro")));
	TestEqual(TEXT("SubDialogue asset compiles"), Asset->Nodes[3].SubDialogueAsset.ToString(), FString(TEXT("/Game/Dialogue/DA_Sub.DA_Sub")));
	TestEqual(TEXT("Return node compiles"), Asset->Nodes[4].Type, ETerDialogueNodeType::Return);

	const FString UnreachableSource = ExtendedSource.Replace(
		TEXT("    { \"nodeId\": \"Node.Return\", \"type\": \"Return\" }"),
		TEXT("    { \"nodeId\": \"Node.Return\", \"type\": \"Return\" },\n    { \"nodeId\": \"Node.Orphan\", \"type\": \"End\" }"));
	Asset = NewObject<UTerDialogueScriptDataAsset>();
	Error.Reset();
	TestFalse(TEXT("Unreachable node is rejected"), FTerDialogueCompiler::ParseSource(
		UnreachableSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestTrue(TEXT("Unreachable diagnostic identifies reachability"), Error.Contains(TEXT("cannot be reached")));

	const FString LoopSource = TEXT(R"JSON(
{
  "schemaVersion": 4,
  "dialogueId": "Test.Loop",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "Ter.Dialogue.Presentation.Standard",
    "enterCueTag": "Ter.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "Ter.Dialogue.Presentation.Standard.Exit.Default"
  },
  "nodes": [
    { "nodeId": "Node.Entry", "type": "Entry", "next": "Node.A" },
    { "nodeId": "Node.A", "type": "Jump", "target": "Node.B" },
    { "nodeId": "Node.B", "type": "Jump", "target": "Node.A" }
  ]
}
)JSON");
	Asset = NewObject<UTerDialogueScriptDataAsset>();
	Error.Reset();
	TestFalse(TEXT("Graph without a terminating route is rejected"), FTerDialogueCompiler::ParseSource(
		LoopSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestTrue(TEXT("Non-terminating diagnostic identifies missing terminal path"), Error.Contains(TEXT("no path to End or Return")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueFormatBindingCompilerTest,
	"Ter.Dialogue.Compiler.ParsesTypedFormatBindings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueFormatBindingCompilerTest::RunTest(const FString& Parameters)
{
	FTerDialogueRule Rule;
	Rule.Id = TEXT("TestRule");
	Rule.LocalizationDomain = TEXT("Ter.Dialogue");
	Rule.SchemaPath = TEXT("Config/Dialogue/TerDialogue.schema.json");

	const FString Source = TEXT(R"JSON(
{
  "schemaVersion": 5,
  "dialogueId": "Test.Format",
  "entryNodeId": "Node.Entry",
  "presentation": {
    "styleTag": "Ter.Dialogue.Presentation.Standard",
    "enterCueTag": "Ter.Dialogue.Presentation.Standard.Enter.Default",
    "exitCueTag": "Ter.Dialogue.Presentation.Standard.Exit.Default"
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
		  { "name": "PlayerName", "type": "FText", "provider": "BP_TestProvider", "key": "PlayerName" },
		  { "name": "Count", "type": "int64", "provider": "BP_TestProvider", "key": "ItemCount" }
        ]
      },
      "presentation": { "emotion": "Ter.Dialogue.Emotion.Neutral" },
      "next": "Node.End"
    },
    { "nodeId": "Node.End", "type": "End" }
  ]
}
)JSON");

	UTerDialogueScriptDataAsset* Asset = NewObject<UTerDialogueScriptDataAsset>();
	TArray<FName> SpeakerIds;
	TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
	FString Error;
	if (!TestTrue(TEXT("Schema v5 typed format bindings parse"), FTerDialogueCompiler::ParseSource(
		Source, Rule, *Asset, SpeakerIds, LocalizationRecords, Error)))
	{
		AddError(Error);
		return false;
	}
	if (!TestEqual(TEXT("Two format bindings compile"), Asset->Nodes[1].FormatBindings.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("Provider id compiles"), Asset->Nodes[1].FormatBindings[0].ProviderId, FName(TEXT("BP_TestProvider")));
	TestEqual(TEXT("Integer type compiles"), Asset->Nodes[1].FormatBindings[1].ArgumentType,
		ENKMTextFormatArgumentType::Integer);
	TestTrue(TEXT("Format argument types are carried into localization records"), LocalizationRecords[0].ArgumentTypes.FindChecked(TEXT("Count")) == ENKMTextFormatArgumentType::Integer);
	const FString WrongModifier = Source.Replace(TEXT("{Count}|plural(one=item,other=items)"), TEXT("{Count}|gender(he,she,they)"));
	TestFalse(TEXT("Compiler rejects a numeric binding feeding gender"), FTerDialogueCompiler::ParseSource(WrongModifier, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));

	const FString MismatchedSource = Source.Replace(TEXT("\"name\": \"Count\""), TEXT("\"name\": \"Other\""));
	Asset = NewObject<UTerDialogueScriptDataAsset>();
	Error.Reset();
	TestFalse(TEXT("Binding names must match source placeholders"), FTerDialogueCompiler::ParseSource(
		MismatchedSource, Rule, *Asset, SpeakerIds, LocalizationRecords, Error));
	TestTrue(TEXT("Mismatch diagnostic mentions format arguments"), Error.Contains(TEXT("format arguments"), ESearchCase::IgnoreCase));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
