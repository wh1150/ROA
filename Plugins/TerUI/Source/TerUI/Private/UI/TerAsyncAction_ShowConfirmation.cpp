#include "UI/TerAsyncAction_ShowConfirmation.h"
#include "Engine/GameInstance.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h" // UI.Layer.Modal 태그를 가져오기 위함

UTerAsyncAction_ShowConfirmation* UTerAsyncAction_ShowConfirmation::ShowConfirmation(UObject* WorldContextObject, TSubclassOf<UTerUIDialogBase> DialogClass, FTerUIDialogDescriptor Descriptor)
{
	UTerAsyncAction_ShowConfirmation* Action = NewObject<UTerAsyncAction_ShowConfirmation>();
	Action->WorldContextObject = WorldContextObject;
	Action->TargetDialogClass = DialogClass;
	Action->TargetDescriptor = Descriptor;
	if (WorldContextObject)
	{
		Action->RegisterWithGameInstance(WorldContextObject);
	}

	return Action;
}

void UTerAsyncAction_ShowConfirmation::Activate()
{
	if (!WorldContextObject || !TargetDialogClass)
	{
		HandleDialogClosed(ETerUIDialogResult::Ignored);
		return;
	}

	UWorld* World = WorldContextObject->GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	if (!GI)
	{
		HandleDialogClosed(ETerUIDialogResult::Ignored);
		return;
	}

	if (UTerUIManagerSubsystem* UIManager = GI->GetSubsystem<UTerUIManagerSubsystem>())
	{
		// 이전에 만든 UIManager를 통해 Modal Layer에 팝업 Push
		UTerUIActivatableWidget* Widget = Cast<UTerUIActivatableWidget>(
			UIManager->PushWidget(UITags::UI_Layer_Modal, TargetDialogClass));

		if (UTerUIDialogBase* Dialog = Cast<UTerUIDialogBase>(Widget))
		{
			// 데이터 주입 및 종료 콜백 연결
			Dialog->SetupDialog(TargetDescriptor);
			Dialog->OnDialogClosed.AddDynamic(this, &UTerAsyncAction_ShowConfirmation::HandleDialogClosed);
			return;
		}
	}

	// 실패 시 무시됨 처리
	HandleDialogClosed(ETerUIDialogResult::Ignored);
}

void UTerAsyncAction_ShowConfirmation::HandleDialogClosed(ETerUIDialogResult Result)
{
	if (bCompleted)
	{
		return;
	}
	bCompleted = true;

	// 팝업이 닫히면 블루프린트 핀으로 신호를 보내고, 비동기 노드 스스로를 메모리에서 해제합니다.
	OnResult.Broadcast(Result);
	SetReadyToDestroy();
}
