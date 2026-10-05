// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerGame.h"
#include "Modules/ModuleManager.h"
#include "Dialogue/TerDialogueCheatExtension.h"
#include "Items/Inventory/TerInventoryCheatExtension.h"
#include "GameFramework/CheatManager.h"

class FTerGameModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FDefaultGameModuleImpl::StartupModule();
#if !UE_BUILD_SHIPPING
		CheatRegistration = UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
		{
			if (!Manager->FindCheatManagerExtension<UTerDialogueCheatExtension>())
			{ Manager->AddCheatManagerExtension(NewObject<UTerDialogueCheatExtension>(Manager)); }
			if (!Manager->FindCheatManagerExtension<UTerInventoryCheatExtension>())
			{ Manager->AddCheatManagerExtension(NewObject<UTerInventoryCheatExtension>(Manager)); }
		}));
#endif
	}
	virtual void ShutdownModule() override
	{
#if !UE_BUILD_SHIPPING
		UCheatManager::UnregisterFromOnCheatManagerCreated(CheatRegistration);
#endif
		FDefaultGameModuleImpl::ShutdownModule();
	}
private:
	FDelegateHandle CheatRegistration;
};

IMPLEMENT_PRIMARY_GAME_MODULE( FTerGameModule, TerGame, "TerGame" );
