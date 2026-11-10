#include "Dialogue/TerDialogueRunner.h"

#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Misc/SecureHash.h"
#include "NKMLocalizationSubsystem.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "TerDialogueSnapshot"

namespace TerDialogueRunnerSavePrivate
{
	/** Unchanged pre-v11 assets keep their pre-option snapshot fingerprint. */
	class FRuntimeFingerprintArchive : public FObjectAndNameAsStringProxyArchive
	{
	public:
		FRuntimeFingerprintArchive(FArchive& Inner, bool bInLegacySchema)
			: FObjectAndNameAsStringProxyArchive(Inner, false)
			, bLegacySchema(bInLegacySchema)
		{
		}

		virtual bool ShouldSkipProperty(const FProperty* Property) const override
		{
			if (bLegacySchema && Property
				&& Property->GetOwnerStruct() == FTerDialogueNodeData::StaticStruct()
				&& Property->GetFName() == GET_MEMBER_NAME_CHECKED(FTerDialogueNodeData, bContinueImmediately))
			{
				return true;
			}
			return FObjectAndNameAsStringProxyArchive::ShouldSkipProperty(Property);
		}

	private:
		bool bLegacySchema;
	};

	bool PersistentScriptPath(const FSoftObjectPath& Path)
	{
		return Path.IsAsset() && FPackageName::IsValidLongPackageName(Path.GetLongPackageName())
			&& FPackageName::DoesPackageExist(Path.GetLongPackageName());
	}

