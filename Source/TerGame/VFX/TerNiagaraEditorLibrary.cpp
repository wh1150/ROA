#include "VFX/TerNiagaraEditorLibrary.h"

#if WITH_EDITOR
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeInput.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraParameterMapHistory.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraScriptVariable.h"
#include "NiagaraSystem.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"

bool UTerNiagaraEditorLibrary::RebuildNiagaraSystem(UNiagaraSystem* System)
{
	if (!System) return false;
	for (FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
	{
		const FVersionedNiagaraEmitterData* Data = Handle.GetInstance().GetEmitterData();
		if (!Data || !Handle.GetIsEnabled()) continue;
		bool bHasRenderer = false;
		for (const UNiagaraRendererProperties* Renderer : Data->GetRenderers())
		{
			bHasRenderer |= Renderer && Renderer->GetIsEnabled();
		}
		if (!bHasRenderer) Handle.SetIsEnabled(false, *System, false);
	}
	System->RequestCompile(true);
	System->WaitForCompilationComplete(true);
	System->MarkPackageDirty();
	return System->IsReadyToRun();
}

namespace TerNiagaraEdit
{
	struct FStage
	{
		const TCHAR* Name;
		ENiagaraScriptUsage Usage;
	};
	const FStage Stages[] = {
		{TEXT("EmitterSpawn"), ENiagaraScriptUsage::EmitterSpawnScript},
		{TEXT("EmitterUpdate"), ENiagaraScriptUsage::EmitterUpdateScript},
		{TEXT("ParticleSpawn"), ENiagaraScriptUsage::ParticleSpawnScript},
		{TEXT("ParticleUpdate"), ENiagaraScriptUsage::ParticleUpdateScript},
	};

	bool ParseStage(const FString& Stage, ENiagaraScriptUsage& OutUsage)
	{
		for (const FStage& S : Stages)
		{
			if (Stage.Equals(S.Name, ESearchCase::IgnoreCase))
			{
				OutUsage = S.Usage;
				return true;
			}
		}
		return false;
	}

	UNiagaraGraph* EmitterGraph(const FNiagaraEmitterHandle& Handle)
	{
		const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
		const UNiagaraScriptSource* Source = Data ? Cast<UNiagaraScriptSource>(Data->GraphSource) : nullptr;
		return Source ? Source->NodeGraph : nullptr;
	}

	// the stage's modules in stack order: walk the parameter map chain back from the output node
	void GetModules(UNiagaraNodeOutput& Output, TArray<UNiagaraNodeFunctionCall*>& OutModules)
	{
		UNiagaraNode* Node = &Output;
		for (int32 Guard = 0; Node && Guard < 1024; ++Guard)
		{
			const UEdGraphPin* MapIn = Node->GetInputPin(0);
			if (!MapIn || MapIn->LinkedTo.IsEmpty() || !MapIn->LinkedTo[0])
			{
				break;
			}
			UNiagaraNode* Previous = Cast<UNiagaraNode>(MapIn->LinkedTo[0]->GetOwningNode());
			if (UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Previous))
			{
				OutModules.Insert(Call, 0);
			}
			if (!Previous || Previous->IsA<UNiagaraNodeInput>())
			{
				break;
			}
			Node = Previous;
		}
	}

	FString ValueString(const FNiagaraTypeDefinition& Type, const uint8* Data)
	{
		if (!Data)
		{
			return TEXT("?");
		}
		auto F = [Data](const int32 I) { float V; FMemory::Memcpy(&V, Data + I * sizeof(float), sizeof(float)); return V; };
		if (Type == FNiagaraTypeDefinition::GetFloatDef())
		{
			return FString::Printf(TEXT("%g"), F(0));
		}
		if (Type == FNiagaraTypeDefinition::GetVec2Def())
		{
			return FString::Printf(TEXT("(%g, %g)"), F(0), F(1));
		}
		if (Type == FNiagaraTypeDefinition::GetVec3Def() || Type == FNiagaraTypeDefinition::GetPositionDef())
		{
			return FString::Printf(TEXT("(%g, %g, %g)"), F(0), F(1), F(2));
		}
		if (Type == FNiagaraTypeDefinition::GetVec4Def() || Type == FNiagaraTypeDefinition::GetColorDef() || Type == FNiagaraTypeDefinition::GetQuatDef())
		{
			return FString::Printf(TEXT("(%g, %g, %g, %g)"), F(0), F(1), F(2), F(3));
		}
		if (Type == FNiagaraTypeDefinition::GetIntDef() || Type.IsEnum())
		{
			int32 V;
			FMemory::Memcpy(&V, Data, sizeof(int32));
			return FString::Printf(TEXT("%d"), V);
		}
		if (Type == FNiagaraTypeDefinition::GetBoolDef())
		{
			int32 V;
			FMemory::Memcpy(&V, Data, sizeof(int32));
			return V ? TEXT("true") : TEXT("false");
		}
		return FString::Printf(TEXT("<%s>"), *Type.GetName());
	}

	void DescribeStore(const FNiagaraParameterStore& Store, const FString& Indent, FString& Out)
	{
		for (const FNiagaraVariableWithOffset& P : Store.ReadParameterVariables())
		{
			Out += FString::Printf(TEXT("%s%s = %s\n"), *Indent, *P.GetName().ToString(),
				*ValueString(P.GetType(), P.Offset != INDEX_NONE ? Store.GetParameterData(P.Offset, P.GetType()) : nullptr));
		}
	}

	UNiagaraScript* StageScript(const FVersionedNiagaraEmitterData& Data, const ENiagaraScriptUsage Usage)
	{
		switch (Usage)
		{
		case ENiagaraScriptUsage::EmitterSpawnScript: return Data.EmitterSpawnScriptProps.Script;
		case ENiagaraScriptUsage::EmitterUpdateScript: return Data.EmitterUpdateScriptProps.Script;
		case ENiagaraScriptUsage::ParticleSpawnScript: return Data.SpawnScriptProps.Script;
		case ENiagaraScriptUsage::ParticleUpdateScript: return Data.UpdateScriptProps.Script;
		default: return nullptr;
		}
	}

	template <typename FuncType>
	FString ForEachEmitterStage(UNiagaraSystem* System, const FString& EmitterName, const FString& Stage, FuncType&& Func)
	{
		ENiagaraScriptUsage Usage;
		if (!System)
		{
			return TEXT("error: no system");
		}
		if (!ParseStage(Stage, Usage))
		{
			return FString::Printf(TEXT("error: unknown stage %s"), *Stage);
		}
		FString Result;
		int32 Matched = 0;
		for (FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			if (!EmitterName.IsEmpty() && Handle.GetName().ToString() != EmitterName)
			{
				continue;
			}
			UNiagaraGraph* Graph = EmitterGraph(Handle);
			UNiagaraNodeOutput* Output = Graph ? Graph->FindEquivalentOutputNode(Usage) : nullptr;
			++Matched;
			Result += FString::Printf(TEXT("%s: %s\n"), *Handle.GetName().ToString(),
				Output ? *Func(Handle, *Graph, *Output, Usage) : TEXT("error: no output node for the stage"));
		}
		if (Matched == 0)
		{
			return FString::Printf(TEXT("error: no emitter %s"), *EmitterName);
		}
		System->RequestCompile(false);
		System->MarkPackageDirty();
		return Result;
	}
}

