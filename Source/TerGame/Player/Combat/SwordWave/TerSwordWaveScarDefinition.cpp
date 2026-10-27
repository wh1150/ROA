#include "TerSwordWaveScarDefinition.h"

#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

UTerSwordWaveScarDefinition::UTerSwordWaveScarDefinition()
{
	// A shared authoring default loaded with the scar definition, never at a contact query.
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> DefaultEffect(
		TEXT("/Game/Ter/Player/Combat/SwordWave/Decals/NS_SwordWaveScar_BarbarEffects.NS_SwordWaveScar_BarbarEffects"));
	ScarEffect = DefaultEffect.Object;
}
