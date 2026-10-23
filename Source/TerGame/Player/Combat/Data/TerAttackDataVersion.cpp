#include "TerAttackDataVersion.h"

#include "Serialization/CustomVersion.h"

const FGuid FTerAttackDataVersion::GUID(0x49FD4273, 0x98484639, 0xAF547516, 0xD04AC361);

namespace TerAttackDataVersion
{
	static FCustomVersionRegistration Registration(FTerAttackDataVersion::GUID,
		FTerAttackDataVersion::LatestVersion, TEXT("TerAttackDataVersion"));
}
