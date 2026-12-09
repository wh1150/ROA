#include "Items/Fragment/TerItemFragment_Rechargeable.h"

#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_Rechargeable)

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

void UTerItemFragment_Rechargeable::GetInitialRuntimeState(TArray<TInstancedStruct<FTerItemRuntimeState>>& OutStates) const
{
	Super::GetInitialRuntimeState(OutStates);
	auto& InitialState = OutStates.Add_GetRef(TInstancedStruct<FTerItemRuntimeState>::Make<FTerItemChargeState>());
	FTerItemChargeState& State = InitialState.GetMutable<FTerItemChargeState>();
	State.UpgradeLevel = InitialUpgradeLevel;
	FTerItemChargeStageRow Stage;
	FString Error;
	if (GetStageData(InitialUpgradeLevel, Stage, Error))
	{
		State.CurrentCharges = Stage.MaxCharges;
	}
}

void UTerItemFragment_Rechargeable::OnInstanceCreated(UTerItemInstance& Instance) const
{
	Super::OnInstanceCreated(Instance);
	FTerItemChargeStageRow Stage;
	FString Error;
	if (!GetStageData(InitialUpgradeLevel, Stage, Error))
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
	// 최대치는 플레이어 보너스에 따라 바뀌므로 초과는 에러로 막지 않는다. 보너스 변경과 충전 시 최대치로 맞춘다.
	if (State->CurrentCharges < 0)
	{
		OutError = TEXT("Current charges are negative.");
		return false;
	}
	return true;
}

int32 UTerItemFragment_Rechargeable::GetMaxCharges(const UTerItemInstance& Instance, const FTerItemChargeStageRow& Stage)
{
	// 아이템 인스턴스의 Outer는 소유 인벤토리이고, 인벤토리의 Owner가 플레이어 스테이트다.
	const UTerInventoryManagerComponent* Inventory = Cast<UTerInventoryManagerComponent>(Instance.GetOuter());
	const ATerPlayerState* PlayerState = Inventory ? Cast<ATerPlayerState>(Inventory->GetOwner()) : nullptr;
	const int32 Bonus = PlayerState ? PlayerState->GetPotionMaxChargesBonus() : 0;
	return FMath::Max(0, Stage.MaxCharges + Bonus);
}

float UTerItemFragment_Rechargeable::GetHealAmount(const UTerItemInstance& Instance, const FTerItemChargeStageRow& Stage)
{
	const UTerInventoryManagerComponent* Inventory = Cast<UTerInventoryManagerComponent>(Instance.GetOuter());
	const ATerPlayerState* PlayerState = Inventory ? Cast<ATerPlayerState>(Inventory->GetOwner()) : nullptr;
	return Stage.HealAmount + (PlayerState ? PlayerState->GetPotionHealBonus() : 0.0f);
}

int32 UTerItemFragment_Rechargeable::GetMaxCharges(const UTerItemInstance& Instance) const
{
	FTerItemChargeStageRow Stage;
	FString Error;
	return GetCurrentStage(Instance, Stage, Error) ? GetMaxCharges(Instance, Stage) : 0;
}

bool UTerItemFragment_Rechargeable::ApplyMaxChargesBonusChange(
	UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance, const int32 Delta) const
{
	FTerItemChargeStageRow Stage;
	FString Error;
	if (!CanMutate(Inventory, Instance) || !GetCurrentStage(Instance, Stage, Error))
	{
		return false;
	}
	FTerItemChargeState* State = Instance.FindMutableRuntimeState<FTerItemChargeState>();
	const FTerItemChargeState PreviousState = *State;
	const int32 MaxCharges = GetMaxCharges(Instance, Stage);
	State->CurrentCharges = FMath::Clamp(State->CurrentCharges + FMath::Max(0, Delta), 0, MaxCharges);
	if (State->CurrentCharges != PreviousState.CurrentCharges)
	{
		BroadcastChange(Inventory, Instance, PreviousState);
	}
	return true;
}

bool UTerItemFragment_Rechargeable::ResolveUse(const UTerItemInstance& Instance,
	TArray<FTerResolvedConsumableEffect>& OutEffects, FString& OutError) const
{
	OutEffects.Reset();
	FTerItemChargeStageRow Stage;
	if (!CanUse(Instance, Stage, OutError))
	{
		return false;
	}
	if (!EffectRegistry)
	{
		OutError = TEXT("Rechargeable item effect registry is missing.");
		return false;
	}
	const FTerConsumableEffectRegistration* Registration = EffectRegistry->ResolveEffect(TerItemTags::Effect_Consumable_Heal, OutError);
	if (!Registration)
	{
		return false;
	}
	FTerResolvedConsumableEffect& Effect = OutEffects.AddDefaulted_GetRef();
	Effect.EffectTag = TerItemTags::Effect_Consumable_Heal;
	Effect.EffectClass = Registration->EffectClass;
	Effect.SetByCallerTag = Registration->SetByCallerTag;
	Effect.Magnitude = GetHealAmount(Instance, Stage);
	return true;
}