	FString RuntimeFingerprint(const UTerDialogueScriptDataAsset& Script)
	{
		// Runtime-only data: excludes editor compiler hashes and localized display strings.
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes, true);
		FRuntimeFingerprintArchive Archive(Writer, Script.SchemaVersion < 11);
		int32 Schema = Script.SchemaVersion;
		FName Id = Script.DialogueId, Entry = Script.EntryNodeId, Table = Script.LocalizationTableId;
		Archive << Schema << Id << Entry << Table;
		uint8 Mode = static_cast<uint8>(Script.ExecutionMode);
		Archive << Mode;
		FTerDialoguePresentation::StaticStruct()->SerializeItem(Archive, const_cast<FTerDialoguePresentation*>(&Script.Presentation), nullptr);
		int32 Count = Script.Nodes.Num();
		Archive << Count;
		for (const auto& Node : Script.Nodes)
		{ FTerDialogueNodeData::StaticStruct()->SerializeItem(Archive, const_cast<FTerDialogueNodeData*>(&Node), nullptr); }
		return FMD5::HashBytes(Bytes.GetData(), Bytes.Num());
	}

	bool ValidValue(const FTerDialogueSnapshotValue& Value)
	{
		if (Value.Key.IsNone()) { return false; }
		switch (Value.Type)
		{
		case ENKMTextFormatArgumentType::Text:
		case ENKMTextFormatArgumentType::Integer: return true;
		case ENKMTextFormatArgumentType::Number: return FMath::IsFinite(Value.Number);
		case ENKMTextFormatArgumentType::Gender:
			return Value.Gender == ENKMTextGender::Masculine || Value.Gender == ENKMTextGender::Feminine || Value.Gender == ENKMTextGender::Neuter;
		default: return false;
		}
	}

	bool ValidateStructure(const FTerDialogueSnapshot& Snapshot, FText& Error)
	{
		if ((Snapshot.Version != FTerDialogueSnapshot::CurrentVersion && Snapshot.Version != 2) || Snapshot.Frames.IsEmpty() || Snapshot.Frames.Num() > 32
			|| (Snapshot.Presentation != ETerDialogueSnapshotPresentation::Line && Snapshot.Presentation != ETerDialogueSnapshotPresentation::Choice)
			|| !FMath::IsFinite(Snapshot.RemainingDisplaySeconds) || Snapshot.RemainingDisplaySeconds < 0.0f)
		{ Error = LOCTEXT("InvalidSnapshot", "Invalid or unsupported Dialogue snapshot version/state."); return false; }
		for (int32 Index = 0; Index < Snapshot.Frames.Num(); ++Index)
		{
			const auto& Frame = Snapshot.Frames[Index];
			for (const auto& Pair : Frame.Results)
			{
				if (Snapshot.Version < 3 || Pair.Key.IsNone() || !TerDialogueActionResults::Validate(Pair.Value.ActionTag, Pair.Value, Error)) { return false; }
			}
			if (!PersistentScriptPath(Frame.Script) || Frame.DialogueId.IsNone() || Frame.CurrentNodeId.IsNone()
				|| Frame.RuntimeFingerprint.Len() != 32 || (Index == 0 ? !Frame.ReturnNodeId.IsNone() : Frame.ReturnNodeId.IsNone()))
			{ Error = LOCTEXT("InvalidFrame", "Dialogue snapshot has a missing/non-persistent asset or invalid call frame."); return false; }
		}
		return true;
	}

	bool LoadFrames(const FTerDialogueSnapshot& Snapshot, TArray<FTerDialogueRuntimeFrame>& Frames,
		TArray<TStrongObjectPtr<UTerDialogueScriptDataAsset>>& KeepAlive, FText& Error)
	{
		// Keep assets alive through schema validation AND Blueprint formatting before commit.
		for (const auto& Frame : Snapshot.Frames)
		{
			KeepAlive.Emplace(Cast<UTerDialogueScriptDataAsset>(Frame.Script.ResolveObject()));
			if (!KeepAlive.Last().IsValid()) { Error = LOCTEXT("SnapshotAssetMissing", "Could not load a saved Dialogue script."); return false; }
		}
		for (int32 Index = 0; Index < Snapshot.Frames.Num(); ++Index)
		{
			const auto& Saved = Snapshot.Frames[Index];
			auto* Script = KeepAlive[Index].Get();
			if (!Script->ValidateDialogue(Error)) { return false; }
			if (Script->DialogueId != Saved.DialogueId || RuntimeFingerprint(*Script) != Saved.RuntimeFingerprint)
			{ Error = LOCTEXT("GraphChanged", "Saved Dialogue graph has changed. Migrate the save explicitly or start a new Dialogue."); return false; }
			const auto* Node = Script->Nodes.FindByPredicate([&](const auto& N) { return N.NodeId == Saved.CurrentNodeId; });
			if (!Node) { Error = LOCTEXT("SavedNodeMissing", "Saved Dialogue node no longer exists."); return false; }
			if (Index > 0)
			{
				const auto* Parent = Frames.Last().Script->Nodes.FindByPredicate([&](const auto& N) { return N.NodeId == Frames.Last().CurrentNodeId; });
				if (!Parent || Parent->Type != ETerDialogueNodeType::SubDialogue || Parent->SubDialogueAsset != Saved.Script || Parent->NextNodeId != Saved.ReturnNodeId)
				{ Error = LOCTEXT("InvalidReturn", "Saved Sub-Dialogue return stack does not match its caller."); return false; }
			}
			if (Index == Snapshot.Frames.Num() - 1)
			{
				const bool bChoice = Snapshot.Presentation == ETerDialogueSnapshotPresentation::Choice;
				if (Node->bContinueImmediately)
				{
					Error = LOCTEXT("NonWaitingCheckpoint", "Nonwaiting Lines are not Dialogue checkpoints.");
					return false;
				}
				const bool bCinematic = Script->ExecutionMode == ETerDialogueExecutionMode::CinematicOnly
					|| Frames.ContainsByPredicate([](const FTerDialogueRuntimeFrame& Frame)
					{ return Frame.Script->ExecutionMode == ETerDialogueExecutionMode::CinematicOnly; });
				if ((bCinematic || !Saved.bUIVisible) && (bChoice || Node->AdvancePolicy == ETerDialogueAdvancePolicy::Manual))
				{ Error = LOCTEXT("HiddenCheckpointInput", "CinematicOnly checkpoints cannot restore manual Lines or Choices."); return false; }
				if (Node->Type != (bChoice ? ETerDialogueNodeType::Choice : ETerDialogueNodeType::Line)
					|| ((bChoice || Node->AdvancePolicy == ETerDialogueAdvancePolicy::Manual) && Snapshot.RemainingDisplaySeconds != 0.0f)
					|| (!bChoice && Snapshot.RemainingDisplaySeconds > Node->MinimumDisplaySeconds + KINDA_SMALL_NUMBER))
				{ Error = LOCTEXT("PresentationMismatch", "Saved Dialogue presentation/timer does not match the active node."); return false; }
			}
			auto& Frame = Frames.AddDefaulted_GetRef();
			Frame.Script = Script; Frame.CurrentNodeId = Saved.CurrentNodeId; Frame.ReturnNodeId = Saved.ReturnNodeId;
			Frame.bUIVisible = Saved.bUIVisible;
			Frame.Results = Saved.Results;
		}
		return true;
	}
}

