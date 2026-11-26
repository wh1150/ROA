#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "../../VFX/TerVFXEnvironmentCapture.h"
#include "../../VFX/TerVFXEnvironmentKeyLight.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "Engine/RectLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerVFXEnvironmentKeyLightTest, "Ter.VFX.EnvironmentSheets.KeyLight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerVFXEnvironmentKeyLightTest::RunTest(const FString& Parameters)
{
	using namespace TerVFXEnvironmentSheet;
	const UWorld::InitializationValues Values = UWorld::InitializationValues().CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	if (!TestNotNull(TEXT("Isolated light world"), World)) { return false; }
	ON_SCOPE_EXIT { World->DestroyWorld(false); World->GetOutermost()->SetDirtyFlag(false); };
	auto* Preview = World->SpawnActor<ATerVFXEnvironmentPreview>();
	auto* Source = World->SpawnActor<ASpotLight>();
	auto* Point = World->SpawnActor<APointLight>();
	auto* Spot = World->SpawnActor<ASpotLight>();
	auto* Rect = World->SpawnActor<ARectLight>();
	auto* PP = World->SpawnActor<APostProcessVolume>();
	if (!Preview || !Source || !Point || !Spot || !Rect || !PP) { AddError(TEXT("Cannot spawn light fixtures")); return false; }
	Point->SetMobility(EComponentMobility::Movable);
	Spot->SetMobility(EComponentMobility::Movable);
	Rect->SetMobility(EComponentMobility::Movable);
	auto* SourceLight = CastChecked<USpotLightComponent>(Source->GetLightComponent());
	SourceLight->Intensity = 5432.25f;
	SourceLight->IntensityUnits = ELightUnits::Candelas;
	SourceLight->InnerConeAngle = 12;
	SourceLight->OuterConeAngle = 35;
	SourceLight->LightColor = FColor(120, 200, 255);
	SourceLight->bUseTemperature = true;
	SourceLight->Temperature = 4200;
	SourceLight->bAffectTranslucentLighting = false;
	SourceLight->VolumetricScatteringIntensity = 0.35f;
	TerVFXEnvironmentCapture::FCaptureOptions Options;
	Options.bSky = Options.bWeather = false;
	Options.bKeyLight = true;
	Options.KeyLight = Source;
	FPreparedSnapshot Captured;
	FString Error;
	if (!TestTrue(TEXT("Indoor capture needs no placed sky/weather"), TerVFXEnvironmentCapture::Prepare(nullptr, nullptr, PP, Captured, Error, Options))) { AddError(Error); return false; }
	TestEqual(TEXT("Spot detected before its Point base class"), Captured.KeyLight.Type, ETerVFXKeyLightType::Spot);
	TestEqual(TEXT("Units captured"), Captured.KeyLight.IntensityUnits, ELightUnits::Candelas);
	TestEqual(TEXT("Source intensity captured"), Captured.KeyLight.Intensity, 5432.25f);
	TestFalse(TEXT("Translucent lighting flag captured"), Captured.KeyLight.bAffectTranslucentLighting);
	auto* Profile = NewObject<UTerVFXEnvironmentProfile>(Preview);
	Profile->SheetProfileId = TEXT("Test.IndoorLight");
	Profile->SkyConfiguration = Captured.Sky.Get();
	Profile->WeatherConfiguration = Captured.Weather.Get();
	Profile->bApplySky = Profile->bApplyWeather = false;
	Profile->bApplyKeyLight = true;
	Profile->KeyLight = Captured.KeyLight;
	FString Json;
	if (!TestTrue(TEXT("Export indoor light preset"), ExportSnapshot(Profile, Json, Error))) { AddError(Error); return false; }
	FPreparedSnapshot Received;
	if (!TestTrue(TEXT("Fetch decodes selective sections and light"), PrepareSnapshot(Profile, Json, Received, Error))) { AddError(Error); return false; }
	TestFalse(TEXT("Sky omission survives transfer"), Received.bApplySky);
	TestFalse(TEXT("Weather omission survives transfer"), Received.bApplyWeather);
	TestTrue(TEXT("Light selection survives transfer"), Received.bApplyKeyLight);
	TestTrue(TEXT("All light fields round trip"), FTerVFXKeyLightSettings::StaticStruct()->CompareScriptStruct(&Received.KeyLight, &Captured.KeyLight, 0));
	Profile->KeyLight = Received.KeyLight;
	Preview->Profile = Profile;
	Preview->PointLightTarget = Point;
	Preview->SpotLightTarget = Spot;
	Preview->RectLightTarget = Rect;
	Preview->LocalPostProcessVolume = PP;
	Spot->SetActorLocation(FVector(150, 20, 300));
	Spot->SetActorRotation(FRotator(-30, 45, 0));
	const FTransform Transform = Spot->GetActorTransform();
	Preview->ApplyProfile();
	TestTrue(TEXT("Apply succeeds with no sky/weather targets"), Preview->Status.StartsWith(TEXT("Applied")));
	TestFalse(TEXT("Point disabled for spot preset"), Point->GetLightComponent()->IsVisible());
	TestFalse(TEXT("Rect disabled for spot preset"), Rect->GetLightComponent()->IsVisible());
	TestTrue(TEXT("Spot enabled"), Spot->GetLightComponent()->IsVisible());
	auto* SpotComponent = CastChecked<USpotLightComponent>(Spot->GetLightComponent());
	TestEqual(TEXT("Target intensity exact"), SpotComponent->Intensity, 5432.25f);
	TestEqual(TEXT("Target units exact"), SpotComponent->IntensityUnits, ELightUnits::Candelas);
	TestEqual(TEXT("Target cone exact"), SpotComponent->OuterConeAngle, 35.f);
	TestTrue(TEXT("Target transform preserved"), Transform.Equals(Spot->GetActorTransform()));
	for (ALight* OtherSource : {static_cast<ALight*>(Point), static_cast<ALight*>(Rect)})
	{
		OtherSource->GetLightComponent()->SetVisibility(true);
		TestTrue(TEXT("Capture other supported type"), TerVFXEnvironmentKeyLight::Capture(OtherSource, Profile->KeyLight, Error));
		Preview->ApplyProfile();
		TestTrue(TEXT("Only selected type enabled"), OtherSource->GetLightComponent()->IsVisible());
		TestFalse(TEXT("Previous spot disabled on type switch"), SpotComponent->IsVisible());
	}
	Profile->KeyLight.bEnabled = false;
	Preview->ApplyProfile();
	TestFalse(TEXT("Disabled preset switches all three off"), Point->GetLightComponent()->IsVisible() || SpotComponent->IsVisible() || Rect->GetLightComponent()->IsVisible());
	Profile->bApplyKeyLight = false;
	Point->GetLightComponent()->SetVisibility(true);
	Preview->ApplyProfile();
	TestTrue(TEXT("Omitted light section leaves lights alone"), Point->GetLightComponent()->IsVisible());
	Profile->bApplyKeyLight = true;
	Profile->KeyLight.Type = ETerVFXKeyLightType::Spot;
	Preview->SpotLightTarget = nullptr;
	PP->bEnabled = true;
	Profile->bEnableLocalPostProcess = false;
	Preview->ApplyProfile();
	TestTrue(TEXT("Missing selected target rejects before PP changes"), PP->bEnabled);
	TestTrue(TEXT("Rejected apply leaves other lights alone"), Point->GetLightComponent()->IsVisible());
	SourceLight->SetVisibility(false);
	TestTrue(TEXT("Disabled source captured"), TerVFXEnvironmentKeyLight::Capture(Source, Captured.KeyLight, Error));
	TestFalse(TEXT("Source disabled state retained"), Captured.KeyLight.bEnabled);
	return true;
}
#endif