FString UTerNiagaraEditorLibrary::DescribeNiagaraSystem(UNiagaraSystem* System)
{
	using namespace TerNiagaraEdit;
	if (!System)
	{
		return TEXT("error: no system");
	}
	FString Out = FString::Printf(TEXT("System %s\nUser parameters:\n"), *System->GetPathName());
	DescribeStore(System->GetExposedParameters(), TEXT("  "), Out);
	for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
	{
		const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
		UNiagaraGraph* Graph = EmitterGraph(Handle);
		Out += FString::Printf(TEXT("Emitter %s%s\n"), *Handle.GetName().ToString(), Handle.GetIsEnabled() ? TEXT("") : TEXT(" (disabled)"));
		if (!Data || !Graph)
		{
			continue;
		}
		for (const FStage& S : Stages)
		{
			UNiagaraNodeOutput* Output = Graph->FindEquivalentOutputNode(S.Usage);
			if (!Output)
			{
				continue;
			}
			Out += FString::Printf(TEXT("  [%s]\n"), S.Name);
			TArray<UNiagaraNodeFunctionCall*> Modules;
			GetModules(*Output, Modules);
			for (UNiagaraNodeFunctionCall* Call : Modules)
			{
				Out += FString::Printf(TEXT("    %s%s (%s)\n"), *Call->GetFunctionName(), Call->IsNodeEnabled() ? TEXT("") : TEXT(" (disabled)"),
					*GetNameSafe(Call->FunctionScript));
				// overridden inputs live on the parameter map set node right before the module
				const UEdGraphPin* MapIn = Call->GetInputPin(0);
				const UEdGraphNode* OverrideNode = MapIn && MapIn->LinkedTo.Num() ? MapIn->LinkedTo[0]->GetOwningNode() : nullptr;
				if (OverrideNode && !OverrideNode->IsA<UNiagaraNodeFunctionCall>() && !OverrideNode->IsA<UNiagaraNodeInput>())
				{
					const FString Prefix = Call->GetFunctionName() + TEXT(".");
					for (const UEdGraphPin* Pin : OverrideNode->Pins)
					{
						if (!Pin || Pin->Direction != EGPD_Input || !Pin->PinName.ToString().StartsWith(Prefix))
						{
							continue;
						}
						const UEdGraphPin* Linked = Pin->LinkedTo.Num() ? Pin->LinkedTo[0] : nullptr;
						const UNiagaraNodeFunctionCall* Dynamic = Linked ? Cast<UNiagaraNodeFunctionCall>(Linked->GetOwningNode()) : nullptr;
						Out += FString::Printf(TEXT("      %s <- %s\n"), *Pin->PinName.ToString().RightChop(Prefix.Len()),
							Dynamic ? *FString::Printf(TEXT("dynamic input %s"), *Dynamic->GetFunctionName())
							: Linked ? *FString::Printf(TEXT("link %s"), *Linked->PinName.ToString()) : *FString::Printf(TEXT("value %s"), *Pin->DefaultValue));
					}
				}
			}
			if (const UNiagaraScript* Script = StageScript(*Data, S.Usage))
			{
				Out += TEXT("    local values:\n");
				DescribeStore(Script->RapidIterationParameters, TEXT("      "), Out);
			}
		}
	}
	return Out;
}

