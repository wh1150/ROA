#include "Sound/TerGameplayAudioMixData.h"

#include "Serialization/Archive.h"
#include "Serialization/CustomVersion.h"
#include "UObject/PropertyPortFlags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAudioMixData)

namespace TerGameplayAudioMixDataPrivate
{
	const FGuid VersionGuid(0xE623F19A, 0x36144C3F, 0x9C1862F7, 0xBFB862A5);
	constexpr int32 IndependentFadesAndAmbience = 1;
	const FCustomVersionRegistration VersionRegistration(VersionGuid, IndependentFadesAndAmbience,
		TEXT("TerGameplayAudioMixVersion"));
}

void UTerGameplayAudioMixData::Serialize(FArchive& Ar)
{
	using namespace TerGameplayAudioMixDataPrivate;
	Ar.UsingCustomVersion(VersionGuid);
	Super::Serialize(Ar);

	if (Ar.IsLoading() && Ar.IsPersistent() && !Ar.IsTransacting() && !(Ar.GetPortFlags() & PPF_Duplicate)
		&& Ar.CustomVer(VersionGuid) < IndependentFadesAndAmbience)
	{
		MusicVolumeFadeOutSeconds = MusicVolumeFadeSeconds;
		MenuFilterFadeOutSeconds = MenuFilterFadeSeconds;
		AmbienceLowPassFrequency = EffectsLowPassFrequency;
	}
}
