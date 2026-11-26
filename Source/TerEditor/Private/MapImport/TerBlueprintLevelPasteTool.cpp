// Copyright Epic Games, Inc. All Rights Reserved.
#include "MapImport/TerBlueprintLevelPasteTool.h"

#include "BlueprintEditor.h"
#include "BlueprintEditorContext.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/Selection.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Framework/Notifications/NotificationManager.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/Kismet2NameValidators.h"
#include "Map/TerShantyHouse.h"
#include "Materials/MaterialInterface.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "SubobjectData.h"
#include "SubobjectDataSubsystem.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenu.h"
#include "ToolMenuEntry.h"
#include "ToolMenuSection.h"
#include "ToolMenus.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "TerBlueprintLevelPasteTool"

namespace TerLevelPasteImpl
{
	static const FName ShantyPieceTag(TEXT("ShantyPiece"));
	static const FName ShantyGroupTag(TEXT("ShantyPieceGroup"));
	static const FName ShantyBoundsTag(TEXT("ShantyBounds"));

	static void ShowToast(const FText& Message, SNotificationItem::ECompletionState State)
	{
		if (!FSlateNotificationManager::Get().AreNotificationsAllowed())
		{
			return;
		}
		FNotificationInfo Info(Message);
		Info.ExpireDuration = 4.0f;
		Info.bUseLargeFont = false;
		if (TSharedPtr<SNotificationItem> Notification = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Notification->SetCompletionState(State);
		}
	}

