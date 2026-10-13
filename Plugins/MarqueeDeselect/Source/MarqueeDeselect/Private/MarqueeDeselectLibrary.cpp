#include "MarqueeDeselectLibrary.h"

#include "Editor.h"
#include "EditorDragTools/FrustumSelectInteraction.h"
#include "Elements/Framework/EngineElementsLibrary.h"
#include "Elements/Framework/TypedElementRegistry.h"
#include "Elements/Framework/TypedElementSelectionSet.h"
#include "Elements/Interfaces/TypedElementWorldInterface.h"
#include "Engine/Selection.h"
#include "ILevelEditor.h"
#include "LevelEditor.h"
#include "LevelEditorSubsystem.h"
#include "LevelEditorViewport.h"
#include "Modules/ModuleManager.h"
#include "SceneView.h"
#include "ScopedTransaction.h"
#include "Settings/LevelEditorViewportSettings.h"
#include "SLevelViewport.h"

#define LOCTEXT_NAMESPACE "MarqueeDeselect"

int32 UMarqueeDeselectLibrary::DeselectInRect(FLevelEditorViewportClient& ViewportClient, const FIntPoint& A, const FIntPoint& B)
{
	ULevelEditorSubsystem* LevelEditorSubsystem = GEditor ? GEditor->GetEditorSubsystem<ULevelEditorSubsystem>() : nullptr;
	UTypedElementSelectionSet* SelectionSet = LevelEditorSubsystem ? LevelEditorSubsystem->GetSelectionSet() : nullptr;
	if (!SelectionSet || !ViewportClient.Viewport || GEditor->GetSelectedActorCount() == 0)
	{
		return 0;
	}

	const FIntPoint ViewportSize = ViewportClient.Viewport->GetSizeXY();
	const FIntRect Rect(
		FIntPoint(FMath::Clamp(FMath::Min(A.X, B.X), 0, ViewportSize.X), FMath::Clamp(FMath::Min(A.Y, B.Y), 0, ViewportSize.Y)),
		FIntPoint(FMath::Clamp(FMath::Max(A.X, B.X) + 1, 0, ViewportSize.X), FMath::Clamp(FMath::Max(A.Y, B.Y) + 1, 0, ViewportSize.Y)));
	if (Rect.Area() <= 0)
	{
		return 0;
	}

	// Same rules as the engine's Ctrl + Alt marquee (FDragTool_ActorFrustumSelect)
	const ULevelEditorViewportSettings* ViewportSettings = GetDefault<ULevelEditorViewportSettings>();
	const bool bStrict = ViewportSettings->bStrictBoxSelection;
	const bool bTransparent = ViewportSettings->bTransparentBoxSelection;

	FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(ViewportClient.Viewport, ViewportClient.GetScene(), ViewportClient.EngineShowFlags));
	FSceneView* SceneView = ViewportClient.CalcSceneView(&ViewFamily);
	const FVector Start(Rect.Min.X, Rect.Min.Y, 0.0);
	const FVector End(Rect.Max.X, Rect.Max.Y, 0.0);
	FConvexVolume Frustum;
	UE::EditorDragTools::FViewportFrustum(ViewportClient, *SceneView, Start, End, true).Calculate(Frustum);

	// Without transparent box selection only what is visible in the rectangle counts (hit proxies)
	TSet<AActor*> VisibleActors;
	if (!bTransparent)
	{
		TSet<UModel*> Models;
		ViewportClient.Viewport->GetActorsAndModelsInHitProxy(Rect, VisibleActors, Models);
	}

	TArray<FTypedElementHandle> ToDeselect;
	for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
	{
		AActor* Actor = Cast<AActor>(*It);
		if (!Actor || (!bTransparent && !VisibleActors.Contains(Actor)))
		{
			continue;
		}
		const FTypedElementHandle Handle = UEngineElementsLibrary::AcquireEditorActorElementHandle(Actor);
		if (!Handle)
		{
			continue;
		}
		if (bStrict || bTransparent)
		{
			const TTypedElement<ITypedElementWorldInterface> WorldElement = UTypedElementRegistry::GetInstance()->GetElement<ITypedElementWorldInterface>(Handle);
			if (!WorldElement || !WorldElement.IsElementInConvexVolume(Frustum, bStrict))
			{
				continue;
			}
		}
		ToDeselect.Add(Handle);
	}

	if (ToDeselect.Num() > 0)
	{
		const FScopedTransaction Transaction(LOCTEXT("MarqueeDeselectTransaction", "Marquee Deselect"));
		SelectionSet->Modify();
		SelectionSet->DeselectElements(ToDeselect, FTypedElementSelectionOptions());
	}
	return ToDeselect.Num();
}

int32 UMarqueeDeselectLibrary::DeselectSelectedActorsInViewportRect(int32 X0, int32 Y0, int32 X1, int32 Y1)
{
	FLevelEditorModule& LevelEditorModule = FModuleManager::GetModuleChecked<FLevelEditorModule>(TEXT("LevelEditor"));
	TSharedPtr<SLevelViewport> Viewport = LevelEditorModule.GetFirstActiveLevelViewport();
	if (!Viewport.IsValid() || !Viewport->GetLevelViewportClient().IsPerspective())
	{
		Viewport.Reset();
		if (TSharedPtr<ILevelEditor> LevelEditor = LevelEditorModule.GetFirstLevelEditor())
		{
			for (const TSharedPtr<SLevelViewport>& Candidate : LevelEditor->GetViewports())
			{
				if (Candidate.IsValid() && Candidate->GetLevelViewportClient().IsPerspective())
				{
					Viewport = Candidate;
					break;
				}
			}
		}
	}
	return Viewport.IsValid() ? DeselectInRect(Viewport->GetLevelViewportClient(), FIntPoint(X0, Y0), FIntPoint(X1, Y1)) : -1;
}

#undef LOCTEXT_NAMESPACE
