#include "World/Spawn/TerSpawnAppearance_SpawnAnim.h"

#include "LevelSequence.h"
#include "World/DropPod/TerDropPod.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

bool UTerSpawnAppearance_SpawnAnim::StartAppearance(APawn* Enemy, FSimpleDelegate OnFinished) const
{
	if (ATerDropPod* Pod = Cast<ATerDropPod>(Enemy))
	{
		return Pod->BeginAppearance(*this, MoveTemp(OnFinished), false);
	}

	return false;
}

void UTerSpawnAppearance_SpawnAnim::SkipAppearance(APawn* Enemy) const
{
	if (ATerDropPod* Pod = Cast<ATerDropPod>(Enemy))
	{
		Pod->BeginAppearance(*this, FSimpleDelegate(), true);
	}
}

void UTerSpawnAppearance_SpawnAnim::OnAppearanceTimedOut(APawn* Enemy) const
{
	if (ATerDropPod* Pod = Cast<ATerDropPod>(Enemy))
	{
		Pod->HandleAppearanceTimeout();
	}
}

#if WITH_EDITOR
EDataValidationResult UTerSpawnAppearance_SpawnAnim::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	if (!Sequence)
	{
		Context.AddError(NSLOCTEXT("TerSpawnAppearance", "MissingSpawnSequence", "Spawn animation requires a Level Sequence."));
		return EDataValidationResult::Invalid;
	}

	return Result;
}
#endif