	static FString ExtractQuotedValue(const FString& Raw)
	{
		FString Trimmed = Raw.TrimStartAndEnd();
		if (Trimmed.Equals(TEXT("None"), ESearchCase::IgnoreCase) || Trimmed.IsEmpty())
		{
			return FString();
		}

		// Handle e.g. "/Script/Engine.StaticMesh'/Game/Foo.Foo'" or StaticMesh'"/Game/Foo.Foo"'
		int32 SingleQuoteStart = INDEX_NONE;
		int32 SingleQuoteEnd = INDEX_NONE;
		if (Trimmed.FindChar(TEXT('\''), SingleQuoteStart))
		{
			SingleQuoteEnd = Trimmed.Find(TEXT("'"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
			if (SingleQuoteEnd > SingleQuoteStart)
			{
				FString Inner = Trimmed.Mid(SingleQuoteStart + 1, SingleQuoteEnd - SingleQuoteStart - 1);
				Inner.TrimCharInline(TEXT('"'), nullptr);
				return Inner;
			}
		}

		if (Trimmed.StartsWith(TEXT("\"")) && Trimmed.EndsWith(TEXT("\"")) && Trimmed.Len() >= 2)
		{
			return Trimmed.Mid(1, Trimmed.Len() - 2);
		}
		return Trimmed;
	}

	static bool ParseVectorComponents(const FString& Value, FVector& InOutVec)
	{
		bool bAny = false;
		bAny |= FParse::Value(*Value, TEXT("X="), InOutVec.X);
		bAny |= FParse::Value(*Value, TEXT("Y="), InOutVec.Y);
		bAny |= FParse::Value(*Value, TEXT("Z="), InOutVec.Z);
		return bAny;
	}

	static bool ParseRotatorComponents(const FString& Value, FRotator& InOutRot)
	{
		bool bAny = false;
		bAny |= FParse::Value(*Value, TEXT("Pitch="), InOutRot.Pitch);
		bAny |= FParse::Value(*Value, TEXT("Yaw="), InOutRot.Yaw);
		bAny |= FParse::Value(*Value, TEXT("Roll="), InOutRot.Roll);
		if (!bAny)
		{
			bAny |= FParse::Value(*Value, TEXT("P="), InOutRot.Pitch);
			bAny |= FParse::Value(*Value, TEXT("Y="), InOutRot.Yaw);
			bAny |= FParse::Value(*Value, TEXT("R="), InOutRot.Roll);
		}
		return bAny;
	}

	static FString ParseHeaderToken(const FString& Line, const TCHAR* Key)
	{
		FString Out;
		if (FParse::Value(*Line, Key, Out))
		{
			return Out;
		}
		return FString();
	}

	static FName ClassifyShantyGroup(const FString& MeshName, float RelZ, float BoxHeight)
	{
		const FString Lower = MeshName.ToLower();
		if (Lower.StartsWith(TEXT("sm_b")) || Lower.Contains(TEXT("wall")) || Lower.Contains(TEXT("door"))
			|| Lower.Contains(TEXT("window")) || Lower.Contains(TEXT("frame")))
		{
			return FName(TEXT("Walls"));
		}
		if (Lower.Contains(TEXT("roof")) || Lower.Contains(TEXT("antenn"))
			|| (Lower.Contains(TEXT("waterbarrel")) && RelZ >= BoxHeight * 0.5f)
			|| (Lower.Contains(TEXT("metal")) && RelZ >= BoxHeight * 0.75f))
		{
			return FName(TEXT("Roof"));
		}
		if (Lower.Contains(TEXT("floor")))
		{
			return FName(TEXT("Floor"));
		}
		return FName(TEXT("Other"));
	}

	static FString SanitizeVarName(const FString& Raw)
	{
		FString Clean;
		Clean.Reserve(Raw.Len());
		for (TCHAR Ch : Raw)
		{
			Clean.AppendChar((FChar::IsAlnum(Ch) || Ch == TEXT('_')) ? Ch : TEXT('_'));
		}
		if (Clean.IsEmpty() || FChar::IsDigit(Clean[0]))
		{
			Clean = TEXT("SM_") + Clean;
		}
		return Clean;
	}

	static FString MakeUniqueComponentName(const FString& BaseName, TSet<FName>& UsedNames)
	{
		const FString Sanitized = SanitizeVarName(BaseName);
		FString Candidate = Sanitized;
		int32 Suffix = 1;
		while (UsedNames.Contains(FName(*Candidate)))
		{
			Candidate = FString::Printf(TEXT("%s_%d"), *Sanitized, Suffix++);
		}
		UsedNames.Add(FName(*Candidate));
		return Candidate;
	}

	static USCS_Node* FindSCSNodeForTemplate(USimpleConstructionScript* SCS, FName VariableName, const UActorComponent* ComponentTemplate)
	{
		if (!SCS || !ComponentTemplate)
		{
			return nullptr;
		}
		if (USCS_Node* ByName = SCS->FindSCSNode(VariableName))
		{
			if (ByName->ComponentTemplate == ComponentTemplate)
			{
				return ByName;
			}
		}
		for (USCS_Node* Node : SCS->GetAllNodes())
		{
			if (Node && Node->ComponentTemplate == ComponentTemplate)
			{
				return Node;
			}
		}
		return nullptr;
	}

	static void FillLevelPasteSubmenu(UToolMenu* Menu)
	{
		const UBlueprintEditorToolMenuContext* Context = Menu ? Menu->FindContext<UBlueprintEditorToolMenuContext>() : nullptr;
		TWeakObjectPtr<UBlueprint> WeakBP = Context ? Context->GetBlueprintObj() : nullptr;

		FToolMenuSection& Section = Menu->AddSection(TEXT("TerLevelPasteActions"), LOCTEXT("LevelPasteActionsHeading", "Level Mesh Import (Append)"));

		Section.AddMenuEntry(
			TEXT("PasteLevelActorsClipboard"),
			LOCTEXT("PasteClipboardLabel", "Paste Level Actors (Clipboard)"),
			LOCTEXT("PasteClipboardTooltip", "레벨에서 Ctrl+C로 복사한 StaticMeshActor들의 메시·트랜스폼·머티리얼을 원점 정규화 후 추가합니다."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("GenericCommands.Paste")),
			FUIAction(FExecuteAction::CreateLambda([WeakBP]()
			{
				FTerBlueprintLevelPasteTool::ExecutePasteFromClipboard(WeakBP.Get());
			}))
		);

		Section.AddMenuEntry(
			TEXT("ImportSelectedLevelActors"),
			LOCTEXT("ImportSelectedLabel", "Import Selected Level Actors"),
			LOCTEXT("ImportSelectedTooltip", "현재 레벨 뷰포트에서 선택된 StaticMeshActor들을 이 블루프린트에 원점 정규화 후 추가합니다."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("LevelEditor.Tabs.Details")),
			FUIAction(FExecuteAction::CreateLambda([WeakBP]()
			{
				FTerBlueprintLevelPasteTool::ExecuteImportFromLevelSelection(WeakBP.Get());
			}))
		);
	}
}

void FTerBlueprintLevelPasteTool::RegisterMenus()
{
	UToolMenus* ToolMenus = UToolMenus::Get();
	if (!ToolMenus)
	{
		return;
	}

	UToolMenu* Toolbar = ToolMenus->ExtendMenu(TEXT("AssetEditor.BlueprintEditor.ToolBar"));
	if (!Toolbar)
	{
		return;
	}

	FToolMenuSection& Section = Toolbar->FindOrAddSection(TEXT("TerLevelPaste"));
	Section.InsertPosition = FToolMenuInsert(TEXT("Asset"), EToolMenuInsertType::After);
	Section.AddDynamicEntry(TEXT("TerLevelPasteEntry"), FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
	{
		const UBlueprintEditorToolMenuContext* Context = InSection.FindContext<UBlueprintEditorToolMenuContext>();
		UBlueprint* Blueprint = Context ? Context->GetBlueprintObj() : nullptr;
		if (!Blueprint || !Blueprint->ParentClass || !Blueprint->ParentClass->IsChildOf(AActor::StaticClass()))
		{
			return;
		}

		FToolMenuEntry Entry = FToolMenuEntry::InitComboButton(
			TEXT("TerLevelPasteCombo"),
			FUIAction(),
			FNewToolMenuDelegate::CreateStatic(&TerLevelPasteImpl::FillLevelPasteSubmenu),
			LOCTEXT("LevelPasteButton", "Level Paste"),
			LOCTEXT("LevelPasteTooltip", "레벨에서 복사하거나 선택한 StaticMeshActor들을 블루프린트에 추가(Append)합니다."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("GenericCommands.Paste"))
		);
		Entry.StyleNameOverride = TEXT("CalloutToolbar");
		InSection.AddEntry(Entry);
	}));
}

bool FTerBlueprintLevelPasteTool::ParseLevelClipboardT3D(const FString& ClipboardText, TArray<FTerImportedMeshPiece>& OutPieces)
{
	OutPieces.Reset();
	if (ClipboardText.IsEmpty())
	{
		return false;
	}

	struct FParsedObj
	{
		FString Name;
		FString ClassName;
		FSoftObjectPath MeshPath;
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		FVector Scale = FVector::OneVector;
		TMap<int32, FSoftObjectPath> Overrides;
	};

	struct FParsedActor
	{
		FString ActorLabel;
		FString ActorName;
		TArray<FParsedObj> Objects;
		TMap<FString, int32> ObjIndexByName;

		FParsedObj& FindOrAddObj(const FString& ObjName)
		{
			if (const int32* Found = ObjIndexByName.Find(ObjName))
			{
				return Objects[*Found];
			}
			const int32 NewIdx = Objects.AddDefaulted();
			Objects[NewIdx].Name = ObjName;
			ObjIndexByName.Add(ObjName, NewIdx);
			return Objects[NewIdx];
		}
	};

	TArray<FString> Lines;
	ClipboardText.ParseIntoArrayLines(Lines, false);

	bool bInActor = false;
	int32 ObjectDepth = 0;
	TArray<FString> ObjectNameStack;
	FParsedActor CurrentActor;
	TArray<FParsedObj> StandaloneObjects;

	auto FlushActor = [&]()
	{
		const FString Label = !CurrentActor.ActorLabel.IsEmpty() ? CurrentActor.ActorLabel : CurrentActor.ActorName;
		for (const FParsedObj& Obj : CurrentActor.Objects)
		{
			const bool bIsStaticMeshClass = Obj.ClassName.IsEmpty() || Obj.ClassName.Contains(TEXT("StaticMeshComponent"));
			if (bIsStaticMeshClass && Obj.MeshPath.IsValid())
			{
				FTerImportedMeshPiece& Piece = OutPieces.AddDefaulted_GetRef();
				Piece.Label = !Label.IsEmpty() ? Label : Obj.Name;
				Piece.MeshPath = Obj.MeshPath;
				Piece.WorldTransform = FTransform(Obj.Rotation, Obj.Location, Obj.Scale);

				int32 MaxSlot = -1;
				for (const TPair<int32, FSoftObjectPath>& Pair : Obj.Overrides)
				{
					MaxSlot = FMath::Max(MaxSlot, Pair.Key);
				}
				if (MaxSlot >= 0)
				{
					Piece.OverrideMaterials.SetNum(MaxSlot + 1);
					for (const TPair<int32, FSoftObjectPath>& Pair : Obj.Overrides)
					{
						Piece.OverrideMaterials[Pair.Key] = Pair.Value;
					}
				}
			}
		}
		CurrentActor = FParsedActor();
	};

	for (const FString& RawLine : Lines)
	{
		const FString Line = RawLine.TrimStartAndEnd();
		if (Line.StartsWith(TEXT("Begin Actor"), ESearchCase::IgnoreCase))
		{
			bInActor = true;
			ObjectDepth = 0;
			ObjectNameStack.Reset();
			CurrentActor = FParsedActor();
			CurrentActor.ActorName = TerLevelPasteImpl::ParseHeaderToken(Line, TEXT("Name="));
			continue;
		}
		if (Line.StartsWith(TEXT("End Actor"), ESearchCase::IgnoreCase))
		{
			if (bInActor)
			{
				FlushActor();
			}
			bInActor = false;
			ObjectDepth = 0;
			ObjectNameStack.Reset();
			continue;
		}
		if (Line.StartsWith(TEXT("Begin Object"), ESearchCase::IgnoreCase))
		{
			++ObjectDepth;
			FString ObjName = TerLevelPasteImpl::ParseHeaderToken(Line, TEXT("Name="));
			const FString ObjClass = TerLevelPasteImpl::ParseHeaderToken(Line, TEXT("Class="));
			if (ObjName.IsEmpty())
			{
				ObjName = FString::Printf(TEXT("Obj_%d"), ObjectDepth);
			}
			ObjectNameStack.Push(ObjName);

			if (ObjectDepth == 1)
			{
				FParsedObj& Obj = bInActor ? CurrentActor.FindOrAddObj(ObjName) : StandaloneObjects.AddDefaulted_GetRef();
				Obj.Name = ObjName;
				if (!ObjClass.IsEmpty())
				{
					Obj.ClassName = ObjClass;
				}
			}
			continue;
		}
		if (Line.StartsWith(TEXT("End Object"), ESearchCase::IgnoreCase))
		{
			if (ObjectDepth > 0)
			{
				--ObjectDepth;
				if (ObjectNameStack.Num() > 0)
				{
					ObjectNameStack.Pop();
				}
			}
			continue;
		}

		if (bInActor && ObjectDepth == 0)
		{
			if (Line.StartsWith(TEXT("ActorLabel="), ESearchCase::IgnoreCase))
			{
				CurrentActor.ActorLabel = TerLevelPasteImpl::ExtractQuotedValue(Line.Mid(11));
			}
			continue;
		}

		if (ObjectDepth != 1 || ObjectNameStack.Num() == 0)
		{
			continue;
		}

		FParsedObj& ActiveObj = bInActor
			? CurrentActor.FindOrAddObj(ObjectNameStack.Last())
			: StandaloneObjects.Last();

		int32 EqIdx = INDEX_NONE;
		if (!Line.FindChar(TEXT('='), EqIdx) || EqIdx <= 0)
		{
			continue;
		}
		const FString Key = Line.Left(EqIdx).TrimStartAndEnd();
		const FString Val = Line.Mid(EqIdx + 1).TrimStartAndEnd();

		if (Key.Equals(TEXT("StaticMesh"), ESearchCase::IgnoreCase))
		{
			const FString AssetStr = TerLevelPasteImpl::ExtractQuotedValue(Val);
			if (!AssetStr.IsEmpty())
			{
				ActiveObj.MeshPath = FSoftObjectPath(AssetStr);
			}
		}
		else if (Key.StartsWith(TEXT("OverrideMaterials("), ESearchCase::IgnoreCase) && Key.EndsWith(TEXT(")")))
		{
			const FString IndexStr = Key.Mid(18, Key.Len() - 19);
			if (IndexStr.IsNumeric())
			{
				const int32 SlotIdx = FCString::Atoi(*IndexStr);
				if (SlotIdx >= 0)
				{
					const FString MatStr = TerLevelPasteImpl::ExtractQuotedValue(Val);
					ActiveObj.Overrides.Add(SlotIdx, MatStr.IsEmpty() ? FSoftObjectPath() : FSoftObjectPath(MatStr));
				}
			}
		}
		else if (Key.Equals(TEXT("RelativeLocation"), ESearchCase::IgnoreCase))
		{
			TerLevelPasteImpl::ParseVectorComponents(Val, ActiveObj.Location);
		}
		else if (Key.Equals(TEXT("RelativeRotation"), ESearchCase::IgnoreCase))
		{
			TerLevelPasteImpl::ParseRotatorComponents(Val, ActiveObj.Rotation);
		}
		else if (Key.Equals(TEXT("RelativeScale3D"), ESearchCase::IgnoreCase))
		{
			TerLevelPasteImpl::ParseVectorComponents(Val, ActiveObj.Scale);
		}
	}

	if (bInActor)
	{
		FlushActor();
	}

	for (const FParsedObj& Obj : StandaloneObjects)
	{
		if (Obj.MeshPath.IsValid() && (Obj.ClassName.IsEmpty() || Obj.ClassName.Contains(TEXT("StaticMeshComponent"))))
		{
			FTerImportedMeshPiece& Piece = OutPieces.AddDefaulted_GetRef();
			Piece.Label = Obj.Name;
			Piece.MeshPath = Obj.MeshPath;
			Piece.WorldTransform = FTransform(Obj.Rotation, Obj.Location, Obj.Scale);

			int32 MaxSlot = -1;
			for (const TPair<int32, FSoftObjectPath>& Pair : Obj.Overrides)
			{
				MaxSlot = FMath::Max(MaxSlot, Pair.Key);
			}
			if (MaxSlot >= 0)
			{
				Piece.OverrideMaterials.SetNum(MaxSlot + 1);
				for (const TPair<int32, FSoftObjectPath>& Pair : Obj.Overrides)
				{
					Piece.OverrideMaterials[Pair.Key] = Pair.Value;
				}
			}
		}
	}

	return OutPieces.Num() > 0;
}

bool FTerBlueprintLevelPasteTool::GatherSelectedLevelMeshes(TArray<FTerImportedMeshPiece>& OutPieces)
{
	OutPieces.Reset();
	if (!GEditor)
	{
		return false;
	}

	USelection* SelectedActors = GEditor->GetSelectedActors();
	if (!SelectedActors)
	{
		return false;
	}

	for (FSelectionIterator It(*SelectedActors); It; ++It)
	{
		AActor* Actor = Cast<AActor>(*It);
		if (!Actor)
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> MeshComponents;
		Actor->GetComponents<UStaticMeshComponent>(MeshComponents);
		for (UStaticMeshComponent* SMC : MeshComponents)
		{
			if (!SMC)
			{
				continue;
			}
			UStaticMesh* Mesh = SMC->GetStaticMesh();
			if (!Mesh)
			{
				continue;
			}
			FTerImportedMeshPiece& Piece = OutPieces.AddDefaulted_GetRef();
			Piece.Label = Actor->GetActorLabel();
			Piece.MeshPath = FSoftObjectPath(Mesh);
			Piece.WorldTransform = SMC->GetComponentTransform();
			Piece.OverrideMaterials.Reserve(SMC->OverrideMaterials.Num());
			for (const TObjectPtr<UMaterialInterface>& Mat : SMC->OverrideMaterials)
			{
				Piece.OverrideMaterials.Add(Mat ? FSoftObjectPath(Mat.Get()) : FSoftObjectPath());
			}
		}
	}

	return OutPieces.Num() > 0;
}

int32 FTerBlueprintLevelPasteTool::AppendPiecesToBlueprint(UBlueprint* Blueprint, const TArray<FTerImportedMeshPiece>& Pieces, bool bNormalizeToOrigin)
{
	if (!Blueprint || Pieces.Num() == 0)
	{
		return 0;
	}

	USubobjectDataSubsystem* SubobjectSubsystem = USubobjectDataSubsystem::Get();
	if (!SubobjectSubsystem)
	{
		return 0;
	}

	// Load static meshes up front and compute world bounding box for origin normalization.
	struct FLoadedPiece
	{
		const FTerImportedMeshPiece* Source = nullptr;
		UStaticMesh* Mesh = nullptr;
		FBox WorldBox = FBox(ForceInit);
	};
	TArray<FLoadedPiece> Loaded;
	Loaded.Reserve(Pieces.Num());
	FBox CombinedWorldBox(ForceInit);

	for (const FTerImportedMeshPiece& Piece : Pieces)
	{
		UStaticMesh* Mesh = Cast<UStaticMesh>(Piece.MeshPath.TryLoad());
		if (!Mesh)
		{
			continue;
		}
		const FBox Box = Mesh->GetBoundingBox().TransformBy(Piece.WorldTransform);
		if (Box.IsValid)
		{
			CombinedWorldBox += Box;
		}
		Loaded.Add({ &Piece, Mesh, Box });
	}
	if (Loaded.Num() == 0)
	{
		return 0;
	}

	const FVector Anchor = (bNormalizeToOrigin && CombinedWorldBox.IsValid)
		? FVector(CombinedWorldBox.GetCenter().X, CombinedWorldBox.GetCenter().Y, CombinedWorldBox.Min.Z)
		: FVector::ZeroVector;
	const float CombinedHeight = CombinedWorldBox.IsValid ? CombinedWorldBox.GetSize().Z : 300.0f;

	const FScopedTransaction Transaction(LOCTEXT("AppendLevelMeshesToBP", "Paste Level Static Meshes to Blueprint"));
	Blueprint->Modify();

	TArray<FSubobjectDataHandle> Handles;
	SubobjectSubsystem->K2_GatherSubobjectDataForBlueprint(Blueprint, Handles);

	const bool bIsShantyHouse = Blueprint->ParentClass && Blueprint->ParentClass->IsChildOf(ATerShantyHouse::StaticClass());
	FSubobjectDataHandle RootHandle;
	TMap<FName, FSubobjectDataHandle> GroupHandles;
	UBoxComponent* HouseBounds = nullptr;
	TSet<FName> UsedNames;

	for (const FSubobjectDataHandle& Handle : Handles)
	{
		FSubobjectData Data;
		if (!SubobjectSubsystem->K2_FindSubobjectDataFromHandle(Handle, Data))
		{
			continue;
		}
		const FName VarName = Data.GetVariableName();
		if (VarName != NAME_None)
		{
			UsedNames.Add(VarName);
		}
		if (Data.IsRootComponent())
		{
			RootHandle = Handle;
		}
		if (const UActorComponent* Comp = Data.GetObjectForBlueprint<UActorComponent>(Blueprint))
		{
			if (Comp->ComponentHasTag(TerLevelPasteImpl::ShantyGroupTag) && !GroupHandles.Contains(VarName))
			{
				GroupHandles.Add(VarName, Handle);
			}
			if (bIsShantyHouse && !HouseBounds && Comp->ComponentHasTag(TerLevelPasteImpl::ShantyBoundsTag))
			{
				HouseBounds = const_cast<UBoxComponent*>(Cast<UBoxComponent>(Comp));
			}
		}
	}

	if (!RootHandle.IsValid() && Handles.Num() > 0)
	{
		RootHandle = Handles[0];
	}

	int32 AddedCount = 0;
	for (const FLoadedPiece& Entry : Loaded)
	{
		const FTerImportedMeshPiece& Piece = *Entry.Source;
		const float RelZ = Piece.WorldTransform.GetLocation().Z - Anchor.Z;
		FSubobjectDataHandle ParentHandle = RootHandle;
		if (bIsShantyHouse && GroupHandles.Num() > 0)
		{
			const FName TargetGroup = TerLevelPasteImpl::ClassifyShantyGroup(Entry.Mesh->GetName(), RelZ, CombinedHeight);
			if (const FSubobjectDataHandle* FoundGroup = GroupHandles.Find(TargetGroup))
			{
				ParentHandle = *FoundGroup;
			}
			else if (const FSubobjectDataHandle* FallbackGroup = GroupHandles.Find(FName(TEXT("Other"))))
			{
				ParentHandle = *FallbackGroup;
			}
		}

		FAddNewSubobjectParams Params;
		Params.ParentHandle = ParentHandle;
		Params.NewClass = UStaticMeshComponent::StaticClass();
		Params.BlueprintContext = Blueprint;
		Params.bConformTransformToParent = false;
		Params.bSkipMarkBlueprintModified = true;

		FText FailReason;
		const FSubobjectDataHandle NewHandle = SubobjectSubsystem->AddNewSubobject(Params, FailReason);
		if (!NewHandle.IsValid())
		{
			continue;
		}

		FSubobjectData NewData;
		if (!SubobjectSubsystem->K2_FindSubobjectDataFromHandle(NewHandle, NewData))
		{
			continue;
		}
		UStaticMeshComponent* NewComp = const_cast<UStaticMeshComponent*>(NewData.GetObjectForBlueprint<UStaticMeshComponent>(Blueprint));
		if (!NewComp)
		{
			continue;
		}

		// Configure the component template BEFORE renaming/notifying the Blueprint so the preview
		// actor is never constructed from an empty (StaticMesh=None, origin) template.
		NewComp->Modify();
		NewComp->SetStaticMesh(Entry.Mesh);

		FTransform LocalTr = Piece.WorldTransform;
		LocalTr.AddToTranslation(-Anchor);
		NewComp->SetRelativeLocation(LocalTr.GetLocation());
		NewComp->SetRelativeRotation(LocalTr.GetRotation().Rotator());
		NewComp->SetRelativeScale3D(LocalTr.GetScale3D());
		NewComp->SetMobility(EComponentMobility::Static);

		for (int32 SlotIdx = 0; SlotIdx < Piece.OverrideMaterials.Num(); ++SlotIdx)
		{
			if (!Piece.OverrideMaterials[SlotIdx].IsValid())
			{
				continue;
			}
			if (UMaterialInterface* Mat = Cast<UMaterialInterface>(Piece.OverrideMaterials[SlotIdx].TryLoad()))
			{
				NewComp->SetMaterial(SlotIdx, Mat);
			}
		}

		if (bIsShantyHouse)
		{
			NewComp->ComponentTags.AddUnique(TerLevelPasteImpl::ShantyPieceTag);
		}

		// Rename the SCS node directly instead of SubobjectSubsystem->RenameSubobject(), which
		// triggers MarkBlueprintAsStructurallyModified() on every loop iteration.
		const FString BaseName = !Piece.Label.IsEmpty() ? Piece.Label : Entry.Mesh->GetName();
		const FString UniqueName = TerLevelPasteImpl::MakeUniqueComponentName(BaseName, UsedNames);
		const FName ValidatedName = FKismetNameValidator(Blueprint).IsValid(UniqueName) == EValidatorResult::Ok
			? FName(*UniqueName)
			: FBlueprintEditorUtils::FindUniqueKismetName(Blueprint, UniqueName);
		UsedNames.Add(ValidatedName);

		if (USCS_Node* NewSCSNode = TerLevelPasteImpl::FindSCSNodeForTemplate(Blueprint->SimpleConstructionScript, NewData.GetVariableName(), NewComp))
		{
			NewSCSNode->Modify();
			FBlueprintEditorUtils::ValidateBlueprintChildVariables(Blueprint, ValidatedName);
			NewSCSNode->SetVariableName(ValidatedName, /*bRenameTemplate=*/true);
			NewSCSNode->NameWasModified();
		}
		else
		{
			SubobjectSubsystem->RenameSubobject(NewHandle, FText::FromName(ValidatedName));
		}

		++AddedCount;
	}

	if (bIsShantyHouse && HouseBounds && AddedCount > 0)
	{
		TArray<FSubobjectDataHandle> UpdatedHandles;
		SubobjectSubsystem->K2_GatherSubobjectDataForBlueprint(Blueprint, UpdatedHandles);
		FBox UnionBox(ForceInit);
		TSet<const UObject*> VisitedTemplates;

		for (const FSubobjectDataHandle& Handle : UpdatedHandles)
		{
			FSubobjectData Data;
			if (!SubobjectSubsystem->K2_FindSubobjectDataFromHandle(Handle, Data))
			{
				continue;
			}
			const UStaticMeshComponent* SMC = Data.GetObjectForBlueprint<UStaticMeshComponent>(Blueprint);
			if (!SMC || VisitedTemplates.Contains(SMC) || !SMC->ComponentHasTag(TerLevelPasteImpl::ShantyPieceTag))
			{
				continue;
			}
			VisitedTemplates.Add(SMC);

			UStaticMesh* Mesh = SMC->GetStaticMesh();
			if (!Mesh)
			{
				continue;
			}
			FTransform RelTr = SMC->GetRelativeTransform();
			FSubobjectData ParentData;
			if (Data.HasParent() && SubobjectSubsystem->K2_FindSubobjectDataFromHandle(Data.GetParentHandle(), ParentData))
			{
				if (const USceneComponent* ParentComp = ParentData.GetObjectForBlueprint<USceneComponent>(Blueprint))
				{
					if (ParentComp->ComponentHasTag(TerLevelPasteImpl::ShantyGroupTag))
					{
						RelTr *= ParentComp->GetRelativeTransform();
					}
				}
			}
			UnionBox += Mesh->GetBoundingBox().TransformBy(RelTr);
		}

		if (UnionBox.IsValid)
		{
			if (UnionBox.Max.Z > 0.0)
			{
				UnionBox.Min.Z = 0.0;
			}
			HouseBounds->Modify();
			HouseBounds->SetRelativeLocation(UnionBox.GetCenter());
			HouseBounds->SetBoxExtent(UnionBox.GetExtent(), false);
		}
	}

	if (AddedCount > 0)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);

