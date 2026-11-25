#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "../../VFX/TerVFXEnvironmentCapture.h"
#include "../../VFX/TerVFXEnvironmentPreview.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "Engine/SpotLight.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "ScopedTransaction.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerVFXEnvironmentCaptureTest, "Ter.VFX.EnvironmentSheets.Capture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerVFXEnvironmentCaptureTest::RunTest(const FString& Parameters)
{
	using namespace TerVFXEnvironmentSheet;
	UClass* SkyClass = LoadClass<AActor>(nullptr, TEXT("/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Sky.Ultra_Dynamic_Sky_C"));
	UClass* WeatherClass = LoadClass<AActor>(nullptr, TEXT("/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Weather.Ultra_Dynamic_Weather_C"));
	if (!TestNotNull(TEXT("UDS class"), SkyClass) || !TestNotNull(TEXT("UDW class"), WeatherClass)) { return false; }
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("Isolated capture test world"), World)) { return false; }
	TArray<UObject*> Assets;
	FScopedTransaction TestTransaction(FText::FromString(TEXT("Test VFX environment capture")));
	ON_SCOPE_EXIT
	{
		TestTransaction.Cancel();
		for (UObject* Asset : Assets)
		{
			UPackage* Package = Asset->GetOutermost();
			FAssetRegistryModule::AssetDeleted(Asset);
			Asset->ClearFlags(RF_Public | RF_Standalone);
			Asset->SetFlags(RF_Transient);
			Asset->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			Package->SetDirtyFlag(false);
		}
		World->DestroyWorld(false);
		World->GetOutermost()->SetDirtyFlag(false);
	};
	FActorSpawnParameters Spawn;
	Spawn.bDeferConstruction = true;
	Spawn.ObjectFlags = RF_Transient;
	AActor* Sky = World->SpawnActor<AActor>(SkyClass, FTransform::Identity, Spawn);
	AActor* Weather = World->SpawnActor<AActor>(WeatherClass, FTransform::Identity, Spawn);
	APostProcessVolume* PP = World->SpawnActor<APostProcessVolume>();
	ATerVFXEnvironmentPreview* Capture = World->SpawnActor<ATerVFXEnvironmentPreview>();
	if (!Sky || !Weather || !PP || !Capture) { AddError(TEXT("Cannot spawn capture fixtures")); return false; }
	Capture->CaptureSkyActor = Sky;
	Capture->CaptureWeatherActor = Weather;
	Capture->NewProfileId = TEXT("Capture.Test.") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	// The deferred fixtures skip UDS construction, which normally initializes this field.
	const auto* Version = FindFProperty<FStrProperty>(SkyClass, TEXT("UDS Version"));
	if (!TestNotNull(TEXT("UDS version field"), Version)) { return false; }
	Version->SetPropertyValue_InContainer(Sky, TEXT("9.7"));
	const auto* Time = FindFProperty<FDoubleProperty>(SkyClass, TEXT("Time of Day"));
	if (!TestNotNull(TEXT("UDS authored time field"), Time)) { return false; }
	Time->SetPropertyValue_InContainer(Sky, 832.123456789);
	FPreparedSnapshot First;
	FString Error;
	if (!TestTrue(TEXT("Capture actual UDS/UDW fields without PP"), TerVFXEnvironmentCapture::Prepare(Sky, Weather, nullptr, First, Error))) { AddError(Error); return false; }
	TestFalse(TEXT("No assigned PP disables local PP"), First.bEnabled);
	const auto* Floats = FindFProperty<FArrayProperty>(First.Sky->GetClass(), TEXT("Runtime Float Properties"));
	if (!TestNotNull(TEXT("Captured runtime float array"), Floats)) { return false; }
	FScriptArrayHelper FloatValues(Floats, Floats->ContainerPtrToValuePtr<void>(First.Sky.Get()));
	TestTrue(TEXT("Runtime values populated"), FloatValues.Num() > 0);
	const int32 InitialCount = FloatValues.Num();
	TestEqual(TEXT("Full precision time captured"), CastFieldChecked<FDoubleProperty>(Floats->Inner)->GetPropertyValue(FloatValues.GetRawPtr(0)), 832.123456789);
	TestEqual(TEXT("Capture leaves source time unchanged"), Time->GetPropertyValue_InContainer(Sky), 832.123456789);
	PP->Settings.bOverride_BloomIntensity = true;
	PP->Settings.BloomIntensity = 3.75f;
	PP->Priority = 9;
	PP->BlendWeight = 0.6f;
	FPreparedSnapshot WithPP;
	if (!TestTrue(TEXT("Explicit PP captured"), TerVFXEnvironmentCapture::Prepare(Sky, Weather, PP, WithPP, Error))) { AddError(Error); return false; }
	TestTrue(TEXT("Complete PP settings and override bits preserved"), FPostProcessSettings::StaticStruct()->CompareScriptStruct(&PP->Settings, &WithPP.PostProcess, 0));
	TestEqual(TEXT("PP priority preserved"), WithPP.Priority, 9.f);
	TestEqual(TEXT("PP weight preserved"), WithPP.Weight, 0.6f);
	Capture->CapturePostProcessVolume = PP;
	Capture->CaptureProfile();
	if (!TestNotNull(TEXT("Capture button creates a new profile"), Capture->Profile.Get())) { AddError(Capture->Status); return false; }
	UTerVFXEnvironmentProfile* Profile = Capture->Profile;
	Assets = {Profile};
	TestTrue(TEXT("Sky is owned by the profile"), Profile->SkyConfiguration->GetOuter() == Profile);
	TestTrue(TEXT("Weather is owned by the profile"), Profile->WeatherConfiguration->GetOuter() == Profile);
	TestTrue(TEXT("Sky shares the profile package"), Profile->SkyConfiguration->GetOutermost() == Profile->GetOutermost());
	TestTrue(TEXT("Weather shares the profile package"), Profile->WeatherConfiguration->GetOutermost() == Profile->GetOutermost());
	TestFalse(TEXT("Sky is not a standalone asset"), Profile->SkyConfiguration->IsAsset());
	TestFalse(TEXT("Weather is not a standalone asset"), Profile->WeatherConfiguration->IsAsset());
	TestTrue(TEXT("Embedded sky may be referenced from a map"), Profile->SkyConfiguration->HasAnyFlags(RF_Public));
	TestEqual(TEXT("New profile ID retained"), Profile->SheetProfileId, Capture->NewProfileId);
	TestEqual(TEXT("Captured data is not claimed as a published revision"), Profile->SheetRevision, 0);
	UDataAsset* OriginalSky = Profile->SkyConfiguration;
	UDataAsset* OriginalWeather = Profile->WeatherConfiguration;
	Profile->SheetRevision = 7;
	Profile->SheetUpdatedAt = TEXT("previous publication");
	Capture->CapturePostProcessVolume = nullptr;
	Capture->CaptureProfile();
	TestTrue(TEXT("Recapture reuses dedicated sky asset"), Profile->SkyConfiguration == OriginalSky);
	TestTrue(TEXT("Recapture reuses dedicated weather asset"), Profile->WeatherConfiguration == OriginalWeather);
	TestEqual(TEXT("Repeated capture never appends old runtime entries"), FScriptArrayHelper(Floats, Floats->ContainerPtrToValuePtr<void>(Profile->SkyConfiguration)).Num(), InitialCount);
	TestFalse(TEXT("Removing PP assignment clears enabled flag"), Profile->bEnableLocalPostProcess);
	TestTrue(TEXT("Removing PP assignment clears all old settings"), FPostProcessSettings::StaticStruct()->CompareScriptStruct(&Profile->LocalPostProcess, &First.PostProcess, 0));
	TestEqual(TEXT("Recapture clears published revision"), Profile->SheetRevision, 0);
	TestTrue(TEXT("Recapture clears published timestamp"), Profile->SheetUpdatedAt.IsEmpty());
	FString Before, After;
	TestTrue(TEXT("Captured profile supports existing sheet export"), ExportSnapshot(Profile, Before, Error));
	FPreparedSnapshot RoundTrip;
	TestTrue(TEXT("Captured profile supports existing sheet import"), PrepareSnapshot(Profile, Before, RoundTrip, Error));
	RoundTrip.Priority = 13;
	if (!TestTrue(TEXT("Fetch updates a previously captured profile"), CommitSnapshot(Profile, RoundTrip, 3, TEXT("2026-11-04T00:00:00Z"), Error))) { AddError(Error); return false; }
	TestTrue(TEXT("Fetch after capture reuses the same sky asset"), Profile->SkyConfiguration == OriginalSky);
	TestTrue(TEXT("Fetch after capture reuses the same weather asset"), Profile->WeatherConfiguration == OriginalWeather);
	TestEqual(TEXT("Fetch updates local settings"), Profile->LocalPostProcessPriority, 13.f);
	TestEqual(TEXT("Fetch records the received revision"), Profile->SheetRevision, 3);
	Time->SetPropertyValue_InContainer(Sky, 933.25);
	Capture->CaptureProfile();
	TestTrue(TEXT("Capture after fetch reuses the same sky asset"), Profile->SkyConfiguration == OriginalSky);
	TestTrue(TEXT("Capture after fetch reuses the same weather asset"), Profile->WeatherConfiguration == OriginalWeather);
	TestEqual(TEXT("Capture replaces received PP metadata"), Profile->LocalPostProcessPriority, 0.f);
	TestEqual(TEXT("Capture clears received revision"), Profile->SheetRevision, 0);
	TestEqual(TEXT("Alternating capture/fetch owns exactly one asset"), Assets.Num(), 1);
	TestFalse(TEXT("Fetch does not promote sky to an asset"), Profile->SkyConfiguration->IsAsset());
	TestFalse(TEXT("Fetch does not promote weather to an asset"), Profile->WeatherConfiguration->IsAsset());
	FScriptArrayHelper UpdatedFloats(Floats, Floats->ContainerPtrToValuePtr<void>(Profile->SkyConfiguration));
	TestEqual(TEXT("Recapture replaces received sky values"), CastFieldChecked<FDoubleProperty>(Floats->Inner)->GetPropertyValue(UpdatedFloats.GetRawPtr(0)), 933.25);
	TestTrue(TEXT("Export updated capture before rejection checks"), ExportSnapshot(Profile, Before, Error));
	Capture->CaptureSkyActor = nullptr;
	Capture->CaptureProfile();
	TestTrue(TEXT("Export after rejected capture"), ExportSnapshot(Profile, After, Error));
	TestEqual(TEXT("Invalid source leaves profile unchanged"), After, Before);
	Capture->CaptureSkyActor = Sky;
	Capture->bSheetRequestInFlight = true;
	Capture->CaptureProfile();
	TestTrue(TEXT("Export after in-flight guard"), ExportSnapshot(Profile, After, Error));
	TestEqual(TEXT("Capture during sheet request leaves profile unchanged"), After, Before);
	Capture->bSheetRequestInFlight = false;
	Capture->CapturePostProcessVolume = TSoftObjectPtr<APostProcessVolume>(FSoftObjectPath(TEXT("/Game/NotLoaded.NotLoaded:PersistentLevel.PP")));
	Capture->CaptureProfile();
	TestTrue(TEXT("Export after unloaded PP guard"), ExportSnapshot(Profile, After, Error));
	TestEqual(TEXT("Assigned but unloaded PP never silently clears profile settings"), After, Before);
	Capture->CapturePostProcessVolume.Reset();
	Capture->Profile = nullptr;
	Capture->CaptureProfile();
	TestNull(TEXT("Existing asset name cannot be overwritten implicitly"), Capture->Profile.Get());
	FPreparedSnapshot Invalid;
	TestFalse(TEXT("Wrong source actor type rejected"), TerVFXEnvironmentCapture::Prepare(PP, Weather, nullptr, Invalid, Error));
	// Exercise the actual button/status path with no placed UDS/UDW, not only Prepare().
	Capture->Profile = Profile;
	Capture->CaptureSkyActor.Reset();
	Capture->CaptureWeatherActor.Reset();
	Capture->bCaptureSky = Capture->bCaptureWeather = false;
	Capture->bCaptureKeyLight = true;
	Capture->CaptureKeyLight = World->SpawnActor<ASpotLight>();
	Capture->CaptureProfile();
	TestTrue(TEXT("Indoor capture button succeeds without sky/weather references"), Capture->Status.StartsWith(TEXT("Captured")));
	TestFalse(TEXT("Indoor button stores sky omission"), Profile->bApplySky);
	TestFalse(TEXT("Indoor button stores weather omission"), Profile->bApplyWeather);
	TestTrue(TEXT("Indoor button stores key light selection"), Profile->bApplyKeyLight);

	// Save and reload one real package under Saved, without adding persistent test assets to Content.
	const FString Guid = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("VFXEnvironmentSheets/SingleAssetTests") / Guid / TEXT("");
	const FString Mount = TEXT("/VFXEnvironmentProfileTest_") + Guid + TEXT("/");
	const FString PackageName = Mount + TEXT("DA_Profile");
	const FString Filename = Directory / TEXT("DA_Profile.uasset");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	UPackage* Package = CreatePackage(*PackageName);
	UTerVFXEnvironmentProfile* Copy = DuplicateObject<UTerVFXEnvironmentProfile>(Profile, Package, TEXT("DA_Profile"));
	TArray<UTerVFXEnvironmentProfile*> SavedProfiles = {Copy};
	ON_SCOPE_EXIT
	{
		for (UTerVFXEnvironmentProfile* SavedProfile : SavedProfiles)
		{
			FAssetRegistryModule::AssetDeleted(SavedProfile);
			SavedProfile->ClearFlags(RF_Public | RF_Standalone);
			SavedProfile->GetOutermost()->SetDirtyFlag(false);
		}
		FPackageName::UnRegisterMountPoint(Mount, Directory);
	};
	TestTrue(TEXT("Duplicating a profile duplicates its embedded sky"), Copy->SkyConfiguration != Profile->SkyConfiguration && Copy->SkyConfiguration->GetOuter() == Copy);
	TestTrue(TEXT("Duplicating a profile duplicates its embedded weather"), Copy->WeatherConfiguration != Profile->WeatherConfiguration && Copy->WeatherConfiguration->GetOuter() == Copy);
	Copy->SheetRevision = 42;
	Copy->SheetUpdatedAt = TEXT("2026-11-04T00:00:00Z");
	Copy->bEnableLocalPostProcess = true;
	Copy->LocalPostProcess.bOverride_BloomIntensity = true;
	Copy->LocalPostProcess.BloomIntensity = 3.75f;
	Copy->bApplySky = false;
	Copy->bApplyWeather = false;
	Copy->bApplyKeyLight = true;
	Copy->KeyLight.Type = ETerVFXKeyLightType::Spot;
	Copy->KeyLight.Intensity = 1432.5f;
	FString SavedJson;
	if (!TestTrue(TEXT("Export before single-file save"), ExportSnapshot(Copy, SavedJson, Error))) { AddError(Error); return false; }
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	if (!TestTrue(TEXT("Profile and both configurations save as one file"), UPackage::SavePackage(Package, Copy, *Filename, SaveArgs))) { return false; }
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.uasset")), true, false);
	TestEqual(TEXT("Exactly one uasset file written"), Files.Num(), 1);
	// Free the package name while keeping the source objects alive: loading must read the file.
	Package->Rename(*(PackageName + TEXT("_Original")), nullptr, REN_DontCreateRedirectors | REN_NonTransactional);
	UPackage* LoadedPackage = LoadPackage(nullptr, *PackageName, LOAD_None);
	UTerVFXEnvironmentProfile* Loaded = LoadedPackage ? FindObject<UTerVFXEnvironmentProfile>(LoadedPackage, TEXT("DA_Profile")) : nullptr;
	if (!TestNotNull(TEXT("Single-file profile reloads from disk"), Loaded)) { return false; }
	SavedProfiles.Add(Loaded);
	if (!TestNotNull(TEXT("Reload retains embedded sky"), Loaded->SkyConfiguration.Get())
		|| !TestNotNull(TEXT("Reload retains embedded weather"), Loaded->WeatherConfiguration.Get())) { return false; }
	TestTrue(TEXT("Reloaded sky belongs to reloaded profile"), Loaded->SkyConfiguration->GetOuter() == Loaded);
	TestTrue(TEXT("Reloaded weather belongs to reloaded profile"), Loaded->WeatherConfiguration->GetOuter() == Loaded);
	TestFalse(TEXT("Reloaded sky remains hidden as a standalone asset"), Loaded->SkyConfiguration->IsAsset());
	TestFalse(TEXT("Reloaded weather remains hidden as a standalone asset"), Loaded->WeatherConfiguration->IsAsset());
	TestEqual(TEXT("Revision survives reload"), Loaded->SheetRevision, 42);
	TestEqual(TEXT("Publication time survives reload"), Loaded->SheetUpdatedAt, FString(TEXT("2026-11-04T00:00:00Z")));
	FString LoadedJson;
	if (!TestTrue(TEXT("Export reloaded single-file profile"), ExportSnapshot(Loaded, LoadedJson, Error))) { AddError(Error); return false; }
	TestEqual(TEXT("All sky/weather/PP values survive one-file save and reload"), LoadedJson, SavedJson);
	// A real map must be able to persist UDS's reference to the public embedded export.
	const UWorld::InitializationValues MapValues = UWorld::InitializationValues().CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UPackage* MapPackage = CreatePackage(*(Mount + TEXT("PreviewMap")));
	UWorld* MapWorld = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("PreviewMap"), MapPackage, true, ERHIFeatureLevel::Num, &MapValues);
	if (!TestNotNull(TEXT("Map reference fixture"), MapWorld)) { return false; }
	ON_SCOPE_EXIT
	{
		FAssetRegistryModule::AssetDeleted(MapWorld);
		MapWorld->ClearFlags(RF_Standalone);
		MapWorld->DestroyWorld(false);
		MapPackage->SetDirtyFlag(false);
	};
	MapWorld->SetFlags(RF_Public | RF_Standalone);
	FActorSpawnParameters MapSpawn;
	MapSpawn.bDeferConstruction = true;
	AActor* MapSky = MapWorld->SpawnActor<AActor>(SkyClass, FTransform::Identity, MapSpawn);
	auto* Override = FindFProperty<FObjectPropertyBase>(SkyClass, TEXT("Sky Configuration Override"));
	if (!TestNotNull(TEXT("Map UDS fixture"), MapSky) || !TestNotNull(TEXT("UDS override field"), Override)) { return false; }
	Override->SetObjectPropertyValue_InContainer(MapSky, Loaded->SkyConfiguration);
	TestTrue(TEXT("Map saves with a cross-package reference to embedded sky settings"),
		UPackage::SavePackage(MapPackage, MapWorld, *(Directory / TEXT("PreviewMap.umap")), SaveArgs));
	return true;
}

#endif
