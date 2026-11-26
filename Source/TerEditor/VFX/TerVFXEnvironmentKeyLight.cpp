#include "TerVFXEnvironmentKeyLight.h"

#include "Components/LocalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Light.h"
#include "Engine/PointLight.h"
#include "Engine/RectLight.h"
#include "Engine/SpotLight.h"
#include "UObject/UnrealType.h"

namespace TerVFXEnvironmentKeyLight
{
namespace
{
	ULocalLightComponent* Component(ALight* Actor)
	{
		return IsValid(Actor) ? Cast<ULocalLightComponent>(Actor->GetLightComponent()) : nullptr;
	}
	bool TypeOf(ULocalLightComponent* Light, ETerVFXKeyLightType& Out)
	{
		if (Cast<USpotLightComponent>(Light)) { Out = ETerVFXKeyLightType::Spot; }
		else if (Cast<URectLightComponent>(Light)) { Out = ETerVFXKeyLightType::Rect; }
		else if (Cast<UPointLightComponent>(Light)) { Out = ETerVFXKeyLightType::Point; }
		else { return false; }
		return true;
	}
	// Matching field names make the bounded list explicit in the settings struct, without
	// serializing the component, actor references, transform or arbitrary Blueprint properties.
	void CopySettings(ULocalLightComponent* Light, FTerVFXKeyLightSettings& Settings, bool bCapture)
	{
		for (TFieldIterator<FProperty> It(FTerVFXKeyLightSettings::StaticStruct()); It; ++It)
		{
			if (It->GetFName() == TEXT("Type") || It->GetFName() == TEXT("bEnabled")) { continue; }
			FProperty* Property = Light->GetClass()->FindPropertyByName(It->GetFName());
			if (!Property || !It->SameType(Property)) { continue; }
			void* Value = It->ContainerPtrToValuePtr<void>(&Settings);
			void* LightValue = Property->ContainerPtrToValuePtr<void>(Light);
			if (auto* Bool = CastField<FBoolProperty>(*It))
			{
				auto* LightBool = CastFieldChecked<FBoolProperty>(Property);
				if (bCapture) { Bool->SetPropertyValue(Value, LightBool->GetPropertyValue(LightValue)); }
				else { LightBool->SetPropertyValue(LightValue, Bool->GetPropertyValue(Value)); }
				continue;
			}
			if (bCapture) { It->CopyCompleteValue(Value, LightValue); }
			else { Property->CopyCompleteValue(LightValue, Value); }
		}
	}
	ALight* SelectedTarget(const ATerVFXEnvironmentPreview* Preview)
	{
		switch (Preview->Profile->KeyLight.Type)
		{
		case ETerVFXKeyLightType::Point: return Preview->PointLightTarget;
		case ETerVFXKeyLightType::Spot: return Preview->SpotLightTarget;
		case ETerVFXKeyLightType::Rect: return Preview->RectLightTarget;
		default: return nullptr;
		}
	}
}

bool Validate(const FTerVFXKeyLightSettings& S, FString& Error)
{
	const float Numbers[] = {S.Temperature, S.AttenuationRadius, S.IndirectLightingIntensity,
		S.VolumetricScatteringIntensity, S.SpecularScale, S.DiffuseScale, S.InverseExposureBlend,
		S.LightFalloffExponent, S.SourceRadius, S.SoftSourceRadius, S.SourceLength,
		S.InnerConeAngle, S.OuterConeAngle, S.SourceWidth, S.SourceHeight, S.BarnDoorAngle, S.BarnDoorLength};
	for (float Value : Numbers)
	{
		if (!FMath::IsFinite(Value) || Value < 0) { Error = TEXT("Key light contains a negative or non-finite setting."); return false; }
	}
	if (static_cast<uint8>(S.Type) > static_cast<uint8>(ETerVFXKeyLightType::Rect)
		|| static_cast<uint8>(S.IntensityUnits) > static_cast<uint8>(ELightUnits::Nits)
		|| !FMath::IsFinite(S.Intensity) || (S.Intensity < 0 && S.IntensityUnits != ELightUnits::EV) || S.InverseExposureBlend > 1
		|| S.InnerConeAngle > S.OuterConeAngle || S.OuterConeAngle >= 90 || S.BarnDoorAngle > 90)
	{
		Error = TEXT("Key light type, units or angular settings are invalid."); return false;
	}
	return true;
}

bool Capture(ALight* Source, FTerVFXKeyLightSettings& Out, FString& Error)
{
	Out = FTerVFXKeyLightSettings();
	ULocalLightComponent* Light = Component(Source);
	if (!TypeOf(Light, Out.Type)) { Error = TEXT("Capture Key Light must be a Point, Spot or Rect light."); return false; }
	CopySettings(Light, Out, true);
	Out.bEnabled = Light->IsVisible() && !Light->bHiddenInGame && Light->bAffectsWorld && !Source->IsHidden();
	return Validate(Out, Error);
}

bool ValidateTargets(const ATerVFXEnvironmentPreview* Preview, FString& Error)
{
	if (!Validate(Preview->Profile->KeyLight, Error)) { return false; }
	const ALight* Selected = SelectedTarget(Preview);
	const ALight* Targets[] = {Preview->PointLightTarget, Preview->SpotLightTarget, Preview->RectLightTarget};
	for (int32 I = 0; I < 3; ++I)
	{
		const ALight* Target = Targets[I];
		if (!Target) { continue; }
		ETerVFXKeyLightType Type;
		if (!IsValid(Target) || Target->GetWorld() != Preview->GetWorld()
			|| !TypeOf(Component(const_cast<ALight*>(Target)), Type) || static_cast<int32>(Type) != I)
		{
			Error = TEXT("Key light targets must match their Point/Spot/Rect slots and belong to this world."); return false;
		}
		if (Target->GetLightComponent()->Mobility != EComponentMobility::Movable || !Target->GetLightComponent()->bAffectsWorld
			|| Target->GetLightComponent()->bHiddenInGame || Target->IsHidden())
		{
			Error = TEXT("Use visible Movable key light targets with Affects World enabled; baked lighting cannot be switched by this preset."); return false;
		}
	}
	if (!Selected) { Error = TEXT("Assign the target matching the profile's key light type. No settings changed."); return false; }
	return true;
}

void Apply(ATerVFXEnvironmentPreview* Preview)
{
	ALight* Selected = SelectedTarget(Preview);
	ALight* Targets[] = {Preview->PointLightTarget, Preview->SpotLightTarget, Preview->RectLightTarget};
	for (ALight* Target : Targets)
	{
		if (!Target) { continue; }
		ULocalLightComponent* Light = Component(Target);
		Target->Modify();
		Light->Modify();
		if (Target == Selected)
		{
			FTerVFXKeyLightSettings Settings = Preview->Profile->KeyLight;
			CopySettings(Light, Settings, false);
			// These per-map texture/function overrides are outside the representative-light preset.
			Light->SetLightFunctionMaterial(nullptr);
			Light->bUseIESBrightness = false;
			Light->IESTexture = nullptr;
			if (auto* Rect = Cast<URectLightComponent>(Light)) { Rect->SetSourceTexture(nullptr); }
			Light->PostEditChange();
		}
		Light->SetVisibility(Target == Selected && Preview->Profile->KeyLight.bEnabled);
		Target->MarkPackageDirty();
	}
}
}
