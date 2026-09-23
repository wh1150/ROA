// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/TerGameViewportClient.h"

#include "CommonUISettings.h"
#include "ICommonUIModule.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameViewportClient)

namespace TerGameViewportTags
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Platform_Trait_Input_HardwareCursor, "Platform.Trait.Input.HardwareCursor");
}

UTerGameViewportClient::UTerGameViewportClient()
	: Super(FObjectInitializer::Get())
{
}

void UTerGameViewportClient::Init(FWorldContext& WorldContext, UGameInstance* OwningGameInstance, bool bCreateNewAudioDevice)
{
	Super::Init(WorldContext, OwningGameInstance, bCreateNewAudioDevice);

	// Keep Lyra's platform-aware cursor behavior while using only Ter classes.
	const bool bUseHardwareCursor = ICommonUIModule::GetSettings().GetPlatformTraits().HasTag(
		TerGameViewportTags::TAG_Platform_Trait_Input_HardwareCursor);
	SetUseSoftwareCursorWidgets(!bUseHardwareCursor);
}
