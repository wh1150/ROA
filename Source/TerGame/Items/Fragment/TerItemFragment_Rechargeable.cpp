#include "Items/Fragment/TerItemFragment_Rechargeable.h"

#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Items/Fragment/TerItemFragment_Consumable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_Rechargeable)

UTerItemFragment_Rechargeable::UTerItemFragment_Rechargeable()
{
	InitialRuntimeState.Add(TInstancedStruct<FTerItemRuntimeState>::Make<FTerItemChargeState>());
}

bool UTerItemFragment_Rechargeable::ValidateStages(FString& OutError) const
{
	if (!StageTable || StageTable->GetRowStruct() != FTerItemChargeStageRow::StaticStruct() || StageTable->GetRowMap().IsEmpty())
	{
		OutError = TEXT("Rechargeable Fragment requires a nonempty FTerItemChargeStageRow table.");
		return false;
	}
	int32 PreviousMax = 0;
	float PreviousHeal = 0.0f;
	for (int32 Level = 0; Level < StageTable->GetRowMap().Num(); ++Level)
	{
		const FName RowName(*LexToString(Level));
		const FTerItemChargeStageRow* Row = StageTable->FindRow<FTerItemChargeStageRow>(RowName, TEXT("Rechargeable::ValidateStages"), false);
		if (!Row || Row->MaxCharges < 1 || !FMath::IsFinite(Row->HealAmount) || Row->HealAmount <= 0.0f ||
			Row->MaxCharges < PreviousMax || Row->HealAmount < PreviousHeal)
		{
			OutError = FString::Printf(TEXT("Charge stage '%s' is missing or invalid. Use contiguous numeric rows from 0, positive values and nondecreasing capacities/healing."), *RowName.ToString());
			return false;
		}
		PreviousMax = Row->MaxCharges;
		PreviousHeal = Row->HealAmount;
	}
	return true;
}

bool UTerItemFragment_Rechargeable::GetStageData(const int32 UpgradeLevel, FTerItemChargeStageRow& OutStage, FString& OutError) const
{
	if (!ValidateStages(OutError))
	{
		return false;
	}
	if (UpgradeLevel < 0 || UpgradeLevel >= StageTable->GetRowMap().Num())
	{
		OutError = TEXT("Charge upgrade level is outside the stage table.");
		return false;
	}
	OutStage = *StageTable->FindRow<FTerItemChargeStageRow>(FName(*LexToString(UpgradeLevel)), TEXT("Rechargeable::GetStageData"), false);
	return true;
}

void UTerItemFragment_Rechargeable::OnInstanceCreated(UTerItemInstance& Instance) const
{
	Super::OnInstanceCreated(Instance);
	FTerItemChargeState* State = Instance.FindMutableRuntimeState<FTerItemChargeState>();
	FTerItemChargeStageRow Stage;
	FString Error;
	if (State && GetStageData(State->UpgradeLevel, Stage, Error))
	{
		State->CurrentCharges = Stage.MaxCharges;
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("Rechargeable item '%s' could not initialize charges: %s"), *GetNameSafe(Instance.GetDefinition()), *Error);
	}
}

bool UTerItemFragment_Rechargeable::GetCurrentStage(const UTerItemInstance& Instance, FTerItemChargeStageRow& OutStage, FString& OutError) const
{
	const UTerItemDefinition* Definition = Instance.GetDefinition();
	const FTerItemChargeState* State = Instance.FindRuntimeState<FTerItemChargeState>();
	if (!Definition || Definition->FindFragment<UTerItemFragment_Rechargeable>() != this || !State)
	{
		OutError = TEXT("Item does not own this Rechargeable Fragment or its declared charge state.");
		return false;
	}
	if (!GetStageData(State->UpgradeLevel, OutStage, OutError))
	{
		return false;
	}
	if (State->CurrentCharges < 0 || State->CurrentCharges > OutStage.MaxCharges)
	{
		OutError = TEXT("Current charges are outside the current stage capacity.");
		return false;
	}
	return true;
}

bool UTerItemFragment_Rechargeable::ResolveUse(const UTerItemInstance& Instance,
	TArray<FTerResolvedConsumableEffect>& OutEffects, FString& OutError) const
{
	OutEffects.Reset();
	FTerItemChargeStageRow Stage;
	if (!GetCurrentStage(Instance, Stage, OutError))
	{
		return false;
	}
	if (Instance.FindRuntimeState<FTerItemChargeState>()->CurrentCharges == 0 || !EffectRegistry)
	{
		OutError = TEXT("Rechargeable item is empty or its effect registry is missing.");
		return false;
	}
	const FTerConsumableEffectRegistration* Registration = EffectRegistry->ResolveEffect(TerItemTags::Effect_Heal, OutError);
	if (!Registration)
	{
		return false;
	}
	FTerResolvedConsumableEffect& Effect = OutEffects.AddDefaulted_GetRef();
	Effect.EffectClass = Registration->EffectClass;
	Effect.SetByCallerTag = Registration->SetByCallerTag;
	Effect.Magnitude = Stage.HealAmount;
	return true;
}

bool UTerItemFragment_Rechargeable::CanMutate(const UTerInventoryManagerComponent& Inventory, const UTerItemInstance& Instance) const
{
	return Inventory.GetOwner() && Inventory.GetOwner()->HasAuthority() && Inventory.ContainsItem(&Instance);
}

