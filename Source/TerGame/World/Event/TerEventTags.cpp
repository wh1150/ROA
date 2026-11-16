#include "World/Event/TerEventTags.h"

namespace TerEventTags
{
	UE_DEFINE_GAMEPLAY_TAG(Action_SetActive, "Ter.Dialogue.Action.Event.SetActive");
	UE_DEFINE_GAMEPLAY_TAG(Action_Spawn, "Ter.Dialogue.Action.Event.Spawn");
	UE_DEFINE_GAMEPLAY_TAG(Action_WaitDefeated, "Ter.Dialogue.Action.Event.WaitDefeated");
	UE_DEFINE_GAMEPLAY_TAG(Action_StartBossCombat, "Ter.Dialogue.Action.Event.StartBossCombat");
	UE_DEFINE_GAMEPLAY_TAG(Action_PlayCinematic, "Ter.Dialogue.Action.Event.PlayCinematic");
	UE_DEFINE_GAMEPLAY_TAG(Action_TransitionArea, "Ter.Dialogue.Action.Event.TransitionArea");
	UE_DEFINE_GAMEPLAY_TAG(Action_MovePlayer, "Ter.Dialogue.Action.Event.MovePlayer");
	UE_DEFINE_GAMEPLAY_TAG(Action_ShowPopup, "Ter.Dialogue.Action.Event.ShowPopup");
	UE_DEFINE_GAMEPLAY_TAG(Action_TrackObjective, "Ter.Dialogue.Action.Event.TrackObjective");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_ShowObjective, "Ter.Dialogue.Action.Event.ShowObjective", "Shows a session objective by key; completes immediately.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_CompleteObjective, "Ter.Dialogue.Action.Event.CompleteObjective", "Completes a session objective by key; waits for the panel fade when it was the last one.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_EquipItem, "Ter.Dialogue.Action.Event.EquipItem", "v2: grant one if unowned, optionally request immediate equip.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_TrainingDemo, "Ter.Dialogue.Action.Event.TrainingDemo", "Training dummy attack with a QTE time stop; completes on the expected real defense result.");
}
