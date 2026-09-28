#include "Dialogue/NKMDialogueGameplayTags.h"

namespace NKMDialogueTags
{
	UE_DEFINE_GAMEPLAY_TAG(Condition_GameplayTag, "NKM.Dialogue.Condition.GameplayTag");
	UE_DEFINE_GAMEPLAY_TAG(Condition_GameplayTagQuery, "NKM.Dialogue.Condition.GameplayTagQuery");

	UE_DEFINE_GAMEPLAY_TAG(Emotion_Neutral, "NKM.Dialogue.Emotion.Neutral");
	UE_DEFINE_GAMEPLAY_TAG(Emotion_Happy, "NKM.Dialogue.Emotion.Happy");
	UE_DEFINE_GAMEPLAY_TAG(Emotion_Angry, "NKM.Dialogue.Emotion.Angry");

	UE_DEFINE_GAMEPLAY_TAG(Presentation_Standard, "NKM.Dialogue.Presentation.Standard");
	UE_DEFINE_GAMEPLAY_TAG(Presentation_Standard_Enter_Default, "NKM.Dialogue.Presentation.Standard.Enter.Default");
	UE_DEFINE_GAMEPLAY_TAG(Presentation_Standard_Exit_Default, "NKM.Dialogue.Presentation.Standard.Exit.Default");
	UE_DEFINE_GAMEPLAY_TAG(Motion_Enter_Default, "NKM.Dialogue.Motion.Enter.Default");
}
