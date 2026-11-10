#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "../../VFX/TerVFXEnvironmentPreview.h"
#include "../../VFX/TerVFXEnvironmentSheetCodec.h"
#include "../../VFX/TerVFXEnvironmentCapture.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Misc/Guid.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ScopedTransaction.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UnrealType.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerVFXEnvironmentSheetTest, "Ter.VFX.EnvironmentSheets.Codec",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerVFXEnvironmentSheetTest::RunTest(const FString& Parameters)
{
	using namespace TerVFXEnvironmentSheet;
	// Build an unsaved fixture so users can clear/recreate every preset without breaking this test.
	UClass* SkyClass = LoadClass<AActor>(nullptr, TEXT("/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Sky.Ultra_Dynamic_Sky_C"));
	UClass* WeatherClass = LoadClass<AActor>(nullptr, TEXT("/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Weather.Ultra_Dynamic_Weather_C"));
	if (!TestNotNull(TEXT("UDS fixture class"), SkyClass) || !TestNotNull(TEXT("UDW fixture class"), WeatherClass)) { return false; }
	const UWorld::InitializationValues Values = UWorld::InitializationValues().CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	if (!TestNotNull(TEXT("Codec fixture world"), World)) { return false; }
	ON_SCOPE_EXIT { World->DestroyWorld(false); World->GetOutermost()->SetDirtyFlag(false); };
	FActorSpawnParameters Spawn;
	Spawn.bDeferConstruction = true;
	Spawn.ObjectFlags = RF_Transient;
	AActor* Sky = World->SpawnActor<AActor>(SkyClass, FTransform::Identity, Spawn);
	AActor* Weather = World->SpawnActor<AActor>(WeatherClass, FTransform::Identity, Spawn);
	if (!TestNotNull(TEXT("Sky fixture"), Sky) || !TestNotNull(TEXT("Weather fixture"), Weather)) { return false; }
	const auto* Version = FindFProperty<FStrProperty>(SkyClass, TEXT("UDS Version"));
	if (!TestNotNull(TEXT("UDS fixture version field"), Version)) { return false; }
	Version->SetPropertyValue_InContainer(Sky, TEXT("9.7"));
	FPreparedSnapshot Captured;
	FString CaptureError;
	if (!TestTrue(TEXT("Prepare actual UDS/UDW configuration fixture"), TerVFXEnvironmentCapture::Prepare(Sky, Weather, nullptr, Captured, CaptureError))) { AddError(CaptureError); return false; }
	TStrongObjectPtr<UTerVFXEnvironmentProfile> Profile(NewObject<UTerVFXEnvironmentProfile>());
	Profile->SkyConfiguration = DuplicateObject<UDataAsset>(Captured.Sky.Get(), Profile.Get(), TEXT("SkyConfiguration"));
	Profile->WeatherConfiguration = DuplicateObject<UDataAsset>(Captured.Weather.Get(), Profile.Get(), TEXT("WeatherConfiguration"));
	Profile->bEnableLocalPostProcess = true;
	Profile->SheetProfileId = TEXT("Codec.Subway");
	// Exercise a native fixed array in addition to the actual UDS/UDW maps, arrays and references.
	Profile->LocalPostProcess.bOverride_LensFlareTints = true;
	for (int32 I = 0; I < 8; ++I) { Profile->LocalPostProcess.LensFlareTints[I] = FLinearColor(I * 0.125f, 0.25f, 0.5f, 1); }
	FString Json, Error;
	if (!TestTrue(TEXT("Export complete environment snapshot"), ExportSnapshot(Profile.Get(), Json, Error))) { AddError(Error); return false; }
	FPreparedSnapshot Prepared;
	if (!TestTrue(TEXT("Decode actual UDS/UDW configurations"), PrepareSnapshot(Profile.Get(), Json, Prepared, Error))) { AddError(Error); return false; }
	TestEqual(TEXT("PP enable flag round trips"), Prepared.bEnabled, Profile->bEnableLocalPostProcess);
	TestTrue(TEXT("All PP values, bits and fixed-array elements round trip"), FPostProcessSettings::StaticStruct()->CompareScriptStruct(&Prepared.PostProcess, &Profile->LocalPostProcess, 0));
	for (const auto& Pair : {TPair<UDataAsset*, UDataAsset*>(Profile->SkyConfiguration, Prepared.Sky.Get()), TPair<UDataAsset*, UDataAsset*>(Profile->WeatherConfiguration, Prepared.Weather.Get())})
	{
		for (TFieldIterator<FProperty> It(Pair.Key->GetClass()); It; ++It)
		{
			if (It->GetFName() == TEXT("AssetBundleData") || It->GetFName() == TEXT("Thumbnail") || It->HasAnyPropertyFlags(CPF_Transient | CPF_SkipSerialization)) { continue; }
			TestTrue(*FString::Printf(TEXT("Configuration round trip: %s"), *It->GetName()), It->Identical_InContainer(Pair.Key, Pair.Value, 0));
		}
	}
	const FString Folder = FPaths::ProjectSavedDir() / TEXT("VFXEnvironmentSheets");
	IFileManager::Get().MakeDirectory(*Folder, true);
	TestTrue(TEXT("Write real snapshot fixture for Apps Script protocol test"), FFileHelper::SaveStringToFile(Json, *(Folder / TEXT("codec-fixture.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	auto Mutate = [&](TFunctionRef<void(TSharedPtr<FJsonObject>)> Change)
	{
		TSharedPtr<FJsonObject> Root;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root);
		Change(Root);
		FString Changed;
		FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Changed));
		FPreparedSnapshot Rejected;
		FString Rejection;
		return PrepareSnapshot(Profile.Get(), Changed, Rejected, Rejection);
	};
	TestFalse(TEXT("Wrong profile ID rejected"), Mutate([](auto Root) { Root->SetStringField(TEXT("profileId"), TEXT("Other.Profile")); }));
	TestFalse(TEXT("Different schema rejected"), Mutate([](auto Root) { Root->SetNumberField(TEXT("schemaVersion"), 2); }));
	TestFalse(TEXT("Fractional schema rejected"), Mutate([](auto Root) { Root->SetNumberField(TEXT("schemaVersion"), 1.5); }));
	TestFalse(TEXT("Different UDS version rejected"), Mutate([](auto Root) { Root->SetStringField(TEXT("udsVersion"), TEXT("old")); }));
	TestFalse(TEXT("Unknown configuration property rejected"), Mutate([](auto Root) { Root->GetObjectField(TEXT("sky"))->GetObjectField(TEXT("properties"))->SetStringField(TEXT("Unknown"), TEXT("1")); }));
	TestFalse(TEXT("Missing configuration property rejected"), Mutate([](auto Root) { Root->GetObjectField(TEXT("weather"))->GetObjectField(TEXT("properties"))->RemoveField(TEXT("UDS Version")); }));
	TestFalse(TEXT("Incompatible runtime array layout rejected"), Mutate([](auto Root) { Root->GetObjectField(TEXT("sky"))->GetObjectField(TEXT("properties"))->SetStringField(TEXT("Runtime Float Properties"), TEXT("()")); }));
	TestFalse(TEXT("Unknown PP setting rejected"), Mutate([](auto Root) { Root->GetObjectField(TEXT("localPP"))->GetObjectField(TEXT("settings"))->SetStringField(TEXT("Unknown"), TEXT("1")); }));
	TestFalse(TEXT("Out-of-range blend weight rejected"), Mutate([](auto Root) { Root->GetObjectField(TEXT("localPP"))->SetNumberField(TEXT("weight"), 2); }));
	TestFalse(TEXT("Incomplete fixed array rejected"), Mutate([](auto Root) { Root->GetObjectField(TEXT("localPP"))->GetObjectField(TEXT("settings"))->SetArrayField(TEXT("LensFlareTints"), {}); }));
	TestFalse(TEXT("Partial section metadata rejected"), Mutate([](auto Root) { Root->GetObjectField(TEXT("sections"))->RemoveField(TEXT("sky")); }));
	TestFalse(TEXT("Invalid light type rejected"), Mutate([](auto Root) { Root->GetObjectField(TEXT("keyLight"))->SetStringField(TEXT("Type"), TEXT("Invalid")); }));
	TestFalse(TEXT("Incomplete light settings rejected"), Mutate([](auto Root) { Root->GetObjectField(TEXT("keyLight"))->RemoveField(TEXT("Intensity")); }));
	TestTrue(TEXT("Legacy snapshot defaults to sky/weather/PP and leaves lights untouched"), Mutate([](auto Root) { Root->RemoveField(TEXT("sections")); Root->RemoveField(TEXT("keyLight")); }));
	FString After;
	TestTrue(TEXT("Export again after rejected inputs"), ExportSnapshot(Profile.Get(), After, Error));
	TestEqual(TEXT("Failures do not mutate original profile/configurations"), After, Json);

	// Exercise actual receiver asset updates in disposable, unsaved packages.
	const FString TestFolder = TEXT("/Game/__TerVFXSheetTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TStrongObjectPtr<UTerVFXEnvironmentProfile> Receiver(DuplicateObject<UTerVFXEnvironmentProfile>(Profile.Get(), CreatePackage(*(TestFolder / TEXT("DA_Receiver"))), TEXT("DA_Receiver")));
	Receiver->ClearFlags(RF_Transient);
	Receiver->SetFlags(RF_Public | RF_Standalone | RF_Transactional);
	FAssetRegistryModule::AssetCreated(Receiver.Get());
	TArray<UObject*> Owned = {Receiver.Get()};
	FScopedTransaction TestTransaction(FText::FromString(TEXT("Test VFX environment receiver")));
	ON_SCOPE_EXIT
	{
		TestTransaction.Cancel();
		for (UObject* Object : Owned)
		{
			UPackage* Package = Object->GetOutermost();
			FAssetRegistryModule::AssetDeleted(Object);
			Object->ClearFlags(RF_Public | RF_Standalone);
			Object->SetFlags(RF_Transient);
			Object->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			Package->SetDirtyFlag(false);
		}
	};
	const UDataAsset* SharedSky = Profile->SkyConfiguration;
	const UDataAsset* SharedWeather = Profile->WeatherConfiguration;
	if (!TestTrue(TEXT("Commit fully validated snapshot to receiver DA"), CommitSnapshot(Receiver.Get(), Prepared, 1, TEXT("2026-11-03T00:00:00Z"), Error))) { AddError(Error); return false; }
	TestTrue(TEXT("Receiver owns separate sky configuration"), Receiver->SkyConfiguration != SharedSky);
	TestTrue(TEXT("Receiver owns separate weather configuration"), Receiver->WeatherConfiguration != SharedWeather);
	TestTrue(TEXT("Receiver sky is embedded"), Receiver->SkyConfiguration->GetOuter() == Receiver.Get());
	TestTrue(TEXT("Receiver weather is embedded"), Receiver->WeatherConfiguration->GetOuter() == Receiver.Get());
	TestTrue(TEXT("Receiver config stays in the profile package"), Receiver->SkyConfiguration->GetOutermost() == Receiver->GetOutermost());
	TestEqual(TEXT("Received revision recorded"), Receiver->SheetRevision, 1);
	UDataAsset* ReceivedSky = Receiver->SkyConfiguration;
	UDataAsset* ReceivedWeather = Receiver->WeatherConfiguration;
	Prepared.Priority = 7;
	TestTrue(TEXT("A subsequent fetch updates existing receiver config assets"), CommitSnapshot(Receiver.Get(), Prepared, 2, TEXT("2026-11-03T01:00:00Z"), Error));
	TestTrue(TEXT("No duplicate sky asset on repeat fetch"), Receiver->SkyConfiguration == ReceivedSky);
	TestTrue(TEXT("No duplicate weather asset on repeat fetch"), Receiver->WeatherConfiguration == ReceivedWeather);
	TestEqual(TEXT("New revision replaces local PP metadata"), Receiver->LocalPostProcessPriority, 7.f);
	TestEqual(TEXT("New revision number recorded"), Receiver->SheetRevision, 2);
	TestTrue(TEXT("Source sky reference retained"), Profile->SkyConfiguration == SharedSky);
	TestTrue(TEXT("Source weather reference retained"), Profile->WeatherConfiguration == SharedWeather);
	TestTrue(TEXT("Export original after receiver commits"), ExportSnapshot(Profile.Get(), After, Error));
	TestEqual(TEXT("Receiving does not overwrite shared original settings"), After, Json);

	// First fetch requires neither a local profile nor placed sky/weather actors.
	const FString FetchId = TEXT("Fetch.Test.") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString FetchPackage = TEXT("/Game/Ter/VFX/Environment/Profiles/DA_") + FetchId.Replace(TEXT("."), TEXT("_"));
	TSharedPtr<FJsonObject> FetchRoot;
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), FetchRoot);
	FetchRoot->SetStringField(TEXT("profileId"), FetchId);
	auto FetchPayload = [&]()
	{
		FString Payload;
		FJsonSerializer::Serialize(FetchRoot.ToSharedRef(), TJsonWriterFactory<>::Create(&Payload));
		return Payload;
	};
	UTerVFXEnvironmentProfile* Fetched = nullptr;
	FString FetchError;
	TestFalse(TEXT("Malformed first fetch rejected"), ImportFetchedSnapshot(nullptr, FetchId, TEXT("not json"), 1, TEXT("test"), Fetched, FetchError));
	TestNull(TEXT("Rejected first fetch creates no package"), FindPackage(nullptr, *FetchPackage));
	const FString InstalledVersion = FetchRoot->GetStringField(TEXT("udsVersion"));
	FetchRoot->SetStringField(TEXT("udsVersion"), TEXT("incompatible"));
	TestFalse(TEXT("First fetch validates installed UDS version"), ImportFetchedSnapshot(nullptr, FetchId, FetchPayload(), 1, TEXT("test"), Fetched, FetchError));
	FetchRoot->SetStringField(TEXT("udsVersion"), InstalledVersion);
	const auto SkyJson = FetchRoot->GetObjectField(TEXT("sky"));
	const FString SkyClassPath = SkyJson->GetStringField(TEXT("classPath"));
	SkyJson->SetStringField(TEXT("classPath"), TEXT("/Script/Engine.DataAsset"));
	TestFalse(TEXT("First fetch rejects incompatible configuration class"), ImportFetchedSnapshot(nullptr, FetchId, FetchPayload(), 1, TEXT("test"), Fetched, FetchError));
	SkyJson->SetStringField(TEXT("classPath"), SkyClassPath);
	const auto SkyFields = SkyJson->GetObjectField(TEXT("properties"));
	const FString RuntimeFloats = SkyFields->GetStringField(TEXT("Runtime Float Properties"));
	SkyFields->SetStringField(TEXT("Runtime Float Properties"), TEXT("()"));
	TestFalse(TEXT("First fetch validates local runtime array layout"), ImportFetchedSnapshot(nullptr, FetchId, FetchPayload(), 1, TEXT("test"), Fetched, FetchError));
	SkyFields->SetStringField(TEXT("Runtime Float Properties"), RuntimeFloats);
	TestNull(TEXT("Rejected version/class/layout leaves no destination package"), FindPackage(nullptr, *FetchPackage));
	const FString ValidPayload = FetchPayload();
	if (!TestTrue(TEXT("First fetch creates a profile by ID"), ImportFetchedSnapshot(nullptr, FetchId, ValidPayload, 1, TEXT("2026-11-04T00:00:00Z"), Fetched, FetchError))) { AddError(FetchError); return false; }
	Owned.Add(Fetched);
	UTerVFXEnvironmentProfile* FirstFetched = Fetched;
	UDataAsset* FirstSky = Fetched->SkyConfiguration;
	UDataAsset* FirstWeather = Fetched->WeatherConfiguration;
	TestEqual(TEXT("First fetch uses canonical profile package"), Fetched->GetOutermost()->GetName(), FetchPackage);
	TestTrue(TEXT("First fetch embeds sky"), FirstSky->GetOuter() == Fetched && !FirstSky->IsAsset());
	TestTrue(TEXT("First fetch embeds weather"), FirstWeather->GetOuter() == Fetched && !FirstWeather->IsAsset());
	TestTrue(TEXT("Fetch by ID reuses an existing profile"), ImportFetchedSnapshot(nullptr, FetchId, ValidPayload, 2, TEXT("2026-11-04T01:00:00Z"), Fetched, FetchError));
	TestTrue(TEXT("No duplicate profile on repeated first-fetch flow"), Fetched == FirstFetched);
	TestTrue(TEXT("No duplicate embedded sky on repeated fetch"), Fetched->SkyConfiguration == FirstSky);
	TestTrue(TEXT("No duplicate embedded weather on repeated fetch"), Fetched->WeatherConfiguration == FirstWeather);
	TestEqual(TEXT("Latest revision replaces local revision"), Fetched->SheetRevision, 2);
	FString BeforeCollision;
	ExportSnapshot(FirstFetched, BeforeCollision, FetchError);
	const FString CollisionId = FetchId.Replace(TEXT("."), TEXT("_"));
	FetchRoot->SetStringField(TEXT("profileId"), CollisionId);
	TestFalse(TEXT("Different IDs mapping to the same filename cannot overwrite"), ImportFetchedSnapshot(nullptr, CollisionId, FetchPayload(), 3, TEXT("test"), Fetched, FetchError));
	TestNull(TEXT("Rejected collision returns no profile"), Fetched);
	ExportSnapshot(FirstFetched, After, FetchError);
	TestEqual(TEXT("Filename collision leaves settings untouched"), After, BeforeCollision);
	TestEqual(TEXT("Filename collision leaves revision untouched"), FirstFetched->SheetRevision, 2);
	FetchRoot->SetStringField(TEXT("profileId"), FetchId);
	TestFalse(TEXT("Invalid path-like profile ID rejected"), ImportFetchedSnapshot(nullptr, TEXT("../Invalid"), ValidPayload, 1, TEXT("test"), Fetched, FetchError));
	TestFalse(TEXT("Zero revision cannot create/update a profile"), ImportFetchedSnapshot(FirstFetched, FetchId, ValidPayload, 0, TEXT("test"), Fetched, FetchError));
	return true;
}
#endif
