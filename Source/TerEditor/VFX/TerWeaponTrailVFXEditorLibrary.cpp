#include "TerWeaponTrailVFXEditorLibrary.h"

#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_Niagara.h"
#include "NiagaraDataInterfaceArrayFloat.h"
#include "NiagaraEmitter.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeAssignment.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraParameterMapHistory.h"
#include "NiagaraRibbonRendererProperties.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraSystem.h"
#include "ScopedTransaction.h"
#include "TransformMotion/TerWeaponTrailComponent.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"

namespace TerWeaponTrailVFXEditor
{
	const TCHAR* SpawnPerUnitPath = TEXT("/Niagara/Modules/Emitter/SpawnPerUnit.SpawnPerUnit");
	const TCHAR* SpawnPerFramePath = TEXT("/Niagara/Modules/Emitter/SpawnPerFrame.SpawnPerFrame");
	const TCHAR* PositionCountPath = TEXT("/Niagara/DynamicInputs/Math/GetPositionArrayCount.GetPositionArrayCount");
	const TCHAR* SelectPositionPath = TEXT("/Niagara/DynamicInputs/Arrays/SelectPositionFromArray.SelectPositionFromArray");
	const TCHAR* SelectFloatPath = TEXT("/Niagara/DynamicInputs/Arrays/SelectFloatFromArray.SelectFloatFromArray");
	const TCHAR* SelectVectorPath = TEXT("/Niagara/DynamicInputs/Arrays/SelectVectorFromArray.SelectVectorFromArray");
	/** ENiagaraArraySamplingMode "Direct Set"; the default (Random) ignores the index. */
	const TCHAR* DirectSetSampling = TEXT("NewEnumerator1");
	const TCHAR* ExecIndexPath = TEXT("/Niagara/DynamicInputs/Execution/ReturnExecIndex.ReturnExecIndex");

	struct FInput
	{
		FNiagaraVariable Variable;
		UEdGraphPin* Pin = nullptr;
	};

	/** Override pin for one stack input of FunctionCall, matched by a name predicate. */
	bool FindInput(UNiagaraNodeFunctionCall& FunctionCall, TFunctionRef<bool(const FNiagaraVariable&)> Match,
		FInput& Out, FString& Report)
	{
		TArray<FNiagaraVariable> Inputs;
		FNiagaraStackGraphUtilities::GetStackFunctionInputs(FunctionCall, Inputs, FCompileConstantResolver(),
			FNiagaraStackGraphUtilities::ENiagaraGetStackFunctionInputPinsOptions::ModuleInputsOnly);
		TArray<FString> Names;
		for (const FNiagaraVariable& Input : Inputs)
		{
			Names.Add(FString::Printf(TEXT("%s(%s)"), *Input.GetName().ToString(), *Input.GetType().GetName()));
			if (!Match(Input))
			{
				continue;
			}
			const FNiagaraParameterHandle Alias = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
				FNiagaraParameterHandle(Input.GetName()), &FunctionCall);
			Out.Variable = Input;
			Out.Pin = &FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
				FunctionCall, Alias, Input.GetType(), FGuid(), FGuid());
			return true;
		}
		Report += FString::Printf(TEXT("  no matching input on %s; inputs: %s\n"),
			*FunctionCall.GetFunctionName(), *FString::Join(Names, TEXT(", ")));
		return false;
	}

	bool NameEndsWith(const FNiagaraVariable& Variable, const TCHAR* Suffix)
	{
		return Variable.GetName().ToString().EndsWith(Suffix, ESearchCase::IgnoreCase);
	}

	/** Clears whatever drives Pin, then wires DynamicInput into it. */
	UNiagaraNodeFunctionCall* SetDynamicInput(UEdGraphPin& Pin, const TCHAR* ScriptPath, FString& Report)
	{
		UNiagaraScript* Script = LoadObject<UNiagaraScript>(nullptr, ScriptPath);
		if (!Script)
		{
			Report += FString::Printf(TEXT("  missing script %s\n"), ScriptPath);
			return nullptr;
		}
		if (!Pin.LinkedTo.IsEmpty())
		{
			Report += FString::Printf(TEXT("  %s was already driven; leaving it\n"), *Pin.PinName.ToString());
			return nullptr;
		}
		UNiagaraNodeFunctionCall* Node = nullptr;
		FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(Pin, Script, Node);
		if (!Node)
		{
			Report += FString::Printf(TEXT("  could not attach %s\n"), ScriptPath);
		}
		return Node;
	}

	bool LinkUserArray(UNiagaraNodeFunctionCall& DynamicInput, const FNiagaraVariable& UserVariable, FString& Report)
	{
		FInput ArrayInput;
		if (!FindInput(DynamicInput, [&](const FNiagaraVariable& Variable)
			{
				return Variable.GetType().IsDataInterface();
			}, ArrayInput, Report))
		{
			return false;
		}
		TSet<FNiagaraVariableBase> Known;
		Known.Add(UserVariable);
		FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(*ArrayInput.Pin, UserVariable, Known);
		return true;
	}

	/** Select<Type>FromArray(UserArray, Index = ExecIndex) wired into Pin. */
	bool WireSelectByExecIndex(UEdGraphPin& Pin, const TCHAR* SelectPath, const FNiagaraVariable& UserArray, FString& Report)
	{
		UNiagaraNodeFunctionCall* Select = SetDynamicInput(Pin, SelectPath, Report);
		if (!Select || !LinkUserArray(*Select, UserArray, Report))
		{
			return false;
		}
		// Static switch: read the element at Index rather than a random one.
		bool bSwitchSet = false;
		for (UEdGraphPin* SwitchPin : Select->Pins)
		{
			if (SwitchPin && SwitchPin->Direction == EGPD_Input && SwitchPin->PinName == TEXT("Array Sampling Mode"))
			{
				Select->Modify();
				SwitchPin->Modify();
				SwitchPin->DefaultValue = DirectSetSampling;
				Select->MarkNodeRequiresSynchronization(TEXT("TerWeaponTrailVFX"), true);
				bSwitchSet = true;
			}
		}
		if (!bSwitchSet)
		{
			Report += FString::Printf(TEXT("  no Array Sampling Mode switch on %s\n"), *Select->GetFunctionName());
			return false;
		}
		FInput Index;
		if (!FindInput(*Select, [](const FNiagaraVariable& Variable)
			{
				return Variable.GetType() == FNiagaraTypeDefinition::GetIntDef() &&
					Variable.GetName().ToString().Contains(TEXT("Index"), ESearchCase::IgnoreCase);
			}, Index, Report))
		{
			return false;
		}
		return SetDynamicInput(*Index.Pin, ExecIndexPath, Report) != nullptr;
	}
}

