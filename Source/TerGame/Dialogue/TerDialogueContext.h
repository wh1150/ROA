#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueTypes.h"
#include "UObject/Interface.h"
#include "TerDialogueContext.generated.h"

class AActor;
class UTerDialogueRunner;

UENUM(BlueprintType)
enum class ETerDialogueResolveResult : uint8
{
	Succeeded,
	NotFound,
	TypeMismatch,
	Failed
};

UENUM(BlueprintType)
enum class ETerDialogueActionResult : uint8
{
	Succeeded,
	Pending,
	Failed
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueDiagnostic
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FString ArgumentName;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FText Message;
};

UINTERFACE(BlueprintType)
class TERGAME_API UTerDialogueContextProvider : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerDialogueContextProvider
{
	GENERATED_BODY()

public:
	/** Describes the stable keys offered by this provider for editor validation and dropdowns. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Dialogue")
	void GetDialogueValueDescriptors(TArray<FTerDialogueProvidedValueDescriptor>& OutValues) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Dialogue")
	ETerDialogueResolveResult ResolveDialogueArgument(
		FName ValueKey,
		ENKMTextFormatArgumentType ExpectedType,
		FNKMTextFormatArgument& OutValue,
		FText& OutError) const;
};

UINTERFACE(BlueprintType)
class TERGAME_API UTerDialogueActionHandler : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerDialogueActionHandler
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Dialogue")
	ETerDialogueActionResult ExecuteDialogueAction(
		UTerDialogueRunner* Runner,
		FName ActionId,
		const TArray<FTerDialogueMetadataValue>& Parameters,
		FText& OutError);
};

/** Simple mutable provider for dialogue-local variables and player-entered values. */
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerDialogueValueMapProvider : public UObject, public ITerDialogueContextProvider
{
	GENERATED_BODY()

public:
	/** Stable value schema read from the provider class defaults by the Dialogue Editor. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Dialogue|Provider", meta=(TitleProperty="ValueKey"))
	TArray<FTerDialogueProvidedValueDescriptor> DeclaredValues;

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	void SetText(FName ValueKey, FText Value);

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	void SetInteger(FName ValueKey, int64 Value);

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	void SetNumber(FName ValueKey, double Value);

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	void SetGender(FName ValueKey, ENKMTextGender Value);

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool RemoveValue(FName ValueKey);

	virtual void GetDialogueValueDescriptors_Implementation(
		TArray<FTerDialogueProvidedValueDescriptor>& OutValues) const override;

	virtual ETerDialogueResolveResult ResolveDialogueArgument_Implementation(
		FName ValueKey,
		ENKMTextFormatArgumentType ExpectedType,
		FNKMTextFormatArgument& OutValue,
		FText& OutError) const override;

private:
	friend class UTerDialogueRunner;
	UPROPERTY(Transient)
	TMap<FName, FNKMTextFormatArgument> Values;
};

/** Per-conversation runtime context. It owns provider registrations, not provider identities in source JSON. */
UCLASS(BlueprintType)
class TERGAME_API UTerDialogueContext : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool RegisterProvider(FName ProviderId, UObject* Provider);

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool UnregisterProvider(FName ProviderId);

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	UObject* FindProvider(FName ProviderId) const;

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	void SetTargetActor(AActor* InTargetActor) { TargetActor = InTargetActor; }

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	AActor* GetTargetActor() const { return TargetActor; }

	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	bool SetActionHandler(UObject* InActionHandler);

	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	UObject* GetActionHandler() const { return ActionHandler; }

	/** Session-local state; does not grant abilities or modify the player's ASC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Dialogue")
	FGameplayTagContainer DialogueTags;

	bool ResolveArguments(
		const TArray<FTerDialogueFormatBinding>& Bindings,
		TArray<FNKMTextFormatArgument>& OutArguments,
		TArray<FTerDialogueDiagnostic>& OutDiagnostics) const;

	bool FormatTextReference(
		const FNKMTextRef& TextReference,
		const TArray<FTerDialogueFormatBinding>& Bindings,
		FText& OutText,
		TArray<FTerDialogueDiagnostic>& OutDiagnostics) const;

private:
	friend class UTerDialogueRunner;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UObject>> Providers;

	UPROPERTY(Transient)
	TObjectPtr<AActor> TargetActor;

	UPROPERTY(Transient)
	TObjectPtr<UObject> ActionHandler;
};