FString UTerNiagaraEditorLibrary::SetNiagaraUserFloat(UNiagaraSystem* System, const FName Name, const float Value)
{
	if (!System)
	{
		return TEXT("error: no system");
	}
	System->Modify();
	const FNiagaraVariable Var(FNiagaraTypeDefinition::GetFloatDef(), FName(TEXT("User.") + Name.ToString()));
	FNiagaraUserRedirectionParameterStore& Store = System->GetExposedParameters();
	Store.SetParameterValue(Value, Var, /*bAdd*/ true);
	System->MarkPackageDirty();
	return FString::Printf(TEXT("ok: %s = %g"), *Var.GetName().ToString(), Value);
}

FString UTerNiagaraEditorLibrary::SetNiagaraUserVector(UNiagaraSystem* System, const FName Name, const FVector Value)
{
	if (!System)
	{
		return TEXT("error: no system");
	}
	System->Modify();
	const FNiagaraVariable Var(FNiagaraTypeDefinition::GetVec3Def(), FName(TEXT("User.") + Name.ToString()));
	FNiagaraUserRedirectionParameterStore& Store = System->GetExposedParameters();
	Store.SetParameterValue(FVector3f(Value), Var, /*bAdd*/ true);
	System->MarkPackageDirty();
	return FString::Printf(TEXT("ok: %s = %s"), *Var.GetName().ToString(), *Value.ToString());
}

FString UTerNiagaraEditorLibrary::AddNiagaraModule(UNiagaraSystem* System, const FString& EmitterName, const FString& Stage, UNiagaraScript* Module)
{
	using namespace TerNiagaraEdit;
	if (!Module)
	{
		return TEXT("error: no module");
	}
	if (System)
	{
		System->Modify();
	}
	return ForEachEmitterStage(System, EmitterName, Stage,
		[Module](FNiagaraEmitterHandle&, UNiagaraGraph& Graph, UNiagaraNodeOutput& Output, ENiagaraScriptUsage) -> FString
		{
			TArray<UNiagaraNodeFunctionCall*> Modules;
			GetModules(Output, Modules);
			for (const UNiagaraNodeFunctionCall* Call : Modules)
			{
				if (Call->FunctionScript == Module)
				{
					return FString::Printf(TEXT("ok: already has %s"), *Call->GetFunctionName());
				}
			}
			Graph.Modify();
			UNiagaraNodeFunctionCall* Added = FNiagaraStackGraphUtilities::AddScriptModuleToStack(Module, Output);
			Graph.NotifyGraphChanged();
			return Added ? FString::Printf(TEXT("ok: added %s"), *Added->GetFunctionName()) : FString(TEXT("error: could not add"));
		});
}

