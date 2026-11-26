#include "TerVFXEnvironmentCapture.h"
#include "TerVFXEnvironmentPreview.h"
#include "TerVFXEnvironmentKeyLight.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "Engine/Light.h"
#include "Misc/PackageName.h"
#include "ScopedTransaction.h"
#include "UObject/Package.h"
#include "UObject/Script.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
	bool Fail(FString& Error, const FString& Message) { Error = Message; return false; }

	FName SourceProperty(FName ConfigurationProperty)
	{
		if (ConfigurationProperty == TEXT("Sky Mode Map")) { return TEXT("Sky Mode Scalability Map"); }
		if (ConfigurationProperty == TEXT("PhysMats_Disable Snow")) { return TEXT("Physical Materials which disable Snow/Dust Sounds and Particles"); }
		if (ConfigurationProperty == TEXT("PhysMats_Disable Puddles")) { return TEXT("Physical Materials which disable Puddle Sounds and Particles"); }
		return FName(*ConfigurationProperty.ToString().Replace(TEXT("Weather Probability ("), TEXT("Weather Type Probabilities (")));
	}

	bool PrepareConfiguration(AActor* Actor, const TCHAR* ApplyFunction, const FString& Version,
		TStrongObjectPtr<UDataAsset>& Out, FString& Error)
	{
		const FString Label = Actor->HasAnyFlags(RF_ClassDefaultObject) ? Actor->GetName() : Actor->GetActorLabel();
		UFunction* Populate = Actor->FindFunction(TEXT("Populate Runtime Config Properties"));
		UFunction* Apply = Actor->FindFunction(ApplyFunction);
		auto* Argument = Populate ? FindFProperty<FObjectPropertyBase>(Populate, TEXT("Configuration")) : nullptr;
		auto* ApplyArgument = Apply ? FindFProperty<FObjectPropertyBase>(Apply, TEXT("Configuration")) : nullptr;
		if (!Argument || !ApplyArgument || !Argument->HasAnyPropertyFlags(CPF_Parm)
			|| Argument->PropertyClass != ApplyArgument->PropertyClass || !Argument->PropertyClass->IsChildOf(UDataAsset::StaticClass()))
		{
			return Fail(Error, FString::Printf(TEXT("%s is not a compatible UDS/UDW source."), *Label));
		}
		Out.Reset(NewObject<UDataAsset>(GetTransientPackage(), Argument->PropertyClass, NAME_None, RF_Transient));
		for (TFieldIterator<FProperty> It(Out->GetClass()); It; ++It)
		{
			const FName Name = It->GetFName();
			if (Name == TEXT("Thumbnail") || Name == TEXT("AssetBundleData") || It->HasAnyPropertyFlags(CPF_Transient | CPF_SkipSerialization)) { continue; }
			if (It->GetName().StartsWith(TEXT("Runtime ")))
			{
				if (auto* Array = CastField<FArrayProperty>(*It)) { FScriptArrayHelper(Array, Array->ContainerPtrToValuePtr<void>(Out.Get())).EmptyValues(); }
				continue;
			}
			if (Name == TEXT("UDS Version") || Name == TEXT("Name"))
			{
				auto* String = CastField<FStrProperty>(*It);
				if (!String) { return Fail(Error, TEXT("UDS configuration string layout differs.")); }
				String->SetPropertyValue_InContainer(Out.Get(), Name == TEXT("UDS Version") ? Version : Label);
				continue;
			}
			FProperty* Source = FindFProperty<FProperty>(Actor->GetClass(), SourceProperty(Name));
			if (!Source || !It->SameType(Source)) { return Fail(Error, TEXT("UDS capture field is missing or incompatible: ") + It->GetName()); }
			It->CopyCompleteValue(It->ContainerPtrToValuePtr<void>(Out.Get()), Source->ContainerPtrToValuePtr<void>(Actor));
		}
		FStructOnScope Parameters(Populate);
		Argument->SetObjectPropertyValue_InContainer(Parameters.GetStructMemory(), Out.Get());
		Actor->ProcessEvent(Populate, Parameters.GetStructMemory());
		return true;
	}

	bool ValidId(const FString& Id)
	{
		if (Id.IsEmpty() || Id.Len() > 80) { return false; }
		for (const TCHAR C : Id)
		{
			if (!((C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '.' || C == '_' || C == '-')) { return false; }
		}
		return true;
	}
}

