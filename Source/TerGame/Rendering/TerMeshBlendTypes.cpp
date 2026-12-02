// Copyright Epic Games, Inc. All Rights Reserved.

#include "Rendering/TerMeshBlendTypes.h"

namespace TerMeshBlend
{
	float GetDefaultWidthCm(ETerMeshBlendSize Size)
	{
		switch (Size)
		{
		case ETerMeshBlendSize::Small:      return 6.0f;
		case ETerMeshBlendSize::Medium:     return 14.0f;
		case ETerMeshBlendSize::Large:      return 24.0f;
		case ETerMeshBlendSize::ExtraLarge: return 36.0f;
		default:                            return 14.0f;
		}
	}

	bool TryParseTags(TConstArrayView<FName> Tags, TOptional<ETerMeshBlendSize>& OutSize, bool& bOutExcluded)
	{
		bool bFoundAny = false;
		for (const FName& Tag : Tags)
		{
			if (Tag == TagExclude)
			{
				bOutExcluded = true;
				bFoundAny = true;
			}
			else if (Tag == TagSmall)
			{
				OutSize = ETerMeshBlendSize::Small;
				bFoundAny = true;
			}
			else if (Tag == TagMedium)
			{
				OutSize = ETerMeshBlendSize::Medium;
				bFoundAny = true;
			}
			else if (Tag == TagLarge)
			{
				OutSize = ETerMeshBlendSize::Large;
				bFoundAny = true;
			}
			else if (Tag == TagXLarge || Tag == TagExtraLarge)
			{
				OutSize = ETerMeshBlendSize::ExtraLarge;
				bFoundAny = true;
			}
		}
		return bFoundAny;
	}
}
