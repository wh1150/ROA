#pragma once

#include "UObject/Interface.h"
#include "TerSugetCustomizationProvider.generated.h"

class ATerSuget;

/** Core contract. The optional Game Feature owns the editor and its lifetime. */
UINTERFACE(MinimalAPI)
class UTerSugetCustomizationProvider : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerSugetCustomizationProvider
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Companion")
	bool OpenCustomization(ATerSuget* Suget);

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Companion")
	void CloseCustomization();
};
