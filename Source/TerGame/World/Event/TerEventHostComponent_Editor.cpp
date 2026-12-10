#include "World/Event/TerEventHostComponent.h"

#if WITH_EDITOR
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/DataValidation.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventCinematicPayload.h"
#include "World/Event/TerEventCinematicReceiverComponent.h"
#include "World/Event/TerEventReceiverComponent.h"
#include "World/Event/TerEventUIReceiverComponent.h"
#include "World/Event/TerEventTrainingReceiverComponent.h"
#include "World/Event/TerEventObjectivePayload.h"
#include "World/Event/TerEventObjectiveReceiverComponent.h"
#include "World/Objective/TerObjectiveSettings.h"
#include "World/Event/TerEventTransitionDefinition.h"
#include "World/Event/TerEventTransitionReceiverComponent.h"
#include "World/Event/TerEventTags.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "UObject/UnrealType.h"

namespace TerEventHostComponent_EditorPrivate
{
	void CollectRoleKeys(const UScriptStruct* Type, const void* Data, TSet<FName>& OutKeys)
	{
		if (Type == FTerEventRole::StaticStruct())
		{
			OutKeys.Add(static_cast<const FTerEventRole*>(Data)->Key);
			return;
		}

		for (TFieldIterator<FProperty> It(Type); It; ++It)
		{
			const FStructProperty* Field = CastField<FStructProperty>(*It);
			if (Field)
			{
				CollectRoleKeys(Field->Struct, Field->ContainerPtrToValuePtr<void>(Data), OutKeys);
			}
		}
	}

