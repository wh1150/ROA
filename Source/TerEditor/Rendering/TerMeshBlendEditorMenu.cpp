// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerMeshBlendEditorMenu.h"

#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/IConsoleManager.h"
#include "LevelEditorViewport.h"
#include "Rendering/TerMeshBlendTypes.h"
#include "Rendering/TerMeshBlendVolume.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "TerMeshBlendEditorSubsystem.h"
#include "ToolMenus.h"
#include "Widgets/Notifications/SNotificationList.h"

namespace TerMeshBlendMenuPrivate
{
	static const FName OwnerName(TEXT("TerMeshBlendEditorMenu"));

	static UTerMeshBlendEditorSubsystem* GetSubsystem()
	{
		return GEditor ? GEditor->GetEditorSubsystem<UTerMeshBlendEditorSubsystem>() : nullptr;
	}

	static UWorld* GetEditorWorld()
	{
		return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	}

	static void ShowToast(const FString& Message)
	{
		FNotificationInfo Info(FText::FromString(Message));
		Info.ExpireDuration = 3.5f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}

	static void SpawnVolume()
	{
		UWorld* World = GetEditorWorld();
		if (!World)
		{
			return;
		}
		FVector SpawnLocation = FVector::ZeroVector;
		if (GCurrentLevelEditingViewportClient)
		{
			const FVector CamLoc = GCurrentLevelEditingViewportClient->GetViewLocation();
			const FVector CamDir = GCurrentLevelEditingViewportClient->GetViewRotation().Vector();
			SpawnLocation = CamLoc + CamDir * 600.0;
		}

		const FScopedTransaction Transaction(NSLOCTEXT("TerMeshBlend", "SpawnVolume", "Spawn MeshBlend Volume"));
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ATerMeshBlendVolume* Volume = World->SpawnActor<ATerMeshBlendVolume>(SpawnLocation, FRotator::ZeroRotator, Params))
		{
			GEditor->SelectNone(false, true);
			GEditor->SelectActor(Volume, true, true);
			ShowToast(TEXT("MeshBlend Volume을 생성했습니다."));
		}
	}

	static void BakeSelectedVolumes()
	{
		UTerMeshBlendEditorSubsystem* Subsystem = GetSubsystem();
		if (!Subsystem || !GEditor)
		{
			return;
		}
		TArray<ATerMeshBlendVolume*> SelectedVolumes;
		if (USelection* Selection = GEditor->GetSelectedActors())
		{
			for (FSelectionIterator It(*Selection); It; ++It)
			{
				if (ATerMeshBlendVolume* Vol = Cast<ATerMeshBlendVolume>(*It))
				{
					SelectedVolumes.Add(Vol);
				}
			}
		}
		if (SelectedVolumes.IsEmpty())
		{
			ShowToast(TEXT("선택된 ATerMeshBlendVolume이 없습니다."));
			return;
		}
		const FTerMeshBlendBakeReport Report = Subsystem->BakeVolumes(SelectedVolumes);
		ShowToast(FString::Printf(
			TEXT("MeshBlend 베이크 완료: 볼륨 %d개, 배정 %d개 (지형 %d개, 충돌 %d건)"),
			Report.VolumeCount, Report.AssignedComponents, Report.LandscapeComponents, Report.ConflictCount));
	}

	static void BakeAllLoadedVolumes()
	{
		UTerMeshBlendEditorSubsystem* Subsystem = GetSubsystem();
		UWorld* World = GetEditorWorld();
		if (!Subsystem || !World)
		{
			return;
		}
		TArray<ATerMeshBlendVolume*> Volumes;
		for (TActorIterator<ATerMeshBlendVolume> It(World); It; ++It)
		{
			if (IsValid(*It) && (*It)->bEnabled)
			{
				Volumes.Add(*It);
			}
		}
		if (Volumes.IsEmpty())
		{
			ShowToast(TEXT("현재 로드된 활성 ATerMeshBlendVolume이 없습니다."));
			return;
		}
		const FTerMeshBlendBakeReport Report = Subsystem->BakeVolumes(Volumes);
		ShowToast(FString::Printf(
			TEXT("전체 MeshBlend 베이크 완료: 볼륨 %d개, 배정 %d개 (지형 %d개, 충돌 %d건)"),
			Report.VolumeCount, Report.AssignedComponents, Report.LandscapeComponents, Report.ConflictCount));
	}

	static void ClearAllLoadedStencils()
	{
		UTerMeshBlendEditorSubsystem* Subsystem = GetSubsystem();
		UWorld* World = GetEditorWorld();
		if (!Subsystem || !World)
		{
			return;
		}
		const int32 Cleared = Subsystem->ClearAllLoadedMeshBlendStencils(World);
		ShowToast(FString::Printf(TEXT("로드된 MeshBlend Stencil %d개를 초기화했습니다."), Cleared));
	}

	static void SetSelectedSize(ETerMeshBlendSize Size)
	{
		if (UTerMeshBlendEditorSubsystem* Subsystem = GetSubsystem())
		{
			const int32 Count = Subsystem->SetSelectedActorsBlendSize(Size);
			ShowToast(FString::Printf(TEXT("선택 액터 %d개에 블렌드 폭 태그를 지정했습니다."), Count));
		}
	}

	static void ExcludeSelected()
	{
		if (UTerMeshBlendEditorSubsystem* Subsystem = GetSubsystem())
		{
			const int32 Count = Subsystem->ExcludeSelectedActors();
			ShowToast(FString::Printf(TEXT("선택 액터 %d개를 MeshBlend에서 제외했습니다."), Count));
		}
	}

	static void ClearSelectedTags()
	{
		if (UTerMeshBlendEditorSubsystem* Subsystem = GetSubsystem())
		{
			const int32 Count = Subsystem->ClearSelectedActorsBlendTags();
			ShowToast(FString::Printf(TEXT("선택 액터 %d개의 MeshBlend 태그를 제거했습니다."), Count));
		}
	}

	static int32 GetCVarInt(const TCHAR* Name, int32 DefaultValue)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			return CVar->GetInt();
		}
		return DefaultValue;
	}

	static void SetCVarInt(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			CVar->Set(Value, ECVF_SetByConsole);
		}
	}

	static void PopulateMenu(UToolMenu* Menu)
	{
		if (!Menu)
		{
			return;
		}

		FToolMenuSection& VolumeSection = Menu->AddSection(TEXT("VolumeActions"), NSLOCTEXT("TerMeshBlend", "VolumeSec", "Volume"));
		VolumeSection.AddMenuEntry(
			TEXT("SpawnVolume"),
			NSLOCTEXT("TerMeshBlend", "SpawnVol", "Spawn MeshBlend Volume"),
			NSLOCTEXT("TerMeshBlend", "SpawnVolTip", "현재 뷰포트 앞에 새 ATerMeshBlendVolume을 배치합니다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&SpawnVolume)));
		VolumeSection.AddMenuEntry(
			TEXT("BakeSelected"),
			NSLOCTEXT("TerMeshBlend", "BakeSel", "Bake Selected Volume(s)"),
			NSLOCTEXT("TerMeshBlend", "BakeSelTip", "선택된 ATerMeshBlendVolume 영역의 Stencil ID를 배정합니다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&BakeSelectedVolumes)));
		VolumeSection.AddMenuEntry(
			TEXT("BakeAll"),
			NSLOCTEXT("TerMeshBlend", "BakeAll", "Bake All Loaded Volumes"),
			NSLOCTEXT("TerMeshBlend", "BakeAllTip", "로드된 모든 활성 ATerMeshBlendVolume 영역을 함께 배정합니다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&BakeAllLoadedVolumes)));
		VolumeSection.AddMenuEntry(
			TEXT("ClearAll"),
			NSLOCTEXT("TerMeshBlend", "ClearAll", "Clear All Loaded MeshBlend Stencils"),
			NSLOCTEXT("TerMeshBlend", "ClearAllTip", "로드된 모든 액터의 MeshBlend Stencil을 초기화합니다(예약 대역 보존)."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&ClearAllLoadedStencils)));

		FToolMenuSection& ActorSection = Menu->AddSection(TEXT("SelectedActors"), NSLOCTEXT("TerMeshBlend", "ActorSec", "Selected Actors"));
		ActorSection.AddMenuEntry(
			TEXT("SizeSmall"),
			NSLOCTEXT("TerMeshBlend", "SizeSmall", "Set Small (6 cm)"),
			NSLOCTEXT("TerMeshBlend", "SizeSmallTip", "선택 액터에 TerBlend_Small 태그를 설정합니다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&SetSelectedSize, ETerMeshBlendSize::Small)));
		ActorSection.AddMenuEntry(
			TEXT("SizeMedium"),
			NSLOCTEXT("TerMeshBlend", "SizeMedium", "Set Medium (14 cm)"),
			NSLOCTEXT("TerMeshBlend", "SizeMediumTip", "선택 액터에 TerBlend_Medium 태그를 설정합니다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&SetSelectedSize, ETerMeshBlendSize::Medium)));
		ActorSection.AddMenuEntry(
			TEXT("SizeLarge"),
			NSLOCTEXT("TerMeshBlend", "SizeLarge", "Set Large (24 cm)"),
			NSLOCTEXT("TerMeshBlend", "SizeLargeTip", "선택 액터에 TerBlend_Large 태그를 설정합니다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&SetSelectedSize, ETerMeshBlendSize::Large)));
		ActorSection.AddMenuEntry(
			TEXT("SizeXLarge"),
			NSLOCTEXT("TerMeshBlend", "SizeXLarge", "Set Extra Large (36 cm)"),
			NSLOCTEXT("TerMeshBlend", "SizeXLargeTip", "선택 액터에 TerBlend_ExtraLarge 태그를 설정합니다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&SetSelectedSize, ETerMeshBlendSize::ExtraLarge)));
		ActorSection.AddMenuEntry(
			TEXT("ExcludeActors"),
			NSLOCTEXT("TerMeshBlend", "ExcludeActors", "Exclude from MeshBlend"),
			NSLOCTEXT("TerMeshBlend", "ExcludeActorsTip", "선택 액터에 TerBlend_Exclude 태그를 설정합니다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&ExcludeSelected)));
		ActorSection.AddMenuEntry(
			TEXT("ClearTags"),
			NSLOCTEXT("TerMeshBlend", "ClearTags", "Clear Blend Tags"),
			NSLOCTEXT("TerMeshBlend", "ClearTagsTip", "선택 액터의 TerBlend_* 태그를 모두 제거합니다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&ClearSelectedTags)));

		FToolMenuSection& DebugSection = Menu->AddSection(TEXT("DebugView"), NSLOCTEXT("TerMeshBlend", "DebugSec", "Rendering & Debug View"));
		DebugSection.AddMenuEntry(
			TEXT("TogglePass"),
			NSLOCTEXT("TerMeshBlend", "TogglePass", "Enable MeshBlend Pass"),
			NSLOCTEXT("TerMeshBlend", "TogglePassTip", "r.TerBlend.Enable 패스 활성/비활성 전환"),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([]()
				{
					const int32 Current = GetCVarInt(TEXT("r.TerBlend.Enable"), 1);
					SetCVarInt(TEXT("r.TerBlend.Enable"), Current == 0 ? 1 : 0);
				}),
				FCanExecuteAction(),
				FIsActionChecked::CreateLambda([]()
				{
					return GetCVarInt(TEXT("r.TerBlend.Enable"), 1) != 0;
				})),
			EUserInterfaceActionType::ToggleButton);

		auto AddDebugRadio = [&DebugSection](const TCHAR* Id, const FText& Label, int32 ModeValue)
		{
			DebugSection.AddMenuEntry(
				Id,
				Label,
				FText::Format(NSLOCTEXT("TerMeshBlend", "DebugModeTip", "r.TerBlend.DebugView = {0}"), FText::AsNumber(ModeValue)),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([ModeValue]()
					{
						SetCVarInt(TEXT("r.TerBlend.DebugView"), ModeValue);
					}),
					FCanExecuteAction(),
					FIsActionChecked::CreateLambda([ModeValue]()
					{
						return GetCVarInt(TEXT("r.TerBlend.DebugView"), 0) == ModeValue;
					})),
				EUserInterfaceActionType::RadioButton);
		};

		AddDebugRadio(TEXT("DebugOff"), NSLOCTEXT("TerMeshBlend", "DebugOff", "Debug: Off (0)"), 0);
		AddDebugRadio(TEXT("DebugIds"), NSLOCTEXT("TerMeshBlend", "DebugIds", "Debug: Mesh IDs (1)"), 1);
		AddDebugRadio(TEXT("DebugSizes"), NSLOCTEXT("TerMeshBlend", "DebugSizes", "Debug: Blend Width Tiers (2)"), 2);
		AddDebugRadio(TEXT("DebugWeight"), NSLOCTEXT("TerMeshBlend", "DebugWeight", "Debug: Weight Heatmap (3)"), 3);
		AddDebugRadio(TEXT("DebugVolume"), NSLOCTEXT("TerMeshBlend", "DebugVolume", "Debug: Volume Mask (4)"), 4);
	}
}

void FTerMeshBlendEditorMenu::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(TerMeshBlendMenuPrivate::OwnerName);

	if (UToolMenu* ToolsMenu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools")))
	{
		FToolMenuSection& Section = ToolsMenu->FindOrAddSection(TEXT("Ter"));
		Section.AddSubMenu(
			TEXT("TerMeshBlendSubMenu"),
			NSLOCTEXT("TerMeshBlend", "ToolsSubMenu", "MeshBlend"),
			NSLOCTEXT("TerMeshBlend", "ToolsSubMenuTip", "MeshBlend 볼륨 베이크, 폭 설정 및 디버그 뷰"),
			FNewToolMenuDelegate::CreateStatic(&TerMeshBlendMenuPrivate::PopulateMenu));
	}

	if (UToolMenu* PlayToolBar = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.LevelEditorToolBar.PlayToolBar")))
	{
		FToolMenuSection& Section = PlayToolBar->FindOrAddSection(TEXT("Play"));
		FToolMenuEntry ComboEntry = FToolMenuEntry::InitComboButton(
			TEXT("TerMeshBlendToolbar"),
			FUIAction(),
			FNewToolMenuDelegate::CreateStatic(&TerMeshBlendMenuPrivate::PopulateMenu),
			NSLOCTEXT("TerMeshBlend", "ToolbarLabel", "MeshBlend"),
			NSLOCTEXT("TerMeshBlend", "ToolbarTip", "MeshBlend 볼륨 베이크, 선택 액터 블렌드 폭 및 디버그 뷰"),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("LevelEditor.ViewOptions")));
		ComboEntry.StyleNameOverride = TEXT("CalloutToolbar");
		Section.AddEntry(ComboEntry);
	}
}

void FTerMeshBlendEditorMenu::UnregisterMenus()
{
	if (UToolMenus* ToolMenus = UToolMenus::TryGet())
	{
		ToolMenus->UnregisterOwnerByName(TerMeshBlendMenuPrivate::OwnerName);
	}
}