FString UTerNiagaraEditorLibrary::LinkNiagaraModuleInput(UNiagaraSystem* System, const FString& EmitterName, const FString& Stage,
	const FString& ModuleName, const FString& InputName, const FName Parameter)
{
	using namespace TerNiagaraEdit;
	if (System)
	{
		System->Modify();
	}
	return ForEachEmitterStage(System, EmitterName, Stage,
		[&ModuleName, &InputName, Parameter](FNiagaraEmitterHandle& Handle, UNiagaraGraph& Graph, UNiagaraNodeOutput& Output,
			const ENiagaraScriptUsage Usage) -> FString
		{
			TArray<UNiagaraNodeFunctionCall*> Modules;
			GetModules(Output, Modules);
			// stack modules first, then any function call of the emitter graph (dynamic inputs inside module inputs)
			for (UEdGraphNode* Node : Graph.Nodes)
			{
				UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node);
				if (Call && !Modules.Contains(Call))
				{
					Modules.Add(Call);
				}
			}
			UNiagaraNodeFunctionCall** Found = Modules.FindByPredicate([&ModuleName](const UNiagaraNodeFunctionCall* Call)
			{
				return Call->GetFunctionName() == ModuleName;
			});
			if (!Found)
			{
				return FString::Printf(TEXT("error: no module %s"), *ModuleName);
			}
			UNiagaraNodeFunctionCall& Call = **Found;
			TArray<FNiagaraVariable> Inputs;
			FNiagaraStackGraphUtilities::GetStackFunctionInputs(Call, Inputs, FCompileConstantResolver(Handle.GetInstance(), Usage),
				FNiagaraStackGraphUtilities::ENiagaraGetStackFunctionInputPinsOptions::AllInputs);
			const FNiagaraVariable* Input = Inputs.FindByPredicate([&InputName](const FNiagaraVariable& V)
			{
				const FString Name = V.GetName().ToString();
				return Name == InputName || Name == TEXT("Module.") + InputName;
			});
			if (!Input)
			{
				FString Names;
				for (const FNiagaraVariable& V : Inputs)
				{
					Names += V.GetName().ToString() + TEXT(", ");
				}
				return FString::Printf(TEXT("error: no input %s (inputs: %s)"), *InputName, *Names);
			}
			const UNiagaraGraph* Called = Call.GetCalledGraph();
			const UNiagaraScriptVariable* ScriptVar = Called ? Called->GetScriptVariable(Input->GetName()) : nullptr;
			const FNiagaraParameterHandle Aliased = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(Input->GetName()), &Call);
			Graph.Modify();
			UEdGraphPin& Pin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(Call, Aliased, Input->GetType(),
				ScriptVar ? ScriptVar->Metadata.GetVariableGuid() : FGuid(), FGuid());
			if (Pin.LinkedTo.Num() > 0)
			{
				return FString::Printf(TEXT("error: %s.%s already has a linked value: reset it in the Niagara editor first"), *ModuleName, *InputName);
			}
			TSet<FNiagaraVariableBase> Known;
			const FNiagaraVariableBase Linked(Input->GetType(), Parameter);
			Known.Add(Linked);
			FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(Pin, Linked, Known);
			Graph.NotifyGraphChanged();
			return FString::Printf(TEXT("ok: %s.%s <- %s"), *ModuleName, *InputName, *Parameter.ToString());
		});
}
FString UTerNiagaraEditorLibrary::SetNiagaraLocalFloat(UNiagaraSystem* System, const FString& EmitterName, const FString& Stage,
	const FString& ModuleName, const FString& InputName, const float Value)
{
	using namespace TerNiagaraEdit;
	if (System)
	{
		System->Modify();
	}
	return ForEachEmitterStage(System, EmitterName, Stage,
		[&ModuleName, &InputName, Value](FNiagaraEmitterHandle& Handle, UNiagaraGraph&, UNiagaraNodeOutput&, const ENiagaraScriptUsage Usage) -> FString
		{
			const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
			UNiagaraScript* Script = Data ? StageScript(*Data, Usage) : nullptr;
			if (!Script)
			{
				return TEXT("error: no script for the stage");
			}
			// local (rapid iteration) values: Constants.<Emitter>.<Module>.<Input>
			const FName Name(FString::Printf(TEXT("Constants.%s.%s.%s"), *Handle.GetUniqueInstanceName(), *ModuleName, *InputName));
			const FNiagaraVariable Var(FNiagaraTypeDefinition::GetFloatDef(), Name);
			if (Script->RapidIterationParameters.IndexOf(Var) == INDEX_NONE)
			{
				return FString::Printf(TEXT("error: no local float %s"), *Name.ToString());
			}
			Script->Modify();
			Script->RapidIterationParameters.SetParameterValue(Value, Var);
			return FString::Printf(TEXT("ok: %s = %g"), *Name.ToString(), Value);
		});
}

