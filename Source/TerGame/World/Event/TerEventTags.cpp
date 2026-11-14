#include "World/Event/TerEventTags.h"

namespace TerEventTags
{
	UE_DEFINE_GAMEPLAY_TAG(Action_SetActive, "Ter.Dialogue.Action.Event.World.SetActive");
	UE_DEFINE_GAMEPLAY_TAG(Action_Spawn, "Ter.Dialogue.Action.Event.World.Spawn");
	UE_DEFINE_GAMEPLAY_TAG(Action_WaitDefeated, "Ter.Dialogue.Action.Event.Combat.WaitDefeated");
	UE_DEFINE_GAMEPLAY_TAG(Action_StartBossCombat, "Ter.Dialogue.Action.Event.Combat.StartBossCombat");
	UE_DEFINE_GAMEPLAY_TAG(Action_PlayCinematic, "Ter.Dialogue.Action.Event.Cinematic.PlayCinematic");
	UE_DEFINE_GAMEPLAY_TAG(Action_TransitionArea, "Ter.Dialogue.Action.Event.Transition.TransitionArea");
	UE_DEFINE_GAMEPLAY_TAG(Action_MovePlayer, "Ter.Dialogue.Action.Event.Transition.MovePlayer");
	UE_DEFINE_GAMEPLAY_TAG(Action_ShowPopup, "Ter.Dialogue.Action.Event.UI.ShowPopup");
	UE_DEFINE_GAMEPLAY_TAG(Action_TrackObjective, "Ter.Dialogue.Action.Event.Objective.TrackObjective");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_ShowObjective, "Ter.Dialogue.Action.Event.Objective.ShowObjective", "Shows a session objective by key; completes immediately.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_CompleteObjective, "Ter.Dialogue.Action.Event.Objective.CompleteObjective", "Completes a session objective by key; waits for the panel fade when it was the last one.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_EquipItem, "Ter.Dialogue.Action.Event.Item.EquipItem", "v2: grant one if unowned, optionally request immediate equip.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_TrainingDemo, "Ter.Dialogue.Action.Event.Combat.TrainingDemo", "Training dummy attack with a QTE time stop; completes on the expected real defense result.");
}
