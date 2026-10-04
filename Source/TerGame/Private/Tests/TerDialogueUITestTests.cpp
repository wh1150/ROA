#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "UI/Tests/TerDialogueUITestActor.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueUITestAuthoring, "Ter.Dialogue.UITest.AuthoredGraphCoverage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueUITestAuthoring::RunTest(const FString& Parameters)
{
	TSet<ETerDialogueNodeType> Types;
	for (const FString Name : {TEXT("UITestAllNodes"), TEXT("UITestChild"), TEXT("UITestNested"), TEXT("UITestTimeout"), TEXT("UITestResult")})
	{
		const FString Path = FString::Printf(TEXT("/Game/Ter/Localization/Dialogue/Scripts/PDA_TerDialogue_%s.PDA_TerDialogue_%s"), *Name, *Name);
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
#endif
