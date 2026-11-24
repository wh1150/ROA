#include "TerEnemyModule.h"
#include "Modules/ModuleManager.h"
#include "GameFramework/CheatManager.h"
#include "Common/TerWalkerDamageCheatExtension.h"

class FTerEnemyModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FDefaultModuleImpl::StartupModule();
#if !UE_BUILD_SHIPPING
		CheatRegistration = UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
		{
			if (!Manager->FindCheatManagerExtension<UTerWalkerDamageCheatExtension>())
			{ Manager->AddCheatManagerExtension(NewObject<UTerWalkerDamageCheatExtension>(Manager)); }
		}));
#endif
	}

	virtual void ShutdownModule() override
	{
#if !UE_BUILD_SHIPPING
		UCheatManager::UnregisterFromOnCheatManagerCreated(CheatRegistration);
#endif
		FDefaultModuleImpl::ShutdownModule();
	}

private:
	FDelegateHandle CheatRegistration;
};

IMPLEMENT_MODULE(FTerEnemyModule, TerEnemy);
