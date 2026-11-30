// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetUserData.h"
#include "TerMeshBlendTypes.generated.h"

/**
 * Blend width tier encoded into the upper 2 bits of MeshBlend Custom Stencil values.
 */
UENUM(BlueprintType)
enum class ETerMeshBlendSize : uint8
{
	Small = 0 UMETA(DisplayName = "Small (6 cm)"),
	Medium = 1 UMETA(DisplayName = "Medium (14 cm)"),
	Large = 2 UMETA(DisplayName = "Large (24 cm)"),
	ExtraLarge = 3 UMETA(DisplayName = "Extra Large (36 cm)")
};

namespace TerMeshBlend
{
	inline const FName TagSmall(TEXT("TerBlend_Small"));
	inline const FName TagMedium(TEXT("TerBlend_Medium"));
	inline const FName TagLarge(TEXT("TerBlend_Large"));
	inline const FName TagXLarge(TEXT("TerBlend_XLarge"));
	inline const FName TagExtraLarge(TEXT("TerBlend_ExtraLarge"));
	inline const FName TagExclude(TEXT("TerBlend_Exclude"));

	TERGAME_API float GetDefaultWidthCm(ETerMeshBlendSize Size);

	/**
	 * Parses TerBlend_* tags in order; last matching size tag wins and TagExclude marks exclusion.
	 * @return true if any recognized TerBlend_* tag was found.
	 */
	TERGAME_API bool TryParseTags(
		TConstArrayView<FName> Tags,
		TOptional<ETerMeshBlendSize>& OutSize,
		bool& bOutExcluded);
}

/**
 * Per-StaticMesh asset setting for MeshBlend width tier or exclusion.
 */
UCLASS(EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerMeshBlendAssetUserData : public UAssetUserData
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MeshBlend")
	bool bExcludeFromBlend = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MeshBlend", meta = (EditCondition = "!bExcludeFromBlend"))
	ETerMeshBlendSize BlendSize = ETerMeshBlendSize::Medium;
};
