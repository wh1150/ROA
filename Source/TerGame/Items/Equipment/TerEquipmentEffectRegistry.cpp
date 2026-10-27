#include "Items/Equipment/TerEquipmentEffectRegistry.h"

#include "GameplayEffect.h"
#include "Items/Equipment/TerEquipmentValidation.h"
#include "Items/Equipment/TerEquipmentEffectSource.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentEffectRegistry)

FText FTerEquipmentEffectRegistration::FormatValue(const float Value) const
{
	if (ValueFormat == ETerEquipmentValueFormat::Default) return FText::AsNumber(Value);
	FNumberFormattingOptions Options;
	Options.MinimumFractionalDigits = Options.MaximumFractionalDigits =
		ValueFormat == ETerEquipmentValueFormat::Integer ? 0 : FMath::Clamp(FractionalDigits, 0, 9);
	return ValueFormat == ETerEquipmentValueFormat::Percent
		? FText::AsPercent(Value, &Options) : FText::AsNumber(Value, &Options);
}

FText UTerEquipmentEffectRegistry::GetEffectDisplayName(const FGameplayTag EffectTag) const
{
	const FTerEquipmentEffectRegistration* Entry = Effects.Find(EffectTag);
	return Entry && !Entry->DisplayName.IsEmpty() ? Entry->DisplayName : FText::FromString(EffectTag.ToString());
}

#if WITH_EDITOR
void UTerEquipmentEffectRegistry::CollectRegistrationErrors(FGameplayTag EffectTag,
	const FString& Path, TArray<FString>& Errors) const
{
	using namespace TerEquipmentValidation;
	auto AddError = [&](const FString& Field, const FString& Description, const FString& Current = FString(), const FString& Required = FString())
	{
		Errors.Add(RegistryMessage(Path, this, EffectTag, Field, Description, Current, Required));
	};
	const auto* Entry = Effects.Find(EffectTag);
	if (!Entry) { AddError(TEXT(""), TEXT("레지스트리에 등록되지 않음")); return; }
	if (!EffectTag.IsValid()) AddError(TEXT(""), TEXT("태그가 지정되지 않음"));
	if (!Entry->EffectClass) AddError(TEXT(".EffectClass"), TEXT("GE 클래스가 지정되지 않음"));
	if (Entry->EffectClass && Entry->EffectClass->HasAnyClassFlags(CLASS_Abstract))
		AddError(TEXT(".EffectClass"), TEXT("abstract 클래스는 사용할 수 없음"), Entry->EffectClass->GetName(), TEXT("concrete GameplayEffect"));
	if (!Entry->SetByCallerTag.IsValid()) AddError(TEXT(".SetByCallerTag"), TEXT("태그가 지정되지 않음"));
}

EDataValidationResult UTerEquipmentEffectRegistry::IsDataValid(FDataValidationContext& Context) const
{
	using namespace TerEquipmentValidation;
	const auto SuperResult = Super::IsDataValid(Context);
	TArray<FString> Errors;
	for (const auto& Pair : Effects)
	{
		const FString Location = Path(this, FString::Printf(TEXT("EffectRegistry.Effects[%s]"), *Pair.Key.ToString()));
		CollectRegistrationErrors(Pair.Key, FString(), Errors);
		if (Pair.Value.EffectClass) TerEquipmentEffects::CollectEffectShapeErrors(
			*Pair.Value.EffectClass->GetDefaultObject<UGameplayEffect>(), Pair.Value.SetByCallerTag, Location, Errors);
		if (Pair.Value.DisplayName.IsEmpty()) Context.AddWarning(FText::FromString(Message(Location + TEXT(".DisplayName"), TEXT("표시 이름이 없어 태그를 표시함"))));
		if (Pair.Value.FractionalDigits < 0 || Pair.Value.FractionalDigits > 9)
			Context.AddWarning(FText::FromString(Message(Location + TEXT(".FractionalDigits"), TEXT("표시 소수 자릿수를 범위 안으로 제한함"), LexToString(Pair.Value.FractionalDigits), TEXT("0..9"))));
	}
	for (const auto& Pair : EventDisplayNames)
	{
		const FString Location = Path(this, FString::Printf(TEXT("EffectRegistry.EventDisplayNames[%s]"), *Pair.Key.ToString()));
		if (!Pair.Key.IsValid()) Context.AddWarning(FText::FromString(Message(Location, TEXT("이벤트 태그가 지정되지 않음"))));
		if (Pair.Value.IsEmpty()) Context.AddWarning(FText::FromString(Message(Location, TEXT("이벤트 표시 이름이 비어 있음"))));
	}
	return CombineDataValidationResults(SuperResult, Report(Context, Errors));
}
#endif