bool TerVFXEnvironmentCapture::PrepareDefaults(TerVFXEnvironmentSheet::FPreparedSnapshot& Out, FString& Error)
{
	UClass* SkyClass = LoadClass<AActor>(nullptr, TEXT("/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Sky.Ultra_Dynamic_Sky_C"));
	UClass* WeatherClass = LoadClass<AActor>(nullptr, TEXT("/Game/UltraDynamicSky/Blueprints/Ultra_Dynamic_Weather.Ultra_Dynamic_Weather_C"));
	if (!SkyClass || !WeatherClass) { return Fail(Error, TEXT("The local UDS/UDW classes are required to receive a new profile.")); }
	AActor* Sky = SkyClass->GetDefaultObject<AActor>();
	AActor* Weather = WeatherClass->GetDefaultObject<AActor>();
	const auto* InfoProperty = FindFProperty<FObjectPropertyBase>(SkyClass, TEXT("UDS Version Info"));
	const UObject* Info = InfoProperty ? InfoProperty->GetObjectPropertyValue_InContainer(Sky) : nullptr;
	const auto* Label = Info ? FindFProperty<FStrProperty>(Info->GetClass(), TEXT("Version Label")) : nullptr;
	const FString Version = Label ? Label->GetPropertyValue_InContainer(Info) : FString();
	if (Version.IsEmpty()) { return Fail(Error, TEXT("The installed UDS version could not be determined.")); }
	const FEditorScriptExecutionGuard ScriptGuard;
	return PrepareConfiguration(Sky, TEXT("Apply Sky Configuration"), Version, Out.Sky, Error)
		&& PrepareConfiguration(Weather, TEXT("Apply Weather Configuration"), Version, Out.Weather, Error);
}

bool TerVFXEnvironmentCapture::Prepare(AActor* Sky, AActor* Weather, APostProcessVolume* PostProcess,
	TerVFXEnvironmentSheet::FPreparedSnapshot& Out, FString& Error, const FCaptureOptions& Options)
{
	UWorld* World = nullptr;
	for (AActor* Actor : {Options.bSky ? Sky : nullptr, Options.bWeather ? Weather : nullptr,
		Options.bPostProcess ? static_cast<AActor*>(PostProcess) : nullptr, Options.bKeyLight ? static_cast<AActor*>(Options.KeyLight) : nullptr})
	{
		if (!Actor) { continue; }
		if (!IsValid(Actor) || !Actor->GetWorld() || (World && World != Actor->GetWorld()))
		{
			return Fail(Error, TEXT("All selected capture actors must belong to the same loaded world."));
		}
		World = Actor->GetWorld();
	}
	if ((Options.bSky && !IsValid(Sky)) || (Options.bWeather && !IsValid(Weather)) || (Options.bKeyLight && !IsValid(Options.KeyLight))
		|| !(Options.bSky || Options.bWeather || Options.bPostProcess || Options.bKeyLight))
	{
		return Fail(Error, TEXT("Select at least one capture section and assign its source actor (PP may be empty to disable it)."));
	}
	// Retain schema-1 configuration envelopes even for omitted sections. No placed UDS/UDW
	// actors are required for a PP/key-light-only preset; omitted sections never apply these defaults.
	if (!PrepareDefaults(Out, Error)) { return false; }
	const auto* VersionProperty = FindFProperty<FStrProperty>(Out.Sky->GetClass(), TEXT("UDS Version"));
	const FString Version = VersionProperty->GetPropertyValue_InContainer(Out.Sky.Get());
	const FEditorScriptExecutionGuard ScriptGuard;
	if ((Options.bSky && !PrepareConfiguration(Sky, TEXT("Apply Sky Configuration"), Version, Out.Sky, Error))
		|| (Options.bWeather && !PrepareConfiguration(Weather, TEXT("Apply Weather Configuration"), Version, Out.Weather, Error))) { return false; }
	Out.bApplySky = Options.bSky;
	Out.bApplyWeather = Options.bWeather;
	Out.bApplyLocalPostProcess = Options.bPostProcess;
	Out.bApplyKeyLight = Options.bKeyLight;
	if (Options.bKeyLight && !TerVFXEnvironmentKeyLight::Capture(Options.KeyLight, Out.KeyLight, Error)) { return false; }
	if (!Options.bPostProcess) { PostProcess = nullptr; }
	Out.PostProcess = PostProcess ? PostProcess->Settings : FPostProcessSettings();
	Out.bEnabled = PostProcess && PostProcess->bEnabled;
	Out.Priority = PostProcess ? PostProcess->Priority : 0;
	Out.Weight = PostProcess ? PostProcess->BlendWeight : 1;
	// Apply the same reference and numeric validation as publishing, before creating any assets.
	TStrongObjectPtr<UTerVFXEnvironmentProfile> Candidate(NewObject<UTerVFXEnvironmentProfile>());
	Candidate->SheetProfileId = TEXT("Capture.Validation");
	Candidate->SkyConfiguration = Out.Sky.Get();
	Candidate->WeatherConfiguration = Out.Weather.Get();
	Candidate->LocalPostProcess = Out.PostProcess;
	Candidate->bEnableLocalPostProcess = Out.bEnabled;
	Candidate->LocalPostProcessPriority = Out.Priority;
	Candidate->LocalPostProcessWeight = Out.Weight;
	Candidate->bApplySky = Out.bApplySky;
	Candidate->bApplyWeather = Out.bApplyWeather;
	Candidate->bApplyLocalPostProcess = Out.bApplyLocalPostProcess;
	Candidate->bApplyKeyLight = Out.bApplyKeyLight;
	Candidate->KeyLight = Out.KeyLight;
	FString Json;
	return TerVFXEnvironmentSheet::ExportSnapshot(Candidate.Get(), Json, Error);
}