bool UTerDialogueRunner::ValidateSnapshotContext(const FTerDialogueSnapshot& Snapshot, UTerDialogueContext* Context, FText& Error) const
{
	if (!IsValid(Context)) { Error = LOCTEXT("ContextMissing", "Restore requires a reconnected runtime Dialogue context."); return false; }
	TSet<FName> Providers;
	TMap<const UObject*, const FTerDialogueSnapshotProvider*> Aliases;
	for (const auto& Saved : Snapshot.LocalProviders)
	{
		auto* Provider = Cast<UTerDialogueValueMapProvider>(Context->FindProvider(Saved.ProviderId));
		if (Saved.ProviderId.IsNone() || Providers.Contains(Saved.ProviderId) || !IsValid(Provider)
			|| Saved.ProviderClass != FSoftClassPath(Provider->GetClass())
			|| !GetDefault<UTerDialogueSettings>()->IsProviderInstanceCompatible(Saved.ProviderId, Provider))
		{ Error = LOCTEXT("ProviderChanged", "Saved local Provider is missing, duplicated, or has a different class. Re-register matching Providers before restore."); return false; }
		Providers.Add(Saved.ProviderId);
		TSet<FName> Keys;
		for (const auto& Value : Saved.Values)
		{
			if (!TerDialogueRunnerSavePrivate::ValidValue(Value) || Keys.Contains(Value.Key))
			{ Error = LOCTEXT("InvalidValue", "Saved local Provider contains an invalid type/value or duplicate key."); return false; }
			Keys.Add(Value.Key);
		}
		if (const auto* Prior = Aliases.Find(Provider))
		{
			if ((*Prior)->Values.Num() != Saved.Values.Num()) { Error = LOCTEXT("AliasConflict", "Saved aliases of the same Provider contain conflicting values."); return false; }
			for (int32 Index = 0; Index < Saved.Values.Num(); ++Index)
			{
				if (!FTerDialogueSnapshotValue::StaticStruct()->CompareScriptStruct(&(*Prior)->Values[Index], &Saved.Values[Index], 0))
				{ Error = LOCTEXT("AliasConflict", "Saved aliases of the same Provider contain conflicting values."); return false; }
			}
		}
		else { Aliases.Add(Provider, &Saved); }
	}
	return true;
}

