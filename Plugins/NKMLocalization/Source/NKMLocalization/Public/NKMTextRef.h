#pragma once

#include "CoreMinimal.h"
#include "Internationalization/Text.h"
#include "Internationalization/LocKeyFuncs.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NKMTextRef.generated.h"

UENUM(BlueprintType)
enum class ENKMTextFormatArgumentType : uint8
{
	Text UMETA(DisplayName="FText"),
	Integer UMETA(DisplayName="int64"),
	Number UMETA(DisplayName="double"),
	Gender UMETA(DisplayName="ENKMTextGender")
};

UENUM(BlueprintType)
enum class ENKMTextGender : uint8
{
	Masculine,
	Feminine,
	Neuter
};

/** A named, typed value supplied to an Unreal FText format pattern. */
USTRUCT(BlueprintType)
struct NKMLOCALIZATION_API FNKMTextFormatArgument
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Localization")
	FString ArgumentName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Localization")
	ENKMTextFormatArgumentType ArgumentType = ENKMTextFormatArgumentType::Text;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Localization")
	FText TextValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Localization")
	int64 IntegerValue = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Localization")
	double NumberValue = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Localization")
	ENKMTextGender GenderValue = ENKMTextGender::Neuter;
};

USTRUCT(BlueprintType)
struct NKMLOCALIZATION_API FNKMTextRef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Localization")
	FName TableId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Localization")
	FString Key;

	FNKMTextRef() = default;
	FNKMTextRef(FName InTableId, FString InKey)
		: TableId(InTableId), Key(MoveTemp(InKey))
	{
	}

	bool IsSet() const { return !TableId.IsNone() && !Key.IsEmpty(); }
	FString ToString() const;
	FText Resolve() const;
	/** Non-blocking resolution that rejects missing tables/keys instead of returning a placeholder. */
	bool TryResolve(FText& OutText) const;

	static bool Parse(const FString& Value, FName DefaultTableId, FNKMTextRef& OutRef, FString* OutError = nullptr);
	static bool ResolveTableId(FName AliasOrObjectPath, FName& OutRuntimeTableId);

	bool ExportTextItem(FString& ValueStr, const FNKMTextRef& DefaultValue, UObject* Parent, int32 PortFlags, UObject* ExportRootScope) const;
	bool ImportTextItem(const TCHAR*& Buffer, int32 PortFlags, UObject* Parent, FOutputDevice* ErrorText);

	bool operator==(const FNKMTextRef& Other) const { return TableId == Other.TableId && Key == Other.Key; }
	bool operator!=(const FNKMTextRef& Other) const { return !(*this == Other); }
};

template<>
struct TStructOpsTypeTraits<FNKMTextRef> : public TStructOpsTypeTraitsBase2<FNKMTextRef>
{
	enum
	{
		WithIdenticalViaEquality = true,
		WithExportTextItem = true,
		WithImportTextItem = true
	};
};

/** Shared authoring/runtime validation for standard Unreal argument modifiers. */
using FNKMTextArgumentTypes = TMap<FString, ENKMTextFormatArgumentType, FDefaultSetAllocator, FLocKeyMapFuncs<ENKMTextFormatArgumentType>>;

class NKMLOCALIZATION_API FNKMTextFormatValidator
{
public:
	static bool Validate(const FString& Pattern, const FString& Culture,
		const FNKMTextArgumentTypes& Types, TArray<FString>& Errors, TArray<FString>& Warnings);
	/** Infer only types constrained by plural/ordinal/gender/hpp, for texts without typed metadata. */
	static void InferArgumentTypes(const FString& Pattern, FNKMTextArgumentTypes& Types);
	static bool ReadArgumentTypes(const TMap<FName, FString>& Metadata, FNKMTextArgumentTypes& Types, TArray<FString>& Errors);
	static FString WriteArgumentTypes(const FNKMTextArgumentTypes& Types);
};

UCLASS()
class NKMLOCALIZATION_API UNKMLocalizationTextLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category="NKM|Localization")
	static FText ResolveTextReference(const FNKMTextRef& TextReference);

	/** Resolve a String Table entry and format named text, numeric, plural, and gender arguments. */
	UFUNCTION(BlueprintPure, Category="NKM|Localization")
	static FText FormatTextReference(const FNKMTextRef& TextReference, const TArray<FNKMTextFormatArgument>& Arguments);

	/** Format any FText using Unreal's named FTextFormat/ICU syntax. */
	UFUNCTION(BlueprintPure, Category="NKM|Localization")
	static FText FormatText(const FText& Pattern, const TArray<FNKMTextFormatArgument>& Arguments);

	UFUNCTION(BlueprintPure, Category="NKM|Localization", meta=(DisplayName="Make NKM Text Format Argument"))
	static FNKMTextFormatArgument MakeTextArgument(const FString& ArgumentName, const FText& Value);

	UFUNCTION(BlueprintPure, Category="NKM|Localization", meta=(DisplayName="Make NKM Integer Format Argument"))
	static FNKMTextFormatArgument MakeIntegerArgument(const FString& ArgumentName, int64 Value);

	UFUNCTION(BlueprintPure, Category="NKM|Localization", meta=(DisplayName="Make NKM Number Format Argument"))
	static FNKMTextFormatArgument MakeNumberArgument(const FString& ArgumentName, double Value);

	UFUNCTION(BlueprintPure, Category="NKM|Localization", meta=(DisplayName="Make NKM Gender Format Argument"))
	static FNKMTextFormatArgument MakeGenderArgument(const FString& ArgumentName, ENKMTextGender Value);

	UFUNCTION(BlueprintPure, Category="NKM|Localization")
	static bool ParseTextReference(const FString& Value, FName DefaultTableId, FNKMTextRef& OutReference);

	UFUNCTION(BlueprintPure, Category="NKM|Localization")
	static bool MakeBoundTextReference(FName BindingProfile, FName RecordId, FName FieldName, FNKMTextRef& OutReference);

	/** Canonical runtime entry point for data-driven localized fields. */
	UFUNCTION(BlueprintPure, Category="NKM|Localization")
	static FText ResolveBoundText(FName BindingProfile, FName RecordId, FName FieldName);

	/** Returns false for absent optional fields or tables not yet preloaded. Never blocks on asset loading. */
	UFUNCTION(BlueprintPure, Category="NKM|Localization")
	static bool TryResolveBoundText(FName BindingProfile, FName RecordId, FName FieldName, FText& OutText);
};
