#include "TerVFXEnvironmentSheetCodec.h"

#include "TerVFXEnvironmentPreview.h"
#include "TerVFXEnvironmentCapture.h"
#include "TerVFXEnvironmentKeyLight.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/ActorComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DataAsset.h"
#include "Misc/StringOutputDevice.h"
#include "Misc/PackageName.h"
#include "ScopedTransaction.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

namespace TerVFXEnvironmentSheet
{
namespace
{
	bool Fail(FString& Error, const FString& Message) { Error = Message; return false; }
	bool IsSnapshotProperty(const FProperty* Property)
	{
		return !Property->HasAnyPropertyFlags(CPF_Transient | CPF_SkipSerialization)
			&& Property->GetFName() != TEXT("AssetBundleData") && Property->GetFName() != TEXT("Thumbnail");
	}
	FString Version(const UObject* Object)
	{
		const auto* Property = FindFProperty<FStrProperty>(Object->GetClass(), TEXT("UDS Version"));
		return Property ? Property->GetPropertyValue_InContainer(Object) : FString();
	}
	bool ShareableReference(const UObject* Object)
	{
		if (Object && Object->IsA<UClass>() && Object->GetOutermost()->HasAnyPackageFlags(PKG_CompiledIn)) { return true; }
		return !Object || (!Object->IsA<AActor>() && !Object->IsA<UActorComponent>()
			&& !Object->GetTypedOuter<AActor>() && !Object->GetTypedOuter<UActorComponent>()
			&& !Object->GetOutermost()->ContainsMap() && !Object->HasAnyFlags(RF_Transient));
	}
	bool ValidateValue(const FProperty* Property, const void* Address, FString& Error)
	{
		if (const auto* Number = CastField<FNumericProperty>(Property))
		{
			if (Number->IsFloatingPoint() && !FMath::IsFinite(Number->GetFloatingPointPropertyValue(Address))) { return Fail(Error, TEXT("Non-finite number: ") + Property->GetName()); }
		}
		else if (const auto* Soft = CastField<FSoftObjectProperty>(Property))
		{
			const FSoftObjectPtr& Reference = Soft->GetPropertyValue(Address);
			if (!Reference.IsNull())
			{
				// UDS ships optional /Script/Water soft classes even when that plugin is disabled.
				if (Reference.ToSoftObjectPath().GetLongPackageName().StartsWith(TEXT("/Script/")))
				{
					return ShareableReference(Reference.Get()) || Fail(Error, TEXT("Scene-owned script reference: ") + Reference.ToSoftObjectPath().ToString());
				}
				const UObject* Object = Reference.ToSoftObjectPath().TryLoad();
				if (!Object || !ShareableReference(Object)) { return Fail(Error, TEXT("Missing or scene-owned local reference: ") + Reference.ToSoftObjectPath().ToString()); }
			}
		}
		else if (const auto* ObjectProperty = CastField<FObjectPropertyBase>(Property))
		{
			const UObject* Object = ObjectProperty->GetObjectPropertyValue(Address);
			if (!ShareableReference(Object)) { return Fail(Error, TEXT("Scene/transient references cannot be shared: ") + Property->GetName()); }
		}
		else if (const auto* Array = CastField<FArrayProperty>(Property))
		{
			FScriptArrayHelper Helper(Array, Address);
			for (int32 I = 0; I < Helper.Num(); ++I) { if (!ValidateValue(Array->Inner, Helper.GetRawPtr(I), Error)) { return false; } }
		}
		else if (const auto* Map = CastField<FMapProperty>(Property))
		{
			FScriptMapHelper Helper(Map, Address);
			for (int32 I = 0; I < Helper.GetMaxIndex(); ++I)
			{
				if (Helper.IsValidIndex(I) && (!ValidateValue(Map->KeyProp, Helper.GetKeyPtr(I), Error) || !ValidateValue(Map->ValueProp, Helper.GetValuePtr(I), Error))) { return false; }
			}
		}
		else if (const auto* Set = CastField<FSetProperty>(Property))
		{
			FScriptSetHelper Helper(Set, Address);
			for (int32 I = 0; I < Helper.GetMaxIndex(); ++I) { if (Helper.IsValidIndex(I) && !ValidateValue(Set->ElementProp, Helper.GetElementPtr(I), Error)) { return false; } }
		}
		else if (const auto* Struct = CastField<FStructProperty>(Property))
		{
			for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It) { if (!ValidateValue(*It, It->ContainerPtrToValuePtr<void>(Address), Error)) { return false; } }
		}
		return true;
	}
	FString NumberText(double Value)
	{
		FString Text = FString::Printf(TEXT("%.17g"), Value);
		const int32 ExponentIndex = Text.Find(TEXT("e"), ESearchCase::IgnoreCase);
		if (ExponentIndex == INDEX_NONE) { return Text; }
		// UE numeric property import does not consume scientific notation.
		const int32 Exponent = FCString::Atoi(*Text.Mid(ExponentIndex + 1));
		FString Digits = Text.Left(ExponentIndex);
		const bool bNegative = Digits.RemoveFromStart(TEXT("-"));
		int32 Decimal = Digits.Find(TEXT("."));
		if (Decimal == INDEX_NONE) { Decimal = Digits.Len(); }
		Digits.ReplaceInline(TEXT("."), TEXT(""));
		Decimal += Exponent;
		if (Decimal <= 0) { Text = TEXT("0.") + FString::ChrN(-Decimal, TEXT('0')) + Digits; }
		else if (Decimal >= Digits.Len()) { Text = Digits + FString::ChrN(Decimal - Digits.Len(), TEXT('0')); }
		else { Text = Digits.Left(Decimal) + TEXT(".") + Digits.Mid(Decimal); }
		return bNegative ? TEXT("-") + Text : Text;
	}
	// Default UE text export rounds doubles/vectors. Preserve their full precision recursively.
	FString PropertyText(const FProperty* Property, const void* Address, UObject* Owner)
	{
		if (const auto* Number = CastField<FNumericProperty>(Property); Number && Number->IsFloatingPoint())
		{
			return NumberText(Number->GetFloatingPointPropertyValue(Address));
		}
		TArray<FString> Parts;
		if (const auto* Array = CastField<FArrayProperty>(Property))
		{
			FScriptArrayHelper Helper(Array, Address);
			for (int32 I = 0; I < Helper.Num(); ++I) { Parts.Add(PropertyText(Array->Inner, Helper.GetRawPtr(I), Owner)); }
			return TEXT("(") + FString::Join(Parts, TEXT(",")) + TEXT(")");
		}
		if (const auto* Map = CastField<FMapProperty>(Property))
		{
			FScriptMapHelper Helper(Map, Address);
			for (int32 I = 0; I < Helper.GetMaxIndex(); ++I)
			{
				if (Helper.IsValidIndex(I)) { Parts.Add(TEXT("(") + PropertyText(Map->KeyProp, Helper.GetKeyPtr(I), Owner) + TEXT(",") + PropertyText(Map->ValueProp, Helper.GetValuePtr(I), Owner) + TEXT(")")); }
			}
			return TEXT("(") + FString::Join(Parts, TEXT(",")) + TEXT(")");
		}
		if (const auto* Set = CastField<FSetProperty>(Property))
		{
			FScriptSetHelper Helper(Set, Address);
			for (int32 I = 0; I < Helper.GetMaxIndex(); ++I) { if (Helper.IsValidIndex(I)) { Parts.Add(PropertyText(Set->ElementProp, Helper.GetElementPtr(I), Owner)); } }
			return TEXT("(") + FString::Join(Parts, TEXT(",")) + TEXT(")");
		}
		if (const auto* Struct = CastField<FStructProperty>(Property))
		{
			const FName Name = Struct->Struct->GetFName();
			const bool bMath = Name == TEXT("Vector") || Name == TEXT("Vector2D") || Name == TEXT("Vector4") || Name == TEXT("Rotator") || Name == TEXT("Quat") || Name == TEXT("LinearColor");
			const auto* Ops = Struct->Struct->GetCppStructOps();
			if (bMath || !Ops || !Ops->HasExportTextItem())
			{
				for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It)
				{
					if (!IsSnapshotProperty(*It)) { continue; }
					for (int32 I = 0; I < It->ArrayDim; ++I)
					{
						const FString Index = It->ArrayDim > 1 ? FString::Printf(TEXT("[%d]"), I) : FString();
						Parts.Add(It->GetName() + Index + TEXT("=") + PropertyText(*It, It->ContainerPtrToValuePtr<void>(Address, I), Owner));
					}
				}
				if (!Parts.IsEmpty()) { return TEXT("(") + FString::Join(Parts, TEXT(",")) + TEXT(")"); }
			}
		}
		FString Text;
		Property->ExportTextItem_Direct(Text, Address, nullptr, CastField<FObjectPropertyBase>(Property) ? nullptr : Owner, PPF_Delimited);
		return Text;
	}
	bool ExportValue(const FProperty* Property, const void* Container, const UObject* Owner, TSharedRef<FJsonObject> Json, FString& Error)
	{
		TArray<TSharedPtr<FJsonValue>> Elements;
		for (int32 I = 0; I < Property->ArrayDim; ++I)
		{
			const void* Address = Property->ContainerPtrToValuePtr<void>(Container, I);
			if (!ValidateValue(Property, Address, Error)) { return false; }
			const FString Text = PropertyText(Property, Address, const_cast<UObject*>(Owner));
			Elements.Add(MakeShared<FJsonValueString>(Text));
		}
		if (Property->ArrayDim == 1) { Json->SetField(Property->GetName(), Elements[0]); }
		else { Json->SetArrayField(Property->GetName(), Elements); }
		return true;
	}
	bool ImportValue(FProperty* Property, void* Container, UObject* Owner, const TSharedPtr<FJsonValue>& Json, FString& Error)
	{
		const TArray<TSharedPtr<FJsonValue>>* Elements = nullptr;
		if (!Json.IsValid() || (Property->ArrayDim > 1 && (!Json->TryGetArray(Elements) || Elements->Num() != Property->ArrayDim))) { return Fail(Error, TEXT("Invalid fixed array: ") + Property->GetName()); }
		for (int32 I = 0; I < Property->ArrayDim; ++I)
		{
			FString Text;
			if (!(Elements ? (*Elements)[I] : Json)->TryGetString(Text)) { return Fail(Error, TEXT("Expected property text: ") + Property->GetName()); }
			FStringOutputDevice Diagnostics;
			void* Address = Property->ContainerPtrToValuePtr<void>(Container, I);
			const TCHAR* End = Property->ImportText_Direct(*Text, Address, Owner, PPF_Delimited, &Diagnostics);
			if (!End || !FString(End).TrimStartAndEnd().IsEmpty() || !Diagnostics.IsEmpty()) { return Fail(Error, TEXT("Cannot parse property: ") + Property->GetName()); }
			if (!ValidateValue(Property, Address, Error)) { return false; }
		}
		return true;
	}
	bool ExportConfiguration(const UDataAsset* Configuration, TSharedRef<FJsonObject> Out, FString& Error)
	{
		Out->SetStringField(TEXT("classPath"), Configuration->GetClass()->GetPathName());
		const auto Properties = MakeShared<FJsonObject>();
		for (TFieldIterator<FProperty> It(Configuration->GetClass()); It; ++It)
		{
			if (IsSnapshotProperty(*It) && !ExportValue(*It, Configuration, Configuration, Properties, Error)) { return false; }
		}
		Out->SetObjectField(TEXT("properties"), Properties);
		return true;
	}
	bool PrepareConfiguration(const UDataAsset* Local, const TSharedPtr<FJsonObject>& Json, TStrongObjectPtr<UDataAsset>& Out, FString& Error)
	{
		FString ClassPath;
		const TSharedPtr<FJsonObject>* Properties = nullptr;
		if (!Json.IsValid() || !Json->TryGetStringField(TEXT("classPath"), ClassPath) || ClassPath != Local->GetClass()->GetPathName()
			|| !Json->TryGetObjectField(TEXT("properties"), Properties)) { return Fail(Error, TEXT("UDS/UDW configuration class or property format differs.")); }
		Out.Reset(DuplicateObject<UDataAsset>(Local, GetTransientPackage()));
		Out->ClearFlags(RF_Public | RF_Standalone);
		Out->SetFlags(RF_Transient);
		int32 Count = 0;
		for (TFieldIterator<FProperty> It(Local->GetClass()); It; ++It)
		{
			if (!IsSnapshotProperty(*It)) { continue; }
			++Count;
			const auto Value = (*Properties)->TryGetField(It->GetName());
			if (!Value.IsValid() || !ImportValue(*It, Out.Get(), Out.Get(), Value, Error)) { return Fail(Error, TEXT("Invalid/missing configuration property: ") + It->GetName() + TEXT(". ") + Error); }
			if (const auto* Array = CastField<FArrayProperty>(*It); Array && It->GetName().StartsWith(TEXT("Runtime ")))
			{
				if (FScriptArrayHelper(Array, Array->ContainerPtrToValuePtr<void>(Local)).Num() != FScriptArrayHelper(Array, Array->ContainerPtrToValuePtr<void>(Out.Get())).Num()) { return Fail(Error, TEXT("UDS runtime property array layout differs: ") + It->GetName()); }
			}
		}
		return Count == (*Properties)->Values.Num() || Fail(Error, TEXT("Unexpected configuration properties; recapture using the same UDS version."));
	}
}

