#pragma once

#include "CoreMinimal.h"
#include "Misc/Paths.h"

namespace TerDialogueProjectPaths
{
	/** ProjectDir can itself be relative to the executable. Resolve that base first. */
	inline FString Resolve(const FString& Path, const FString& ProjectDirectory = FPaths::ProjectDir())
	{
		const FString AbsoluteProjectDirectory = FPaths::ConvertRelativePathToFull(ProjectDirectory);
		FString Resolved = FPaths::ConvertRelativePathToFull(AbsoluteProjectDirectory, Path);
		FPaths::NormalizeFilename(Resolved);
		FPaths::CollapseRelativeDirectories(Resolved);
		return Resolved;
	}
}
