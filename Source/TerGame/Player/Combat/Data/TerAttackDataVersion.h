#pragma once

#include "Misc/Guid.h"

struct FTerAttackDataVersion
{
	static const FGuid GUID;
	enum Type
	{
		BeforeStructSettings = 0,
		StructSettings,
		LatestVersion = StructSettings
	};
};