FString UTerNiagaraEditorLibrary::MultiplyNiagaraModuleInput(UNiagaraSystem* System, const FString& EmitterName, const FString& Stage,
	const FString& ModuleName, const FString& InputName, const FName Parameter)
{
	using namespace TerNiagaraEdit;
	if (System)
	{
		System->Modify();
	}
	return ForEachEmitterStage(System, EmitterName, Stage,
		[&ModuleName, &InputName, Parameter](FNiagaraEmitterHandle& Handle, UNiagaraGraph& Graph, UNiagaraNodeOutput& Output,
			const ENiagaraScriptUsage Usage) -> FString
		{
			const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
			UNiagaraScript* StageOwner = Data ? StageScript(*Data, Usage) : nullptr;
			if (!StageOwner)
			{
				return TEXT("error: no script for the stage");
			}
			const FCompileConstantResolver Resolver(Handle.GetInstance(), Usage);
			// stack modules and the dynamic inputs inside module inputs
			TArray<UNiagaraNodeFunctionCall*> Calls;
			GetModules(Output, Calls);
			for (UEdGraphNode* Node : Graph.Nodes)
			{
				UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node);
				if (Call && !Calls.Contains(Call))
				{
					Calls.Add(Call);
				}
			}
			UNiagaraNodeFunctionCall** Found = Calls.FindByPredicate([&ModuleName](const UNiagaraNodeFunctionCall* Call)
			{
				return Call->GetFunctionName() == ModuleName;
			});
			if (!Found)
			{
				return FString::Printf(TEXT("error: no module %s"), *ModuleName);
			}
			auto FindInput = [&Resolver](UNiagaraNodeFunctionCall& Call, TFunctionRef<bool(const FNiagaraVariable&)> Pred) -> TOptional<FNiagaraVariable>
			{
				TArray<FNiagaraVariable> Inputs;
				FNiagaraStackGraphUtilities::GetStackFunctionInputs(Call, Inputs, Resolver,
					FNiagaraStackGraphUtilities::ENiagaraGetStackFunctionInputPinsOptions::AllInputs);
				const FNiagaraVariable* Input = Inputs.FindByPredicate(Pred);
				return Input ? TOptional<FNiagaraVariable>(*Input) : TOptional<FNiagaraVariable>();
			};
			auto OverridePin = [](UNiagaraNodeFunctionCall& Call, const FNiagaraVariable& Input) -> UEdGraphPin&
			{
				const UNiagaraGraph* Called = Call.GetCalledGraph();
				const UNiagaraScriptVariable* ScriptVar = Called ? Called->GetScriptVariable(Input.GetName()) : nullptr;
				const FNiagaraParameterHandle Aliased = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(Input.GetName()), &Call);
				return FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(Call, Aliased, Input.GetType(),
					ScriptVar ? ScriptVar->Metadata.GetVariableGuid() : FGuid(), FGuid());
			};
			// local values: Constants.<Emitter>.<Module>.<Input>
			auto LocalName = [&Handle](const FString& Module, const FString& Input)
			{
				return FName(FString::Printf(TEXT("Constants.%s.%s.%s"), *Handle.GetUniqueInstanceName(), *Module, *Input));
			};

			UNiagaraNodeFunctionCall& Call = **Found;
			const TOptional<FNiagaraVariable> Input = FindInput(Call, [&InputName](const FNiagaraVariable& V)
			{
				const FString Name = V.GetName().ToString();
				return Name == InputName || Name == TEXT("Module.") + InputName;
			});
			if (!Input)
			{
				return FString::Printf(TEXT("error: no input %s"), *InputName);
			}
			const FNiagaraTypeDefinition Type = Input->GetType();
			const TCHAR* MultiplyPath = Type == FNiagaraTypeDefinition::GetFloatDef() ? TEXT("/Niagara/DynamicInputs/Multiply/Multiply_Float.Multiply_Float")
				: Type == FNiagaraTypeDefinition::GetVec3Def() ? TEXT("/Niagara/DynamicInputs/Multiply/Multiply_VectorByFloat.Multiply_VectorByFloat")
				: Type == FNiagaraTypeDefinition::GetVec2Def() ? TEXT("/Niagara/DynamicInputs/Multiply/Multiply_Vector2D_ByFloat.Multiply_Vector2D_ByFloat")
				: nullptr;
			if (!MultiplyPath)
			{
				return FString::Printf(TEXT("error: %s.%s is %s (float, vector, vector2D only)"), *ModuleName, *InputName, *Type.GetName());
			}
			UNiagaraScript* Multiply = LoadObject<UNiagaraScript>(nullptr, MultiplyPath);
			const FNiagaraVariable OldLocal(Type, LocalName(ModuleName, InputName));
			const uint8* OldValue = StageOwner->RapidIterationParameters.GetParameterData(OldLocal);
			if (!Multiply || !OldValue)
			{
				return FString::Printf(TEXT("error: %s"), !Multiply ? TEXT("no multiply dynamic input") : TEXT("the input has no local value (linked or set elsewhere)"));
			}
			TArray<uint8> Value(OldValue, Type.GetSize());  // copy before the parameter store changes

			Graph.Modify();
			StageOwner->Modify();
			UEdGraphPin& Pin = OverridePin(Call, *Input);
			if (Pin.LinkedTo.Num() > 0)
			{
				return FString::Printf(TEXT("error: %s.%s already has a linked value"), *ModuleName, *InputName);
			}
			UNiagaraNodeFunctionCall* Wrap = nullptr;
			FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(Pin, Multiply, Wrap);
			if (!Wrap)
			{
				return TEXT("error: could not add the multiply dynamic input");
			}
			// the multiply's value input (same type) keeps the old value, its float input follows the parameter
			const TOptional<FNiagaraVariable> ValueInput = FindInput(*Wrap, [&Type](const FNiagaraVariable& V) { return V.GetType() == Type; });
			const TOptional<FNiagaraVariable> ScaleInput = FindInput(*Wrap, [&ValueInput](const FNiagaraVariable& V)
			{
				return V.GetType() == FNiagaraTypeDefinition::GetFloatDef() && !(ValueInput && V.GetName() == ValueInput->GetName());
			});
			if (!ValueInput || !ScaleInput)
			{
				return FString::Printf(TEXT("error: %s has unexpected inputs"), *Wrap->GetFunctionName());
			}
			const FString ValueName = ValueInput->GetName().ToString().Replace(TEXT("Module."), TEXT(""));
			const FNiagaraVariable NewLocal(Type, LocalName(Wrap->GetFunctionName(), ValueName));
			StageOwner->RapidIterationParameters.SetParameterData(Value.GetData(), NewLocal, /*bAdd*/ true);
			TSet<FNiagaraVariableBase> Known;
			const FNiagaraVariableBase Linked(FNiagaraTypeDefinition::GetFloatDef(), Parameter);
			Known.Add(Linked);
			FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(OverridePin(*Wrap, *ScaleInput), Linked, Known);
			Graph.NotifyGraphChanged();
			return FString::Printf(TEXT("ok: %s.%s = %s(%s) x %s"), *ModuleName, *InputName, *Wrap->GetFunctionName(),
				*ValueString(Type, Value.GetData()), *Parameter.ToString());
		});
}
#endif
