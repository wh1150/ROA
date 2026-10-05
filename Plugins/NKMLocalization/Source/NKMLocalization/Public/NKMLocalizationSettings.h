#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPath.h"
#include "NKMLocalizationSettings.generated.h"

struct FNKMTextRef;

USTRUCT(BlueprintType)
struct NKMLOCALIZATION_API FNKMStringTableAliasOverride
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Localization")
	FName Alias;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Localization", meta=(AllowedClasses="/Script/Engine.StringTable"))
	FSoftObjectPath TableAsset;
};

USTRUCT(BlueprintType)
struct NKMLOCALIZATION_API FNKMTextBindingField
{
	GENERATED_BODY()

	/** Logical localized field name used by {Field} in the profile key pattern. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding")
	FName FieldName;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding")
	FText DisplayLabel;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding")
	bool bRequired = true;

	/** Optional legacy row property used only by the one-time JSON migration tool. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding")
	FName LegacySourceProperty;
};

USTRUCT(BlueprintType)
struct NKMLOCALIZATION_API FNKMTextBindingProfile
{
	GENERATED_BODY()

	/** Stable profile name referenced by gameplay parsers. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding")
	FName ProfileName;

	/** String Table alias receiving this profile's generated keys. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding")
	FName TableId;

	/** Supports {Id} and {Field}; for example Item.{Id}.{Field}. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding")
	FString KeyPattern = TEXT("{Id}.{Field}");

	/** Opt-in for new profiles; legacy keys remain unchanged. ASCII IDs use R_, others UTF-8 hex H_. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding")
	bool bEncodeRecordIds = false;

	/** Saved table produced by GoogleSheetLoader or another importer. Empty ID property uses RowName. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Record Provider", meta=(AllowedClasses="/Script/Engine.DataTable"))
	FSoftObjectPath RecordDataTable;

	/** Structured JSON filename relative to Authoring Source Root. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Migration")
	FString AuthoringSourceFile;

	/** New authoring profiles may remain drafts until their first JSON/table publication. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding", AdvancedDisplay)
	bool bAllowUnpublishedSource = false;

	/** Stable ID column used by the generic CSV record provider. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Record Provider")
	FName RecordIdColumn;

	/** Optional project-relative CSV used by Reconcile/Verify. An explicit command line CSV overrides it. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Record Provider", meta=(RelativeToGameDir))
	FFilePath RecordSourceFile;

	/** Optional asset containing a reflected record provider object. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Record Provider", meta=(AllowedClasses="/Script/CoreUObject.Object"))
	FSoftObjectPath RecordSourceAsset;

	/** Optional UObject property on Record Source Asset. Empty means the asset itself owns the map. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Record Provider")
	FName RecordSourceObjectProperty;

	/** TMap property containing records on the provider object. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Record Provider")
	FName RecordMapProperty;

	/** Stable ID property on each reflected record. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Record Provider")
	FName RecordIdProperty;

	/** Optional data asset containing the legacy parser object for one-time migration. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Migration", meta=(AllowedClasses="/Script/CoreUObject.Object"))
	FSoftObjectPath LegacySourceAsset;

	/** Object property on Legacy Source Asset that owns the parser UObject. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Migration")
	FName LegacyParserProperty = TEXT("DataParser");

	/** TMap property on the parser containing gameplay rows. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Migration")
	FName LegacyRowMapProperty;

	/** Stable ID property on each legacy row. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Migration")
	FName LegacyRecordIdProperty;

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Binding")
	TArray<FNKMTextBindingField> Fields;
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="NKM Localization"))
class NKMLOCALIZATION_API UNKMLocalizationSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Unreal localization target name and generated artifact stem. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Identity")
	FString LocalizationTargetName = TEXT("NKMText");

	/** Optional segmented table alias prefix. For example NKM allows NKM.Items. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Identity")
	FString TableIdPrefix = TEXT("NKM");

	/** Prefix applied to the full table alias when deriving an asset name. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Identity")
	FString StringTableAssetPrefix = TEXT("ST_");

	/** Native source culture. Keep it first in Supported Cultures. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Cultures")
	FString NativeCulture = TEXT("ko");

	/** Cultures generated, compiled, staged, and exposed by the NKM dashboard. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Cultures")
	TArray<FString> SupportedCultures = {
		TEXT("ko"), TEXT("en"), TEXT("ar"), TEXT("fr"), TEXT("zh-Hans"), TEXT("de"), TEXT("it"),
		TEXT("ja"), TEXT("pt-BR"), TEXT("pl"), TEXT("ru"), TEXT("es-419"), TEXT("es"), TEXT("tr")};

	/** Root package path containing manual UI and generated String Table assets. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Paths", meta=(ContentDir))
	FDirectoryPath StringTableAssetRoot = {TEXT("/Game/Ter/Localization/StringTables")};

	/** DataTable asset folders gathered directly as FText, without profiles or source JSON. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Paths", meta=(ContentDir))
	TArray<FDirectoryPath> DataTableAssetRoots;

	/**
	 * Project-relative directory containing authoring JSON/CSV files shown in the dashboard Texts tab.
	 * Editable from Project Settings or the NKM Localization dashboard. Empty falls back to the default root.
	 */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Paths", meta=(RelativeToGameDir))
	FDirectoryPath AuthoringSourceRoot = {TEXT("Content/Ter/Localization/Source")};

