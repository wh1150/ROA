#include "Items/Fragment/TerItemFragment_Consumable.h"

#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemRowData.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_Consumable)

bool UTerItemFragment_Consumable::CanUse(const UTerItemInstance& Instance, FString& OutError) const
{
	const UTerItemDefinition* Definition = Instance.GetDefinition();
	if (!Definition || Definition->FindFragment<UTerItemFragment_Usable>() != this)
	{
		OutError = TEXT("The requested item has no supported consumable Fragment.");
		return false;
	}
	if (Definition->IsRemovalBlocked())
	{
		OutError = TEXT("Consumption is blocked by the common row.");
		return false;
	}
	if (ConsumeCount < 1)
	{
		OutError = TEXT("The configured consume count must be at least one.");
		return false;
	}
	if (Instance.GetStackCount() < ConsumeCount)
	{
		OutError = TEXT("The requested item stack cannot pay the configured consume count.");
		return false;
	}
	return true;
}

bool UTerItemFragment_Consumable::ResolveUse(const UTerItemInstance& Instance,
	TArray<FTerResolvedConsumableEffect>& OutEffects, FString& OutError) const
{
	OutEffects.Reset();
	return CanUse(Instance, OutError) && ResolveEffects(*Instance.GetDefinition(), OutEffects, OutError);
}

bool UTerItemFragment_Consumable::PayUseCost(UTerInventoryManagerComponent& Inventory, UTerItemInstance& Instance) const
{
	FString Error;
	return CanUse(Instance, Error) && Inventory.ConsumeItem(&Instance, ConsumeCount) == ConsumeCount;
}

bool UTerItemFragment_Consumable::ResolveEffects(const UTerItemDefinition& Definition,
	TArray<FTerResolvedConsumableEffect>& OutEffects, FString& OutError) const
{
	OutEffects.Reset();
	if (!EffectRegistry || EffectRows.IsEmpty() || Definition.GetRowName().IsNone())
	{
		OutError = TEXT("Consumable requires a registry, selected effect rows and an item common RowName.");
		return false;
	}
	for (const FDataTableRowHandle& Handle : EffectRows)
	{
		if (!Handle.DataTable || Handle.DataTable->GetRowStruct() != FTerConsumableEffectRow::StaticStruct() || Handle.RowName.IsNone())
		{
			OutError = TEXT("Consumable effect row must select a table of FTerConsumableEffectRow and a row name.");
			return false;
		}
		const FTerConsumableEffectRow* Row = Handle.DataTable->FindRow<FTerConsumableEffectRow>(
			Handle.RowName, TEXT("Consumable::ResolveEffects"), false);
		if (!Row || Row->ItemRowName != Definition.GetRowName() || !FMath::IsFinite(Row->Magnitude))
		{
			OutError = FString::Printf(TEXT("Consumable row '%s' is missing, belongs to another item or has a non-finite magnitude."), *Handle.RowName.ToString());
			return false;
		}
		const FTerConsumableEffectRegistration* Registration = EffectRegistry->ResolveEffect(Row->EffectTag, OutError);
		if (!Registration)
		{
			return false;
		}
		FTerResolvedConsumableEffect& Effect = OutEffects.AddDefaulted_GetRef();
		Effect.EffectTag = Row->EffectTag;
		Effect.EffectClass = Registration->EffectClass;
		Effect.SetByCallerTag = Registration->SetByCallerTag;
		Effect.Magnitude = Row->Magnitude;
	}
	return true;
}

void UTerItemFragment_Consumable::GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context) const
{
	TArray<FTerResolvedConsumableEffect> Effects;
	FString Error;
	if (!Instance.GetDefinition() || !ResolveEffects(*Instance.GetDefinition(), Effects, Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot build consumable info for '%s': %s"), *GetNameSafe(Instance.GetDefinition()), *Error);
		return;
	}
	for (const FTerResolvedConsumableEffect& Effect : Effects)
	{
		FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
		Row.KeyTag = Effect.EffectTag;
		Row.Label = EffectRegistry->GetEffectDisplayName(Effect.EffectTag);
		Row.Value = FText::AsNumber(Effect.Magnitude);
	}
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_Consumable::ValidateFragment(
	const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::ValidateFragment(OwnerDefinition, Context);
	if (!OwnerDefinition.ItemCategory.MatchesTagExact(TerItemTags::Category_Consumable))
	{
		Context.AddError(FText::FromString(TEXT("Consumable Fragment requires Ter.Item.Category.Consumable.")));
		Result = EDataValidationResult::Invalid;
	}
	TArray<FTerResolvedConsumableEffect> ResolvedEffects;
	FString Error;
	if (!ResolveEffects(OwnerDefinition, ResolvedEffects, Error))
	{
		Context.AddError(FText::FromString(Error));
		Result = EDataValidationResult::Invalid;
	}
	if (ConsumeCount < 1)
	{
		Context.AddError(FText::FromString(TEXT("Consumable ConsumeCount must be at least 1.")));
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}
#endif