void ATerVFXEnvironmentPreview::CaptureProfile()
{
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::Editor || (GEditor && GEditor->PlayWorld))
	{
		Status = TEXT("Capture is available only in the editor world, outside PIE."); return;
	}
	if (bSheetRequestInFlight) { Status = TEXT("Wait for the sheet request before capturing."); return; }
	AActor* CaptureSky = CaptureSkyActor.Get();
	AActor* CaptureWeather = CaptureWeatherActor.Get();
	APostProcessVolume* CapturePP = CapturePostProcessVolume.Get();
	ALight* CaptureLight = CaptureKeyLight.Get();
	if ((bCaptureSky && (!IsValid(CaptureSky) || CaptureSky->GetWorld() != World))
		|| (bCaptureWeather && (!IsValid(CaptureWeather) || CaptureWeather->GetWorld() != World))
		|| (bCaptureLocalPostProcess && !CapturePostProcessVolume.IsNull() && (!IsValid(CapturePP) || CapturePP->GetWorld() != World))
		|| (bCaptureKeyLight && (!IsValid(CaptureLight) || CaptureLight->GetWorld() != World)))
	{
		Status = TEXT("Assign the checked capture sections from this map and load their sublevels. Uncheck Sky/Weather for indoor presets. PP may be empty to disable it."); return;
	}
	const FString Id = IsValid(Profile) ? Profile->SheetProfileId : NewProfileId.TrimStartAndEnd();
	if (!ValidId(Id)) { Status = TEXT("Set a valid Sheet Profile ID on the profile, or New Profile ID when creating one (max 80; letters, digits, ._-)."); return; }
	const FString AssetName = TEXT("DA_") + Id.Replace(TEXT("."), TEXT("_")).Replace(TEXT("-"), TEXT("_"));
	const FString PackageName = TEXT("/Game/Ter/VFX/Environment/Profiles/") + AssetName;
	if (!Profile && (FPackageName::DoesPackageExist(PackageName) || FindPackage(nullptr, *PackageName)))
	{
		Status = TEXT("That profile asset name already exists. Select the existing Profile explicitly or use another New Profile ID."); return;
	}
	TerVFXEnvironmentSheet::FPreparedSnapshot Snapshot;
	FString Error;
	TerVFXEnvironmentCapture::FCaptureOptions Options;
	Options.bSky = bCaptureSky;
	Options.bWeather = bCaptureWeather;
	Options.bPostProcess = bCaptureLocalPostProcess;
	Options.bKeyLight = bCaptureKeyLight;
	Options.KeyLight = CaptureLight;
	if (!TerVFXEnvironmentCapture::Prepare(CaptureSky, CaptureWeather, CapturePP, Snapshot, Error, Options)) { Status = Error; return; }
	const FScopedTransaction Transaction(FText::FromString(TEXT("Capture actors to VFX environment profile")));
	const bool bCreate = !Profile;
	UTerVFXEnvironmentProfile* Target = Profile;
	if (bCreate)
	{
		Target = NewObject<UTerVFXEnvironmentProfile>(CreatePackage(*PackageName), FName(AssetName), RF_Public | RF_Standalone | RF_Transactional);
		Target->SheetProfileId = Id;
	}
	if (!TerVFXEnvironmentSheet::CommitCapturedSnapshot(Target, Snapshot, Error))
	{
		if (bCreate)
		{
			UPackage* Package = Target->GetOutermost();
			Target->ClearFlags(RF_Public | RF_Standalone);
			Target->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			Package->SetDirtyFlag(false);
		}
		Status = Error; return;
	}
	if (bCreate) { FAssetRegistryModule::AssetCreated(Target); }
	Modify();
	Profile = Target;
	MarkPackageDirty();
	Status = FString::Printf(TEXT("Captured %s. Sky:%d Weather:%d PP:%d KeyLight:%d. Save this profile, then Publish Profile To Sheet."),
		*Id, bCaptureSky, bCaptureWeather, bCaptureLocalPostProcess, bCaptureKeyLight);
}