namespace TerWeaponTrailVFXEditor
{
	FVersionedNiagaraEmitterData* FindEmitter(UNiagaraSystem* System, const FString& EmitterName, UNiagaraGraph*& OutGraph,
		FString& Report)
	{
		OutGraph = nullptr;
		const FNiagaraEmitterHandle* Handle = System ? System->GetEmitterHandles().FindByPredicate([&](const FNiagaraEmitterHandle& Candidate)
		{
			return Candidate.GetName().ToString().Equals(EmitterName, ESearchCase::IgnoreCase) ||
				Candidate.GetUniqueInstanceName().Equals(EmitterName, ESearchCase::IgnoreCase);
		}) : nullptr;
		FVersionedNiagaraEmitterData* Data = Handle ? Handle->GetEmitterData() : nullptr;
		UNiagaraScriptSource* Source = Data ? Cast<UNiagaraScriptSource>(Data->GraphSource) : nullptr;
		OutGraph = Source ? Source->NodeGraph : nullptr;
		if (!OutGraph)
		{
			Report += FString::Printf(TEXT("Emitter '%s' not found or has no graph\n"), *EmitterName);
			return nullptr;
		}
		return Data;
	}
}

bool UTerWeaponTrailVFXEditorLibrary::AddBladeSideFacing(UNiagaraSystem* System, FString EmitterName, FString& OutReport)
{
	using namespace TerWeaponTrailVFXEditor;
	UNiagaraGraph* Graph = nullptr;
	FVersionedNiagaraEmitterData* Data = FindEmitter(System, EmitterName, Graph, OutReport);
	UNiagaraNodeOutput* ParticleSpawn = Graph ? Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleSpawnScript) : nullptr;
	if (!Data || !ParticleSpawn)
	{
		return false;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("TerWeaponTrailVFX", "Side", "Per-sample ribbon side vector"));
	System->Modify();
	Graph->Modify();

	// The User array is system-wide, so "already wired" is judged per emitter: by its ribbon renderers' facing mode.
	bool bAllSideVector = true;
	bool bHasRibbon = false;
	for (const UNiagaraRendererProperties* Renderer : Data->GetRenderers())
	{
		if (const UNiagaraRibbonRendererProperties* Ribbon = Cast<UNiagaraRibbonRendererProperties>(Renderer))
		{
			bHasRibbon = true;
			bAllSideVector &= Ribbon->FacingMode == ENiagaraRibbonFacingMode::CustomSideVector;
		}
	}
	if (!bHasRibbon || bAllSideVector)
	{
		OutReport += FString::Printf(TEXT("%s: %s; skipped\n"), *EmitterName,
			bHasRibbon ? TEXT("already CustomSideVector") : TEXT("no ribbon renderer"));
		return bHasRibbon;
	}
	const FNiagaraVariable SideArray(FNiagaraTypeDefinition(UNiagaraDataInterfaceArrayFloat3::StaticClass()),
		UTerWeaponTrailComponent::BladeSideSamplesParameter);
	const bool bAdded = System->GetExposedParameters().AddParameter(SideArray, true, true);
	OutReport += FString::Printf(TEXT("User BladeSideSamples: %s\n"), bAdded ? TEXT("added") : TEXT("exists"));

	const FNiagaraVariable Facing(FNiagaraTypeDefinition::GetVec3Def(), TEXT("Particles.RibbonFacing"));
	UNiagaraNodeFunctionCall* Assignment = FNiagaraStackGraphUtilities::AddParameterModuleToStack(
		{Facing}, *ParticleSpawn, INDEX_NONE, {FString()});
	FInput FacingInput;
	const bool bOk = Assignment
		&& FindInput(*Assignment, [](const FNiagaraVariable& Variable) { return NameEndsWith(Variable, TEXT("RibbonFacing")); }, FacingInput, OutReport)
		&& WireSelectByExecIndex(*FacingInput.Pin, SelectVectorPath, SideArray, OutReport);
	OutReport += FString::Printf(TEXT("Set Parameters (RibbonFacing): %s\n"), bOk ? TEXT("ok") : TEXT("FAILED"));

	// RibbonFacing is now the width direction (the blade), not a face normal.
	for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
	{
		if (UNiagaraRibbonRendererProperties* Ribbon = Cast<UNiagaraRibbonRendererProperties>(Renderer))
		{
			Ribbon->Modify();
			Ribbon->FacingMode = ENiagaraRibbonFacingMode::CustomSideVector;
			Ribbon->PostEditChange();
			OutReport += FString::Printf(TEXT("%s: FacingMode = CustomSideVector\n"), *Ribbon->GetName());
		}
	}
	Graph->NotifyGraphChanged();
	System->RequestCompile(false);
	System->MarkPackageDirty();
	return bOk;
}

