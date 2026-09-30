#pragma once

#include "CoreMinimal.h"
#include "Dialogue/NKMDialogueTypes.h"
#include "UObject/Interface.h"
#include "NKMDialogueContext.generated.h"

class AActor;
class UNKMDialogueRunner;

UENUM(BlueprintType)
enum class ENKMDialogueResolveResult : uint8
{
	Succeeded,
	NotFound,
	TypeMismatch,
	Failed
};

UENUM(BlueprintType)
enum class ENKMDialogueActionResult : uint8
{
	Succeeded,
	Pending,
	Failed
};

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialogueDiagnostic
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FName ArgumentName;

	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FText Message;
};

UINTERFACE(BlueprintType)
class TERGAME_API UNKMDialogueContextProvider : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API INKMDialogueContextProvider
{
	GENERATED_BODY()

public:
	/** Describes the stable keys offered by this provider for editor validation and dropdowns. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="NKM|Dialogue")
	void GetDialogueValueDescriptors(TArray<FNKMDialogueProvidedValueDescriptor>& OutValues) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="NKM|Dialogue")
	ENKMDialogueResolveResult ResolveDialogueArgument(
		FName ValueKey,
		ENKMTextFormatArgumentType ExpectedType,
		FNKMTextFormatArgument& OutValue,
		FText& OutError) const;
};

UINTERFACE(BlueprintType)
class TERGAME_API UNKMDialogueActionHandler : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API INKMDialogueActionHandler
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="NKM|Dialogue")
	ENKMDialogueActionResult ExecuteDialogueAction(
		UNKMDialogueRunner* Runner,
		FName ActionId,
		const TArray<FNKMDialogueMetadataValue>& Parameters,
		FText& OutError);
};

/** Simple mutable provider for dialogue-local variables and player-entered values. */
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UNKMDialogueValueMapProvider : public UObject, public INKMDialogueContextProvider
{
	GENERATED_BODY()

public:
	/** Stable value schema read from the provider class defaults by the Dialogue Editor. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="NKM|Dialogue|Provider", meta=(TitleProperty="ValueKey"))
	TArray<FNKMDialogueProvidedValueDescriptor> DeclaredValues;

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	void SetText(FName ValueKey, FText Value);

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	void SetInteger(FName ValueKey, int64 Value);

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	void SetNumber(FName ValueKey, double Value);

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	void SetGender(FName ValueKey, ENKMTextGender Value);

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	bool RemoveValue(FName ValueKey);

	virtual void GetDialogueValueDescriptors_Implementation(
		TArray<FNKMDialogueProvidedValueDescriptor>& OutValues) const override;

	virtual ENKMDialogueResolveResult ResolveDialogueArgument_Implementation(
		FName ValueKey,
		ENKMTextFormatArgumentType ExpectedType,
		FNKMTextFormatArgument& OutValue,
		FText& OutError) const override;

private:
	UPROPERTY(Transient)
	TMap<FName, FNKMTextFormatArgument> Values;
};

/** Per-conversation runtime context. It owns provider registrations, not provider identities in source JSON. */
UCLASS(BlueprintType)
class TERGAME_API UNKMDialogueContext : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	bool RegisterProvider(FName ProviderId, UObject* Provider);

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	bool UnregisterProvider(FName ProviderId);

	UFUNCTION(BlueprintPure, Category="NKM|Dialogue")
	UObject* FindProvider(FName ProviderId) const;

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	void SetTargetActor(AActor* InTargetActor) { TargetActor = InTargetActor; }

	UFUNCTION(BlueprintPure, Category="NKM|Dialogue")
	AActor* GetTargetActor() const { return TargetActor; }

	UFUNCTION(BlueprintCallable, Category="NKM|Dialogue")
	bool SetActionHandler(UObject* InActionHandler);

	UFUNCTION(BlueprintPure, Category="NKM|Dialogue")
	UObject* GetActionHandler() const { return ActionHandler; }

	bool ResolveArguments(
		const TArray<FNKMDialogueFormatBinding>& Bindings,
		TArray<FNKMTextFormatArgument>& OutArguments,
		TArray<FNKMDialogueDiagnostic>& OutDiagnostics) const;

	bool FormatTextReference(
		const FNKMTextRef& TextReference,
		const TArray<FNKMDialogueFormatBinding>& Bindings,
		FText& OutText,
		TArray<FNKMDialogueDiagnostic>& OutDiagnostics) const;

private:
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UObject>> Providers;

	UPROPERTY(Transient)
	TObjectPtr<AActor> TargetActor;

	UPROPERTY(Transient)
	TObjectPtr<UObject> ActionHandler;
};
