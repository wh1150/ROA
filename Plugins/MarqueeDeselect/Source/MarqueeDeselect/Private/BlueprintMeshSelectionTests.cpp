#if WITH_DEV_AUTOMATION_TESTS

#include "BlueprintMeshSelectionInputProcessor.h"
#include "BlueprintEditor.h"
#include "BlueprintEditorTabs.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "SEditorViewport.h"
#include "SKismetInspector.h"
#include "SSubobjectEditor.h"
#include "Slate/SceneViewport.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Tests/AutomationCommon.h"
#include "Toolkits/ToolkitManager.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWindow.h"

namespace BlueprintMeshSelectionTest
{
	class FRunStep : public IAutomationLatentCommand
	{
	public:
		explicit FRunStep(TFunction<void()> InStep) : Step(MoveTemp(InStep)) {}
		virtual bool Update() override { Step(); return true; }
	private:
		TFunction<void()> Step;
	};

	struct FFixture
	{
		TStrongObjectPtr<UBlueprint> Blueprint;
		TSharedPtr<FBlueprintEditor> Editor;
		TSharedPtr<SEditorViewport> Widget;
		FBlueprintMeshSelectionInputProcessor Processor;
	};

	TSharedPtr<SEditorViewport> FindViewport(const TSharedRef<SWidget>& Widget, const void* Target)
	{
		if (&Widget.Get() == Target)
		{
			return StaticCastSharedRef<SEditorViewport>(Widget);
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (TSharedPtr<SEditorViewport> Found = FindViewport(Children->GetChildAt(Index), Target))
			{
				return Found;
			}
		}
		return nullptr;
	}

	FModifierKeysState Modifiers(bool Shift, bool Ctrl, bool Alt, bool Win = false)
	{
		return FModifierKeysState(Shift, false, Ctrl, false, Alt, false, Win, false, false);
	}

