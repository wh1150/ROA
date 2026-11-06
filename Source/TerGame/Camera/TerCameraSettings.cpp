#include "Camera/TerCameraSettings.h"

#include "Camera/TerCameraTags.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"

#if WITH_EDITOR
#include "UObject/UnrealType.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCameraSettings)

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
	for (const FSoftObjectPath& Path :
		{
			ScreenEffectLibrary.ToSoftObjectPath(),
			PreloadMovementProfile.ToSoftObjectPath()
		})
	{
		if (Path.IsValid())
		{
			OutPaths.AddUnique(Path);
		}
	}
}
