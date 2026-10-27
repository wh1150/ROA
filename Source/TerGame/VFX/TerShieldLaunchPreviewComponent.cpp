#include "VFX/TerShieldLaunchPreviewComponent.h"
#include "VFX/TerShieldProjectileTestActor.h"

#include "PrimitiveSceneProxy.h"
#include "PrimitiveViewRelevance.h"
#include "SceneManagement.h"
#include "SceneView.h"

UTerShieldLaunchPreviewComponent::UTerShieldLaunchPreviewComponent()
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetHiddenInGame(true);
	SetCastShadow(false);
	SetCanEverAffectNavigation(false);
	bIsEditorOnly = true;
#if WITH_EDITORONLY_DATA
	bUseEditorCompositing = true;
#endif
}

void UTerShieldLaunchPreviewComponent::SetRadius(const float Value)
{
	Radius = FMath::Max(0.0f, Value);
	UpdateBounds();
	MarkRenderStateDirty();
}

void UTerShieldLaunchPreviewComponent::OnRegister()
{
	if (const ATerShieldProjectileTestActor* Emitter = Cast<ATerShieldProjectileTestActor>(GetOwner()))
	{
		Radius = FMath::Max(0.0f, Emitter->SpawnRadius);
	}
	Super::OnRegister();
}

FBoxSphereBounds UTerShieldLaunchPreviewComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	// SpawnRadius is world centimeters, independent of the emitter's scale.
	return FBoxSphereBounds(LocalToWorld.GetLocation(), FVector(Radius), Radius);
}

FPrimitiveSceneProxy* UTerShieldLaunchPreviewComponent::CreateSceneProxy()
{
#if WITH_EDITOR
	class FLaunchDiskProxy final : public FPrimitiveSceneProxy
	{
	public:
		explicit FLaunchDiskProxy(const UTerShieldLaunchPreviewComponent* Component)
			: FPrimitiveSceneProxy(Component), DiskRadius(Component->GetRadius()) { bWillEverBeLit = false; }

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t Unique;
			return reinterpret_cast<SIZE_T>(&Unique);
		}
		virtual uint32 GetMemoryFootprint() const override { return sizeof(*this) + GetAllocatedSize(); }
		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = IsShown(View) && IsSelected() && DiskRadius > 0 && !View->Family->EngineShowFlags.Game;
			Result.bDynamicRelevance = true;
			Result.bEditorPrimitiveRelevance = UseEditorCompositing(View);
			return Result;
		}
		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& ViewFamily,
			uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			for (int32 Index = 0; Index < Views.Num(); ++Index)
			{
				if (VisibilityMap & (1u << Index))
				{
					DrawCircle(Collector.GetPDI(Index), GetLocalToWorld().GetOrigin(),
						GetLocalToWorld().GetUnitAxis(EAxis::Y), GetLocalToWorld().GetUnitAxis(EAxis::Z),
						FLinearColor::FromSRGBColor(FColor::Cyan), DiskRadius, 48, SDPG_World, 1.0f);
				}
			}
		}
	private:
		float DiskRadius;
	};
	return new FLaunchDiskProxy(this);
#else
	return nullptr;
#endif
}
