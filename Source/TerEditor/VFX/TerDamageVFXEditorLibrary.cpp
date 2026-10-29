#include "TerDamageVFXEditorLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraScriptSource.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeFunctionCall.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "ScopedTransaction.h"

bool UTerDamageVFXEditorLibrary::BindDamageVFXFloat(UNiagaraSystem* System, int32 EmitterIndex,
	FString ModuleName, FName InputName, FName UserParameter, float DefaultValue)
{
	if (!System || !System->GetEmitterHandles().IsValidIndex(EmitterIndex)
		|| !UserParameter.ToString().StartsWith(TEXT("User."))) return false;
	auto* Data = System->GetEmitterHandles()[EmitterIndex].GetEmitterData();
	auto* Source = Data ? Cast<UNiagaraScriptSource>(Data->GraphSource) : nullptr;
	if (!Source || !Source->NodeGraph) return false;
	TArray<UNiagaraNodeFunctionCall*> Functions;
	Source->NodeGraph->GetNodesOfClass(Functions);
	UNiagaraNodeFunctionCall* Function = nullptr;
	for (auto* Node : Functions)
	{
		if (Node->GetFunctionName() == ModuleName) { Function = Node; break; }
	}
	if (!Function) return false;
	const auto FindMapInput = [](const UEdGraphNode* Node) -> UEdGraphPin*
	{
		for (UEdGraphPin* Candidate : Node->Pins)
		{
			if (Candidate->Direction == EGPD_Input && Candidate->PinType.PinSubCategoryObject == FNiagaraTypeDefinition::GetParameterMapStruct()) return Candidate;
		}
		return nullptr;
	};
	const UEdGraphPin* FunctionMap = FindMapInput(Function);
	if (!FunctionMap || FunctionMap->LinkedTo.Num() != 1) return false;
	const FScopedTransaction Transaction(NSLOCTEXT("DamageVFX", "Bind", "Bind damage VFX user parameter"));
	System->Modify();
	Source->NodeGraph->Modify();
	Function->Modify();
	const FNiagaraTypeDefinition Type = FNiagaraTypeDefinition::GetFloatDef();
	const FNiagaraVariable Variable(Type, UserParameter);
	System->GetExposedParameters().SetParameterValue<float>(DefaultValue, Variable, true);
	const auto Alias = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
		FNiagaraParameterHandle::CreateModuleParameterHandle(InputName), Function);
	UEdGraphPin& Pin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
		*Function, Alias, Type, FGuid(), FGuid());
	// Authoring targets are plain float inputs (SpawnRate/curve scale), with no dynamic input to replace.
	const UEdGraphPin* OverrideMap = FindMapInput(Pin.GetOwningNode());
	if (!OverrideMap || OverrideMap->LinkedTo.Num() != 1 || !Pin.LinkedTo.IsEmpty()) return false;
	TSet<FNiagaraVariableBase> KnownParameters;
	KnownParameters.Add(Variable);
	FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(Pin, Variable, KnownParameters);
	Source->NodeGraph->NotifyGraphChanged();
	System->RequestCompile(false);
	System->MarkPackageDirty();
	return true;
}