bool UTerItemFragment_Rechargeable::ConsumeCharge(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance) const
{
	FTerItemChargeStageRow Stage;
	FString Error;
	if (!CanMutate(Inventory, Instance) || !GetCurrentStage(Instance, Stage, Error))
	{
		return false;
	}
	FTerItemChargeState* State = Instance.FindMutableRuntimeState<FTerItemChargeState>();
	if (State->CurrentCharges == 0)
	{
		return false;
	}
	const FTerItemChargeState PreviousState = *State;
	--State->CurrentCharges;
	BroadcastChange(Inventory, Instance, PreviousState);
	return true;
}

bool UTerItemFragment_Rechargeable::RefillCharges(UTerInventoryManagerComponent* Inventory, UTerItemInstance* Instance) const
{
	if (!Inventory || !Instance || !CanMutate(*Inventory, *Instance))
	{
		return false;
	}
	const UTerItemDefinition* Definition = Instance->GetDefinition();
	FTerItemChargeState* State = Instance->FindMutableRuntimeState<FTerItemChargeState>();
	if (!Definition || Definition->FindFragment<UTerItemFragment_Rechargeable>() != this || !State)
	{
		return false;
	}
	const int32 LastLevel = StageTable ? StageTable->GetRowMap().Num() - 1 : INDEX_NONE;
	const int32 RefillLevel = State->UpgradeLevel < 0 || State->UpgradeLevel > LastLevel ? LastLevel : State->UpgradeLevel;
	FTerItemChargeStageRow Stage;
	FString Error;
	if (!GetStageData(RefillLevel, Stage, Error))
	{
		return false;
	}
	const FTerItemChargeState PreviousState = *State;
	if (State->UpgradeLevel != RefillLevel)
	{
		UE_LOG(LogTer, Warning, TEXT("Rechargeable item '%s' rest refill recovered out-of-range upgrade level %d to last stage %d."),
			*GetNameSafe(Definition), State->UpgradeLevel, RefillLevel);
	}
	State->UpgradeLevel = RefillLevel;
	State->CurrentCharges = Stage.MaxCharges;
	if (PreviousState.UpgradeLevel != State->UpgradeLevel || PreviousState.CurrentCharges != State->CurrentCharges)
	{
		BroadcastChange(*Inventory, *Instance, PreviousState);
	}
	return true;
}

bool UTerItemFragment_Rechargeable::Upgrade(UTerInventoryManagerComponent* Inventory, UTerItemInstance* Instance) const
{
	FTerItemChargeStageRow Stage;
	FString Error;
	if (!Inventory || !Instance || !CanMutate(*Inventory, *Instance) || !GetCurrentStage(*Instance, Stage, Error))
	{
		return false;
	}
	FTerItemChargeState* State = Instance->FindMutableRuntimeState<FTerItemChargeState>();
	if (State->UpgradeLevel >= StageTable->GetRowMap().Num() - 1)
	{
		return false;
	}
	const FTerItemChargeState PreviousState = *State;
	++State->UpgradeLevel;
	BroadcastChange(*Inventory, *Instance, PreviousState);
	return true;
}

void UTerItemFragment_Rechargeable::BroadcastChange(UTerInventoryManagerComponent& Inventory,
	UTerItemInstance& Instance, const FTerItemChargeState& PreviousState) const
{
	if (Inventory.GetWorld() && UGameplayMessageSubsystem::HasInstance(&Inventory))
	{
		FTerItemChargeChangedMessage Message;
		Message.Inventory = &Inventory;
		Message.ItemInstance = &Instance;
		Message.PreviousState = PreviousState;
		Message.State = *Instance.FindRuntimeState<FTerItemChargeState>();
		UGameplayMessageSubsystem::Get(&Inventory).BroadcastMessage(TerItemTags::Message_ItemChargeChanged, Message);
	}
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_Rechargeable::ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::ValidateFragment(OwnerDefinition, Context);
	FString Error;
	if (!ValidateStages(Error))
	{
		Context.AddError(FText::FromString(Error));
		Result = EDataValidationResult::Invalid;
	}
	const FTerConsumableEffectRegistration* Registration = EffectRegistry ? EffectRegistry->ResolveEffect(TerItemTags::Effect_Heal, Error) : nullptr;
	if (!Registration)
	{
		Context.AddError(FText::FromString(EffectRegistry ? Error : TEXT("Rechargeable Fragment requires a healing effect registry.")));
		Result = EDataValidationResult::Invalid;
	}
	const FTerItemChargeState* InitialState = nullptr;
	for (const auto& State : InitialRuntimeState)
	{
		if (State.GetScriptStruct() == FTerItemChargeState::StaticStruct())
		{
			InitialState = State.GetPtr<FTerItemChargeState>();
		}
	}
	FTerItemChargeStageRow Stage;
	if (!InitialState || !GetStageData(InitialState->UpgradeLevel, Stage, Error))
	{
		Context.AddError(FText::FromString(TEXT("Rechargeable Fragment must declare FTerItemChargeState with a valid initial upgrade level.")));
		Result = EDataValidationResult::Invalid;
	}
	if (!OwnerDefinition.ItemCategory.MatchesTagExact(TerItemTags::Category_Consumable) || OwnerDefinition.FindFragment<UTerItemFragment_Consumable>())
	{
		Context.AddError(FText::FromString(TEXT("Rechargeable items require the Consumable category and must not also have a Consumable Fragment.")));
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}
#endif