	void GatherScriptRoles(
		const FSoftObjectPath& Root, TSet<FName>& OutKeys, TSet<FSoftObjectPath>& OutMissingScripts,
		FDataValidationContext* Validation = nullptr, bool* bNeedsTransition = nullptr,
		bool* bNeedsUI = nullptr, bool* bNeedsTraining = nullptr, bool* bNeedsObjective = nullptr)
	{
		const UDataTable* ObjectiveTable = Validation ? GetDefault<UTerObjectiveSettings>()->ObjectiveTable.LoadSynchronous() : nullptr;
		TArray<FSoftObjectPath> Pending;
		TSet<FSoftObjectPath> Visited;
		Pending.Add(Root);
		while (!Pending.IsEmpty())
		{
			const FSoftObjectPath Path = Pending.Pop(EAllowShrinking::No);
			if (Visited.Contains(Path))
			{
				continue;
			}
			Visited.Add(Path);
			const UTerDialogueScriptDataAsset* LoadedScript = Cast<UTerDialogueScriptDataAsset>(Path.ResolveObject());
			if (!LoadedScript)
			{
				OutMissingScripts.Add(Path);
				continue;
			}

			for (const FTerDialogueNodeData& Node : LoadedScript->Nodes)
			{
				if (Node.Type == ETerDialogueNodeType::Action)
				{
					const bool bObjectiveAction = Node.ActionTag == TerEventTags::Action_IssueObjective
						|| Node.ActionTag == TerEventTags::Action_CheckObjective
						|| Node.ActionTag == TerEventTags::Action_CompleteObjective
						|| Node.ActionTag == TerEventTags::Action_ResetObjective;
					if (bNeedsObjective && bObjectiveAction)
					{
						*bNeedsObjective = true;
					}
					if (Validation && ObjectiveTable && bObjectiveAction)
					{
						FName ObjectiveId;
						if (const FTerEventIssueObjectivePayload* IssuePayload = Node.ActionPayload.GetPtr<FTerEventIssueObjectivePayload>())
						{
							ObjectiveId = IssuePayload->ObjectiveId;
						}
						else if (const FTerEventCheckObjectivePayload* CheckPayload = Node.ActionPayload.GetPtr<FTerEventCheckObjectivePayload>())
						{
							ObjectiveId = CheckPayload->ObjectiveId;
						}
						else if (const FTerEventCompleteObjectivePayload* CompletePayload = Node.ActionPayload.GetPtr<FTerEventCompleteObjectivePayload>())
						{
							ObjectiveId = CompletePayload->ObjectiveId;
						}
						else if (const FTerEventResetObjectivePayload* ResetPayload =
							Node.ActionPayload.GetPtr<FTerEventResetObjectivePayload>())
						{
							ObjectiveId = ResetPayload->ObjectiveId;
						}
						if (!ObjectiveTable->GetRowMap().Contains(ObjectiveId))
						{
							Validation->AddWarning(FText::FromString(FString::Printf(
								TEXT("Script '%s' node '%s': ObjectiveId '%s' is absent from the objective table."),
								*Path.ToString(), *Node.NodeId.ToString(), *ObjectiveId.ToString())));
						}
					}
					if (bNeedsUI && (Node.ActionTag == TerEventTags::Action_ShowPopup
						|| Node.ActionTag == TerEventTags::Action_ShowHint
						|| Node.ActionTag == TerEventTags::Action_FeatureLock
						|| Node.ActionTag == TerEventTags::Action_FeatureUnlock
						|| Node.ActionTag == TerEventTags::Action_DeathOutcome
						|| Node.ActionTag == TerEventTags::Action_ProfileUnlock))
					{
						*bNeedsUI = true;
					}
					if (bNeedsTraining && Node.ActionTag == TerEventTags::Action_TrainingDemo)
					{
						*bNeedsTraining = true;
					}
				}
				if (bNeedsTransition && Node.Type == ETerDialogueNodeType::Action
					&& (Node.ActionTag == TerEventTags::Action_TransitionArea
						|| Node.ActionTag == TerEventTags::Action_MovePlayer
						|| Node.ActionTag == TerEventTags::Action_OpenLevel
						|| Node.ActionTag == TerEventTags::Action_SetReturnRest
						|| Node.ActionTag == TerEventTags::Action_ReturnToTitle
						|| Node.ActionTag == TerEventTags::Action_WaitTransition))
				{
					*bNeedsTransition = true;
				}
				if (Validation && Node.Type == ETerDialogueNodeType::Action
					&& Node.ActionTag == TerEventTags::Action_PlayCinematic)
				{
					if (!Node.bAllowActionSkip)
					{
						Validation->AddWarning(FText::FromString(FString::Printf(
							TEXT("Script '%s' node '%s': PlayCinematic must enable Allow Action Skip."),
							*Path.ToString(), *Node.NodeId.ToString())));
					}
					if (Node.ActionWaitPolicy != ETerDialogueActionWaitPolicy::WaitForCompletion)
					{
						Validation->AddWarning(FText::FromString(FString::Printf(
							TEXT("Script '%s' node '%s': PlayCinematic supports WaitForCompletion only."),
							*Path.ToString(), *Node.NodeId.ToString())));
					}
				}
				if (Validation && Node.Type == ETerDialogueNodeType::Action
					&& Node.ActionTag == TerEventTags::Action_TrainingDemo
					&& Node.ActionWaitPolicy != ETerDialogueActionWaitPolicy::WaitForCompletion)
				{
					Validation->AddWarning(FText::FromString(FString::Printf(
						TEXT("Script '%s' node '%s': TrainingDemo supports WaitForCompletion only."),
						*Path.ToString(), *Node.NodeId.ToString())));
				}
				if (Node.Type == ETerDialogueNodeType::Action && Node.ActionPayload.IsValid())
				{
					const FTerEventCinematicPayload* Cinematic = Node.ActionPayload.GetPtr<FTerEventCinematicPayload>();
					if (Cinematic)
					{
						// OriginRole is optional; other Action role references still warn about None.
						if (!Cinematic->OriginRole.Key.IsNone())
						{
							OutKeys.Add(Cinematic->OriginRole.Key);
						}
					}
					else if (const FTerEventTransitionPayload* Transition = Node.ActionPayload.GetPtr<FTerEventTransitionPayload>())
					{
						if (!Transition->MoveTargetRole.Key.IsNone())
						{
							OutKeys.Add(Transition->MoveTargetRole.Key);
						}
					}
					else
					{
						CollectRoleKeys(Node.ActionPayload.GetScriptStruct(), Node.ActionPayload.GetMemory(), OutKeys);
					}
				}
				if (Node.Type == ETerDialogueNodeType::SubDialogue && !Node.SubDialogueAsset.IsNull())
				{
					Pending.Add(Node.SubDialogueAsset);
				}
			}
		}
	}

