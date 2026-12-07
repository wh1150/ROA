#pragma once

#include "Engine/DataAsset.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerSurfaceHitProfile.generated.h"

class UPhysicalMaterial;

UENUM(BlueprintType)
enum class ETerSurfaceHitWeapon : uint8
{
	Katana,
	GreatSword
};

USTRUCT(BlueprintType)
struct FTerSurfaceHitEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surface")
	FName SurfaceName;

	/** Assign this physical material to the environment. Its Surface Type selects this row. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surface")
	TObjectPtr<UPhysicalMaterial> PhysicalMaterial;

	/** Local +Z points out of the surface; +X follows the blade along it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects")
	FTerHitVFXSettings Katana;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects")
	FTerHitVFXSettings GreatSword;
};

/** Shared environment surface materials and weapon impact effects. */
UCLASS(BlueprintType)
class TERGAME_API UTerSurfaceHitProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surface Hits", meta=(TitleProperty="SurfaceName"))
	TArray<FTerSurfaceHitEntry> Surfaces;

	const FTerHitVFXSettings* FindEffect(const UPhysicalMaterial* Material, ETerSurfaceHitWeapon Weapon) const;
};