bool UTerDialogueRunner::CaptureSnapshot(FTerDialogueSnapshot& OutSnapshot, FText& OutError) const
{
	OutError = FText();
	if (!IsInGameThread() || bRestoringSnapshot || bLinePresentationSuppressed
		|| CurrentLine.bContinueImmediately || !RuntimeContext || Frames.IsEmpty()
		|| (State != ETerDialogueRunnerState::WaitingForContinue && State != ETerDialogueRunnerState::WaitingForChoice))
	{ OutError = LOCTEXT("UnsafeCheckpoint", "Save only while waiting on a Line/Choice, not during loading, Actions, or a finished session."); return false; }
	FTerDialogueSnapshot Snapshot;
	const uint64 CaptureSession = SessionGeneration;
	Snapshot.Presentation = State == ETerDialogueRunnerState::WaitingForChoice ? ETerDialogueSnapshotPresentation::Choice : ETerDialogueSnapshotPresentation::Line;
	for (const auto& Frame : Frames)
	{
		if (!IsValid(Frame.Script)) { OutError = LOCTEXT("InvalidScript", "Active Dialogue script is invalid."); return false; }
		auto& Saved = Snapshot.Frames.AddDefaulted_GetRef();
		Saved.Script = FSoftObjectPath(Frame.Script); Saved.DialogueId = Frame.Script->DialogueId;
		Saved.CurrentNodeId = Frame.CurrentNodeId; Saved.ReturnNodeId = Frame.ReturnNodeId;
		Saved.bUIVisible = Frame.bUIVisible;
		Saved.Results = Frame.Results;
		Saved.RuntimeFingerprint = TerDialogueRunnerSavePrivate::RuntimeFingerprint(*Frame.Script);
	}
	if (State == ETerDialogueRunnerState::WaitingForContinue && CurrentLine.AdvancePolicy == ETerDialogueAdvancePolicy::Timed)
	{
		const UWorld* World = GetWorld();
		if (!World) { OutError = LOCTEXT("TimerMissing", "Timed Dialogue checkpoint requires its World timer."); return false; }
		Snapshot.RemainingDisplaySeconds = FMath::Max(0.0f, World->GetTimerManager().GetTimerRemaining(LineTimer));
	}
	Snapshot.DialogueTags = RuntimeContext->DialogueTags;
	for (const auto& Pair : RuntimeContext->Providers)
	{
		auto* Provider = Cast<UTerDialogueValueMapProvider>(Pair.Value.Get());
		if (!IsValid(Provider)) { continue; }
		auto& Saved = Snapshot.LocalProviders.AddDefaulted_GetRef();
		Saved.ProviderId = Pair.Key; Saved.ProviderClass = FSoftClassPath(Provider->GetClass());
		TArray<FName> Keys; Provider->Values.GetKeys(Keys); Keys.Sort(FNameLexicalLess());
		for (const FName Key : Keys)
		{
			const auto& Value = Provider->Values.FindChecked(Key);
			auto& Copy = Saved.Values.AddDefaulted_GetRef();
			Copy.Key = Key; Copy.Type = Value.ArgumentType; Copy.Text = Value.TextValue;
			Copy.Integer = Value.IntegerValue; Copy.Number = Value.NumberValue; Copy.Gender = Value.GenderValue;
		}
	}
	if (!TerDialogueRunnerSavePrivate::ValidateStructure(Snapshot, OutError) || !ValidateSnapshotContext(Snapshot, RuntimeContext, OutError)) { return false; }
	TArray<FTerDialogueRuntimeFrame> CheckedFrames;
	TArray<TStrongObjectPtr<UTerDialogueScriptDataAsset>> ScriptGuards;
	if (!TerDialogueRunnerSavePrivate::LoadFrames(Snapshot, CheckedFrames, ScriptGuards, OutError)) { return false; }
	if (CaptureSession != SessionGeneration)
	{ OutError = LOCTEXT("CaptureSessionChanged", "Dialogue changed during checkpoint validation."); return false; }
	OutSnapshot = MoveTemp(Snapshot);
	return true;
}

