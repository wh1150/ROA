
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TerItemInstance.generated.h"

class UTerItemDefinition;

UCLASS(BlueprintType, NotBlueprintable)
class TERGAME_API UTerItemInstance : public UObject
{
	GENERATED_BODY()

public:
	static UTerItemInstance* Create(UObject* Outer, const UTerItemDefinition* Definition, int32 StackCount = 1);

	UFUNCTION(BlueprintPure, Category="Item")
	const UTerItemDefinition* GetDefinition() const { return Definition; }

	UFUNCTION(BlueprintPure, Category="Item")
	int32 GetStackCount() const { return StackCount; }

	UFUNCTION(BlueprintPure, Category="Item")
	const FGuid& GetInstanceId() const { return InstanceId; }

private:
	UPROPERTY()
	TObjectPtr<const UTerItemDefinition> Definition;

	UPROPERTY()
	int32 StackCount = 1;

	UPROPERTY()
	FGuid InstanceId;
};
