#include "VFX/Hit/TerSurfaceHitProfile.h"

#include "PhysicalMaterials/PhysicalMaterial.h"

const FTerHitVFXSettings* UTerSurfaceHitProfile::FindEffect(const UPhysicalMaterial* Material,
	ETerSurfaceHitWeapon Weapon) const
{
	if (!Material) return nullptr;
	for (const FTerSurfaceHitEntry& Entry : Surfaces)
	{
		if (Entry.PhysicalMaterial && Entry.PhysicalMaterial->SurfaceType == Material->SurfaceType)
		{
			return Weapon == ETerSurfaceHitWeapon::GreatSword ? &Entry.GreatSword : &Entry.Katana;
		}
	}
	return nullptr;
}
