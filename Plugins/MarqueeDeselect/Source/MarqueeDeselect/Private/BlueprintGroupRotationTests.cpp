#if WITH_DEV_AUTOMATION_TESTS

#include "BlueprintEditor.h"
#include "BlueprintEditorTabs.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "GizmoEdModeInterface.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "PackageTools.h"
#include "UObject/SavePackage.h"
#include "SEditorViewport.h"
#include "SSubobjectEditor.h"
#include "Slate/SceneViewport.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Tests/AutomationCommon.h"
#include "Toolkits/ToolkitManager.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWindow.h"

namespace BlueprintGroupRotationTest
{
	class FStep : public IAutomationLatentCommand
	{
	public:
		explicit FStep(TFunction<void()> InStep) : Step(MoveTemp(InStep)) {}
		virtual bool Update() override { Step(); return true; }
	private:
		TFunction<void()> Step;
	};

	struct FFixture
	{
		TStrongObjectPtr<UBlueprint> Blueprint;
		TSharedPtr<FBlueprintEditor> Editor;
		TSharedPtr<SEditorViewport> Widget;

		USceneComponent* Template(FName Name) const
		{
			return CastChecked<USceneComponent>(Blueprint->SimpleConstructionScript->FindSCSNode(Name)->ComponentTemplate);
		}
		USceneComponent* Preview(FName Name) const
		{
			AActor* Actor = Editor->GetPreviewActor();
			if (!Actor) { return nullptr; }
			for (UActorComponent* Component : Actor->GetComponents())
			{
				if (Component->GetFName() == Name) { return Cast<USceneComponent>(Component); }
			}
			return nullptr;
		}
		void Select(std::initializer_list<FName> Names) const
		{
			const auto Tree = Editor->GetSubobjectEditor();
			TArray<FSubobjectEditorTreeNodePtrType> Nodes;
			for (FName Name : Names) { Nodes.Add(Tree->FindSlateNodeForObject(Template(Name), false)); }
			Tree->ClearSelection();
			Tree->GetDragDropTree()->SetItemSelection(Nodes, true, ESelectInfo::Direct);
		}
		void Rotate(const FQuat& WorldDelta, int32 Steps = 1) const
		{
			const auto Client = Widget->GetViewportClient();
			Client->SetWidgetMode(UE::Widget::WM_Rotate);
			Client->BeginTransform(FGizmoState());
			for (int32 Index = 0; Index < Steps; ++Index)
			{
				FVector Drag = FVector::ZeroVector, Scale = FVector::ZeroVector;
				FRotator Rotation = WorldDelta.Rotator();
				Client->InputWidgetDelta(Widget->GetSceneViewport().Get(), EAxisList::Z, Drag, Rotation, Scale);
			}
			Client->EndTransform(FGizmoState());
		}
	};

