#include "Dialogue/TerDialogueActionReceiver.h"
#include "Dialogue/TerDialogueRunner.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialogueActionReceiver)

ETerDialogueReceiverPreparation ITerDialogueActionReceiver::PrepareDialogue_Implementation(FGuid, UTerDialogueScriptDataAsset*, UTerDialogueContext*, FText& OutError)
{
	OutError = FText::FromString(TEXT("Receiver must implement PrepareDialogue for PreloadBeforePlay."));
	return ETerDialogueReceiverPreparation::Failed;
}
void ITerDialogueActionReceiver::CancelDialogueAction_Implementation(const FTerDialogueActionRequest&) {}
bool ITerDialogueActionReceiver::SupportsDialogueActionSkip_Implementation(const FTerDialogueActionRequest&) const { return false; }
void ITerDialogueActionReceiver::ReleaseDialogue_Implementation(FGuid, UTerDialogueRunner*, bool) {}
