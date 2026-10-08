#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueActionReceiver.h"
#include "TerDialogueReceiverTestObject.generated.h"

/** Transient automation receiver, never used by game content. */
UCLASS(Transient, NotBlueprintable)
class UTerDialogueReceiverTestObject : public UObject, public ITerDialogueActionReceiver
{
	GENERATED_BODY()
public:
	virtual bool SupportsDialogueActionSkip_Implementation(const FTerDialogueActionRequest&) const override { return bSupportsSkip; }
	bool bSupportsSkip = false;
	virtual UWorld* GetWorld() const override { return GetOuter() ? GetOuter()->GetWorld() : nullptr; }
	virtual ETerDialogueReceiverPreparation PrepareDialogue_Implementation(FGuid Id, UTerDialogueScriptDataAsset*, UTerDialogueContext*, FText&) override
	{ ++PrepareCount; if (OnPrepare) { OnPrepare(Id); } return PreparationResult; }
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest&) override { ++CancelCount; }
	virtual void ReleaseDialogue_Implementation(FGuid, UTerDialogueRunner*, bool bCancelled) override { ++ReleaseCount; bLastReleaseCancelled = bCancelled; }
	ETerDialogueReceiverPreparation PreparationResult = ETerDialogueReceiverPreparation::Pending;
	TFunction<void(FGuid)> OnPrepare;
	int32 PrepareCount = 0, CancelCount = 0, ReleaseCount = 0;
	bool bLastReleaseCancelled = false;
};
