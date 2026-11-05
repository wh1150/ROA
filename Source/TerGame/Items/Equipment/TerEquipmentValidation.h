#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

/** Shared diagnostic formatting; no editor types enter runtime resolution. */
namespace TerEquipmentValidation
{
	inline FString Path(const UObject* Asset, const FString& Field, const UDataTable* Table = nullptr, FName Row = NAME_None)
	{
		return FString::Printf(TEXT("%s › %s%s"), *GetPathNameSafe(Asset), *Field,
			Table || !Row.IsNone() ? *FString::Printf(TEXT(" (%s:%s)"), *GetNameSafe(Table), *Row.ToString()) : TEXT(""));
	}

	inline FString Message(const FString& Path, const FString& Description,
		const FString& Current = FString(), const FString& Required = FString())
	{
		FString Location = Path;
		// Keep a field suffix before the optional table/row locator.
		int32 RowStart;
		if (Location.FindChar(TEXT('('), RowStart))
		{
			const int32 RowEnd = Location.Find(TEXT(")"), ESearchCase::CaseSensitive, ESearchDir::FromStart, RowStart);
			if (RowEnd != INDEX_NONE && RowEnd + 1 < Location.Len())
				Location = Location.Left(RowStart - 1) + Location.Mid(RowEnd + 1) + TEXT(" ") + Location.Mid(RowStart, RowEnd - RowStart + 1);
		}
		FString Detail = Description;
		if (!Current.IsEmpty() && !Required.IsEmpty())
			Detail += FString::Printf(TEXT(" (현재: %s, 필요: %s)"), *Current, *Required);
		else if (!Current.IsEmpty()) Detail += TEXT("; 현재: ") + Current;
		else if (!Required.IsEmpty()) Detail += TEXT("; 필요: ") + Required;
		return Location + TEXT(": ") + Detail;
	}

	inline FString RegistryMessage(const FString& SourcePath, const UObject* Registry, FGameplayTag EffectTag,
		const FString& Field, const FString& Description, const FString& Current = FString(), const FString& Required = FString())
	{
		const FString Detail = Message(Path(Registry, FString::Printf(TEXT("Effects[%s]%s"), *EffectTag.ToString(), *Field)),
			Description, Current, Required);
		return SourcePath.IsEmpty() ? Detail : Message(SourcePath, TEXT("레지스트리 결함 — ") + Detail);
	}

	template<typename RowType, typename PathFactory>
	const RowType* CollectRowDeferred(const FDataTableRowHandle& Handle, PathFactory&& MakePath, TArray<FString>& Errors)
	{
		const bool bCorrectStruct = Handle.DataTable && Handle.DataTable->GetRowStruct() == RowType::StaticStruct();
		const RowType* Row = nullptr;
		if (bCorrectStruct && !Handle.RowName.IsNone())
		{
			Row = Handle.DataTable->FindRow<RowType>(Handle.RowName, TEXT("EquipmentResolution"), false);
			if (Row)
			{
				return Row;
			}
		}

		const FString Location = MakePath();
		if (!Handle.DataTable)
		{
			Errors.Add(Message(Location + TEXT(".DataTable"), TEXT("테이블이 지정되지 않음")));
		}
		if (Handle.DataTable && !bCorrectStruct)
		{
			Errors.Add(Message(Location + TEXT(".DataTable.RowStruct"), TEXT("row 형식이 다름"),
				GetNameSafe(Handle.DataTable->GetRowStruct()), RowType::StaticStruct()->GetName()));
		}
		if (Handle.RowName.IsNone())
		{
			Errors.Add(Message(Location + TEXT(".RowName"), TEXT("RowName이 지정되지 않음")));
		}
		if (bCorrectStruct && !Handle.RowName.IsNone())
		{
			Errors.Add(Message(Location, TEXT("선택한 row가 테이블에 없음")));
		}
		return nullptr;
	}

	template<typename RowType>
	const RowType* CollectRow(const FDataTableRowHandle& Handle, const FString& Path, TArray<FString>& Errors)
	{
		return CollectRowDeferred<RowType>(Handle, [&Path]()
		{
			return Path;
		}, Errors);
	}

#if WITH_EDITOR
	inline EDataValidationResult Report(FDataValidationContext& Context, const TArray<FString>& Errors)
	{
		for (const FString& Error : Errors) Context.AddError(FText::FromString(Error));
		return Errors.IsEmpty() ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
	}
#endif
}
