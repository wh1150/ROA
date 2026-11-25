#include "TerVFXEnvironmentPreview.h"
#include "TerVFXEnvironmentKeyLight.h"

#include "Components/SceneComponent.h"
#include "Components/SkyLightComponent.h"
#include "Editor.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/RectLight.h"
#include "Engine/SpotLight.h"
#include "Engine/World.h"
#include "ScopedTransaction.h"
#include "UObject/Script.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
	struct FConfigurationBinding
	{
		UFunction* Function = nullptr;
		FObjectPropertyBase* Argument = nullptr;
		FObjectPropertyBase* Override = nullptr;
	};

	bool ResolveConfiguration(AActor* Actor, UDataAsset* Configuration, const TCHAR* FunctionName,
		const TCHAR* OverrideName, FConfigurationBinding& Binding)
	{
		if (!IsValid(Actor) || !IsValid(Configuration)) { return false; }
		Binding.Function = Actor->FindFunction(FName(FunctionName));
		Binding.Override = FindFProperty<FObjectPropertyBase>(Actor->GetClass(), FName(OverrideName));
		if (!Binding.Function || !Binding.Override) { return false; }
		Binding.Argument = FindFProperty<FObjectPropertyBase>(Binding.Function, TEXT("Configuration"));
		return Binding.Argument && Binding.Argument->HasAnyPropertyFlags(CPF_Parm)
			&& Configuration->IsA(Binding.Argument->PropertyClass)
			&& Configuration->IsA(Binding.Override->PropertyClass);
	}

	void ApplyConfiguration(AActor* Actor, UDataAsset* Configuration, const FConfigurationBinding& Binding)
	{
		Binding.Override->SetObjectPropertyValue_InContainer(Actor, Configuration);
		FStructOnScope Parameters(Binding.Function);
		Binding.Argument->SetObjectPropertyValue_InContainer(Parameters.GetStructMemory(), Configuration);
		Actor->ProcessEvent(Binding.Function, Parameters.GetStructMemory());
	}

	void SetActorVisibility(AActor* Actor, bool bHiddenInEditor, bool bHiddenInGame)
	{
		Actor->Modify();
		Actor->bHiddenEd = bHiddenInEditor;
		Actor->SetActorHiddenInGame(bHiddenInGame);
		Actor->MarkComponentsRenderStateDirty();
	}
}

