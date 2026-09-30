#pragma once

#include "CoreMinimal.h"
#include "Dialogue/NKMDialogueTypes.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "NKMDialogueSettings.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialogueProviderRegistration
{
	GENERATED_BODY()

	/** Stable identifier serialized by Dialogue JSON. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Provider")
	FName ProviderId;

	/** Provider implementation used as the editor schema source and runtime type contract. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Provider",
		meta=(MustImplement="/Script/TerGame.NKMDialogueContextProvider"))
	TSoftClassPtr<UObject> ProviderClass;
};

/** Project-wide provider catalog shared by Dialogue authoring and runtime validation. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="NKM Dialogue"))
class TERGAME_API UNKMDialogueSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category="Providers", meta=(TitleProperty="ProviderId"))
	TArray<FNKMDialogueProviderRegistration> Providers;

	const FNKMDialogueProviderRegistration* FindProvider(FName ProviderId) const;

	bool GetProviderValueDescriptors(
		FName ProviderId,
		TArray<FNKMDialogueProvidedValueDescriptor>& OutValues,
		FText& OutError) const;

	bool IsProviderInstanceCompatible(FName ProviderId, const UObject* Provider) const;
};
