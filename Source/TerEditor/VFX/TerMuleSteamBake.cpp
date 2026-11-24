#include "TerArmorVFXEditorLibrary.h"

#include "EdGraphSchema_Niagara.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeAssignment.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"

bool UTerArmorVFXEditorLibrary::ConfigureMuleSteamJet(UNiagaraSystem* System)
{
	if (!System || System->GetPathName() != TEXT("/Game/Ter/Enemy/MULE/Effects/NS_MuleSteamJet.NS_MuleSteamJet")
		|| System->GetEmitterHandles().Num() != 1) return false;
	FVersionedNiagaraEmitterData* Data = System->GetEmitterHandles()[0].GetInstance().GetEmitterData();
	UNiagaraScriptSource* Source = Data ? Cast<UNiagaraScriptSource>(Data->GraphSource) : nullptr;
	UNiagaraGraph* Graph = Source ? Source->NodeGraph : nullptr;
	UNiagaraNodeOutput* Spawn = Graph ? Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleSpawnScript) : nullptr;
	UNiagaraNodeOutput* Update = Graph ? Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::EmitterUpdateScript) : nullptr;
	UNiagaraScript* Burst = LoadObject<UNiagaraScript>(nullptr,
		TEXT("/Niagara/Modules/Emitter/SpawnBurst_Instantaneous.SpawnBurst_Instantaneous"));
	if (!Spawn || !Update || !Burst) return false;
	const auto Compile = [System]()
	{
		System->RequestCompile(true);
		System->WaitForCompilationComplete();
		TArray<UNiagaraScript*> Scripts;
		System->GetEmitterHandles()[0].GetInstance().GetEmitterData()->GetScripts(Scripts);
		Scripts.Add(System->GetSystemSpawnScript());
		Scripts.Add(System->GetSystemUpdateScript());
		for (UNiagaraScript* Script : Scripts)
		{
			if (!Script->GetVMExecutableData().ErrorMsg.IsEmpty())
				UE_LOG(LogTemp, Error, TEXT("MULE steam %s: %s"), *Script->GetName(), *Script->GetVMExecutableData().ErrorMsg);
		}
		System->MarkPackageDirty();
		return System->IsValid() && System->IsReadyToRun();
	};
	System->Modify();
	Graph->Modify();
	Data->RemoveParent();
	Data->bLocalSpace = true;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node);
		if (!Call || !Call->FunctionScript) continue;
		const FName Name = Call->FunctionScript->GetFName();
		if (Name == TEXT("EmitterState"))
		{
			Call->RefreshFromExternalChanges();
			for (UEdGraphPin* Pin : Call->Pins)
			{
				if (Pin->Direction != EGPD_Input) continue;
				const FString PinName = Pin->PinName.ToString();
				const FString Choice = PinName.EndsWith(TEXT("Life Cycle Mode")) ? TEXT("System") : FString();
				if (Choice.IsEmpty()) continue;
				if (const UEnum* Enum = Cast<UEnum>(Pin->PinType.PinSubCategoryObject.Get()))
					for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
						if (Enum->GetDisplayNameTextByIndex(Index).ToString() == Choice)
							Pin->GetSchema()->TrySetDefaultValue(*Pin, Enum->GetNameStringByIndex(Index));
			}
			Call->RefreshFromExternalChanges();
		}
		if (Name == TEXT("SpawnRate") || Name == TEXT("SolveForcesAndVelocity")
			|| Name == TEXT("Drag") || Name == TEXT("AccelerationForce"))
			FNiagaraStackGraphUtilities::SetModuleIsEnabled(*Call, false);
	}
	if (UNiagaraScriptSource* SystemSource = Cast<UNiagaraScriptSource>(System->GetSystemSpawnScript()->GetLatestSource()))
	{
		SystemSource->NodeGraph->Modify();
		for (UEdGraphNode* Node : SystemSource->NodeGraph->Nodes)
			if (UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node))
				if (Call->FunctionScript && Call->FunctionScript->GetFName() == TEXT("SystemState"))
				{
					Call->RefreshFromExternalChanges();
					for (UEdGraphPin* Pin : Call->Pins)
						if (Pin->Direction == EGPD_Input && Pin->PinName.ToString().EndsWith(TEXT("Loop Behavior")))
							if (const UEnum* Enum = Cast<UEnum>(Pin->PinType.PinSubCategoryObject.Get()))
								for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
									if (Enum->GetDisplayNameTextByIndex(Index).ToString() == TEXT("Once"))
										Pin->GetSchema()->TrySetDefaultValue(*Pin, Enum->GetNameStringByIndex(Index));
				}
		for (UEdGraphNode* Node : SystemSource->NodeGraph->Nodes)
			if (UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node)) Call->RefreshFromExternalChanges();
		SystemSource->NodeGraph->NotifyGraphChanged();
	}
	// Repeat calls may update lifecycle switches, but must not add another burst or assignment.
	for (UEdGraphNode* Node : Graph->Nodes)
		if (UNiagaraNodeAssignment* Assignment = Cast<UNiagaraNodeAssignment>(Node))
			if (Assignment->NumTargets() == 5 && Assignment->FindAssignmentTarget(TEXT("Particles.Position")) != INDEX_NONE
				&& Assignment->FindAssignmentTarget(TEXT("Particles.Lifetime")) != INDEX_NONE)
			{
				const FNiagaraVariable Size(FNiagaraTypeDefinition::GetVec2Def(), TEXT("Particles.SpriteSize"));
				const FString DefaultSize(TEXT("(X=110.0, Y=180.0)"));
				Assignment->SetAssignmentTarget(Assignment->FindAssignmentTarget(Size.GetName()), Size, &DefaultSize);
				Assignment->RefreshFromExternalChanges();
				const auto SizeInput = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
					FNiagaraParameterHandle(TEXT("Module.Particles.SpriteSize")), Assignment);
				UEdGraphPin& SizePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
					*Assignment, SizeInput, Size.GetType(), FGuid(), FGuid());
				SizePin.GetSchema()->TrySetDefaultValue(SizePin, DefaultSize);
				Graph->NotifyGraphChanged();
				return Compile();
			}
	UNiagaraNodeFunctionCall* BurstNode = FNiagaraStackGraphUtilities::AddScriptModuleToStack(Burst, *Update);
	const auto Input = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
		FNiagaraParameterHandle(TEXT("Module.Spawn Count")), BurstNode);
	UEdGraphPin& Count = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
		*BurstNode, Input, FNiagaraTypeDefinition::GetIntDef(), FGuid(), FGuid());
	Count.GetSchema()->TrySetDefaultValue(Count, TEXT("1"));
	const TArray<FNiagaraVariable> Attributes = {
		FNiagaraVariable(FNiagaraTypeDefinition::GetPositionDef(), TEXT("Particles.Position")),
		FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("Particles.Velocity")),
		FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("Particles.SpriteRotation")),
		FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("Particles.Lifetime")),
		FNiagaraVariable(FNiagaraTypeDefinition::GetVec2Def(), TEXT("Particles.SpriteSize"))};
	FNiagaraStackGraphUtilities::AddParameterModuleToStack(Attributes,
		*Spawn, INDEX_NONE, {TEXT("0,0,0"), TEXT("0,0,1"), TEXT("0"), TEXT("0.8"), TEXT("(X=110.0, Y=180.0)")});
	for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
		if (UNiagaraSpriteRendererProperties* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer))
		{
			Sprite->Material = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Game/Ter/Enemy/MULE/Effects/M_MuleSteamJet.M_MuleSteamJet"));
			Sprite->Alignment = ENiagaraSpriteAlignment::VelocityAligned;
			Sprite->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
			Sprite->PivotInUVSpace = FVector2D(0.5, 1.0);
		}
	Graph->NotifyGraphChanged();
	return Compile();
}