bool UTerWeaponTrailVFXEditorLibrary::ConvertRibbonToBladeSamples(UNiagaraSystem* System, FString EmitterName, FString& OutReport)
{
	using namespace TerWeaponTrailVFXEditor;
	OutReport.Reset();
	UNiagaraGraph* Graph = nullptr;
	FVersionedNiagaraEmitterData* Data = FindEmitter(System, EmitterName, Graph, OutReport);
	if (!Data)
	{
		return false;
	}
	UNiagaraNodeOutput* EmitterUpdate = Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::EmitterUpdateScript);
	UNiagaraNodeOutput* ParticleSpawn = Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleSpawnScript);
	if (!EmitterUpdate || !ParticleSpawn)
	{
		OutReport = TEXT("Emitter Update or Particle Spawn output node missing");
		return false;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("TerWeaponTrailVFX", "Convert", "Convert ribbon to blade samples"));
	System->Modify();
	Graph->Modify();

	// 1. User arrays the trail component writes every update.
	const FNiagaraTypeDefinition PositionArrayType(UNiagaraDataInterfaceArrayPosition::StaticClass());
	const FNiagaraTypeDefinition FloatArrayType(UNiagaraDataInterfaceArrayFloat::StaticClass());
	const FNiagaraVariable BaseArray(PositionArrayType, UTerWeaponTrailComponent::BladeBaseSamplesParameter);
	const FNiagaraVariable TipArray(PositionArrayType, UTerWeaponTrailComponent::BladeTipSamplesParameter);
	const FNiagaraVariable AgeArray(FloatArrayType, UTerWeaponTrailComponent::BladeSampleAgesParameter);
	for (const FNiagaraVariable& Variable : {BaseArray, TipArray, AgeArray})
	{
		const bool bAdded = System->GetExposedParameters().AddParameter(Variable, true, true);
		OutReport += FString::Printf(TEXT("User %s: %s\n"), *Variable.GetName().ToString(), bAdded ? TEXT("added") : TEXT("exists"));
	}

	// 2. Stop following the socket; 3. spawn exactly one particle per sample.
	TArray<UNiagaraNodeFunctionCall*> Functions;
	Graph->GetNodesOfClass(Functions);
	bool bHasSpawnPerFrame = false;
	for (UNiagaraNodeFunctionCall* Function : Functions)
	{
		const FString ScriptPath = Function->FunctionScript ? Function->FunctionScript->GetPathName() : FString();
		if (ScriptPath == SpawnPerUnitPath && Function->GetDesiredEnabledState() != ENodeEnabledState::Disabled)
		{
			FNiagaraStackGraphUtilities::SetModuleIsEnabled(*Function, false);
			OutReport += FString::Printf(TEXT("Disabled %s\n"), *Function->GetFunctionName());
		}
		bHasSpawnPerFrame |= ScriptPath == SpawnPerFramePath;
	}
	bool bOk = true;
	if (bHasSpawnPerFrame)
	{
		OutReport += TEXT("SpawnPerFrame already present; not adding another\n");
	}
	else
	{
		UNiagaraScript* SpawnPerFrame = LoadObject<UNiagaraScript>(nullptr, SpawnPerFramePath);
		UNiagaraNodeFunctionCall* Spawn = SpawnPerFrame
			? FNiagaraStackGraphUtilities::AddScriptModuleToStack(SpawnPerFrame, *EmitterUpdate) : nullptr;
		FInput Count;
		UNiagaraNodeFunctionCall* CountInput = nullptr;
		bOk = Spawn && FindInput(*Spawn, [](const FNiagaraVariable& Variable)
			{
				return NameEndsWith(Variable, TEXT("Spawn Count"));
			}, Count, OutReport)
			&& (CountInput = SetDynamicInput(*Count.Pin, PositionCountPath, OutReport)) != nullptr
			&& LinkUserArray(*CountInput, TipArray, OutReport);
		OutReport += FString::Printf(TEXT("SpawnPerFrame + count: %s\n"), bOk ? TEXT("ok") : TEXT("FAILED"));
	}

	// 4. Place and pre-age each particle from its sample, after Initialize Particle.
	if (bOk)
	{
		const FNiagaraVariable Position(FNiagaraTypeDefinition::GetPositionDef(), TEXT("Particles.Position"));
		const FNiagaraVariable Age(FNiagaraTypeDefinition::GetFloatDef(), TEXT("Particles.Age"));
		UNiagaraNodeAssignment* Assignment = FNiagaraStackGraphUtilities::AddParameterModuleToStack(
			{Position, Age}, *ParticleSpawn, INDEX_NONE, {FString(), FString()});
		UNiagaraNodeFunctionCall* AssignmentCall = Assignment;
		FInput PositionInput, AgeInput;
		bOk = AssignmentCall
			&& FindInput(*AssignmentCall, [](const FNiagaraVariable& Variable) { return NameEndsWith(Variable, TEXT("Position")); }, PositionInput, OutReport)
			&& WireSelectByExecIndex(*PositionInput.Pin, SelectPositionPath, TipArray, OutReport)
			&& FindInput(*AssignmentCall, [](const FNiagaraVariable& Variable) { return NameEndsWith(Variable, TEXT("Age")); }, AgeInput, OutReport)
			&& WireSelectByExecIndex(*AgeInput.Pin, SelectFloatPath, AgeArray, OutReport);
		OutReport += FString::Printf(TEXT("Set Parameters (Position, Age): %s\n"), bOk ? TEXT("ok") : TEXT("FAILED"));
	}

	// Samples carry their own positions and ages; engine spawn interpolation would add a second age offset.
	Data->InterpolatedSpawnMode = ENiagaraInterpolatedSpawnMode::NoInterpolation;
	OutReport += TEXT("InterpolatedSpawnMode = NoInterpolation\n");
	if (bOk)
	{
		bOk = AddBladeSideFacing(System, EmitterName, OutReport);
	}
	Graph->NotifyGraphChanged();
	System->RequestCompile(false);
	System->MarkPackageDirty();
	return bOk;
}
