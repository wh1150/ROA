#include "Dialogue/TerDialogueGameplayTags.h"

namespace TerDialogueTags
{
	UE_DEFINE_GAMEPLAY_TAG(Action_Request, "Ter.Dialogue.Action.Request");
	UE_DEFINE_GAMEPLAY_TAG(Condition_GameplayTag, "Ter.Dialogue.Condition.GameplayTag");
	UE_DEFINE_GAMEPLAY_TAG(Condition_GameplayTagQuery, "Ter.Dialogue.Condition.GameplayTagQuery");

	UE_DEFINE_GAMEPLAY_TAG(Emotion_Neutral, "Ter.Dialogue.Emotion.Neutral");
	UE_DEFINE_GAMEPLAY_TAG(Emotion_Happy, "Ter.Dialogue.Emotion.Happy");
	UE_DEFINE_GAMEPLAY_TAG(Emotion_Angry, "Ter.Dialogue.Emotion.Angry");

	UE_DEFINE_GAMEPLAY_TAG(Presentation_Standard, "Ter.Dialogue.Presentation.Standard");
	UE_DEFINE_GAMEPLAY_TAG(Presentation_Standard_Enter_Default, "Ter.Dialogue.Presentation.Standard.Enter.Default");
	UE_DEFINE_GAMEPLAY_TAG(Presentation_Standard_Exit_Default, "Ter.Dialogue.Presentation.Standard.Exit.Default");
	UE_DEFINE_GAMEPLAY_TAG(Motion_Enter_Default, "Ter.Dialogue.Motion.Enter.Default");
}
