#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationPipelineRunner.h"
#include "NKMLocalizationTextIndex.h"

class NKMLOCALIZATIONEDITOR_API FNKMLocalizationOneClickPipeline
{
public:
	/**
	 * Validates/indexes all sources, merges and syncs String Tables, preserves existing PO edits,
	 * then gathers, exports, imports, compiles, verifies, and refreshes the index.
	 */
	static bool Run(
		bool bForcePOOverwrite,
		FNKMLocalizationResult& Result,
		FNKMLocalizationPipelineReport& Report,
		FNKMLocalizationTextIndex& OutIndex);
};