bool ExportSnapshot(const UTerVFXEnvironmentProfile* Profile, FString& OutJson, FString& Error)
{
	if (!IsValid(Profile) || Profile->SheetProfileId.IsEmpty() || !IsValid(Profile->SkyConfiguration) || !IsValid(Profile->WeatherConfiguration)) { return Fail(Error, TEXT("Profile ID, sky and weather configurations are required.")); }
	const FString UDSVersion = Version(Profile->SkyConfiguration);
	if (UDSVersion.IsEmpty() || UDSVersion != Version(Profile->WeatherConfiguration)) { return Fail(Error, TEXT("Sky/weather UDS versions must match.")); }
	const auto Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), SchemaVersion);
	Root->SetStringField(TEXT("profileId"), Profile->SheetProfileId);
	Root->SetStringField(TEXT("udsVersion"), UDSVersion);
	for (const auto& Pair : {TPair<FString, UDataAsset*>(TEXT("sky"), Profile->SkyConfiguration), TPair<FString, UDataAsset*>(TEXT("weather"), Profile->WeatherConfiguration)})
	{
		const auto Config = MakeShared<FJsonObject>();
		if (!ExportConfiguration(Pair.Value, Config, Error)) { return false; }
		Root->SetObjectField(Pair.Key, Config);
	}
	const auto PP = MakeShared<FJsonObject>();
	PP->SetBoolField(TEXT("enabled"), Profile->bEnableLocalPostProcess);
	if (!FMath::IsFinite(Profile->LocalPostProcessPriority) || !FMath::IsFinite(Profile->LocalPostProcessWeight) || Profile->LocalPostProcessWeight < 0 || Profile->LocalPostProcessWeight > 1) { return Fail(Error, TEXT("Invalid PP priority/weight.")); }
	PP->SetNumberField(TEXT("priority"), Profile->LocalPostProcessPriority);
	PP->SetNumberField(TEXT("weight"), Profile->LocalPostProcessWeight);
	const auto Settings = MakeShared<FJsonObject>();
	UScriptStruct* Struct = FPostProcessSettings::StaticStruct();
	for (TFieldIterator<FBoolProperty> It(Struct); It; ++It)
	{
		const FString Name = It->GetName();
		if (!Name.StartsWith(TEXT("bOverride_")) || !It->GetPropertyValue_InContainer(&Profile->LocalPostProcess)) { continue; }
		FProperty* Value = Struct->FindPropertyByName(FName(Name.RightChop(10)));
		if (!Value || !ExportValue(Value, &Profile->LocalPostProcess, Profile, Settings, Error)) { return Fail(Error, TEXT("Cannot export PP override: ") + Name + TEXT(". ") + Error); }
	}
	if (!ExportValue(Struct->FindPropertyByName(TEXT("WeightedBlendables")), &Profile->LocalPostProcess, Profile, Settings, Error)) { return false; }
	PP->SetObjectField(TEXT("settings"), Settings);
	Root->SetObjectField(TEXT("localPP"), PP);
	// Additive schema-1 extension: the deployed sheet transports these fields unchanged.
	const auto Sections = MakeShared<FJsonObject>();
	Sections->SetBoolField(TEXT("sky"), Profile->bApplySky);
	Sections->SetBoolField(TEXT("weather"), Profile->bApplyWeather);
	Sections->SetBoolField(TEXT("localPP"), Profile->bApplyLocalPostProcess);
	Sections->SetBoolField(TEXT("keyLight"), Profile->bApplyKeyLight);
	Root->SetObjectField(TEXT("sections"), Sections);
	if (!TerVFXEnvironmentKeyLight::Validate(Profile->KeyLight, Error)) { return false; }
	const auto Light = MakeShared<FJsonObject>();
	for (TFieldIterator<FProperty> It(FTerVFXKeyLightSettings::StaticStruct()); It; ++It)
	{
		if (!ExportValue(*It, &Profile->KeyLight, Profile, Light, Error)) { return false; }
	}
	Root->SetObjectField(TEXT("keyLight"), Light);
	OutJson.Reset();
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&OutJson));
	return OutJson.Len() <= MaxSnapshotCharacters || Fail(Error, TEXT("Environment snapshot exceeds 512K characters."));
}

