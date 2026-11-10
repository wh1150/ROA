#include "TerArmorVFXEditorLibrary.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "VFX/TerArmorVFXComponent.h"

bool UTerArmorVFXEditorLibrary::RemoveLegacyArmorVFX(UBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->SimpleConstructionScript) return false;
	USimpleConstructionScript* SCS = Blueprint->SimpleConstructionScript;
	const TArray<USCS_Node*> Nodes = SCS->GetAllNodes();
	if (!Nodes.ContainsByPredicate([](const USCS_Node* Node)
	{
		return Node && Node->GetVariableName() == TEXT("ArmorVFX") && Node->ComponentTemplate
			&& Node->ComponentTemplate->IsA<UTerArmorVFXComponent>();
	})) return false;

	auto IsLegacyComponent = [](const USCS_Node* Node)
	{
		const FString Name = Node->GetVariableName().ToString();
		return Name.StartsWith(TEXT("ArmorDamageVFX_")) || Name.StartsWith(TEXT("ArmorDamageSmoke_"))
			|| Name.StartsWith(TEXT("ArmorDamageSparks_"));
	};
	// Do not silently reparent unrelated user-authored children of a legacy marker.
	for (const USCS_Node* Node : Nodes)
	{
		if (!Node || !IsLegacyComponent(Node)) continue;
		for (const USCS_Node* Child : Node->GetChildNodes())
		{
			if (Child && !IsLegacyComponent(Child)) return false;
		}
	}
	Blueprint->Modify();
	TArray<UEdGraph*> Graphs;
	Blueprint->GetAllGraphs(Graphs);
	for (UEdGraph* Graph : Graphs)
	{
		const TArray<TObjectPtr<UEdGraphNode>> GraphNodes = Graph->Nodes;
		for (UEdGraphNode* Node : GraphNodes)
		{
			if (Node && (Node->GetName().StartsWith(TEXT("ArmorVFX_"))
				|| Node->GetName().StartsWith(TEXT("ArmorDamage_"))))
			{
				FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
			}
		}
	}
	for (int32 Index = Nodes.Num() - 1; Index >= 0; --Index)
	{
		USCS_Node* Node = Nodes[Index];
		if (Node && IsLegacyComponent(Node)) SCS->RemoveNodeAndPromoteChildren(Node);
	}
	FBlueprintEditorUtils::RemoveMemberVariable(Blueprint, TEXT("ArmorDamageVFXTestEnabled"));
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	return true;
}