int32 UTerArmorVFXEditorLibrary::ConfigureMuleAttackWarning(UNiagaraSystem* System)
{
	// Only the MULE's own copy: the drone and spider-mine warning (NS_DroneStrafeWarning) stays in world space.
	if (!System || System->GetPathName() != TEXT("/Game/Ter/Enemy/MULE/Effects/NS_MuleAttackWarning.NS_MuleAttackWarning")) return -1;
	System->Modify();
	int32 Changed = 0;
	for (FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
	{
		FVersionedNiagaraEmitterData* Data = Handle.GetInstance().GetEmitterData();
		if (!Data || Data->bLocalSpace) continue;
		if (UNiagaraEmitter* Emitter = Handle.GetInstance().Emitter) Emitter->Modify();
		Data->bLocalSpace = true;
		++Changed;
	}
	System->RequestCompile(true);
	System->WaitForCompilationComplete();
	for (FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
	{
		TArray<UNiagaraScript*> Scripts;
		if (FVersionedNiagaraEmitterData* Data = Handle.GetInstance().GetEmitterData()) Data->GetScripts(Scripts);
		for (UNiagaraScript* Script : Scripts)
			if (Script && !Script->GetVMExecutableData().ErrorMsg.IsEmpty())
				UE_LOG(LogTemp, Error, TEXT("MULE attack warning %s: %s"), *Script->GetName(), *Script->GetVMExecutableData().ErrorMsg);
	}
	System->MarkPackageDirty();
	return System->IsValid() && System->IsReadyToRun() ? Changed : -1;
}
