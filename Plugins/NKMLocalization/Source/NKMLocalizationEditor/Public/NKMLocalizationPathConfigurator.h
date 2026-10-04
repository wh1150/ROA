#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationTypes.h"

class UNKMLocalizationSettings;

/** Propagates the Project Settings asset root to tracked cook/gather configuration. */
class NKMLOCALIZATIONEDITOR_API FNKMLocalizationPathConfigurator
{
public:
	/** Read-only preflight shared by profile authoring and Build All. */
	static bool ValidateSettings(const UNKMLocalizationSettings& Settings, FNKMLocalizationResult& OutResult);
	static bool Apply(FNKMLocalizationResult& OutResult);
	static FString ToProjectContentPath(const FString& LongPackageRoot);
};
