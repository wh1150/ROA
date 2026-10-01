#include "UI/TerUIExtensionData.h"

void UTerUIExtensionData::GetExtensionEntries(TArray<FTerUIExtensionEntry>& OutEntries) const
{
	OutEntries = ExtensionEntries;
}
