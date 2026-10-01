#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "TerUIManagerSettings.generated.h"

class UTerUIPolicy;
class UTerUIExtensionData;

// defaultconfig: DefaultGame.ini에 저장
// DisplayName: 에디터 프로젝트 세팅 목록에 보여질 이름
UCLASS(Config=Game, defaultconfig, meta = (DisplayName = "Ter UI Manager"))
class TERUI_API UTerUIManagerSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTerUIManagerSettings();

	UPROPERTY(Config, EditAnywhere, Category = "UI")
	TSoftClassPtr<UTerUIPolicy> DefaultPolicyClass;

	UPROPERTY(Config, EditAnywhere, Category = "UI|Extension")
	TArray<TSoftObjectPtr<UTerUIExtensionData>> ExtensionDataAssets;
};
