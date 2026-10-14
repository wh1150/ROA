#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/NoExportTypes.h"
#include "UObject/SoftObjectPtr.h"
#include "TerUIPolicy.generated.h"

class UTerUIActivatableWidget;
class ULocalPlayer;
class UTerUIRootLayout;

USTRUCT()
struct FTerRootLayoutInfo
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<ULocalPlayer> LocalPlayer;

	UPROPERTY(Transient)
	TObjectPtr<UTerUIRootLayout> RootLayout;
};

// 역할: TerUILayout 생성; 레이어 라우팅; 게임 모드에 따라 UI 배치가 달라져도 Policy 클ㄹ스만 교체하면 됨
// 호출 타이밍: UNKKMUIManagerSubsystem에서 CreatLayout 호출
UCLASS(Blueprintable, Abstract)
class TERUI_API UTerUIPolicy : public UObject
{
	GENERATED_BODY()

public:
	UTerUIPolicy(const FObjectInitializer& ObjectInitializer);

	virtual TSoftClassPtr<UTerUIRootLayout> GetLayoutClass() const;
	bool CreateLayout(ULocalPlayer* LocalPlayer);
	UTerUIRootLayout* GetRootLayout(ULocalPlayer* LocalPlayer) const;
	UTerUIActivatableWidget* PushWidgetToLayer(
		FGameplayTag LayerTag,
		TSubclassOf<UTerUIActivatableWidget> WidgetClass);
	UTerUIActivatableWidget* PushWidgetToLayerForPlayer(
		ULocalPlayer* LocalPlayer,
		FGameplayTag LayerTag,
		TSubclassOf<UTerUIActivatableWidget> WidgetClass);
	void RemoveWidgetFromLayer(FGameplayTag LayerTag, UTerUIActivatableWidget* Widget, bool bInstant = false);
	void RemoveWidgetFromLayerForPlayer(
		ULocalPlayer* LocalPlayer,
		FGameplayTag LayerTag,
		UTerUIActivatableWidget* Widget,
		bool bInstant = false);
	void ClearLayer(FGameplayTag LayerTag);
	void ClearLayerForPlayer(ULocalPlayer* LocalPlayer, FGameplayTag LayerTag);
	void DestroyLayout(ULocalPlayer* LocalPlayer);
	void DestroyLayout();

protected:
	UPROPERTY(EditAnywhere, Category = "UI|Policy")
	TSoftClassPtr<UTerUIRootLayout> LayoutClass;

	UPROPERTY()
	TObjectPtr<UTerUIRootLayout> RootLayoutInstance;

	UPROPERTY()
	TObjectPtr<ULocalPlayer> OwningLocalPlayer;

	/** One root layout per local player. The legacy fields above remain the primary-player aliases. */
	UPROPERTY(Transient)
	TArray<FTerRootLayoutInfo> RootLayouts;
};