	/** Placed actors only: Blueprint templates are checked when an instance is validated. */
	void ValidateOwnerSetup(const AActor* Owner, bool bRecordCompletion, FDataValidationContext& Context)
	{
		const TInlineComponentArray<UTerEventHostComponent*> Hosts(Owner);
		if (Hosts.Num() > 1)
		{
			Context.AddError(FText::FromString(FString::Printf(
				TEXT("Actor '%s' has %d event host components; only one is allowed."), *Owner->GetName(), Hosts.Num())));
		}

		const TInlineComponentArray<UTerEventReceiverComponent*> EventReceivers(Owner);
		if (EventReceivers.Num() != 1)
		{
			Context.AddError(FText::FromString(FString::Printf(
				TEXT("Actor '%s' needs exactly one Event Receiver component for its event host (found %d)."),
				*Owner->GetName(), EventReceivers.Num())));
		}

		const TInlineComponentArray<UTerEventCinematicReceiverComponent*> CinematicReceivers(Owner);
		if (CinematicReceivers.Num() != 1)
		{
			Context.AddError(FText::FromString(FString::Printf(
				TEXT("Actor '%s' needs exactly one Cinematic Receiver component for its event host (found %d)."),
				*Owner->GetName(), CinematicReceivers.Num())));
		}
		const TInlineComponentArray<UTerEventTransitionReceiverComponent*> TransitionReceivers(Owner);
		const TInlineComponentArray<UTerEventUIReceiverComponent*> UIReceivers(Owner);
		const TInlineComponentArray<UTerEventTrainingReceiverComponent*> TrainingReceivers(Owner);
		if (UIReceivers.Num() > 1 || TrainingReceivers.Num() > 1)
		{
			Context.AddError(FText::FromString(TEXT("An event host may have at most one UI Receiver and one Training Receiver.")));
		}
		if (TransitionReceivers.Num() > 1)
		{
			Context.AddError(FText::FromString(TEXT("An event host may have only one Transition Receiver.")));
		}

		if (bRecordCompletion)
		{
			const TInlineComponentArray<UTerWorldProgressComponent*> ProgressComponents(Owner);
			if (ProgressComponents.Num() != 1)
			{
				Context.AddError(FText::FromString(FString::Printf(
					TEXT("Actor '%s': Record Completion needs exactly one World Progress component (found %d)."),
					*Owner->GetName(), ProgressComponents.Num())));
			}
		}
	}
}

