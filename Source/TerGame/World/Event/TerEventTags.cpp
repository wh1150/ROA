#include "World/Event/TerEventTags.h"

namespace TerEventTags
{
	UE_DEFINE_GAMEPLAY_TAG(Action_IssueObjective, "Ter.Dialogue.Action.Event.Objective.IssueObjective");
	UE_DEFINE_GAMEPLAY_TAG(Action_CheckObjective, "Ter.Dialogue.Action.Event.Objective.CheckObjective");
	UE_DEFINE_GAMEPLAY_TAG(Action_CompleteObjective, "Ter.Dialogue.Action.Event.Objective.CompleteObjective");
	UE_DEFINE_GAMEPLAY_TAG(Action_ResetObjective, "Ter.Dialogue.Action.Event.Objective.ResetObjective");
	UE_DEFINE_GAMEPLAY_TAG(Outcome_Objective_Completed, "Ter.Dialogue.Result.Objective.Completed");
	UE_DEFINE_GAMEPLAY_TAG(Outcome_Objective_Incomplete, "Ter.Dialogue.Result.Objective.Incomplete");
	UE_DEFINE_GAMEPLAY_TAG(Action_SetActive, "Ter.Dialogue.Action.Event.World.SetActive");
	UE_DEFINE_GAMEPLAY_TAG(Action_Spawn, "Ter.Dialogue.Action.Event.World.Spawn");
	UE_DEFINE_GAMEPLAY_TAG(Action_WaitDefeated, "Ter.Dialogue.Action.Event.Combat.WaitDefeated");
	UE_DEFINE_GAMEPLAY_TAG(Action_StartBossCombat, "Ter.Dialogue.Action.Event.Combat.StartBossCombat");
	UE_DEFINE_GAMEPLAY_TAG(Action_PlayCinematic, "Ter.Dialogue.Action.Event.Cinematic.PlayCinematic");
	UE_DEFINE_GAMEPLAY_TAG(Action_TransitionArea, "Ter.Dialogue.Action.Event.Transition.TransitionArea");
	UE_DEFINE_GAMEPLAY_TAG(Action_WaitTransition, "Ter.Dialogue.Action.Event.Transition.Wait");
	UE_DEFINE_GAMEPLAY_TAG(Action_MovePlayer, "Ter.Dialogue.Action.Event.Transition.MovePlayer");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_OpenLevel, "Ter.Dialogue.Action.Event.Transition.OpenLevel", "Fade the session camera to black, then open another map with the current Experience; the world unloads instead of completing.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_SetReturnRest, "Ter.Dialogue.Action.Event.Transition.SetReturnRest", "v1: make Continue resume at the RestCatalog entry carrying the point tag (activation, LastRest, CurrentMap), then auto save; completes when the save finishes.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_ReturnToTitle, "Ter.Dialogue.Action.Event.Transition.ReturnToTitle", "v1: fade the session camera to black, then return to the title map without saving.");
	UE_DEFINE_GAMEPLAY_TAG(Action_ShowPopup, "Ter.Dialogue.Action.Event.UI.ShowPopup");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_ShowHint, "Ter.Dialogue.Action.Event.UI.ShowHint", "Show a non-pausing control hint; completes right after sending it.");
	UE_DEFINE_GAMEPLAY_TAG(Action_FeatureLock, "Ter.Dialogue.Action.Event.Feature.Lock");
	UE_DEFINE_GAMEPLAY_TAG(Action_FeatureUnlock, "Ter.Dialogue.Action.Event.Feature.Unlock");
	UE_DEFINE_GAMEPLAY_TAG(Action_DeathOutcome, "Ter.Dialogue.Action.Event.Player.DeathOutcome");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_ProfileUnlock, "Ter.Dialogue.Action.Event.Profile.Unlock", "v1: record an account-level unlock in the profile slot; completes when the write finishes.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_RestoreHealth, "Ter.Dialogue.Action.Event.Player.RestoreHealth", "v1: restore the living event player's health to their current maximum.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_EquipItem, "Ter.Dialogue.Action.Event.Item.EquipItem", "v2: grant one if unowned, optionally request immediate equip.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_AssignQuickBarItem, "Ter.Dialogue.Action.Event.Item.AssignQuickBarItem", "v1: assign an owned or newly granted usable item to a zero-based QuickBar slot.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_RefillPotion, "Ter.Dialogue.Action.Event.Item.RefillPotion", "v1: refill the event player's owned rechargeable items to their current capacity.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_TrainingDemo, "Ter.Dialogue.Action.Event.Combat.TrainingDemo", "Training dummy attack with a QTE time stop; completes on the expected real defense result.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_DropshipDelivery, "Ter.Dialogue.Action.Event.World.DropshipDelivery", "Fly the role's dropship in, open the ramp and drop its cargo; completes once every enemy has dropped.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Action_SendSignal, "Ter.Dialogue.Action.Event.World.SendSignal", "Send a signal tag to every role actor implementing TerEventSignalReceiver; completes right after the calls.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Signal_Root, "Ter.Event.Signal", "Root for World.SendSignal signals. Add child signals in project GameplayTag settings.");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(Signal_SeawallGateOpen, "Ter.Event.Signal.SeawallGate.Open");
}
