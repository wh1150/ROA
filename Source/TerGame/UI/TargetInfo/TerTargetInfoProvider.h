#pragma once

#include "UObject/Interface.h"
#include "TerTargetInfoProvider.generated.h"

class UTerTargetInfoViewModel;

UINTERFACE(meta=(CannotImplementInterfaceInBlueprint))
class TERGAME_API UTerTargetInfoProvider : public UInterface
{
	GENERATED_BODY()
};

/** Optional presentation capability for lock-on targets that expose the target HUD. */
class TERGAME_API ITerTargetInfoProvider
{
	GENERATED_BODY()

public:
	/** Creates a presentation VM owned by Outer. The provider supplies target-specific data. */
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) = 0;
};