EDataValidationResult UTerEventHostComponent::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	const AActor* Owner = GetOwner();
	if (!IsTemplate() && IsValid(Owner) && !Owner->IsTemplate())
	{
		const uint32 ErrorsBefore = Context.GetNumErrors();
		TerEventHostComponent_EditorPrivate::ValidateOwnerSetup(Owner, bRecordCompletion, Context);
		if (Context.GetNumErrors() > ErrorsBefore)
		{
			Result = EDataValidationResult::Invalid;
		}
	}

	const UWorld* ValidationWorld = GetWorld();
	const bool bPlacedInstance = !IsTemplate() && ValidationWorld
		&& ValidationWorld->WorldType != EWorldType::EditorPreview
		&& ValidationWorld->WorldType != EWorldType::GamePreview;

	if (Script.IsNull())
	{
		if (!bPlacedInstance)
		{
			// Blueprints usually leave Script to the placed level instance; only placed instances require it.
			return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
		}

		Context.AddError(FText::FromString(TEXT("Event host requires a compiled Dialogue Script.")));
		return EDataValidationResult::Invalid;
	}
	if (const UTerDialogueScriptDataAsset* LoadedScript = Script.Get())
	{
		if (LoadedScript->ExecutionMode != ETerDialogueExecutionMode::CinematicOnly)
		{
			Context.AddError(FText::FromString(TEXT("Event host Script must use CinematicOnly execution mode.")));
			Result = EDataValidationResult::Invalid;
		}
	}

	TSet<FName> UsedRoles;
	TSet<FSoftObjectPath> MissingScripts;
	bool bNeedsTransition = false;
	bool bNeedsUI = false;
	bool bNeedsTraining = false;
	bool bNeedsObjective = false;
	TerEventHostComponent_EditorPrivate::GatherScriptRoles(Script.ToSoftObjectPath(), UsedRoles, MissingScripts,
		&Context, &bNeedsTransition, &bNeedsUI, &bNeedsTraining, &bNeedsObjective);
	if (bNeedsObjective && IsValid(Owner) && !Owner->FindComponentByClass<UTerEventObjectiveReceiverComponent>())
	{
		Context.AddError(FText::FromString(TEXT("This Script uses Objective Actions; add an Objective Receiver to its host actor.")));
		Result = EDataValidationResult::Invalid;
	}
	if (bNeedsUI && IsValid(Owner) && !Owner->FindComponentByClass<UTerEventUIReceiverComponent>())
	{
		Context.AddError(FText::FromString(TEXT("This Script uses ShowPopup, ShowHint, or Feature Lock/Unlock. Add a UI Receiver to its host actor.")));
		Result = EDataValidationResult::Invalid;
	}
	if (bNeedsTraining && IsValid(Owner) && !Owner->FindComponentByClass<UTerEventTrainingReceiverComponent>())
	{
		Context.AddError(FText::FromString(TEXT("This Script uses TrainingDemo; add a Training Receiver (or use the Training Event Host actor).")));
		Result = EDataValidationResult::Invalid;
	}
	if (bNeedsTransition && IsValid(Owner) && !Owner->FindComponentByClass<UTerEventTransitionReceiverComponent>())
	{
		Context.AddError(FText::FromString(TEXT("This Script uses TransitionArea/MovePlayer/WaitTransition; add a Transition Receiver to its host actor.")));
		Result = EDataValidationResult::Invalid;
	}
	if (!bPlacedInstance)
	{
		// RoleBindings is EditInstanceOnly, so role checks only make sense on placed level instances.
		return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
	}
	for (const FSoftObjectPath& Missing : MissingScripts)
	{
		Context.AddWarning(FText::FromString(FString::Printf(
			TEXT("Role validation is incomplete: Script '%s' is not resident. Use Add Missing Script Roles to load Script/SubDialogues asynchronously, then validate again."),
			*Missing.ToString())));
	}
	for (FName Key : UsedRoles)
	{
		const FTerEventRoleBinding* Binding = RoleBindings.Find(Key);
		if (Key.IsNone() || !Binding || Binding->Actors.IsEmpty())
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("Script role '%s' has no bound actors."), *Key.ToString())));
		}
	}
	for (const TPair<FName, FTerEventRoleBinding>& Pair : RoleBindings)
	{
		if (Pair.Key.IsNone())
		{
			Context.AddWarning(FText::FromString(TEXT("Event role binding keys must not be None.")));
		}
		if (MissingScripts.IsEmpty() && !UsedRoles.Contains(Pair.Key))
		{
			Context.AddMessage(EMessageSeverity::Info, FText::FromString(FString::Printf(
				TEXT("Bound role '%s' is not used by this Script/SubDialogues."), *Pair.Key.ToString())));
		}
		for (const AActor* Actor : Pair.Value.Actors)
		{
			if (!IsValid(Actor) || Actor->IsActorBeingDestroyed() || Actor->GetWorld() != GetWorld())
			{
				Context.AddWarning(FText::FromString(FString::Printf(
					TEXT("Role '%s' contains an invalid or foreign-world actor."), *Pair.Key.ToString())));
			}
		}
	}
	if (Result != EDataValidationResult::Invalid && MissingScripts.IsEmpty())
	{
		Result = EDataValidationResult::Valid;
	}
	else if (Result != EDataValidationResult::Invalid)
	{
		Result = EDataValidationResult::NotValidated;
	}
	return Result;
}

