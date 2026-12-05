// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerGame.h"
#include "Modules/ModuleManager.h"
#include "Character/BodyPart/TerBodyPartCheatExtension.h"
#include "Cinematic/TerCinematicCheatExtension.h"
#include "Dialogue/TerDialogueCheatExtension.h"
#include "Items/Inventory/TerInventoryCheatExtension.h"
#include "Player/TerPlayerCheatExtension.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackCheatExtension.h"
#include "Player/Combat/SwordWave/TerSwordWaveCheatExtension.h"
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
			if (!Manager->FindCheatManagerExtension<UTerPlayerCheatExtension>())
			{ Manager->AddCheatManagerExtension(NewObject<UTerPlayerCheatExtension>(Manager)); }
			if (!Manager->FindCheatManagerExtension<UTerCooperativeAttackCheatExtension>())
			{ Manager->AddCheatManagerExtension(NewObject<UTerCooperativeAttackCheatExtension>(Manager)); }
			if (!Manager->FindCheatManagerExtension<UTerSwordWaveCheatExtension>())
			{ Manager->AddCheatManagerExtension(NewObject<UTerSwordWaveCheatExtension>(Manager)); }
			if (!Manager->FindCheatManagerExtension<UTerBodyPartCheatExtension>())
			{ Manager->AddCheatManagerExtension(NewObject<UTerBodyPartCheatExtension>(Manager)); }
			if (!Manager->FindCheatManagerExtension<UTerCinematicCheatExtension>())
			{ Manager->AddCheatManagerExtension(NewObject<UTerCinematicCheatExtension>(Manager)); }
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