bool PrepareSnapshot(const UTerVFXEnvironmentProfile* Profile, const FString& Json, FPreparedSnapshot& Out, FString& Error)
{
	if (!IsValid(Profile) || !IsValid(Profile->SkyConfiguration) || !IsValid(Profile->WeatherConfiguration) || Json.Len() > MaxSnapshotCharacters) { return Fail(Error, TEXT("Missing local configuration assets or oversized snapshot.")); }
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid()) { return Fail(Error, TEXT("Invalid snapshot JSON.")); }
	FString Id, UDSVersion;
	double Schema = 0;
	const TSharedPtr<FJsonObject> *Sky = nullptr, *Weather = nullptr, *PP = nullptr, *Settings = nullptr;
	double Priority = 0, Weight = 0;
	if (!Root->TryGetNumberField(TEXT("schemaVersion"), Schema) || Schema != SchemaVersion
		|| !Root->TryGetStringField(TEXT("profileId"), Id) || Id != Profile->SheetProfileId
		|| !Root->TryGetStringField(TEXT("udsVersion"), UDSVersion) || UDSVersion.IsEmpty()
		|| UDSVersion != Version(Profile->SkyConfiguration) || UDSVersion != Version(Profile->WeatherConfiguration)
		|| !Root->TryGetObjectField(TEXT("sky"), Sky) || !Root->TryGetObjectField(TEXT("weather"), Weather)
		|| !Root->TryGetObjectField(TEXT("localPP"), PP) || !(*PP)->TryGetBoolField(TEXT("enabled"), Out.bEnabled)
		|| !(*PP)->TryGetNumberField(TEXT("priority"), Priority) || !(*PP)->TryGetNumberField(TEXT("weight"), Weight)
		|| !FMath::IsFinite(Priority) || FMath::Abs(Priority) > MAX_flt || !FMath::IsFinite(Weight) || Weight < 0 || Weight > 1
		|| !(*PP)->TryGetObjectField(TEXT("settings"), Settings)) { return Fail(Error, TEXT("Profile ID, schema, UDS version or PP metadata is incompatible.")); }
	if (!PrepareConfiguration(Profile->SkyConfiguration, *Sky, Out.Sky, Error) || !PrepareConfiguration(Profile->WeatherConfiguration, *Weather, Out.Weather, Error)) { return false; }
	if (Version(Out.Sky.Get()) != UDSVersion || Version(Out.Weather.Get()) != UDSVersion) { return Fail(Error, TEXT("Configuration UDS version differs from the envelope.")); }
	Out.bApplySky = Out.bApplyWeather = Out.bApplyLocalPostProcess = true;
	Out.bApplyKeyLight = false;
	Out.KeyLight = FTerVFXKeyLightSettings();
	if (Root->HasField(TEXT("sections")))
	{
		const TSharedPtr<FJsonObject> *Sections = nullptr, *Light = nullptr;
		if (!Root->TryGetObjectField(TEXT("sections"), Sections)
			|| !(*Sections)->TryGetBoolField(TEXT("sky"), Out.bApplySky)
			|| !(*Sections)->TryGetBoolField(TEXT("weather"), Out.bApplyWeather)
			|| !(*Sections)->TryGetBoolField(TEXT("localPP"), Out.bApplyLocalPostProcess)
			|| !(*Sections)->TryGetBoolField(TEXT("keyLight"), Out.bApplyKeyLight)
			|| !Root->TryGetObjectField(TEXT("keyLight"), Light)) { return Fail(Error, TEXT("Invalid selective environment metadata.")); }
		int32 Count = 0;
		for (TFieldIterator<FProperty> It(FTerVFXKeyLightSettings::StaticStruct()); It; ++It)
		{
			++Count;
			if (!ImportValue(*It, &Out.KeyLight, nullptr, (*Light)->TryGetField(It->GetName()), Error)) { return false; }
		}
		if (Count != (*Light)->Values.Num() || !TerVFXEnvironmentKeyLight::Validate(Out.KeyLight, Error)) { return Fail(Error, TEXT("Invalid key light settings. ") + Error); }
	}
	else if (Root->HasField(TEXT("keyLight"))) { return Fail(Error, TEXT("Key light requires selective environment metadata.")); }
	Out.Priority = static_cast<float>(Priority);
	Out.Weight = static_cast<float>(Weight);
	Out.PostProcess = FPostProcessSettings();
	UScriptStruct* Struct = FPostProcessSettings::StaticStruct();
	for (const auto& Pair : (*Settings)->Values)
	{
		const FString Name(Pair.Key.ToView());
		FProperty* Property = Struct->FindPropertyByName(FName(Name));
		FBoolProperty* Override = FindFProperty<FBoolProperty>(Struct, FName(TEXT("bOverride_") + Name));
		if (!Property || Name.StartsWith(TEXT("bOverride_")) || (!Override && Name != TEXT("WeightedBlendables"))) { return Fail(Error, TEXT("Unknown PP setting: ") + Name); }
		if (!ImportValue(Property, &Out.PostProcess, nullptr, Pair.Value, Error)) { return false; }
		if (Override) { Override->SetPropertyValue_InContainer(&Out.PostProcess, true); }
	}
	return true;
}

