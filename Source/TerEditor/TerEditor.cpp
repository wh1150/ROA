// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "Editor.h"
#include "Engine/Engine.h"
#include "GameModes/TerExperienceManager.h"

class FTerEditorModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FEditorDelegates::BeginPIE.AddRaw(this, &FTerEditorModule::OnBeginPIE);
	}

	virtual void ShutdownModule() override
	{
		FEditorDelegates::BeginPIE.RemoveAll(this);
	}

private:
	void OnBeginPIE(const bool bIsSimulating)
	{
		if (GEngine)
		{
			if (UTerExperienceManager* ExperienceManager = GEngine->GetEngineSubsystem<UTerExperienceManager>())
			{
				ExperienceManager->OnPlayInEditorBegun();
			}
		}
	}
};

IMPLEMENT_MODULE(FTerEditorModule, TerEditor);