#pragma once

#include "Engine/DeveloperSettings.h"
#include "TerVFXEnvironmentSheetSettings.generated.h"

/** Per-user connection, stored in Saved/Config, never in an environment DataAsset. */
UCLASS(Config=EditorPerProjectUserSettings, meta=(DisplayName="VFX Environment Sheets"))
class TEREDITOR_API UTerVFXEnvironmentSheetSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	virtual FName GetContainerName() const override { return TEXT("Editor"); }
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
	UPROPERTY(Config, EditAnywhere, Category="Connection", meta=(DisplayName="Apps Script Web App URL"))
	FString WebAppUrl;
	UPROPERTY(Config, EditAnywhere, Category="Connection", meta=(PasswordField=true, ToolTip="ACCESS_TOKEN from Apps Script properties. Stored only in this user's editor config."))
	FString AccessToken;
};
