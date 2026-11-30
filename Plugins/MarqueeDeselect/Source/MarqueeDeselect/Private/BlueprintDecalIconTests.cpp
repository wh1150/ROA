#if WITH_DEV_AUTOMATION_TESTS

#include "BlueprintEditor.h"
#include "BlueprintEditorTabs.h"
#include "BlueprintMeshSelectionInputProcessor.h"
#include "Components/BillboardComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "EditorViewportClient.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "SceneView.h"
#include "SEditorViewport.h"
#include "SSubobjectEditor.h"
#include "Slate/SceneViewport.h"
#include "SubobjectData.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Tests/AutomationCommon.h"
#include "Toolkits/ToolkitManager.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWindow.h"

namespace BlueprintDecalIconTest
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
	};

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlueprintDecalIconTest,
	"Ter.Editor.BlueprintMeshSelection.DecalIcon",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlueprintDecalIconTest::RunTest(const FString& Parameters)
{
	using namespace BlueprintDecalIconTest;
	// Ter Decal lives in the game module; the plugin only knows it by name.
	UClass* DecalClass = FindObject<UClass>(nullptr, TEXT("/Script/TerGame.TerDecalComponent"));
	if (!TestNotNull(TEXT("TerDecalComponent class is loaded"), DecalClass)) { return false; }

	auto F = MakeShared<FFixture>();
	F->Blueprint.Reset(FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_DecalIconValidation")), BPTYPE_Normal));
	UBlueprint* BP = F->Blueprint.Get();
	USimpleConstructionScript* SCS = BP->SimpleConstructionScript;
	USCS_Node* Root = SCS->CreateNode(USceneComponent::StaticClass(), TEXT("Root"));
	SCS->AddNode(Root);
	// A 400 x 400 wall, 10 thick, front face at X = +5, with a decal covering most of the front face.
	USCS_Node* Wall = SCS->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("Wall"));
	auto* WallMesh = CastChecked<UStaticMeshComponent>(Wall->ComponentTemplate);
	WallMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	WallMesh->SetRelativeScale3D(FVector(0.1, 4.0, 4.0));
	Root->AddChildNode(Wall);
	USCS_Node* DecalNode = SCS->CreateNode(DecalClass, TEXT("Graffiti"));
	auto* DecalTemplate = CastChecked<UDecalComponent>(DecalNode->ComponentTemplate);
	// Decals project along +X: face the wall from the front (+X side), so the open side of the surface is the decal's -X.
	DecalTemplate->SetRelativeLocation(FVector(5, 0, 0));
	DecalTemplate->SetRelativeRotation(FRotator(0, 180, 0));
	DecalTemplate->DecalSize = FVector(10, 150, 150);
	Root->AddChildNode(DecalNode);
	BP->bForceFullEditor = true;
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
	ADD_LATENT_AUTOMATION_COMMAND(FStep([this, F]()
	{
		if (!F->Editor.IsValid()) { return; }
		TArray<TSharedRef<SWindow>> Windows;
		FSlateApplication::Get().GetAllVisibleWindowsOrdered(Windows);
		for (const auto& Window : Windows)
		{
			F->Widget = FindViewport(Window, F->Editor->GetSubobjectViewport().Get());
			if (F->Widget.IsValid()) { Window->BringToFront(); break; }
		}
		if (!TestTrue(TEXT("Viewport found"), F->Widget.IsValid())) { return; }
		if (!F->Editor->GetPreviewActor())
		{
			F->Editor->UpdatePreviewActor(F->Blueprint.Get(), true);
		}
		AActor* Actor = F->Editor->GetPreviewActor();
		if (!TestNotNull(TEXT("Preview actor spawned"), Actor)) { return; }
		const TSharedPtr<FEditorViewportClient> Client = F->Widget->GetViewportClient();
		Client->SetViewLocation(Actor->GetActorTransform().TransformPosition(FVector(700, 0, 0)));
		Client->SetViewRotation((Actor->GetActorRotation().Quaternion() * FRotator(0, 180, 0).Quaternion()).Rotator());
		Client->Invalidate();
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
	ADD_LATENT_AUTOMATION_COMMAND(FStep([this, F]()
	{
		if (!F->Widget.IsValid()) { return; }
		AActor* Actor = F->Editor->GetPreviewActor();
		const TSharedPtr<FEditorViewportClient> Client = F->Widget->GetViewportClient();
		const TSharedPtr<FSceneViewport> Scene = F->Widget->GetSceneViewport();
		const TSharedPtr<SSubobjectEditor> Tree = F->Editor->GetSubobjectEditor();
		if (!TestTrue(TEXT("Viewport has a size"), Scene.IsValid() && Scene->GetSizeXY().GetMin() > 16)) { return; }

		// The decal shows the decal actor icon, attached to it as a visualization billboard.
		UDecalComponent* Decal = nullptr;
		for (UActorComponent* Component : Actor->GetComponents())
		{
			if (Component->GetFName() == TEXT("Graffiti")) { Decal = Cast<UDecalComponent>(Component); }
		}
		if (!TestNotNull(TEXT("Preview decal"), Decal)) { return; }
		const UBillboardComponent* Icon = nullptr;
		for (const USceneComponent* Child : Decal->GetAttachChildren())
		{
			if (const auto* Billboard = Cast<UBillboardComponent>(Child); Billboard && Billboard->IsVisualizationComponent()) { Icon = Billboard; }
		}
		if (!TestNotNull(TEXT("Decal has an editor icon"), Icon)) { return; }
		TestEqual(TEXT("Icon is the decal actor icon"), GetNameSafe(Icon->Sprite), TEXT("S_DecalActorIcon"));
		const double IconDepth = Actor->GetActorTransform().InverseTransformPosition(Icon->GetComponentLocation()).X;
		TestTrue(TEXT("Icon sits in front of the projected surface (wall face at X = 5)"), IconDepth > 6.0);

		// Find an icon pixel and a wall pixel inside the decal box but away from the icon.
		const FIntPoint Size = Scene->GetSizeXY();
		const bool bWidgets = Client->EngineShowFlags.ModeWidgets;
		Client->EngineShowFlags.SetModeWidgets(false);
		Scene->InvalidateHitProxy();
		const TArray<FColor>& Pixels = Scene->GetRawHitProxyData(FIntRect(0, 0, Size.X, Size.Y));
		FIntPoint IconMin(MAX_int32, MAX_int32), IconMax(-1, -1), WallPixel(-1, -1);
		const FIntPoint Centre(Size.X / 2, Size.Y / 2);
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			for (int32 X = 0; X < Size.X; ++X)
			{
				HHitProxy* Proxy = Pixels.IsValidIndex(Y * Size.X + X) ? GetHitProxyById(FHitProxyId(Pixels[Y * Size.X + X])) : nullptr;
				if (!Proxy || !Proxy->IsA(HActor::StaticGetType())) { continue; }
				const UPrimitiveComponent* Hit = static_cast<HActor*>(Proxy)->PrimComponent;
				if (Hit == Icon) { IconMin = IconMin.ComponentMin(FIntPoint(X, Y)); IconMax = IconMax.ComponentMax(FIntPoint(X, Y)); }
				// Wall pixel: well off the icon, still inside the decal box (it covers +-150 of the 200 half wall).
				if (Hit && Hit->GetFName() == TEXT("Wall") && WallPixel.X < 0 && FMath::Abs(X - Centre.X) > Size.X / 10 && FMath::Abs(X - Centre.X) < Size.X / 6
					&& FMath::Abs(Y - Centre.Y) < 4)
				{
					WallPixel = FIntPoint(X, Y);
				}
			}
		}
		Client->EngineShowFlags.SetModeWidgets(bWidgets);
		Scene->InvalidateHitProxy();
		// Centre of the icon, away from its masked edge.
		const FIntPoint IconPixel = IconMax.X >= 0 ? (IconMin + IconMax) / 2 : FIntPoint(-1, -1);
		AddInfo(FString::Printf(TEXT("Icon pixels %s..%s"), *IconMin.ToString(), *IconMax.ToString()));
		if (!TestTrue(TEXT("Icon is drawn and clickable"), IconPixel.X >= 0) || !TestTrue(TEXT("Wall pixel found"), WallPixel.X >= 0)) { return; }

		auto Selection = [&]()
		{
			TArray<FString> Out;
			for (const FSubobjectEditorTreeNodePtrType& Node : Tree->GetSelectedNodes())
			{
				Out.Add(Node->GetDataSource()->GetVariableName().ToString());
			}
			Out.Sort();
			return FString::Join(Out, TEXT(","));
		};
		// The engine's own click, as the viewport runs it.
		auto EngineClick = [&](FIntPoint Pixel)
		{
			Client->EngineShowFlags.SetModeWidgets(false);
			Scene->InvalidateHitProxy();
			HHitProxy* Proxy = Scene->GetHitProxy(Pixel.X, Pixel.Y);
			FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(Client->Viewport, Client->GetScene(), Client->EngineShowFlags));
			FSceneView* View = Client->CalcSceneView(&Family);
			Client->ProcessClick(*View, Proxy, EKeys::LeftMouseButton, IE_Released, Pixel.X, Pixel.Y);
			Client->EngineShowFlags.SetModeWidgets(bWidgets);
			Scene->InvalidateHitProxy();
		};
		Tree->ClearSelection();
		EngineClick(WallPixel);
		TestEqual(TEXT("Clicking the wall under the decal selects the wall"), Selection(), TEXT("Wall"));
		EngineClick(IconPixel);
		TestEqual(TEXT("Clicking the decal icon selects the decal"), Selection(), TEXT("Graffiti"));

		// Shift click on the icon through the selection processor adds the decal.
		EngineClick(WallPixel);
		FBlueprintMeshSelectionInputProcessor Processor;
		FSlateApplication& App = FSlateApplication::Get();
		const FGeometry Geometry = Scene->GetCachedGeometry();
		const FVector2D LocalSize = Geometry.GetLocalSize();
		const FVector2D P(Geometry.LocalToAbsolute(FVector2D((IconPixel.X + .5) * LocalSize.X / Size.X, (IconPixel.Y + .5) * LocalSize.Y / Size.Y)));
		const FModifierKeysState Shift(true, false, false, false, false, false, false, false, false);
		Client->EngineShowFlags.SetModeWidgets(false);
		TestTrue(TEXT("Icon maps to the decal node"), Tree->FindSlateNodeForObject(Icon, true).IsValid());
		TestTrue(TEXT("Shift press on the icon handled"),
			Processor.HandleMouseButtonDownEvent(App, FPointerEvent(0, P, P, TSet<FKey>{ EKeys::LeftMouseButton }, EKeys::LeftMouseButton, 0, Shift)));
		Processor.HandleMouseButtonUpEvent(App, FPointerEvent(0, P, P, TSet<FKey>(), EKeys::LeftMouseButton, 0, Shift));
		Client->EngineShowFlags.SetModeWidgets(bWidgets);
		Processor.Cancel();
		TestEqual(TEXT("Shift click on the icon adds the decal"), Selection(), TEXT("Graffiti,Wall"));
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