		if (GEditor)
		{
			if (UAssetEditorSubsystem* AssetEditorSubsystem = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>())
			{
				if (IAssetEditorInstance* EditorInst = AssetEditorSubsystem->FindEditorForAsset(Blueprint, /*bFocusIfOpen=*/false))
				{
					if (EditorInst->GetEditorName() == FName(TEXT("BlueprintEditor")))
					{
						static_cast<FBlueprintEditor*>(EditorInst)->UpdatePreviewActor(Blueprint, /*bInForceFullUpdate=*/true);
					}
				}
			}
		}
	}

	return AddedCount;
}

void FTerBlueprintLevelPasteTool::ExecutePasteFromClipboard(UBlueprint* Blueprint)
{
	if (!Blueprint)
	{
		return;
	}

	FString ClipboardText;
	FPlatformApplicationMisc::ClipboardPaste(ClipboardText);

	TArray<FTerImportedMeshPiece> Pieces;
	if (!ParseLevelClipboardT3D(ClipboardText, Pieces))
	{
		TerLevelPasteImpl::ShowToast(
			LOCTEXT("NoLevelActorsClipboard", "클립보드에서 StaticMesh 정보를 가진 레벨 액터를 찾지 못했습니다. 레벨에서 액터를 복사(Ctrl+C)한 뒤 다시 실행하세요."),
			SNotificationItem::CS_Fail);
		return;
	}

	const int32 Added = AppendPiecesToBlueprint(Blueprint, Pieces, true);
	if (Added > 0)
	{
		TerLevelPasteImpl::ShowToast(
			FText::Format(LOCTEXT("PasteSuccessToast", "클립보드에서 {0}개의 StaticMesh 컴포넌트를 추가했습니다."), FText::AsNumber(Added)),
			SNotificationItem::CS_Success);
	}
	else
	{
		TerLevelPasteImpl::ShowToast(
			LOCTEXT("PasteFailedToast", "유효한 StaticMesh 에셋을 로드하지 못해 컴포넌트를 추가하지 못했습니다."),
			SNotificationItem::CS_Fail);
	}
}

