#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "UI/TerUIDialogBase.h"
#include "TerAsyncAction_ShowConfirmation.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnNKMDialogResult, ETerUIDialogResult, Result);

UCLASS()
class TERUI_API UTerAsyncAction_ShowConfirmation : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	// 블루프린트 노드의 출력 핀(Execution Pin)이 될 델리게이트
	UPROPERTY(BlueprintAssignable)
	FOnNKMDialogResult OnResult;

	// 블루프린트에서 호출할 진입점 함수
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"), Category = "Ter|UI")
	static UTerAsyncAction_ShowConfirmation* ShowConfirmation(UObject* WorldContextObject, TSubclassOf<UTerUIDialogBase> DialogClass, FTerUIDialogDescriptor Descriptor);

	virtual void Activate() override;

private:
	UFUNCTION()
	void HandleDialogClosed(ETerUIDialogResult Result);

	UPROPERTY()
	TObjectPtr<UObject> WorldContextObject;

	UPROPERTY()
	TSubclassOf<UTerUIDialogBase> TargetDialogClass;

	FTerUIDialogDescriptor TargetDescriptor;
	bool bCompleted = false;
};
