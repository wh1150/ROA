#include "Dialogue/TerDialogueActionResult.h"
#include "Dialogue/TerDialogueSettings.h"
#include "UObject/UnrealType.h"
#include "Dom/JsonObject.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialogueActionResult)

bool FTerDialogueStoredActionResult::Serialize(FArchive& Ar)
{
	Ar << ActionTag << Status << OutcomeTag << PayloadVersion;
	// Result schemas are validated value objects. Preserve their fields independently
	// of nested SaveGame flags; live request/receiver references are not stored here.
	const bool bSaveGame = Ar.IsSaveGame();
	Ar.ArIsSaveGame = false;
	Payload.Serialize(Ar);
	Ar.ArIsSaveGame = bSaveGame;
	return true;
}

namespace TerDialogueActionResults
{
	bool ImportPredicate(const TSharedPtr<FJsonObject>& Json, FTerDialogueResultPredicate& P, FString& Error)
	{
		FString Key, Field, Op, Tag;
		if (!Json || !Json->TryGetStringField(TEXT("resultKey"), Key) || Key.IsEmpty()
			|| !Json->TryGetStringField(TEXT("field"), Field) || !Json->TryGetStringField(TEXT("comparison"), Op))
		{ Error = TEXT("ActionResult requires resultKey, field and comparison."); return false; }
		const int64 Value = StaticEnum<ETerDialogueResultComparison>()->GetValueByNameString(Op);
		if (Value == INDEX_NONE) { Error = TEXT("Unknown result comparison."); return false; }
		P.ResultKey = FName(*Key); P.Field = FName(*Field); P.Comparison = static_cast<ETerDialogueResultComparison>(Value);
		Json->TryGetStringField(TEXT("value"), P.Value); Json->TryGetNumberField(TEXT("tolerance"), P.Tolerance);
		if (Json->TryGetStringField(TEXT("actionTag"), Tag)) { P.ActionTag = FGameplayTag::RequestGameplayTag(FName(*Tag), false); if (!P.ActionTag.IsValid()) { Error = TEXT("Unknown result ActionTag."); return false; } }
		return true;
	}
	TSharedPtr<FJsonObject> ExportPredicate(const FTerDialogueResultPredicate& P)
	{
		auto Json = MakeShared<FJsonObject>(); Json->SetStringField(TEXT("resultKey"), P.ResultKey.ToString());
		Json->SetStringField(TEXT("field"), P.Field.ToString()); Json->SetStringField(TEXT("comparison"), StaticEnum<ETerDialogueResultComparison>()->GetNameStringByValue(static_cast<int64>(P.Comparison)));
		Json->SetStringField(TEXT("value"), P.Value); Json->SetNumberField(TEXT("tolerance"), P.Tolerance);
		if (P.ActionTag.IsValid()) { Json->SetStringField(TEXT("actionTag"), P.ActionTag.ToString()); } return Json;
	}
	static bool Fail(FText& Error, const TCHAR* Message) { Error = FText::FromString(Message); return false; }
	static bool IsEquality(ETerDialogueResultComparison Op)
	{ return Op == ETerDialogueResultComparison::Equal || Op == ETerDialogueResultComparison::NotEqual; }
	static FProperty* FindField(FGameplayTag Tag, FName Name)
	{
		const auto* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(Tag);
		return Schema && Schema->DefaultResultPayload.IsValid() ? Schema->DefaultResultPayload.GetScriptStruct()->FindPropertyByName(Name) : nullptr;
	}
	bool Validate(FGameplayTag Tag, const FTerDialogueStoredActionResult& Result, FText& Error)
	{
		if (Result.ActionTag != Tag || static_cast<uint8>(Result.Status) > static_cast<uint8>(ETerDialogueActionStatus::TimedOut))
		{ return Fail(Error, TEXT("Invalid Action result identity/status.")); }
		const auto* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(Tag);
		const bool bNormal = Result.Status == ETerDialogueActionStatus::Completed || Result.Status == ETerDialogueActionStatus::Skipped;
		if (Schema && bNormal && !Schema->AllowedOutcomes.IsEmpty() && !Schema->AllowedOutcomes.HasTagExact(Result.OutcomeTag))
		{ return Fail(Error, TEXT("Result OutcomeTag is not registered for this Action.")); }
		if (Result.OutcomeTag.IsValid() && (!Schema || !Schema->AllowedOutcomes.HasTagExact(Result.OutcomeTag)))
		{ return Fail(Error, TEXT("Unregistered Action outcome.")); }
		if (Schema && Schema->DefaultResultPayload.IsValid() && bNormal)
		{
			if (Result.Payload.GetScriptStruct() != Schema->DefaultResultPayload.GetScriptStruct() || Schema->ResultVersion < 1 || Result.PayloadVersion != Schema->ResultVersion)
			{ return Fail(Error, TEXT("Action result payload type/version mismatch.")); }
		}
		if (Result.Payload.IsValid())
		{
			if (!Schema || !Schema->DefaultResultPayload.IsValid() || Result.Payload.GetScriptStruct() != Schema->DefaultResultPayload.GetScriptStruct() || Result.PayloadVersion != Schema->ResultVersion)
			{ return Fail(Error, TEXT("Unregistered result payload.")); }
			return TerDialogueActionPayload::ValidateValue(Result.Payload, Error);
		}
		return Result.PayloadVersion == 0 || Fail(Error, TEXT("Empty result payload requires version zero."));
	}
	TArray<FString> GetFields(FGameplayTag Tag)
	{
		TArray<FString> Fields{TEXT("Status"), TEXT("OutcomeTag")};
		const auto* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(Tag);
		if (Schema && Schema->DefaultResultPayload.IsValid())
		{
			for (TFieldIterator<FProperty> It(Schema->DefaultResultPayload.GetScriptStruct()); It; ++It)
			{
				if (It->ArrayDim == 1 && (CastField<FBoolProperty>(*It) || CastField<FNumericProperty>(*It) || CastField<FEnumProperty>(*It) || CastField<FNameProperty>(*It)
					|| (CastField<FStructProperty>(*It) && CastField<FStructProperty>(*It)->Struct == FGameplayTag::StaticStruct()))) { Fields.Add(It->GetName()); }
			}
		}
		return Fields;
	}
	bool ValidatePredicate(FGameplayTag Tag, const FTerDialogueResultPredicate& P, FText& Error)
	{
		if (P.ResultKey.IsNone() || !FMath::IsFinite(P.Tolerance) || P.Tolerance < 0 || static_cast<uint8>(P.Comparison) > static_cast<uint8>(ETerDialogueResultComparison::NotExists))
		{ return Fail(Error, TEXT("Invalid result predicate.")); }
		if (P.Comparison == ETerDialogueResultComparison::Exists || P.Comparison == ETerDialogueResultComparison::NotExists) { return true; }
		if (!GetFields(Tag).Contains(P.Field.ToString())) { return Fail(Error, TEXT("Unknown or unsupported result field.")); }
		if (P.Field == TEXT("Status"))
		{ return (IsEquality(P.Comparison) && StaticEnum<ETerDialogueActionStatus>()->GetValueByNameString(P.Value) != INDEX_NONE) || Fail(Error, TEXT("Status requires a declared status and equality comparison.")); }
		if (P.Field == TEXT("OutcomeTag"))
		{
			const auto* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(Tag);
			return (IsEquality(P.Comparison) && Schema && Schema->AllowedOutcomes.HasTagExact(FGameplayTag::RequestGameplayTag(FName(*P.Value), false))) || Fail(Error, TEXT("Outcome comparison requires a registered exact outcome."));
		}
		FProperty* Field = FindField(Tag, P.Field);
		UEnum* Enum = nullptr;
		if (auto* E = CastField<FEnumProperty>(Field)) { Enum = E->GetEnum(); }
		if (auto* B = CastField<FByteProperty>(Field)) { Enum = B->Enum; }
		if (Enum) { return (IsEquality(P.Comparison) && Enum->GetValueByNameString(P.Value) != INDEX_NONE) || Fail(Error, TEXT("Enum comparison requires a declared enum value.")); }
		if (auto* N = CastField<FNumericProperty>(Field))
		{
			if (CastField<FUInt64Property>(Field)) { uint64 Value; return (!P.Value.StartsWith(TEXT("-")) && LexTryParseString(Value, *P.Value)) || Fail(Error, TEXT("Result uint64 comparison requires unsigned integer text.")); }
			if (N->IsInteger()) { int64 Value; return LexTryParseString(Value, *P.Value) || Fail(Error, TEXT("Result integer comparison requires int64 text.")); }
			double Value; return (LexTryParseString(Value, *P.Value) && FMath::IsFinite(Value)) || Fail(Error, TEXT("Result numeric comparison requires a finite value."));
		}
		if (!IsEquality(P.Comparison)) { return Fail(Error, TEXT("This result type only supports equality.")); }
		if (CastField<FBoolProperty>(Field)) { return (P.Value == TEXT("true") || P.Value == TEXT("false")) || Fail(Error, TEXT("Result bool requires true/false.")); }
		return true;
	}
	bool Matches(const FTerDialogueStoredActionResult* Result, const FTerDialogueResultPredicate& P)
	{
		if (P.Comparison == ETerDialogueResultComparison::Exists) { return Result != nullptr; }
		if (P.Comparison == ETerDialogueResultComparison::NotExists) { return Result == nullptr; }
		if (!Result) { return false; }
		if (P.ActionTag.IsValid() && P.ActionTag != Result->ActionTag) { return false; }
		FText Error;
		if (!ValidatePredicate(Result->ActionTag, P, Error)) { return false; }
		bool Equal = false;
		if (P.Field == TEXT("Status")) { Equal = StaticEnum<ETerDialogueActionStatus>()->GetValueByNameString(P.Value) == static_cast<int64>(Result->Status); }
		else if (P.Field == TEXT("OutcomeTag")) { Equal = Result->OutcomeTag.ToString() == P.Value; }
		else
		{
			if (!Result->Payload.IsValid()) { return false; }
			FProperty* Field = FindField(Result->ActionTag, P.Field);
			const void* Value = Field->ContainerPtrToValuePtr<void>(Result->Payload.GetMemory());
			UEnum* Enum = nullptr; int64 EnumValue = 0;
			if (auto* E = CastField<FEnumProperty>(Field)) { Enum = E->GetEnum(); EnumValue = E->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value); }
			if (auto* B = CastField<FByteProperty>(Field); B && B->Enum) { Enum = B->Enum; EnumValue = B->GetPropertyValue(Value); }
			if (Enum) { Equal = Enum->GetValueByNameString(P.Value) == EnumValue; }
			else if (auto* N = CastField<FNumericProperty>(Field))
			{
				int Order = 0;
				if (CastField<FUInt64Property>(Field)) { uint64 Expected = 0; LexTryParseString(Expected, *P.Value); const uint64 Actual = N->GetUnsignedIntPropertyValue(Value); Order = Actual < Expected ? -1 : Actual > Expected ? 1 : 0; }
				else if (N->IsInteger()) { int64 Expected = 0; LexTryParseString(Expected, *P.Value); const int64 Actual = N->GetSignedIntPropertyValue(Value); Order = Actual < Expected ? -1 : Actual > Expected ? 1 : 0; }
				else { double Expected = 0; LexTryParseString(Expected, *P.Value); const double Delta = N->GetFloatingPointPropertyValue(Value) - Expected; Order = FMath::Abs(Delta) <= P.Tolerance ? 0 : Delta < 0 ? -1 : 1; }
				switch (P.Comparison)
				{
				case ETerDialogueResultComparison::Equal: return Order == 0;
				case ETerDialogueResultComparison::NotEqual: return Order != 0;
				case ETerDialogueResultComparison::Less: return Order < 0;
				case ETerDialogueResultComparison::LessOrEqual: return Order <= 0;
				case ETerDialogueResultComparison::Greater: return Order > 0;
				case ETerDialogueResultComparison::GreaterOrEqual: return Order >= 0;
				default: return false;
				}
			}
			else if (auto* B = CastField<FBoolProperty>(Field)) { Equal = B->GetPropertyValue(Value) == (P.Value == TEXT("true")); }
			else if (auto* Name = CastField<FNameProperty>(Field)) { Equal = Name->GetPropertyValue(Value) == FName(*P.Value); }
			else { Equal = static_cast<const FGameplayTag*>(Value)->ToString() == P.Value; }
		}
		return P.Comparison == ETerDialogueResultComparison::Equal ? Equal : !Equal;
	}
}