	/**
	 * Project-relative manifest/archive/PO/LocRes output directory.
	 * This is fixed to Content/Ter/Localization/Targets/{LocalizationTargetName}, which Unreal's Localization Dashboard owns.
	 */
	UPROPERTY(VisibleAnywhere, Config, BlueprintReadOnly, Category="Paths", meta=(RelativeToGameDir))
	FDirectoryPath LocalizationTargetRoot = {TEXT("Content/Ter/Localization/Targets/NKMText")};

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="String Tables")
	TArray<FNKMStringTableAliasOverride> TableAliasOverrides;

	/** Central Stable ID + field to String Table key binding rules. */
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Bindings")
	TArray<FNKMTextBindingProfile> TextBindingProfiles;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	bool TryResolveOverride(FName Alias, FName& OutTableId) const;
	const FNKMTextBindingProfile* FindTextBindingProfile(FName ProfileName) const;
	bool TryMakeTextReference(FName ProfileName, FName RecordId, FName FieldName, FNKMTextRef& OutReference) const;
	static bool TryMakeBindingKey(const FNKMTextBindingProfile& Profile, FName RecordId, FName FieldName, FString& OutKey);
	FText ResolveBoundText(FName ProfileName, FName RecordId, FName FieldName) const;
	bool IsAllowedTableId(const FString& TableId) const;
	FString GetNormalizedStringTableAssetRoot() const;
	/** Shared package gather roots used by both Unreal Target and Build All. */
	TArray<FString> GetGatherAssetRoots() const;
	FString GetNormalizedAuthoringSourceRoot() const;
	FString GetNormalizedLocalizationTargetRoot() const;
	static FString GetDefaultAuthoringSourceRoot();
	/** Normalizes a project-relative or absolute in-project directory. Returns false when the path is outside the project. */
	static bool TryNormalizeProjectRelativeDirectory(const FString& InPath, FString& OutRelativePath);
	FString MakeConventionalTablePackagePath(FName Alias) const;
	FString MakeConventionalTableObjectPath(FName Alias) const;

	const FString& GetAppliedStringTableAssetRoot() const { return AppliedStringTableAssetRoot; }
	void SetAppliedStringTableAssetRoot(FString Value) { AppliedStringTableAssetRoot = MoveTemp(Value); }
	const FString& GetAppliedLocalizationTargetRoot() const { return AppliedLocalizationTargetRoot; }
	void SetAppliedLocalizationTargetRoot(FString Value) { AppliedLocalizationTargetRoot = MoveTemp(Value); }
	const FString& GetAppliedLocalizationTargetName() const { return AppliedLocalizationTargetName; }
	void SetAppliedLocalizationTargetName(FString Value) { AppliedLocalizationTargetName = MoveTemp(Value); }
	const TArray<FDirectoryPath>& GetAppliedDataTableAssetRoots() const { return AppliedDataTableAssetRoots; }
	void SetAppliedDataTableAssetRoots(TArray<FDirectoryPath> Value) { AppliedDataTableAssetRoots = MoveTemp(Value); }

private:
	UPROPERTY(Config)
	TArray<FDirectoryPath> AppliedDataTableAssetRoots;

	/** Last root propagated to cook/gather config by the Editor path configurator. */
	UPROPERTY(Config)
	FString AppliedStringTableAssetRoot = TEXT("/Game/Ter/Localization/StringTables");

	UPROPERTY(Config)
	FString AppliedLocalizationTargetRoot = TEXT("Content/Ter/Localization/Targets/NKMText");

	UPROPERTY(Config)
	FString AppliedLocalizationTargetName = TEXT("NKMText");
};