ATerVFXEnvironmentPreview::ATerVFXEnvironmentPreview()
{
	PrimaryActorTick.bCanEverTick = false;
	bIsEditorOnlyActor = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ATerVFXEnvironmentPreview::SetBasicLighting(bool bEnabled)
{
	for (AActor* Actor : BasicLightingActors)
	{
		if (!IsValid(Actor)) { continue; }
		SetActorVisibility(Actor, !bEnabled, !bEnabled);
		if (USceneComponent* Root = Actor->GetRootComponent(); Root && bEnabled && !Root->GetVisibleFlag())
		{
			Root->Modify();
			Root->SetVisibility(true);
		}
	}
	if (bEnabled)
	{
		if (!HiddenEnvironmentActors.IsEmpty()) { return; }
		for (AActor* Actor : { SkyActor.Get(), WeatherActor.Get(), static_cast<AActor*>(PointLightTarget.Get()),
			static_cast<AActor*>(SpotLightTarget.Get()), static_cast<AActor*>(RectLightTarget.Get()) })
		{
			if (!IsValid(Actor)) { continue; }
			HiddenEnvironmentActors.Add({Actor, Actor->IsHiddenEdAtStartup(), Actor->IsHidden()});
			SetActorVisibility(Actor, true, true);
		}
		LocalPostProcessVolume->Modify();
		bLocalPostProcessWasEnabled = LocalPostProcessVolume->bEnabled;
		LocalPostProcessVolume->bEnabled = false;
		for (AActor* Actor : BasicLightingActors)
		{
			if (USkyLightComponent* SkyLight = Actor->FindComponentByClass<USkyLightComponent>())
			{
				SkyLight->RecaptureSky();
			}
		}
	}
	else if (!HiddenEnvironmentActors.IsEmpty())
	{
		for (const FTerVFXEnvironmentActorVisibility& State : HiddenEnvironmentActors)
		{
			if (IsValid(State.Actor)) { SetActorVisibility(State.Actor, State.bHiddenInEditor, State.bHiddenInGame); }
		}
		HiddenEnvironmentActors.Reset();
		if (IsValid(LocalPostProcessVolume))
		{
			LocalPostProcessVolume->Modify();
			LocalPostProcessVolume->bEnabled = bLocalPostProcessWasEnabled;
		}
	}
}

void ATerVFXEnvironmentPreview::ApplyProfile()
{
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::Editor || (GEditor && GEditor->PlayWorld))
	{
		Status = TEXT("Apply is available only in the editor world, outside PIE."); return;
	}
	if (bSheetRequestInFlight) { Status = TEXT("Wait for the sheet request before applying."); return; }
	if (IsValid(Profile) && Profile->bUseBasicLighting)
	{
		const auto IsTarget = [World](const AActor* Actor) { return IsValid(Actor) && Actor->GetWorld() == World; };
		if (BasicLightingActors.IsEmpty() || !IsTarget(SkyActor) || !IsTarget(WeatherActor)
			|| !IsTarget(LocalPostProcessVolume) || BasicLightingActors.ContainsByPredicate(
				[&](const AActor* Actor) { return !IsTarget(Actor) || Actor == SkyActor || Actor == WeatherActor; }))
		{
			Status = TEXT("Assign this level's Basic lighting actors, UDS, UDW and local post process targets."); return;
		}
		const FScopedTransaction Transaction(FText::FromString(TEXT("Apply Unreal Basic lighting")));
		Modify();
		SetBasicLighting(true);
		LastAppliedProfile = Profile;
		Status = FString::Printf(TEXT("Applied %s. Unreal Basic lighting with project default post process."), *Profile->GetName());
		MarkPackageDirty();
		if (GEditor) { GEditor->RedrawLevelEditingViewports(); }
		return;
	}
	if (!IsValid(Profile)
		|| (Profile->bApplySky && (!IsValid(SkyActor) || SkyActor->GetWorld() != World))
		|| (Profile->bApplyWeather && (!IsValid(WeatherActor) || WeatherActor->GetWorld() != World))
		|| (Profile->bApplyLocalPostProcess && (!IsValid(LocalPostProcessVolume) || LocalPostProcessVolume->GetWorld() != World)))
	{
		Status = TEXT("Select a profile and assign targets for its checked Apply Sections in this world."); return;
	}
	FConfigurationBinding SkyBinding, WeatherBinding;
	if ((Profile->bApplySky && !ResolveConfiguration(SkyActor, Profile->SkyConfiguration, TEXT("Apply Sky Configuration"), TEXT("Sky Configuration Override"), SkyBinding))
		|| (Profile->bApplyWeather && !ResolveConfiguration(WeatherActor, Profile->WeatherConfiguration, TEXT("Apply Weather Configuration"), TEXT("Weather Configuration Override"), WeatherBinding)))
	{
		Status = TEXT("Incompatible UDS/UDW actor or configuration asset. No environment settings changed."); return;
	}
	if (Profile->bApplyKeyLight && !TerVFXEnvironmentKeyLight::ValidateTargets(this, Status)) { return; }

	const FScopedTransaction Transaction(FText::FromString(TEXT("Apply VFX environment profile")));
	Modify();
	if (!HiddenEnvironmentActors.IsEmpty()) { SetBasicLighting(false); }
	const FEditorScriptExecutionGuard ScriptGuard;
	// UDW controls weather-driven sky inputs, so initialize it before refreshing UDS.
	if (Profile->bApplyWeather)
	{
		WeatherActor->Modify();
		ApplyConfiguration(WeatherActor, Profile->WeatherConfiguration, WeatherBinding);
		WeatherActor->RerunConstructionScripts();
		WeatherActor->MarkPackageDirty();
	}
	if (Profile->bApplySky)
	{
		SkyActor->Modify();
		ApplyConfiguration(SkyActor, Profile->SkyConfiguration, SkyBinding);
		SkyActor->RerunConstructionScripts();
		SkyActor->MarkPackageDirty();
		for (USkyLightComponent* Component : TInlineComponentArray<USkyLightComponent*>(SkyActor))
		{
			if (Component->IsVisible()) { Component->RecaptureSky(); }
		}
	}

	// Replace the complete struct, including override bits. Never accumulate the previous preset.
	if (Profile->bApplyLocalPostProcess)
	{
		LocalPostProcessVolume->Modify();
		LocalPostProcessVolume->Settings = Profile->LocalPostProcess;
		LocalPostProcessVolume->Priority = Profile->LocalPostProcessPriority;
		LocalPostProcessVolume->BlendWeight = Profile->LocalPostProcessWeight;
		LocalPostProcessVolume->bUnbound = true;
		LocalPostProcessVolume->bEnabled = Profile->bEnableLocalPostProcess;
		LocalPostProcessVolume->MarkPackageDirty();
	}
	if (Profile->bApplyKeyLight) { TerVFXEnvironmentKeyLight::Apply(this); }
	LastAppliedProfile = Profile;
	Status = FString::Printf(TEXT("Applied %s. Sky:%d Weather:%d PP:%d KeyLight:%d. Unchecked sections unchanged. Save the map."),
		*Profile->GetName(), Profile->bApplySky, Profile->bApplyWeather, Profile->bApplyLocalPostProcess, Profile->bApplyKeyLight);
	if (GEditor) { GEditor->RedrawLevelEditingViewports(); }
}
