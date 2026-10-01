#include "UI/TerUIExtensions.h"

#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"

ULocalPlayer* UTerUIExtensions::GetLocalPlayerFromController(APlayerController* PlayerController)
{
	return PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
}