	void VerifySavedDefaults(FAutomationTestBase& Test, UBlueprint* Source)
	{
		const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("BlueprintSelectionValidation/RoundTrip/"));
		IFileManager::Get().MakeDirectory(*Directory, true);
		const FString Mount = TEXT("/BlueprintRotationValidation/");
		FPackageName::RegisterMountPoint(Mount, Directory);
		const FString Name = TEXT("BP_Rotation_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const FString Filename = Directory / (Name + TEXT(".uasset"));
		ON_SCOPE_EXIT
		{
			FPackageName::UnRegisterMountPoint(Mount, Directory);
			IFileManager::Get().Delete(*Filename);
		};
		const FTransform Expected = CastChecked<USceneComponent>(Source->SimpleConstructionScript->FindSCSNode(TEXT("A"))->ComponentTemplate)->GetRelativeTransform();
		UPackage* Package = CreatePackage(*(Mount + Name));
		UBlueprint* Copy = DuplicateObject<UBlueprint>(Source, Package, *Name);
		Copy->SetFlags(RF_Public | RF_Standalone);
		FKismetEditorUtilities::CompileBlueprint(Copy);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!Test.TestTrue(TEXT("Rotated Blueprint saves to temporary package"), UPackage::SavePackage(Package, Copy, *Filename, Args))) { return; }
		Copy = nullptr;
		if (!Test.TestTrue(TEXT("Temporary package unloads before disk read"), UPackageTools::UnloadPackages({Package}))) { return; }
		Package = LoadPackage(nullptr, *(Mount + Name), LOAD_None);
		if (!Test.TestNotNull(TEXT("Rotated Blueprint reloads from disk"), Package)) { return; }
		const UBlueprint* Loaded = FindObject<UBlueprint>(Package, *Name);
		if (Test.TestNotNull(TEXT("Reloaded Blueprint"), Loaded))
		{
			const auto* Component = CastChecked<USceneComponent>(Loaded->SimpleConstructionScript->FindSCSNode(TEXT("A"))->ComponentTemplate);
			Test.TestTrue(TEXT("Saved rotation and orbital location survive disk reload"), Component->GetRelativeTransform().Equals(Expected, .001));
		}
		UPackageTools::UnloadPackages({Package});
	}

	TSharedPtr<SEditorViewport> FindViewport(const TSharedRef<SWidget>& Widget, const void* Target)
	{
		if (&Widget.Get() == Target) { return StaticCastSharedRef<SEditorViewport>(Widget); }
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (auto Found = FindViewport(Children->GetChildAt(Index), Target)) { return Found; }
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlueprintGroupRotationTest,
	"Ter.Editor.BlueprintMeshSelection.GroupRotation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlueprintGroupRotationTest::RunTest(const FString& Parameters)
{
	using namespace BlueprintGroupRotationTest;
	auto F = MakeShared<FFixture>();
	F->Blueprint.Reset(FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_GroupRotationValidation")), BPTYPE_Normal));
	UBlueprint* BP = F->Blueprint.Get();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto Add = [&](FName Name, USCS_Node* Parent, FTransform Transform, bool Mesh)
	{
		USCS_Node* Node = BP->SimpleConstructionScript->CreateNode(Mesh ? UStaticMeshComponent::StaticClass() : USceneComponent::StaticClass(), Name);
		CastChecked<USceneComponent>(Node->ComponentTemplate)->SetRelativeTransform(Transform);
		if (Mesh) { CastChecked<UStaticMeshComponent>(Node->ComponentTemplate)->SetStaticMesh(Cube); }
		if (Parent) { Parent->AddChildNode(Node); }
		else { BP->SimpleConstructionScript->AddNode(Node); }
		return Node;
	};
	USCS_Node* Root = Add(TEXT("Root"), nullptr, FTransform::Identity, false);
	USCS_Node* ParentA = Add(TEXT("ParentA"), Root, FTransform(FRotator(15, 35, 5), FVector(70, -80, 30), FVector(2, 1.5, .75)), false);
	USCS_Node* ParentB = Add(TEXT("ParentB"), Root, FTransform(FRotator(-10, -20, 0), FVector(-120, 90, 50), FVector(.6, 1.2, 1.4)), false);
	USCS_Node* A = Add(TEXT("A"), ParentA, FTransform(FRotator(5, 25, 0), FVector(140, 30, 60)), true);
	Add(TEXT("B"), ParentB, FTransform(FRotator(0, -15, 10), FVector(-90, 180, 20)), true);
	Add(TEXT("Child"), A, FTransform(FVector(60, 0, 30)), true);
	// Ter Decal lives in the game module; the plugin only knows it by name.
	UClass* DecalClass = FindObject<UClass>(nullptr, TEXT("/Script/TerGame.TerDecalComponent"));
	const bool bHasDecal = TestNotNull(TEXT("TerDecalComponent class is loaded"), DecalClass);
	if (bHasDecal)
	{
		auto AddDecal = [&](FName Name, USCS_Node* Parent, FTransform Transform)
		{
			USCS_Node* Node = BP->SimpleConstructionScript->CreateNode(DecalClass, Name);
			CastChecked<USceneComponent>(Node->ComponentTemplate)->SetRelativeTransform(Transform);
			Parent->AddChildNode(Node);
		};
		AddDecal(TEXT("DecalA"), ParentA, FTransform(FRotator(0, 90, 90), FVector(-60, 120, 40), FVector(1, 1.5, .5)));
		AddDecal(TEXT("DecalB"), ParentB, FTransform(FRotator(10, -30, 90), FVector(80, -40, 10)));
	}
	for (int32 Index = 0; Index < 357; ++Index)
	{
		Add(FName(*FString::Printf(TEXT("Background%d"), Index)), Root,
			FTransform(FVector(2000 + Index * 150, 0, 0)), true);
	}
	BP->bForceFullEditor = true;
	BP->bRunConstructionScriptOnDrag = false;
	FKismetEditorUtilities::CompileBlueprint(BP);
	GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(BP);

	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
	ADD_LATENT_AUTOMATION_COMMAND(FStep([this, F]()
	{
		const auto Toolkit = FToolkitManager::Get().FindEditorForAsset(F->Blueprint.Get());
		if (!TestTrue(TEXT("Blueprint editor opened"), Toolkit.IsValid())) { return; }
		F->Editor = StaticCastSharedPtr<FBlueprintEditor>(Toolkit);
		F->Editor->GetTabManager()->TryInvokeTab(FBlueprintEditorTabs::SCSViewportID);
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
	ADD_LATENT_AUTOMATION_COMMAND(FStep([this, F, bHasDecal]()
	{
		if (!F->Editor.IsValid()) { return; }
		TArray<TSharedRef<SWindow>> Windows;
		FSlateApplication::Get().GetAllVisibleWindowsOrdered(Windows);
		for (const auto& Window : Windows)
		{
			F->Widget = FindViewport(Window, F->Editor->GetSubobjectViewport().Get());
			if (F->Widget.IsValid()) { break; }
		}
		if (!TestTrue(TEXT("Viewport found"), F->Widget.IsValid())) { return; }
		// The preview actor is spawned on the viewport's first tick, which a fast test runner may not have given it yet.
		if (!F->Editor->GetPreviewActor())
		{
			F->Editor->UpdatePreviewActor(F->Blueprint.Get(), true);
		}
		if (!TestNotNull(TEXT("Preview actor spawned"), F->Editor->GetPreviewActor())) { return; }
		const auto Client = F->Widget->GetViewportClient();
		Client->SetWidgetCoordSystemSpace(COORD_World);
		auto CheckRotation = [&](FName Name, const FTransform& Before, FVector Pivot, FQuat Rotation)
		{
			const FTransform After = F->Preview(Name)->GetComponentTransform();
			TestTrue(TEXT("Position orbits common pivot"), After.GetLocation().Equals(Pivot + Rotation.RotateVector(Before.GetLocation() - Pivot), .01));
			TestTrue(TEXT("Orientation follows common rotation"), After.GetRotation().Equals((Rotation * Before.GetRotation()).GetNormalized(), .0001));
		};
		F->Select({TEXT("A"), TEXT("B")});
		const FTransform BeforeA = F->Preview(TEXT("A"))->GetComponentTransform();
		const FTransform BeforeB = F->Preview(TEXT("B"))->GetComponentTransform();
		const FTransform RelativeA = F->Template(TEXT("A"))->GetRelativeTransform();
		const FTransform RelativeB = F->Template(TEXT("B"))->GetRelativeTransform();
		const FVector Pivot = Client->GetWidgetLocation();
		const FQuat Delta(FVector::UpVector, PI / 6);
		const FQuat Total(FVector::UpVector, PI / 2);
		F->Rotate(Delta, 3);
		CheckRotation(TEXT("A"), BeforeA, Pivot, Total);
		CheckRotation(TEXT("B"), BeforeB, Pivot, Total);
		TestTrue(TEXT("Spacing preserved with differently rotated, nonuniform parents"),
			FMath::IsNearlyEqual(FVector::Distance(BeforeA.GetLocation(), BeforeB.GetLocation()),
			FVector::Distance(F->Preview(TEXT("A"))->GetComponentLocation(), F->Preview(TEXT("B"))->GetComponentLocation()), .01));
		TestTrue(TEXT("Relative scale preserved"), F->Template(TEXT("A"))->GetRelativeScale3D().Equals(RelativeA.GetScale3D()));
		const FTransform AfterA = F->Template(TEXT("A"))->GetRelativeTransform();
		const FTransform AfterB = F->Template(TEXT("B"))->GetRelativeTransform();
		GEditor->UndoTransaction();
		TestTrue(TEXT("One undo restores whole group A"), F->Template(TEXT("A"))->GetRelativeTransform().Equals(RelativeA, .001));
		TestTrue(TEXT("One undo restores whole group B"), F->Template(TEXT("B"))->GetRelativeTransform().Equals(RelativeB, .001));
		GEditor->RedoTransaction();
		TestTrue(TEXT("Redo restores group A"), F->Template(TEXT("A"))->GetRelativeTransform().Equals(AfterA, .001));
		TestTrue(TEXT("Redo restores group B"), F->Template(TEXT("B"))->GetRelativeTransform().Equals(AfterB, .001));

		F->Select({TEXT("A"), TEXT("Child"), TEXT("B")});
		const FTransform ChildRelative = F->Template(TEXT("Child"))->GetRelativeTransform();
		F->Rotate(Delta);
		TestTrue(TEXT("Selected child is not rotated twice"), F->Template(TEXT("Child"))->GetRelativeTransform().Equals(ChildRelative, .001));

		F->Select({TEXT("ParentA"), TEXT("B")});
		const FTransform GroupBefore = F->Preview(TEXT("ParentA"))->GetComponentTransform();
		const FTransform OtherBefore = F->Preview(TEXT("B"))->GetComponentTransform();
		const FVector GroupPivot = Client->GetWidgetLocation();
		F->Rotate(Delta);
		CheckRotation(TEXT("ParentA"), GroupBefore, GroupPivot, Delta);
		CheckRotation(TEXT("B"), OtherBefore, GroupPivot, Delta);

		F->Select({TEXT("A"), TEXT("B")});
		Client->SetWidgetCoordSystemSpace(COORD_Local);
		const FQuat LocalDelta(Client->GetWidgetCoordSystem().TransformVector(FVector::ForwardVector).GetSafeNormal(), PI / 6);
		const FTransform LocalA = F->Preview(TEXT("A"))->GetComponentTransform();
		const FTransform LocalB = F->Preview(TEXT("B"))->GetComponentTransform();
		const FVector LocalPivot = Client->GetWidgetLocation();
		F->Rotate(LocalDelta);
		CheckRotation(TEXT("A"), LocalA, LocalPivot, LocalDelta);
		CheckRotation(TEXT("B"), LocalB, LocalPivot, LocalDelta);

		if (bHasDecal)
		{
			Client->SetWidgetCoordSystemSpace(COORD_World);
			auto CheckGroup = [&](std::initializer_list<FName> Names, const TCHAR* What)
			{
				F->Select(Names);
				TMap<FName, FTransform> Before, Relative;
				for (FName Name : Names)
				{
					Before.Add(Name, F->Preview(Name)->GetComponentTransform());
					Relative.Add(Name, F->Template(Name)->GetRelativeTransform());
				}
				const FVector GroupPivotNow = Client->GetWidgetLocation();
				F->Rotate(Delta, 2);
				const FQuat Twice(FVector::UpVector, PI / 3);
				for (FName Name : Names)
				{
					AddInfo(FString::Printf(TEXT("%s: %s"), What, *Name.ToString()));
					CheckRotation(Name, Before[Name], GroupPivotNow, Twice);
					TestTrue(TEXT("Decal group keeps relative scale"), F->Template(Name)->GetRelativeScale3D().Equals(Relative[Name].GetScale3D()));
				}
				GEditor->UndoTransaction();
				for (FName Name : Names)
				{
					TestTrue(TEXT("One undo restores the decal group"), F->Template(Name)->GetRelativeTransform().Equals(Relative[Name], .001));
				}
			};
			CheckGroup({TEXT("DecalA"), TEXT("DecalB")}, TEXT("Decals only"));
			CheckGroup({TEXT("A"), TEXT("DecalA"), TEXT("B")}, TEXT("Meshes and decal"));

			F->Select({TEXT("DecalB")});
			const FVector SingleDecal = F->Template(TEXT("DecalB"))->GetRelativeLocation();
			F->Rotate(Delta);
			TestTrue(TEXT("Single decal keeps engine in-place rotation"), F->Template(TEXT("DecalB"))->GetRelativeLocation().Equals(SingleDecal, .001));
		}

		F->Select({TEXT("B")});
		const FVector SingleLocation = F->Template(TEXT("B"))->GetRelativeLocation();
		F->Rotate(Delta);
		TestTrue(TEXT("Single selection keeps engine in-place rotation"), F->Template(TEXT("B"))->GetRelativeLocation().Equals(SingleLocation, .001));
		const FTransform CompiledA = F->Template(TEXT("A"))->GetRelativeTransform();
		FKismetEditorUtilities::CompileBlueprint(F->Blueprint.Get());
		TestTrue(TEXT("Compile preserves component defaults"), F->Template(TEXT("A"))->GetRelativeTransform().Equals(CompiledA, .001));
		VerifySavedDefaults(*this, F->Blueprint.Get());
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FStep([F]()
	{
		GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->CloseAllEditorsForAsset(F->Blueprint.Get());
		F->Widget.Reset();
		F->Editor.Reset();
		F->Blueprint.Reset();
	}));
	return true;
}
#endif