static bool StoreSnapshot(UTerVFXEnvironmentProfile* Profile, FPreparedSnapshot& Snapshot, int32 Revision, const FString& UpdatedAt, bool bCapture, FString& Error)
{
	if (!IsValid(Profile) || !Profile->IsAsset() || !Snapshot.Sky.IsValid() || !Snapshot.Weather.IsValid() || (!bCapture && Revision < 1)) { return Fail(Error, TEXT("A persistent target profile and a validated snapshot are required.")); }
	// Both configurations are exports inside the profile's package, never standalone assets.
	UDataAsset* Targets[2] = {};
	UDataAsset* Sources[2] = {Snapshot.Sky.Get(), Snapshot.Weather.Get()};
	const FName Names[2] = {TEXT("SkyConfiguration"), TEXT("WeatherConfiguration")};
	for (int32 I = 0; I < 2; ++I)
	{
		if (UObject* Existing = FindObject<UObject>(Profile, *Names[I].ToString()))
		{
			Targets[I] = Cast<UDataAsset>(Existing);
			if (!Targets[I] || Targets[I]->GetClass() != Sources[I]->GetClass()) { return Fail(Error, TEXT("Embedded configuration has an incompatible class: ") + Names[I].ToString()); }
		}
	}
	const FScopedTransaction Transaction(FText::FromString(bCapture ? TEXT("Capture VFX environment profile") : TEXT("Fetch VFX environment profile")));
	Profile->Modify();
	for (int32 I = 0; I < 2; ++I)
	{
		if (!Targets[I])
		{
			Targets[I] = NewObject<UDataAsset>(Profile, Sources[I]->GetClass(), Names[I], RF_Public | RF_Transactional);
		}
		Targets[I]->Modify();
		// Public lets a map's UDS/UDW override refer to this export. The non-package outer
		// keeps IsAsset() false, so only the profile appears in the Content Browser.
		Targets[I]->ClearFlags(RF_Transient | RF_Standalone);
		Targets[I]->SetFlags(RF_Public | RF_Transactional);
		for (TFieldIterator<FProperty> It(Sources[I]->GetClass()); It; ++It) { if (IsSnapshotProperty(*It)) { It->CopyCompleteValue_InContainer(Targets[I], Sources[I]); } }
	}
	Profile->SkyConfiguration = Targets[0];
	Profile->WeatherConfiguration = Targets[1];
	Profile->LocalPostProcess = Snapshot.PostProcess;
	Profile->bEnableLocalPostProcess = Snapshot.bEnabled;
	Profile->LocalPostProcessPriority = Snapshot.Priority;
	Profile->LocalPostProcessWeight = Snapshot.Weight;
	Profile->bApplySky = Snapshot.bApplySky;
	Profile->bApplyWeather = Snapshot.bApplyWeather;
	Profile->bApplyLocalPostProcess = Snapshot.bApplyLocalPostProcess;
	Profile->bApplyKeyLight = Snapshot.bApplyKeyLight;
	Profile->KeyLight = Snapshot.KeyLight;
	Profile->SheetRevision = Revision;
	Profile->SheetUpdatedAt = UpdatedAt;
	Profile->MarkPackageDirty();
	return true;
}