bool UTerDialogueRunner::RestoreSnapshot(const FTerDialogueSnapshot& Snapshot, UTerDialogueContext* Context, FText& OutError)
{
	OutError = FText();
	if (!IsInGameThread() || bAdvancing) { OutError = LOCTEXT("RestoreDispatch", "Restore outside active Dialogue dispatch, on the game thread."); return false; }
	if (!TerDialogueRunnerSavePrivate::ValidateStructure(Snapshot, OutError) || !ValidateSnapshotContext(Snapshot, Context, OutError)) { return false; }
	TArray<FSoftObjectPath> Paths;
	bool bLoaded = true;
	for (const auto& Frame : Snapshot.Frames) { Paths.AddUnique(Frame.Script); bLoaded &= Frame.Script.ResolveObject() != nullptr; }
	if (bLoaded) { return ApplySnapshot(Snapshot, Context, OutError); }
	// Accepted asynchronous restore replaces the old session; no Action is dispatched.
	const uint64 ExpectedSession = SessionGeneration + 1;
	StopDialogue();
	if (SessionGeneration != ExpectedSession)
	{ OutError = LOCTEXT("RestoreLoadSuperseded", "Dialogue changed during presentation cleanup. The new session was not replaced."); return false; }
	RuntimeContext = Context; PendingSnapshot = Snapshot; bRestoringSnapshot = true;
	State = ETerDialogueRunnerState::Loading;
	PendingLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleSnapshotLoaded, SessionGeneration));
	if (!PendingLoadHandle.IsValid())
	{
		OutError = LOCTEXT("RestoreLoadFailed", "Could not start loading saved Dialogue assets.");
		bRestoringSnapshot = false; PendingSnapshot = FTerDialogueSnapshot();
		return FailDialogue(OutError);
	}
	return true;
}

void UTerDialogueRunner::HandleSnapshotLoaded(const uint64 ExpectedSession)
{
	if (ExpectedSession != SessionGeneration || !bRestoringSnapshot || State != ETerDialogueRunnerState::Loading) { return; }
	FText Error;
	// ApplySnapshot commits via StopDialogue, so take a value copy before that clears PendingSnapshot.
	const FTerDialogueSnapshot Snapshot = PendingSnapshot;
	if (!ApplySnapshot(Snapshot, RuntimeContext, Error) && ExpectedSession == SessionGeneration)
	{
		PendingLoadHandle.Reset(); PendingSnapshot = FTerDialogueSnapshot(); bRestoringSnapshot = false;
		FailDialogue(Error);
	}
}