bool UTerItemFragment_Rechargeable::CanUse(const UTerItemInstance& Instance, FString& OutError) const
{
	FTerItemChargeStageRow Stage;
	return CanUse(Instance, Stage, OutError);
}

bool UTerItemFragment_Rechargeable::CanUse(const UTerItemInstance& Instance,
	FTerItemChargeStageRow& OutStage, FString& OutError) const
{
	if (Instance.GetStackCount() != 1)
	{
		OutError = TEXT("Rechargeable item requires a single-item stack.");
		return false;
	}
	if (!GetCurrentStage(Instance, OutStage, OutError))
	{
		return false;
	}
	if (Instance.FindRuntimeState<FTerItemChargeState>()->CurrentCharges == 0)
	{
		OutError = TEXT("Rechargeable item is empty.");
		return false;
	}
	return true;
}

bool UTerItemFragment_Rechargeable::PayUseCost(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance) const
{
	FString Error;
	FTerItemChargeStageRow Stage;
	if (!CanUse(Instance, Stage, Error) || !CanMutate(Inventory, Instance))
	{
		return false;
	}
	return ConsumeValidatedCharge(Inventory, Instance);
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
	return ConsumeValidatedCharge(Inventory, Instance);
}

bool UTerItemFragment_Rechargeable::ConsumeValidatedCharge(
	UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance) const
{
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
	const int32 RefillLevel = FMath::Clamp(State->UpgradeLevel, 0, FMath::Max(0, LastLevel));
	FTerItemChargeStageRow Stage;
	FString Error;
	if (!GetStageData(RefillLevel, Stage, Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Rechargeable item '%s' refill failed: %s"), *GetNameSafe(Definition), *Error);
		return false;
	}
	const FTerItemChargeState PreviousState = *State;
	if (State->UpgradeLevel != RefillLevel)
	{
		UE_LOG(LogTer, Warning, TEXT("Rechargeable item '%s' refill recovered out-of-range upgrade level %d to stage %d."),
			*GetNameSafe(Definition), State->UpgradeLevel, RefillLevel);
	}
	State->UpgradeLevel = RefillLevel;
	State->CurrentCharges = GetMaxCharges(*Instance, Stage);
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
	const FTerConsumableEffectRegistration* Registration = EffectRegistry ? EffectRegistry->ResolveEffect(TerItemTags::Effect_Consumable_Heal, Error) : nullptr;
	if (!Registration)
	{
		Context.AddError(FText::FromString(EffectRegistry ? Error : TEXT("Rechargeable Fragment requires a healing effect registry.")));
		Result = EDataValidationResult::Invalid;
	}
	FTerItemChargeStageRow Stage;
	if (!GetStageData(InitialUpgradeLevel, Stage, Error))
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("Rechargeable InitialUpgradeLevel is invalid: %s"), *Error)));
		Result = EDataValidationResult::Invalid;
	}
	if (!OwnerDefinition.ItemCategory.MatchesTagExact(TerItemTags::Category_Consumable))
	{
		Context.AddError(FText::FromString(TEXT("Rechargeable items require the Consumable category.")));
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}
#endif

void UTerItemFragment_Rechargeable::GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context) const
{
	const FTerItemChargeState* State = Instance.FindRuntimeState<FTerItemChargeState>();
	if (!State)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot build charge info for '%s': charge state is missing."), *GetNameSafe(Instance.GetDefinition()));
		return;
	}
	FTerItemInfoRow& Level = OutRows.AddDefaulted_GetRef();
	Level.KeyTag = TerItemTags::Info_UpgradeLevel;
	Level.Label = NSLOCTEXT("TerItemInfo", "UpgradeLevel", "Upgrade level");
	Level.Value = FText::AsNumber(static_cast<int64>(State->UpgradeLevel) + 1);
	FTerItemChargeStageRow Stage;
	FString Error;
	if (!GetCurrentStage(Instance, Stage, Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot build charge stage info for '%s': %s"), *GetNameSafe(Instance.GetDefinition()), *Error);
		return;
	}
	FTerItemInfoRow& Charges = OutRows.AddDefaulted_GetRef();
	Charges.KeyTag = TerItemTags::Info_Charges;
	Charges.Label = NSLOCTEXT("TerItemInfo", "Charges", "Charges");
	Charges.Value = FText::Format(NSLOCTEXT("TerItemInfo", "ChargeFraction", "{0}/{1}"), FText::AsNumber(State->CurrentCharges), FText::AsNumber(GetMaxCharges(Instance, Stage)));
	FTerItemInfoRow& Heal = OutRows.AddDefaulted_GetRef();
	Heal.KeyTag = TerItemTags::Effect_Consumable_Heal;
	Heal.Label = EffectRegistry ? EffectRegistry->GetEffectDisplayName(TerItemTags::Effect_Consumable_Heal) : FText::FromString(TerItemTags::Effect_Consumable_Heal.GetTag().ToString());
	Heal.Value = FText::AsNumber(GetHealAmount(Instance, Stage));
}