	FPointerEvent Pointer(const FVector2D& P, const FVector2D& Previous, const FModifierKeysState& Mods, bool Down,
		const FKey& Button = EKeys::LeftMouseButton, bool bBothButtons = false)
	{
		TSet<FKey> Buttons;
		if (Down) { Buttons.Add(Button); }
		if (bBothButtons)
		{
			Buttons.Add(EKeys::LeftMouseButton);
			Buttons.Add(EKeys::RightMouseButton);
		}
		return FPointerEvent(0, P, Previous, Buttons, Button, 0, Mods);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlueprintMeshSelectionVisibleTest,
	"Ter.Editor.BlueprintMeshSelection.VisibleGestures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlueprintMeshSelectionVisibleTest::RunTest(const FString& Parameters)
{
	using namespace BlueprintMeshSelectionTest;
	auto Fixture = MakeShared<FFixture>();
	const FName Name = MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_SelectionValidation"));
	Fixture->Blueprint.Reset(FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), GetTransientPackage(), Name, BPTYPE_Normal));
	UBlueprint* Blueprint = Fixture->Blueprint.Get();
	if (!TestNotNull(TEXT("Transient Blueprint"), Blueprint)) { return false; }
	USCS_Node* Root = Blueprint->SimpleConstructionScript->CreateNode(USceneComponent::StaticClass(), TEXT("Root"));
	Blueprint->SimpleConstructionScript->AddNode(Root);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const TPair<FName, FVector> Cases[] = {
		{TEXT("Front"), FVector(0, 0, 150)},
		{TEXT("Occluded"), FVector(0, 200, 150)},
		{TEXT("Partial"), FVector(-70, 200, 150)},
		{TEXT("Side"), FVector(250, 0, 150)}
	};
	for (const auto& Entry : Cases)
	{
		USCS_Node* Node = Blueprint->SimpleConstructionScript->CreateNode(UStaticMeshComponent::StaticClass(), Entry.Key);
		auto* Mesh = CastChecked<UStaticMeshComponent>(Node->ComponentTemplate);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetRelativeLocation(Entry.Value);
		Root->AddChildNode(Node);
	}
	Blueprint->bForceFullEditor = true;
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Blueprint);

	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FRunStep([this, Fixture]()
	{
		TSharedPtr<IToolkit> Toolkit = FToolkitManager::Get().FindEditorForAsset(Fixture->Blueprint.Get());
		if (!TestTrue(TEXT("Blueprint editor opened"), Toolkit.IsValid())) { return; }
		Fixture->Editor = StaticCastSharedPtr<FBlueprintEditor>(Toolkit);
		Fixture->Editor->GetTabManager()->TryInvokeTab(FBlueprintEditorTabs::SCSViewportID);
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FRunStep([this, Fixture]()
	{
		if (!Fixture->Editor.IsValid()) { return; }
		TestTrue(TEXT("Subobject viewport created"), Fixture->Editor->GetSubobjectViewport().IsValid());
		TArray<TSharedRef<SWindow>> Windows;
		FSlateApplication::Get().GetAllVisibleWindowsOrdered(Windows);
		for (const auto& Window : Windows)
		{
			Fixture->Widget = FindViewport(Window, Fixture->Editor->GetSubobjectViewport().Get());
			if (Fixture->Widget.IsValid())
			{
				Window->BringToFront();
				break;
			}
		}
		if (!TestTrue(TEXT("Blueprint viewport found"), Fixture->Widget.IsValid())) { return; }
		auto Client = Fixture->Widget->GetViewportClient();
		Client->SetViewLocation(FVector(0, -1000, 150));
		Client->SetViewRotation(FRotator(0, 90, 0));
		Client->SetLookAtLocation(FVector(0, 0, 150), false);
		Client->Invalidate();
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FRunStep([this, Fixture]()
	{
		if (!Fixture->Widget.IsValid()) { return; }
		auto Scene = Fixture->Widget->GetSceneViewport();
		auto Tree = Fixture->Editor->GetSubobjectEditor();
		auto Client = Fixture->Widget->GetViewportClient();
		const FIntPoint Size = Scene->GetSizeXY();
		const bool Widgets = Client->EngineShowFlags.ModeWidgets;
		Client->EngineShowFlags.SetModeWidgets(false);
		Scene->InvalidateHitProxy();
		ON_SCOPE_EXIT
		{
			Client->EngineShowFlags.SetModeWidgets(Widgets);
			Scene->InvalidateHitProxy();
		};
		const TArray<FColor>& Pixels = Scene->GetRawHitProxyData(FIntRect(0, 0, Size.X, Size.Y));
		TMap<FName, FIntPoint> Visible;
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			for (int32 X = 0; X < Size.X; ++X)
			{
				const int32 Index = Y * Size.X + X;
				if (!Pixels.IsValidIndex(Index)) { continue; }
				HHitProxy* Proxy = GetHitProxyById(FHitProxyId(Pixels[Index]));
				if (Proxy && Proxy->IsA(HActor::StaticGetType()))
				{
					const HActor* Hit = static_cast<HActor*>(Proxy);
					if (Hit->Actor == Fixture->Editor->GetPreviewActor() && Hit->PrimComponent)
					{
						Visible.FindOrAdd(Hit->PrimComponent->GetFName(), FIntPoint(X, Y));
					}
				}
			}
		}
		TestFalse(TEXT("Occluded cube has no visible pixels"), Visible.Contains(TEXT("Occluded")));
		TestTrue(TEXT("Partially occluded cube has visible pixels"), Visible.Contains(TEXT("Partial")));
		if (!TestTrue(TEXT("Front and side cubes visible"), Visible.Contains(TEXT("Front")) && Visible.Contains(TEXT("Side")))) { return; }
		const FGeometry Geometry = Scene->GetCachedGeometry();
		auto Screen = [&Geometry, Size](FIntPoint Pixel)
		{
			const FVector2D LocalSize = Geometry.GetLocalSize();
			return FVector2D(Geometry.LocalToAbsolute(FVector2D((Pixel.X + .5) * LocalSize.X / Size.X, (Pixel.Y + .5) * LocalSize.Y / Size.Y)));
		};
		FSlateApplication& App = FSlateApplication::Get();
		auto Click = [&](FName Name)
		{
			const FVector2D P = Screen(Visible[Name]);
			const auto Mods = Modifiers(true, false, false);
			TestTrue(TEXT("Shift press handled"), Fixture->Processor.HandleMouseButtonDownEvent(App, Pointer(P, P, Mods, true)));
			Fixture->Processor.HandleMouseButtonUpEvent(App, Pointer(P, P, Mods, false));
		};
		auto Drag = [&](bool Shift, bool Alt, bool Win = false)
		{
			const FVector2D A = Screen(FIntPoint(2, 2));
			const FVector2D B = Screen(FIntPoint(Size.X - 3, Size.Y - 3));
			const auto Mods = Modifiers(Shift, true, Alt, Win);
			TestTrue(TEXT("Drag press handled"), Fixture->Processor.HandleMouseButtonDownEvent(App, Pointer(A, A, Mods, true)));
			Fixture->Processor.HandleMouseMoveEvent(App, Pointer(B, A, Mods, true));
			Fixture->Processor.HandleMouseButtonUpEvent(App, Pointer(B, B, Mods, false));
		};
		Tree->ClearSelection();
		Click(TEXT("Front"));
		TestEqual(TEXT("Shift click selects one"), Tree->GetNumSelectedNodes(), 1);
		Click(TEXT("Front"));
		TestEqual(TEXT("Repeated Shift click keeps selection"), Tree->GetNumSelectedNodes(), 1);
		Click(TEXT("Side"));
		TestEqual(TEXT("Shift click accumulates"), Tree->GetNumSelectedNodes(), 2);
		const auto Ctrl = Modifiers(false, true, false);
		const FVector2D P = Screen(FIntPoint(2, 2));
		const FVector2D End = Screen(FIntPoint(30, 30));
		TestFalse(TEXT("Ctrl + left passes through"), Fixture->Processor.HandleMouseButtonDownEvent(App, Pointer(P, P, Ctrl, true)));
		TestFalse(TEXT("Ctrl + right passes through"), Fixture->Processor.HandleMouseButtonDownEvent(App, Pointer(P, P, Ctrl, true, EKeys::RightMouseButton)));
		TestFalse(TEXT("Ctrl + both buttons pass through"), Fixture->Processor.HandleMouseButtonDownEvent(App, Pointer(P, P, Ctrl, true, EKeys::LeftMouseButton, true)));
		TestFalse(TEXT("Ctrl + both buttons can drag natively"), Fixture->Processor.HandleMouseMoveEvent(App, Pointer(End, P, Ctrl, true, EKeys::LeftMouseButton, true)));
		TestEqual(TEXT("Ctrl alone keeps selection"), Tree->GetNumSelectedNodes(), 2);
		const auto CtrlWin = Modifiers(false, true, false, true);
		const FVector2D MeshPixel = Screen(Visible[TEXT("Front")]);
		TestTrue(TEXT("Ctrl + Win arms the drag"), Fixture->Processor.HandleMouseButtonDownEvent(App, Pointer(MeshPixel, MeshPixel, CtrlWin, true)));
		Fixture->Processor.HandleMouseButtonUpEvent(App, Pointer(MeshPixel, MeshPixel, CtrlWin, false));
		TestEqual(TEXT("Ctrl + Win without a drag keeps selection"), Tree->GetNumSelectedNodes(), 2);
		Drag(false, false, true);
		TestEqual(TEXT("Ctrl + Win drag removes visible selection"), Tree->GetNumSelectedNodes(), 0);
		Drag(true, true);
		TestEqual(TEXT("Ctrl Alt Shift drag adds visible only"), Tree->GetNumSelectedNodes(), 3);
		Drag(false, true);
		TestEqual(TEXT("Ctrl Alt drag replaces with visible only"), Tree->GetNumSelectedNodes(), 3);
		Fixture->Processor.Cancel();
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FRunStep([this, Fixture]()
	{
		if (Fixture->Widget.IsValid())
		{
			TestEqual(TEXT("Details follows component selection"), Fixture->Editor->GetInspector()->GetSelectedObjects().Num(), 3);
		}
		Fixture->Processor.Cancel();
		GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->CloseAllEditorsForAsset(Fixture->Blueprint.Get());
		Fixture->Editor.Reset();
		Fixture->Widget.Reset();
		Fixture->Blueprint.Reset();
	}));
	return true;
}
#endif