bool UTerDialogueRunner::ApplySnapshot(const FTerDialogueSnapshot& Snapshot, UTerDialogueContext* Context, FText& OutError)
{
	TStrongObjectPtr<UTerDialogueContext> ContextGuard(Context);
	TArray<FTerDialogueRuntimeFrame> Restored;
	TArray<TStrongObjectPtr<UTerDialogueScriptDataAsset>> ScriptGuards;
	const uint64 RestoreSession = SessionGeneration;
	if (!TerDialogueRunnerSavePrivate::LoadFrames(Snapshot, Restored, ScriptGuards, OutError) || !ValidateSnapshotContext(Snapshot, Context, OutError)) { return false; }
	const auto* Node = Restored.Last().Script->Nodes.FindByPredicate([&](const auto& N) { return N.NodeId == Restored.Last().CurrentNodeId; });
	if (Node->Type == ETerDialogueNodeType::Line && Node->AdvancePolicy == ETerDialogueAdvancePolicy::Timed && !GetWorld())
	{ OutError = LOCTEXT("RestoreWorldMissing", "A timed Dialogue restore requires a World."); return false; }
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* Instance = World->GetGameInstance())
		{
			auto* Localization = Instance->GetSubsystem<UNKMLocalizationSubsystem>();
			if (Localization && !Localization->AreStringTablesReady())
			{ OutError = LOCTEXT("RestoreLocalizationMissing", "Load Localization String Tables before restoring Dialogue."); return false; }
		}
	}
	struct FProviderRollback
	{
		TStrongObjectPtr<UTerDialogueValueMapProvider> Provider;
		TMap<FName, FNKMTextFormatArgument> Values;
		TMap<FName, FNKMTextFormatArgument> StagedValues;
	};
	TArray<FProviderRollback> Originals;
	bool bRollbackRequired = true;
	const FGameplayTagContainer OriginalTags = Context->DialogueTags;
	ON_SCOPE_EXIT
	{
		if (bRollbackRequired)
		{
			Context->DialogueTags = OriginalTags;
			for (auto& Original : Originals) { Original.Provider->Values = MoveTemp(Original.Values); }
		}
	};
	Context->DialogueTags = Snapshot.DialogueTags;
	for (const auto& Saved : Snapshot.LocalProviders)
	{
		auto* Provider = CastChecked<UTerDialogueValueMapProvider>(Context->FindProvider(Saved.ProviderId));
		if (!Originals.ContainsByPredicate([&](const auto& Item) { return Item.Provider.Get() == Provider; }))
		{ auto& Original = Originals.AddDefaulted_GetRef(); Original.Provider.Reset(Provider); Original.Values = Provider->Values; }
		Provider->Values.Reset();
		for (const auto& Value : Saved.Values)
		{
			auto& Copy = Provider->Values.Add(Value.Key);
			Copy.ArgumentType = Value.Type; Copy.TextValue = Value.Text; Copy.IntegerValue = Value.Integer;
			Copy.NumberValue = Value.Number; Copy.GenderValue = Value.Gender;
		}
	}
	FTerDialogueLineViewData Line;
	FTerDialogueChoiceSetViewData Choices;
	if (Node->Type == ETerDialogueNodeType::Line)
	{
		if (!BuildLineView(*Node, Restored.Last().Script, Context, Line, OutError)) { return false; }
		if (Node->AdvancePolicy == ETerDialogueAdvancePolicy::Timed) { Line.MinimumDisplaySeconds = Snapshot.RemainingDisplaySeconds; }
	}
	else if (!BuildChoiceView(*Node, Restored.Last().Script, Context, Choices, OutError)) { return false; }
	if (RestoreSession != SessionGeneration)
	{ OutError = LOCTEXT("RestoreSessionChanged", "Dialogue changed during restore formatting. The new session was not replaced."); return false; }
	// Validation and formatting are complete. Failed preflight never modifies the live runner/context.
	// Cleanup listeners must not see temporary saved inputs, nor have their new-session inputs rolled back.
	Context->DialogueTags = OriginalTags;
	for (auto& Original : Originals)
	{
		Original.StagedValues = MoveTemp(Original.Provider->Values);
		Original.Provider->Values = MoveTemp(Original.Values);
	}
	bRollbackRequired = false;
	StopDialogue();
	if (RestoreSession + 1 != SessionGeneration)
	{ OutError = LOCTEXT("RestoreSessionSuperseded", "Dialogue changed during presentation cleanup. The new session was not replaced."); return false; }
	for (const auto& Saved : Snapshot.LocalProviders)
	{
		if (!Originals.ContainsByPredicate([&](const auto& Item) { return Item.Provider.Get() == Context->FindProvider(Saved.ProviderId); }))
		{ OutError = LOCTEXT("RestoreProvidersChanged", "Local providers changed during presentation cleanup. Restore was cancelled."); return false; }
	}
	for (auto& Original : Originals) { Original.Provider->Values = MoveTemp(Original.StagedValues); }
	RuntimeContext = Context; Frames = MoveTemp(Restored); Context->DialogueTags = Snapshot.DialogueTags;
	if (!PublishUIVisibility()) { OutError = LOCTEXT("RestoreUIFailed", "Dialogue UI could not be restored."); return false; }
	{
		TGuardValue<bool> Guard(bAdvancing, true);
		bAdvanceRequested = false;
		if (Node->Type == ETerDialogueNodeType::Line) { if (!PublishLine(Line, Node->NextNodeId)) { return false; } }
		else { PublishChoices(Choices); }
	}
	return bAdvanceRequested ? AdvanceUntilPresentation() : true;
}

#undef LOCTEXT_NAMESPACE
