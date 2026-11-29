// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/TerItemDefinition.h"

#include "Items/TerItemRowData.h"
#include "Items/Equipment/TerEquipmentValidation.h"
#include "Items/TerItemFragment.h"
#include "Items/Fragment/TerItemFragment_Usable.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#if WITH_EDITORONLY_DATA
#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#endif
#include "System/TerAssetManager.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemDefinition)

#define LOCTEXT_NAMESPACE "TerItemDefinition"

namespace TerItemDefinitionPrivate
{
	void CollectRuntimeStateDeclarationErrors(const UTerItemDefinition& Definition,
		const TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& InitialStates, TArray<FString>& Errors)
	{
		using namespace TerEquipmentValidation;
		TSet<const UScriptStruct*> DeclaredTypes;
		for (int32 Index = 0; Index < InitialStates.Num(); ++Index)
		{
			for (int32 StateIndex = 0; StateIndex < InitialStates[Index].Num(); ++StateIndex)
			{
				const auto* Type = InitialStates[Index][StateIndex].GetScriptStruct();
				const FString Location = Path(&Definition, FString::Printf(TEXT("ItemDefinition.Fragments[%d].RuntimeState[%d]"), Index, StateIndex));
				if (!Type || Type == FTerItemRuntimeState::StaticStruct() || !Type->IsChildOf(FTerItemRuntimeState::StaticStruct()))
				{
					Errors.Add(Message(Location, TEXT("RuntimeState 형식이 유효하지 않음"), GetNameSafe(Type), TEXT("FTerItemRuntimeState derived struct")));
				}
				if (DeclaredTypes.Contains(Type))
				{
					Errors.Add(Message(Location, TEXT("RuntimeState 형식이 중복됨"), GetNameSafe(Type), TEXT("unique type")));
				}
				DeclaredTypes.Add(Type);
			}
		}
	}
}

#if WITH_EDITORONLY_DATA
void UTerItemDefinition::UpdateAssetBundleData()
{
	Super::UpdateAssetBundleData();
	if (const auto* Fragment = FindFragment<UTerItemFragment_BurstSlotUpgradeModule>())
	{
		if (const auto* Module = Fragment->Module.Get())
		{
			TArray<FSoftObjectPath> Paths;
			Module->GetPreloadAssets(Paths);
			AssetBundleData.AddBundleAssetsTruncated(FTerBundles::Equipped, Paths);
		}
	}
	if (const auto* Equipment = FindFragment<UTerItemFragment_EquipmentEffects>())
	{
		for (const auto& Ability : Equipment->PassiveAbilities)
		{
			// Editor bundle authoring only; gameplay never loads a class synchronously.
			if (UClass* Class = Ability.LoadSynchronous())
			{
				TArray<FSoftObjectPath> Paths;
				Class->GetDefaultObject<UTerGameplayAbility_EquipmentPassive>()->GetPreloadAssets(Paths);
				AssetBundleData.AddBundleAssetsTruncated(FTerBundles::Equipped, Paths);
			}
		}
	}
}
#endif

const FTerItemCommonRow* UTerItemDefinition::GetCommonData() const
{
	if (CommonDataRow.IsNull())
	{
		return nullptr;
	}

	return CommonDataRow.GetRow<FTerItemCommonRow>(TEXT("UTerItemDefinition::GetCommonData"));
}

FText UTerItemDefinition::GetDisplayName() const
{
	const FTerItemCommonRow* Row = GetCommonData();
	return Row ? Row->DisplayName : FText::GetEmpty();
}

FText UTerItemDefinition::GetDescription() const
{
	const FTerItemCommonRow* Row = GetCommonData();
	return Row ? Row->Description : FText::GetEmpty();
}

ETerItemGrade UTerItemDefinition::GetGrade() const
{
	const FTerItemCommonRow* Row = GetCommonData();
	return Row ? Row->Grade : ETerItemGrade::Common;
}

int32 UTerItemDefinition::GetMaxStackCount() const
{
	const FTerItemCommonRow* CommonData = GetCommonData();
	return !HasRuntimeState() && CommonData ? FMath::Max(1, CommonData->MaxStackCount) : 1;
}

int32 UTerItemDefinition::GetPrice() const
{
	const FTerItemCommonRow* CommonData = GetCommonData();
	return CommonData ? FMath::Max(0, CommonData->Price) : 0;
}

bool UTerItemDefinition::IsSellable() const
{
	const FTerItemCommonRow* Row = GetCommonData();
	return Row && Row->bSellable;
}

bool UTerItemDefinition::IsRemovalBlocked() const
{
	const FTerItemCommonRow* Row = GetCommonData();
	return Row && Row->bRemovalBlocked;
}

bool UTerItemDefinition::HasRuntimeState() const
{
	for (const UTerItemFragment* Fragment : Fragments)
	{
		TArray<TInstancedStruct<FTerItemRuntimeState>> InitialStates;
		if (Fragment)
		{
			Fragment->GetInitialRuntimeState(InitialStates);
		}
		if (!InitialStates.IsEmpty())
		{
			return true;
		}
	}
	return false;
}

void UTerItemDefinition::CollectInitialRuntimeStates(
	TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& OutStates) const
{
	OutStates.Reset();
	OutStates.SetNum(Fragments.Num());
	for (int32 Index = 0; Index < Fragments.Num(); ++Index)
	{
		if (const UTerItemFragment* Fragment = Fragments[Index])
		{
			Fragment->GetInitialRuntimeState(OutStates[Index]);
		}
	}
}

