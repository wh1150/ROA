// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"
#include "UObject/StrongObjectPtr.h"

class UDataTable;

class FGoogleSheetLoaderModule : public IModuleInterface
{
public:

	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void CaptureDataTable(UObject* Object);
	void CompleteDataTableImport(UObject* Object);
	TMap<TWeakObjectPtr<UObject>, TStrongObjectPtr<UDataTable>> ImportSnapshots;
	FDelegateHandle PreImportHandle;
	FDelegateHandle PostImportHandle;
	FDelegateHandle PreReimportHandle;
	FDelegateHandle PostReimportHandle;
	TSharedRef<class SDockTab> OnSpawnDashboardTab(
		const class FSpawnTabArgs& SpawnTabArgs);

	void RegisterMenus();

	void OnOpenDashboard();
};