void UTerEventHostComponent::LoadRoleScanBatch(TArray<FSoftObjectPath> Paths, uint32 Generation)
{
	RoleScanHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateWeakLambda(this, [this, Paths, Generation]()
		{
			if (Generation != RoleScanGeneration)
			{
				return;
			}
			RoleScanHandle.Reset();
			if (Script.ToSoftObjectPath() != RoleScanRoot)
			{
				RoleScanScripts.Reset();
				return;
			}
			TArray<FSoftObjectPath> NextPaths;
			for (const FSoftObjectPath& Path : Paths)
			{
				UTerDialogueScriptDataAsset* LoadedScript = Cast<UTerDialogueScriptDataAsset>(Path.ResolveObject());
				if (!LoadedScript)
				{
					bRoleScanFailed = true;
					UE_LOG(LogTer, Warning, TEXT("Event host %s: could not load role-scan Script '%s'."), *GetPathName(), *Path.ToString());
					continue;
				}
				// Retain successful scans too: IsDataValid inspects resident Scripts only.
				RoleScanScripts.AddUnique(LoadedScript);
				for (const FTerDialogueNodeData& Node : LoadedScript->Nodes)
				{
					if (Node.Type == ETerDialogueNodeType::SubDialogue && !Node.SubDialogueAsset.IsNull()
						&& !RoleScanVisited.Contains(Node.SubDialogueAsset))
					{
						RoleScanVisited.Add(Node.SubDialogueAsset);
						NextPaths.Add(Node.SubDialogueAsset);
					}
				}
			}
			if (!NextPaths.IsEmpty())
			{
				LoadRoleScanBatch(MoveTemp(NextPaths), Generation);
				return;
			}
			FinishRoleScan();
		}), FStreamableManager::DefaultAsyncLoadPriority, false, true, TEXT("Event Role Scan"));
	if (RoleScanHandle)
	{
		RoleScanHandle->StartStalledHandle();
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s: could not start asynchronous Script role scan."), *GetPathName());
	}
}

void UTerEventHostComponent::FinishRoleScan()
{
	if (bRoleScanFailed)
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s: role scan incomplete; existing bindings were preserved."), *GetPathName());
		return;
	}
	TSet<FName> UsedRoles;
	TSet<FSoftObjectPath> MissingScripts;
	TerEventHostComponent_EditorPrivate::GatherScriptRoles(RoleScanRoot, UsedRoles, MissingScripts);
	if (!MissingScripts.IsEmpty())
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s: role scan lost a Script; retry Add Missing Script Roles."), *GetPathName());
		return;
	}

	TArray<FName> MissingKeys;
	for (FName Key : UsedRoles)
	{
		if (!Key.IsNone() && !RoleBindings.Contains(Key))
		{
			MissingKeys.Add(Key);
		}
	}
	MissingKeys.Sort(FNameLexicalLess());
	if (!MissingKeys.IsEmpty())
	{
		// The component instance value is saved with the level and kept across construction-script reruns.
		Modify();
		for (FName Key : MissingKeys)
		{
			RoleBindings.Add(Key);
		}
		MarkPackageDirty();
	}
	UE_LOG(LogTer, Display, TEXT("Event host %s: added %d missing role keys. Set categories and bind actors in Details, then save the level."),
		*GetPathName(), MissingKeys.Num());
}
#endif

void UTerEventHostComponent::AddMissingScriptRoles()
{
#if WITH_EDITOR
	if (IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld() || Script.IsNull())
	{
		return;
	}
	++RoleScanGeneration;
	if (RoleScanHandle)
	{
		RoleScanHandle->CancelHandle();
		RoleScanHandle.Reset();
	}
	RoleScanScripts.Reset();
	RoleScanVisited.Reset();
	bRoleScanFailed = false;
	RoleScanRoot = Script.ToSoftObjectPath();
	RoleScanVisited.Add(RoleScanRoot);
	TArray<FSoftObjectPath> Paths;
	Paths.Add(RoleScanRoot);
	LoadRoleScanBatch(MoveTemp(Paths), RoleScanGeneration);
#endif
}
