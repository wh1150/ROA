// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "NativeGameplayTags.h"

namespace TerSaveTags
{
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Message_SaveCompleted);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Message_LoadCompleted);

	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Reason_Save_Manual);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Reason_Save_Auto);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Reason_Load_UserSelection);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Reason_Debug);
}
