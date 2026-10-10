#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "UI/Tests/TerDialogueUITestActor.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Misc/AutomationTest.h"
#include "Dialogue/TerDialogueActionPayload.h"
#include "UI/Tests/TerDialogueUITestPayload.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueUITestAuthoring, "Ter.Dialogue.UITest.AuthoredGraphCoverage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueUITestAuthoring::RunTest(const FString& Parameters)
{
	TSet<ETerDialogueNodeType> Types;
	for (const FString Name : {TEXT("UITestAllNodes"), TEXT("UITestChild"), TEXT("UITestNested"), TEXT("UITestTimeout"), TEXT("UITestResult")})
	{
		const FString Path = FString::Printf(TEXT("/Game/Ter/Localization/Dialogue/Scripts/Test/PDA_TerDialogue_%s.PDA_TerDialogue_%s"), *Name, *Name);
		auto* Script = LoadObject<UTerDialogueScriptDataAsset>(nullptr, *Path);
		if (!TestNotNull(Name + TEXT(" is compiled from source JSON"), Script)) { continue; }
		FText Error;
		const bool Valid = Script->ValidateDialogue(Error);
		TestTrue(Name + TEXT(" passes runtime graph and localization validation: ") + Error.ToString(), Valid);
		for (const auto& Node : Script->Nodes)
		{
			Types.Add(Node.Type);
			if (Node.Type == ETerDialogueNodeType::SubDialogue) { TestNotNull(TEXT("Sub-dialogue asset exists"), Node.SubDialogueAsset.TryLoad()); }
			if (Node.NodeId == TEXT("Root.Forget")) { TestEqual(TEXT("Forget does not wait"), Node.ActionWaitPolicy, ETerDialogueActionWaitPolicy::FireAndForget); }
			if (Node.NodeId == TEXT("Timeout.Move")) { TestEqual(TEXT("Intentional timeout is 0.5 seconds"), Node.ActionTimeoutSeconds, .5f); }
			if (Node.NodeId == TEXT("Root.Choice")) { TestEqual(TEXT("Left, right, default choices"), Node.Choices.Num(), 3); }
		}
	}
	TestEqual(TEXT("All nine node types exist in authored test graphs"), Types.Num(), 9);
	const auto* Defaults = GetDefault<ATerDialogueUITestActor>();
	TestNotNull(TEXT("Cube mesh is visible"), Defaults->Cube->GetStaticMesh().Get());
	TestNotNull(TEXT("Floor mesh exists"), Defaults->Floor->GetStaticMesh().Get());
	TestTrue(TEXT("Point light illuminates the scene"), Defaults->Light->Intensity > 0);
	TestNotNull(TEXT("Dedicated test camera"), Defaults->Camera.Get());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueUIExpandedAuthoring, "Ter.Dialogue.UITest.ExpandedGraphCoverage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueUIExpandedAuthoring::RunTest(const FString& Parameters)
{
	auto* Script = LoadObject<UTerDialogueScriptDataAsset>(nullptr,
		TEXT("/Game/Ter/Localization/Dialogue/Scripts/Test/PDA_TerDialogue_UITestExpandedNodes.PDA_TerDialogue_UITestExpandedNodes"));
	if (!TestNotNull(TEXT("Expanded source is compiled through the normal pipeline"), Script)) { return false; }
	FText Error;
	const bool bValid = Script->ValidateDialogue(Error);
	TestTrue(TEXT("Expanded graph is valid: ") + Error.ToString(), bValid);
	TSet<ETerDialogueNodeType> Types;
	int32 WaitingActions = 0;
	for (const auto& Node : Script->Nodes)
	{
		Types.Add(Node.Type);
		if (Node.Type == ETerDialogueNodeType::Action)
		{
			TestEqual(TEXT("World animation awaits endpoint/cancellation"), Node.ActionWaitPolicy, ETerDialogueActionWaitPolicy::WaitForCompletion);
			TestEqual(TEXT("Typed payload schema version is authored"), Node.ActionPayloadVersion, 1);
			TestEqual(TEXT("Example does not depend on legacy parameters"), Node.ActionData.Num(), 0);
			if (const auto* Move = Node.ActionPayload.GetPtr<FTerDialogueMovePayload>())
			{
				TestEqual(TEXT("Cube target alias survived JSON compilation"), Move->TargetKey, FName(TEXT("Cube")));
				TestEqual(TEXT("JSON movement offset survived as FVector"), Move->Offset,
					FVector(0, Node.NodeId == TEXT("Expanded.JoinCube") ? 250 : 500, 0));
				TestEqual(TEXT("JSON duration survived as float"), Move->Duration, Node.NodeId == TEXT("Expanded.JoinCube") ? 2.f : 3.f);
				TestTrue(TEXT("JSON bool survived"), Move->bRelative);
			}
			else
			{
				const auto* Light = Node.ActionPayload.GetPtr<FTerDialogueUITestLightPayload>();
				if (TestNotNull(TEXT("Light Action carries the custom USTRUCT"), Light))
				{
					TestEqual(TEXT("Light target alias survived"), Light->TargetKey, FName(TEXT("Light")));
					TestEqual(TEXT("JSON light intensity survived as float"), Light->TargetIntensity, Node.NodeId == TEXT("Expanded.JoinLight") ? 5000.f : 18000.f);
					TestEqual(TEXT("JSON light duration survived as float"), Light->Duration, Node.NodeId == TEXT("Expanded.JoinLight") ? 1.f : .5f);
				}
			}
			++WaitingActions;
		}
	}
	for (const auto Type : {ETerDialogueNodeType::Delay, ETerDialogueNodeType::Fork, ETerDialogueNodeType::Parallel,
		ETerDialogueNodeType::Join, ETerDialogueNodeType::Merge, ETerDialogueNodeType::SetUIVisibility})
	{ TestTrue(TEXT("Expanded node is authored: ") + UEnum::GetValueAsString(Type), Types.Contains(Type)); }
	TestEqual(TEXT("Two independent animation requests per parallel group"), WaitingActions, 4);
	TestTrue(TEXT("Test actor implements receiver cancellation/release contract"),
		ATerDialogueUITestActor::StaticClass()->ImplementsInterface(UTerDialogueActionReceiver::StaticClass()));
	return true;
}
#endif