bool CommitSnapshot(UTerVFXEnvironmentProfile* Profile, FPreparedSnapshot& Snapshot, int32 Revision, const FString& UpdatedAt, FString& Error)
{
	return StoreSnapshot(Profile, Snapshot, Revision, UpdatedAt, false, Error);
}

bool CommitCapturedSnapshot(UTerVFXEnvironmentProfile* Profile, FPreparedSnapshot& Snapshot, FString& Error)
{
	return StoreSnapshot(Profile, Snapshot, 0, FString(), true, Error);
}

bool ImportFetchedSnapshot(UTerVFXEnvironmentProfile* SelectedProfile, const FString& Id, const FString& Json,
	int32 Revision, const FString& UpdatedAt, UTerVFXEnvironmentProfile*& OutProfile, FString& Error)
{
	OutProfile = nullptr;
	if (Id.IsEmpty() || Id.Len() > 80 || Revision < 1) { return Fail(Error, TEXT("Invalid profile ID or revision.")); }
	for (const TCHAR C : Id)
	{
		if (!((C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '.' || C == '_' || C == '-')) { return Fail(Error, TEXT("Invalid profile ID.")); }
	}
	const FString AssetName = TEXT("DA_") + Id.Replace(TEXT("."), TEXT("_")).Replace(TEXT("-"), TEXT("_"));
	const FString PackageName = TEXT("/Game/Ter/VFX/Environment/Profiles/") + AssetName;
	UTerVFXEnvironmentProfile* Target = SelectedProfile;
	if (!Target)
	{
		UPackage* Package = FindPackage(nullptr, *PackageName);
		if (!Package && FPackageName::DoesPackageExist(PackageName)) { Package = LoadPackage(nullptr, *PackageName, LOAD_None); }
		if (Package) { Target = FindObject<UTerVFXEnvironmentProfile>(Package, *AssetName); }
		if (!Target && (Package || FPackageName::DoesPackageExist(PackageName)))
		{
			return Fail(Error, TEXT("The destination package is occupied by another asset: ") + PackageName);
		}
	}
	if (Target && (!IsValid(Target) || !Target->IsAsset() || Target->SheetProfileId != Id))
	{
		return Fail(Error, TEXT("The destination profile has a different ID. No local data was changed."));
	}
	FPreparedSnapshot Prepared;
	if (Target && IsValid(Target->SkyConfiguration) && IsValid(Target->WeatherConfiguration))
	{
		if (!PrepareSnapshot(Target, Json, Prepared, Error)) { return false; }
	}
	else
	{
		FPreparedSnapshot Defaults;
		if (!TerVFXEnvironmentCapture::PrepareDefaults(Defaults, Error)) { return false; }
		TStrongObjectPtr<UTerVFXEnvironmentProfile> Template(NewObject<UTerVFXEnvironmentProfile>());
		Template->SheetProfileId = Id;
		Template->SkyConfiguration = Defaults.Sky.Get();
		Template->WeatherConfiguration = Defaults.Weather.Get();
		if (!PrepareSnapshot(Template.Get(), Json, Prepared, Error)) { return false; }
	}
	// All schema/class/version/reference checks completed before a persistent asset is created.
	const FScopedTransaction Transaction(FText::FromString(TEXT("Receive VFX environment profile")));
	const bool bCreate = !Target;
	if (bCreate)
	{
		Target = NewObject<UTerVFXEnvironmentProfile>(CreatePackage(*PackageName), FName(AssetName), RF_Public | RF_Standalone | RF_Transactional);
		Target->SheetProfileId = Id;
	}
	if (!CommitSnapshot(Target, Prepared, Revision, UpdatedAt, Error))
	{
		if (bCreate)
		{
			UPackage* Package = Target->GetOutermost();
			Target->ClearFlags(RF_Public | RF_Standalone);
			Target->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			Package->SetDirtyFlag(false);
		}
		return false;
	}
	if (bCreate) { FAssetRegistryModule::AssetCreated(Target); }
	OutProfile = Target;
	return true;
}
}
