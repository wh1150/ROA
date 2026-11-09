#include "Dialogue/TerDialogueGameplayTags.h"

namespace TerDialogueTags
{
	UE_DEFINE_GAMEPLAY_TAG(Subtitle_Show, "Ter.Dialogue.Message.Subtitle.Show");
	UE_DEFINE_GAMEPLAY_TAG(Subtitle_Clear, "Ter.Dialogue.Message.Subtitle.Clear");
	UE_DEFINE_GAMEPLAY_TAG(Action_Skip_Request, "Ter.Dialogue.Action.Skip.Request");
	UE_DEFINE_GAMEPLAY_TAG(Play_Request, "Ter.Dialogue.Play.Request");
	UE_DEFINE_GAMEPLAY_TAG(Stop_Request, "Ter.Dialogue.Stop.Request");
	UE_DEFINE_GAMEPLAY_TAG(Play_Started, "Ter.Dialogue.Play.Started");
	UE_DEFINE_GAMEPLAY_TAG(Play_Completed, "Ter.Dialogue.Play.Completed");
	UE_DEFINE_GAMEPLAY_TAG(Play_Failed, "Ter.Dialogue.Play.Failed");
	UE_DEFINE_GAMEPLAY_TAG(Play_Cancelled, "Ter.Dialogue.Play.Cancelled");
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
