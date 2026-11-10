#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TerDialogueActionReceiver.generated.h"

class UTerDialogueScriptDataAsset;
class UTerDialogueContext;
class UTerDialogueRunner;
struct FTerDialogueActionRequest;

UENUM(BlueprintType)
enum class ETerDialogueReceiverPreparation : uint8 { Ready, Pending, Failed };

UINTERFACE(BlueprintType)
class TERGAME_API UTerDialogueActionReceiver : public UInterface { GENERATED_BODY() };

/** Resources are owned by the receiver, not the graph. Pending preload is correlated by session ID. */
class TERGAME_API ITerDialogueActionReceiver
{
	GENERATED_BODY()
public:
	/** Declaration only: receiver must also listen for Action_Skip_Request and acknowledge Skipped. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Dialogue|Receiver")
	bool SupportsDialogueActionSkip(const FTerDialogueActionRequest& Request) const;
	
	virtual bool SupportsDialogueActionSkip_Implementation(const FTerDialogueActionRequest& Request) const;
	
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Dialogue|Receiver")
	ETerDialogueReceiverPreparation PrepareDialogue(FGuid SessionId, UTerDialogueScriptDataAsset* Script, UTerDialogueContext* Context, FText& OutError);
	
	virtual ETerDialogueReceiverPreparation PrepareDialogue_Implementation(FGuid SessionId, UTerDialogueScriptDataAsset* Script, UTerDialogueContext* Context, FText& OutError);
	
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Dialogue|Receiver")
	void CancelDialogueAction(const FTerDialogueActionRequest& Request);
	
	virtual void CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request);
	
	/** Called on all prepared/used receivers. Cancelled includes failure; normal completion must not stop FireAndForget work. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Dialogue|Receiver")
	void ReleaseDialogue(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled);
	
	virtual void ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* Runner, bool bCancelled);
};