int32 UTerItemDefinition::GetMaxStackCount(
	const TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& InitialStates) const
{
	const FTerItemCommonRow* CommonData = GetCommonData();
	for (const auto& States : InitialStates)
	{
		if (!States.IsEmpty())
		{
			return 1;
		}
	}
	return CommonData ? FMath::Max(1, CommonData->MaxStackCount) : 1;
}

bool UTerItemDefinition::ValidateRuntimeStateDeclarations(FString& OutError) const
{
	TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>> InitialStates;
	CollectInitialRuntimeStates(InitialStates);
	return ValidateRuntimeStateDeclarations(InitialStates, OutError);
}

bool UTerItemDefinition::ValidateRuntimeStateDeclarations(
	const TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>>& InitialStates, FString& OutError) const
{
	TArray<FString> Errors;
	TerItemDefinitionPrivate::CollectRuntimeStateDeclarationErrors(*this, InitialStates, Errors);
	if (!Errors.IsEmpty())
	{
		OutError = Errors[0];
		return false;
	}
	return true;
}

const UTerItemFragment* UTerItemDefinition::FindFragmentByClass(TSubclassOf<UTerItemFragment> FragmentClass) const
{
	if (!FragmentClass)
	{
		return nullptr;
	}

	for (const TObjectPtr<UTerItemFragment>& Fragment : Fragments)
	{
		if (Fragment && Fragment->IsA(FragmentClass))
		{
			return Fragment;
		}
	}

	return nullptr;
}

#if WITH_EDITOR
EDataValidationResult UTerItemDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	using namespace TerEquipmentValidation;
	TArray<FString> Errors;
	if (!ItemCategory.IsValid()) Errors.Add(Message(Path(this, TEXT("ItemDefinition.ItemCategory")), TEXT("아이템 분류가 지정되지 않음")));
	const FString CommonPath = Path(this, TEXT("ItemDefinition.CommonDataRow"), CommonDataRow.DataTable, CommonDataRow.RowName);
	const auto* CommonData = CollectRow<FTerItemCommonRow>(CommonDataRow, CommonPath, Errors);
	if (CommonData)
	{
		if (CommonData->MaxStackCount < 1) Errors.Add(Message(CommonPath + TEXT(".MaxStackCount"), TEXT("최대 스택 개수가 너무 작음"), LexToString(CommonData->MaxStackCount), TEXT(">= 1")));
		if (HasRuntimeState() && CommonData->MaxStackCount != 1) Errors.Add(Message(CommonPath + TEXT(".MaxStackCount"), TEXT("RuntimeState 아이템은 스택 개수가 1이어야 함"), LexToString(CommonData->MaxStackCount), TEXT("1")));
		if (CommonData->Price < 0) Errors.Add(Message(CommonPath + TEXT(".Price"), TEXT("가격이 음수임"), LexToString(CommonData->Price), TEXT(">= 0")));
	}
	TArray<TArray<TInstancedStruct<FTerItemRuntimeState>>> InitialStates;
	CollectInitialRuntimeStates(InitialStates);
	TerItemDefinitionPrivate::CollectRuntimeStateDeclarationErrors(*this, InitialStates, Errors);
	TSet<const UClass*> FragmentClasses;
	FGameplayTagContainer DeclaredActions;
	int32 UsableFragmentCount = 0;
	for (int32 Index = 0; Index < Fragments.Num(); ++Index)
	{
		const UTerItemFragment* Fragment = Fragments[Index];
		if (!Fragment)
		{
			Errors.Add(Message(Path(this, FString::Printf(TEXT("ItemDefinition.Fragments[%d]"), Index)), TEXT("Fragment가 지정되지 않음")));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		FGameplayTagContainer FragmentActions;
		Fragment->GetProvidedActions(FragmentActions);
		for (FGameplayTag Action : FragmentActions)
		{
			if (DeclaredActions.HasTagExact(Action))
			{
				Errors.Add(Message(Path(this, FString::Printf(TEXT("ItemDefinition.Fragments[%d].ProvidedActions"), Index)), TEXT("동일한 액션을 여러 Fragment가 선언함"), Action.ToString(), TEXT("unique action")));
				Result = EDataValidationResult::Invalid;
			}
			DeclaredActions.AddTag(Action);
		}
		bool bAlreadyInSet = false;
		if (Fragment->IsA<UTerItemFragment_Usable>() && ++UsableFragmentCount > 1)
		{
			Errors.Add(Message(Path(this, FString::Printf(TEXT("ItemDefinition.Fragments[%d]"), Index)), TEXT("Usable Fragment는 하나만 사용할 수 있음")));
			Result = EDataValidationResult::Invalid;
		}
		FragmentClasses.Add(Fragment->GetClass(), &bAlreadyInSet);
		if (bAlreadyInSet)
		{
			Errors.Add(Message(Path(this, FString::Printf(TEXT("ItemDefinition.Fragments[%d]"), Index)), TEXT("Fragment 클래스가 중복됨"), Fragment->GetClass()->GetName(), TEXT("unique class")));
			Result = EDataValidationResult::Invalid;
		}

		Result = CombineDataValidationResults(Result, Fragment->ValidateFragment(*this, Context));
	}

	return CombineDataValidationResults(Result, Report(Context, Errors));
}
#endif

#undef LOCTEXT_NAMESPACE
