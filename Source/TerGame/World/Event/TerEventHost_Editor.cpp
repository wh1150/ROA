#include "World/Event/TerEventHost.h"

#if WITH_EDITOR
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Misc/DataValidation.h"
#include "TerLogChannels.h"
#include "World/Event/TerEventCinematicPayload.h"
#include "World/Event/TerEventTags.h"
#include "UObject/UnrealType.h"

namespace TerEventHost_EditorPrivate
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

	/** Resident compiled data only; validation must never introduce a blocking asset load. */
	void GatherScriptRoles(
		const FSoftObjectPath& Root, TSet<FName>& OutKeys, TSet<FSoftObjectPath>& OutMissingScripts,
		FDataValidationContext* Validation = nullptr)
	{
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
}

EDataValidationResult ATerEventHost::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	if (Script.IsNull())
	{
		const UWorld* ValidationWorld = GetWorld();
		if (IsTemplate() || !ValidationWorld
			|| ValidationWorld->WorldType == EWorldType::EditorPreview
			|| ValidationWorld->WorldType == EWorldType::GamePreview)
		{
			Context.AddWarning(FText::FromString(TEXT("Event host has no Dialogue Script. Assign it in a child Blueprint or placed level instance.")));
			if (Result == EDataValidationResult::Invalid)
			{
				return Result;
			}
			return EDataValidationResult::Valid;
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
	TerEventHost_EditorPrivate::GatherScriptRoles(Script.ToSoftObjectPath(), UsedRoles, MissingScripts, &Context);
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

void ATerEventHost::LoadRoleScanBatch(TArray<FSoftObjectPath> Paths, uint32 Generation)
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

void ATerEventHost::FinishRoleScan()
{
	if (bRoleScanFailed)
	{
		UE_LOG(LogTer, Warning, TEXT("Event host %s: role scan incomplete; existing bindings were preserved."), *GetPathName());
		return;
	}
	TSet<FName> UsedRoles;
	TSet<FSoftObjectPath> MissingScripts;
	TerEventHost_EditorPrivate::GatherScriptRoles(RoleScanRoot, UsedRoles, MissingScripts);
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

void ATerEventHost::AddMissingScriptRoles()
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
