// Copyright Epic Games, Inc. All Rights Reserved.

#include "Save/TerSaveTags.h"

namespace TerSaveTags
{
	UE_DEFINE_GAMEPLAY_TAG(Message_SaveCompleted, "Ter.Save.Message.SaveCompleted");
	UE_DEFINE_GAMEPLAY_TAG(Message_LoadCompleted, "Ter.Save.Message.LoadCompleted");

	UE_DEFINE_GAMEPLAY_TAG(Reason_Save_Manual, "Ter.Save.Reason.Save.Manual");
	UE_DEFINE_GAMEPLAY_TAG(Reason_Save_Auto, "Ter.Save.Reason.Save.Auto");
	UE_DEFINE_GAMEPLAY_TAG(Reason_Load_UserSelection, "Ter.Save.Reason.Load.UserSelection");
	UE_DEFINE_GAMEPLAY_TAG(Reason_Debug, "Ter.Save.Reason.Debug");
}
