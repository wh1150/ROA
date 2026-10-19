
#include "Items/TerItemInstance.h"

#include "Items/TerItemDefinition.h"
#include "Items/TerItemFragment.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"

UTerItemInstance* UTerItemInstance::Create(UObject* Outer, const UTerItemDefinition* Definition, const int32 StackCount)
{
	if (!IsValid(Outer))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create ItemInstance: Outer is invalid."));
		return nullptr;
	}

	if (!IsValid(Definition))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create ItemInstance: Definition is invalid."));
		return nullptr;
	}

	const int32 MaxStackCount = Definition->GetMaxStackCount();
	if (StackCount < 1 || StackCount > MaxStackCount)
	{
		UE_LOG(
			LogTer,
			Error,
			TEXT("Cannot create ItemInstance for '%s': StackCount %d is outside the valid range [1, %d]."),
			*GetNameSafe(Definition),
			StackCount,
			MaxStackCount);
		return nullptr;
	}

	UTerItemInstance* Instance = NewObject<UTerItemInstance>(Outer);
	if (!Instance)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create ItemInstance for '%s': NewObject failed."), *GetNameSafe(Definition));
		return nullptr;
	}

	Instance->Definition = Definition;
	Instance->StackCount = StackCount;
	Instance->InstanceId = FGuid::NewGuid();
	return Instance->InitializeRuntimeState() ? Instance : nullptr;
}

UTerItemInstance* UTerItemInstance::CreateForRestore(
	UObject* Outer,
	const UTerItemDefinition* Definition,
	const int32 StackCount,
	const FGuid& InInstanceId)
{
	if (!InInstanceId.IsValid())
	{
		UE_LOG(LogTer, Error, TEXT("Cannot restore ItemInstance for '%s': InstanceId is invalid."), *GetNameSafe(Definition));
		return nullptr;
	}

	if (!IsValid(Outer) || !IsValid(Definition) || StackCount < 1 || StackCount > Definition->GetMaxStackCount())
	{
		return nullptr;
	}

	UTerItemInstance* Instance = NewObject<UTerItemInstance>(Outer);
	Instance->Definition = Definition;
	Instance->StackCount = StackCount;
	Instance->InstanceId = InInstanceId;
	return Instance->InitializeRuntimeState() ? Instance : nullptr;
}

bool UTerItemInstance::InitializeRuntimeState()
{
	FString Error;
	if (!Definition->ValidateRuntimeStateDeclarations(Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot initialize ItemInstance: %s"), *Error);
		return false;
	}
	bInitializingRuntimeState = true;
	int32 ExpectedStateCount = 0;
	for (const UTerItemFragment* Fragment : Definition->Fragments)
	{
		if (Fragment)
		{
			TArray<TInstancedStruct<FTerItemRuntimeState>> InitialStates;
			Fragment->GetInitialRuntimeState(InitialStates);
			ExpectedStateCount += InitialStates.Num();
			Fragment->OnInstanceCreated(*this);
		}
	}
	bInitializingRuntimeState = false;
	if (RuntimeState.Num() != ExpectedStateCount)
	{
		UE_LOG(LogTer, Warning, TEXT("Item '%s' creation hooks did not initialize all declared RuntimeState types. Call Super::OnInstanceCreated."),
			*GetNameSafe(Definition));
		return false;
	}
	return true;
}

void UTerItemInstance::AddInitialRuntimeState(const TInstancedStruct<FTerItemRuntimeState>& State)
{
	check(bInitializingRuntimeState);
	RuntimeState.Add(State);
}

bool UTerItemInstance::RestoreRuntimeState(
	const TArray<TInstancedStruct<FTerItemRuntimeState>>& SavedState, FString& OutError)
{
	TArray<TInstancedStruct<FTerItemRuntimeState>> DeclaredStates;
	for (const UTerItemFragment* Fragment : Definition->Fragments)
	{
		if (Fragment)
		{
			Fragment->GetInitialRuntimeState(DeclaredStates);
		}
	}
	TSet<const UScriptStruct*> SeenTypes;
	for (const auto& State : SavedState)
	{
		const UScriptStruct* Type = State.GetScriptStruct();
		const int32 Index = RuntimeState.IndexOfByPredicate([Type](const auto& Default) { return Default.GetScriptStruct() == Type; });
		const bool bDeclared = DeclaredStates.ContainsByPredicate([Type](const auto& Default) { return Default.GetScriptStruct() == Type; });
		if (!State.IsValid() || !bDeclared || Index == INDEX_NONE || SeenTypes.Contains(Type))
		{
			OutError = FString::Printf(TEXT("Item '%s' saved RuntimeState type '%s' is invalid, undeclared or duplicated."),
				*GetNameSafe(Definition), *GetNameSafe(Type));
			return false;
		}
		SeenTypes.Add(Type);
	}
	for (const auto& State : SavedState)
	{
		const int32 Index = RuntimeState.IndexOfByPredicate([&State](const auto& Default)
		{
			return Default.GetScriptStruct() == State.GetScriptStruct();
		});
		RuntimeState[Index] = State;
	}
	return true;
}

bool UTerItemInstance::SetStackCount(const int32 NewStackCount)
{
	if (!Definition || NewStackCount < 1 || NewStackCount > Definition->GetMaxStackCount())
	{
		return false;
	}

	StackCount = NewStackCount;
	return true;
}
