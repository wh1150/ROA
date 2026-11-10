#include "Camera/TerCameraSettings.h"

#include "Camera/TerCameraTags.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"

#if WITH_EDITOR
#include "HAL/IConsoleManager.h"
#include "Misc/DataValidation.h"
#include "UObject/UnrealType.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCameraSettings)

#if WITH_EDITOR
namespace TerCameraSettingsPrivate
{
	FAutoConsoleCommand ValidateLibrariesCommand(
		TEXT("Ter.Camera.ValidateScreenEffectLibraries"),
		TEXT("Validate resident screen-effect libraries configured in Project Settings. Open every library first."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			GetMutableDefault<UTerCameraSettings>()->ValidateScreenEffectLibraries();
		}));
}
#endif

UTerCameraSettings::UTerCameraSettings()
{
	RequestKindOrder =
	{
		TerCameraTags::Request_CompanionAim,
		TerCameraTags::Request_Execution,
		TerCameraTags::Request_Ride,
		TerCameraTags::Request_QTE,
		TerCameraTags::Request_UI,
		TerCameraTags::Request_Death,
		TerCameraTags::Request_Fixed,
		TerCameraTags::Request_Rest,
		TerCameraTags::Request_BossPattern,
		TerCameraTags::Request_LockOn,
		TerCameraTags::Request_Combat,
		TerCameraTags::Request_Exploration
	};
	StateOrder =
	{
		TerCameraTags::Profile_Combat_Player_Charge,
		TerCameraTags::Profile_NonCombat_Player_Sprint
	};
}

void UTerCameraSettings::PostInitProperties()
{
	Super::PostInitProperties();

	if (ScreenEffectLibraries.IsEmpty() && !ScreenEffectLibrary.IsNull())
	{
		ScreenEffectLibraries.Add(ScreenEffectLibrary);
	}
	// Saving settings also retires the old key; clearing the new list must remain possible.
	ScreenEffectLibrary.Reset();
}

#if WITH_EDITOR
void UTerCameraSettings::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	const FName PropertyName = PropertyChangedEvent.GetMemberPropertyName();
	if (PropertyName != GET_MEMBER_NAME_CHECKED(UTerCameraSettings, RequestKindOrder)
		&& PropertyName != GET_MEMBER_NAME_CHECKED(UTerCameraSettings, StateOrder))
	{
		return;
	}

	const TArray<FGameplayTag>& Order = PropertyName == GET_MEMBER_NAME_CHECKED(UTerCameraSettings, RequestKindOrder)
		? RequestKindOrder : StateOrder;
	for (int32 Index = 0; Index < Order.Num(); ++Index)
	{
		if (!Order[Index].IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("Ter Camera %s[%d] is empty and cannot participate in selection."),
				*PropertyName.ToString(), Index);
		}
		else if (Order.IndexOfByKey(Order[Index]) != Index)
		{
			UE_LOG(LogTemp, Warning, TEXT("Ter Camera %s[%d] duplicates %s; the first position takes precedence."),
				*PropertyName.ToString(), Index, *Order[Index].ToString());
		}
	}
}
#endif

void UTerCameraSettings::GetPreloadAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	for (const TSoftObjectPtr<UTerScreenEffectLibrary>& Library : ScreenEffectLibraries)
	{
		const FSoftObjectPath Path = Library.ToSoftObjectPath();
		if (Path.IsValid())
		{
			OutPaths.AddUnique(Path);
		}
	}
	if (!PreloadMovementProfile.IsNull())
	{
		OutPaths.AddUnique(PreloadMovementProfile.ToSoftObjectPath());
	}
}

bool UTerCameraSettings::GetLoadedScreenEffectLibraries(TArray<UTerScreenEffectLibrary*>& OutLibraries) const
{
	OutLibraries.Reset();
	for (const TSoftObjectPtr<UTerScreenEffectLibrary>& Library : ScreenEffectLibraries)
	{
		if (!IsValid(Library.Get()))
		{
			OutLibraries.Reset();
			return false;
		}
		OutLibraries.AddUnique(Library.Get());
	}
	return true;
}

void UTerCameraSettings::ValidateScreenEffectLibraries()
{
#if WITH_EDITOR
	FDataValidationContext Context;
	const EDataValidationResult Result = IsDataValid(Context);
	for (const FDataValidationContext::FIssue& Issue : Context.GetIssues())
	{
		if (Issue.Severity == EMessageSeverity::Error)
		{
			UE_LOG(LogTemp, Error, TEXT("Ter Camera: %s"), *Issue.Message.ToString());
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("Ter Camera: %s"), *Issue.Message.ToString());
		}
	}
	const TCHAR* Status = TEXT("Incomplete (open every configured library and retry)");
	if (Result == EDataValidationResult::Valid)
	{
		Status = TEXT("Valid");
	}
	else if (Result == EDataValidationResult::Invalid)
	{
		Status = TEXT("Invalid");
	}
	UE_LOG(LogTemp, Display, TEXT("Ter Camera library validation: %s"), Status);
#endif
}

#if WITH_EDITOR
EDataValidationResult UTerCameraSettings::IsDataValid(FDataValidationContext& Context) const
{
	Super::IsDataValid(Context);
	const uint32 InitialErrors = Context.GetNumErrors();
	if (!FMath::IsFinite(MinimumFOV) || !FMath::IsFinite(MaximumFOV)
		|| MinimumFOV < 1.0f || MaximumFOV > 179.0f || MinimumFOV > MaximumFOV)
	{
		Context.AddError(FText::FromString(TEXT("FOV limits require 1 <= MinimumFOV <= MaximumFOV <= 179.")));
	}
	bool bComplete = true;
	for (const TSoftObjectPtr<UTerScreenEffectLibrary>& Library : ScreenEffectLibraries)
	{
		if (Library.IsNull())
		{
			Context.AddError(FText::FromString(TEXT("ScreenEffectLibraries contains an empty library.")));
		}
		else if (!IsValid(Library.Get()))
		{
			Context.AddWarning(FText::FromString(FString::Printf(
				TEXT("Validation incomplete: open library %s and retry. No synchronous load was requested."),
				*Library.ToSoftObjectPath().ToString())));
			bComplete = false;
		}
	}
	TArray<UTerScreenEffectLibrary*> Libraries;
	if (GetLoadedScreenEffectLibraries(Libraries))
	{
		FTerScreenEffectLibrarySet Index;
		TArray<FText> Errors;
		const bool bIndexValid = Index.Build(Libraries, Errors);
		for (const FText& Error : Errors)
		{
			Context.AddError(Error);
		}
		for (const UTerScreenEffectLibrary* Library : Libraries)
		{
			Library->IsDataValid(Context);
		}
		if (bIndexValid)
		{
			Index.ValidateReferences(Context);
		}
	}
	if (Context.GetNumErrors() > InitialErrors)
	{
		return EDataValidationResult::Invalid;
	}
	return bComplete ? EDataValidationResult::Valid : EDataValidationResult::NotValidated;
}
#endif
