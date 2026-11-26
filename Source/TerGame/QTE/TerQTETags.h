#pragma once

#include "NativeGameplayTags.h"

namespace TerQTETags
{
	/** FTerQTECueMessage: an animation reached an authored QTE cue on its owning actor. */
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Message_Cue);
	/** Default cue used by training demonstrations. Other users add their own Ter.QTE.Cue.* tags. */
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cue_Training);
	/** FTerQTEPromptMessage: show or hide the input prompt of an active QTE gate. */
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(UI_Prompt);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(UI_GrabMashGauge);
}
