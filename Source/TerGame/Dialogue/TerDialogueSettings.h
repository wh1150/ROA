#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueTypes.h"
#include "Dialogue/TerDialogueActionPayload.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "TerDialogueSettings.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueProviderRegistration
{
	GENERATED_BODY()

	/** Stable identifier serialized by Dialogue JSON. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Provider")
	FName ProviderId;

	/** Provider implementation used as the editor schema source and runtime type contract. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Provider",
		meta=(MustImplement="/Script/TerGame.TerDialogueContextProvider"))
	TSoftClassPtr<UObject> ProviderClass;
};

/** Project-wide provider catalog shared by Dialogue authoring and runtime validation. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ter Dialogue"))
class TERGAME_API UTerDialogueSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category="Providers", meta=(TitleProperty="ProviderId"))
	TArray<FTerDialogueProviderRegistration> Providers;
	UPROPERTY(Config, EditAnywhere, Category="Actions", meta=(TitleProperty="ActionTag"))
	TArray<FTerDialogueActionSchema> ActionSchemas;
	const FTerDialogueActionSchema* FindActionSchema(FGameplayTag Tag) const;

	const FTerDialogueProviderRegistration* FindProvider(FName ProviderId) const;

#if WITH_EDITOR
	/** Loads provider defaults only for editor authoring validation; runtime providers are preloaded asynchronously. */
	bool GetProviderValueDescriptors(
		FName ProviderId,
		TArray<FTerDialogueProvidedValueDescriptor>& OutValues,
		FText& OutError) const;
#endif

	bool IsProviderInstanceCompatible(FName ProviderId, const UObject* Provider) const;
};