void FTerBlueprintLevelPasteTool::ExecuteImportFromLevelSelection(UBlueprint* Blueprint)
{
	if (!Blueprint)
	{
		return;
	}

	TArray<FTerImportedMeshPiece> Pieces;
	if (!GatherSelectedLevelMeshes(Pieces))
	{
		TerLevelPasteImpl::ShowToast(
			LOCTEXT("NoLevelActorsSelected", "레벨 뷰포트에 선택된 StaticMesh 액터가 없습니다."),
			SNotificationItem::CS_Fail);
		return;
	}

	const int32 Added = AppendPiecesToBlueprint(Blueprint, Pieces, true);
	if (Added > 0)
	{
		TerLevelPasteImpl::ShowToast(
			FText::Format(LOCTEXT("ImportSuccessToast", "선택한 레벨 액터에서 {0}개의 StaticMesh 컴포넌트를 추가했습니다."), FText::AsNumber(Added)),
			SNotificationItem::CS_Success);
	}
	else
	{
		TerLevelPasteImpl::ShowToast(
			LOCTEXT("ImportFailedToast", "선택한 액터의 StaticMesh를 블루프린트에 추가하지 못했습니다."),
			SNotificationItem::CS_Fail);
	}
}

#undef LOCTEXT_NAMESPACE
