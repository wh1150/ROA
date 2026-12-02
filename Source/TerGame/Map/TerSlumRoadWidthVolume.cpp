#include "Map/TerSlumRoadWidthVolume.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Map/PCGTerSlumCorridor.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "UObject/UObjectIterator.h"

ATerSlumRoadWidthVolume::ATerSlumRoadWidthVolume()
{
	PrimaryActorTick.bCanEverTick = false;
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(1000, 1000, 500));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->SetCanEverAffectNavigation(false);
	Box->SetHiddenInGame(true);
	Box->ShapeColor = FColor(255, 160, 0);
	Box->SetMobility(EComponentMobility::Static);
	RootComponent = Box;
}

double ATerSlumRoadWidthVolume::GetWeight(const FVector2D& Point) const
{
	const FTransform& T = Box->GetComponentTransform();
	const FVector Extent = Box->GetScaledBoxExtent();
	const FVector2D D = Point - FVector2D(T.GetLocation());
	const double X = FMath::Max(0.0, FMath::Abs(D | FVector2D(T.GetUnitAxis(EAxis::X)).GetSafeNormal()) - Extent.X);
	const double Y = FMath::Max(0.0, FMath::Abs(D | FVector2D(T.GetUnitAxis(EAxis::Y)).GetSafeNormal()) - Extent.Y);
	const double Outside = FMath::Sqrt(X * X + Y * Y);
	if (Outside <= 0) { return 1; }
	return BlendDistance > 0 ? FMath::Clamp(1 - Outside / BlendDistance, 0.0, 1.0) : 0;
}

namespace
{
	/** Calls Fn for every editor-world PCG component whose graph has a Ter Slum Corridor node. */
	void ForEachCorridorComponent(const UWorld* World, TFunctionRef<void(UPCGComponent*)> Fn)
	{
		if (!World || World->IsGameWorld()) { return; }
		for (TObjectIterator<UPCGComponent> It; It; ++It)
		{
			UPCGComponent* Component = *It;
			if (!IsValid(Component) || Component->GetWorld() != World || Component->IsTemplate()) { continue; }
			const UPCGGraph* Graph = Component->GetGraph();
			if (Graph && Graph->GetNodes().ContainsByPredicate([](const UPCGNode* Node)
			{
				return Node && Node->GetSettings() && Node->GetSettings()->IsA<UPCGTerSlumCorridorSettings>();
			}))
			{
				Fn(Component);
			}
		}
	}
}

void ATerSlumRoadWidthVolume::RegenerateCorridors()
{
	// Forced: a plain Generate is skipped when PCG sees no change, and PCG does not track these volumes.
	ForEachCorridorComponent(GetWorld(), [](UPCGComponent* Component) { Component->GenerateLocal(/*bForce=*/true); });
}

#if WITH_EDITOR
void ATerSlumRoadWidthVolume::MarkCorridorsDirty() const
{
	ForEachCorridorComponent(GetWorld(), [](UPCGComponent* Component) { Component->DirtyGenerated(EPCGComponentDirtyFlag::None); });
}

void ATerSlumRoadWidthVolume::PostEditMove(bool bFinished)
{
	Super::PostEditMove(bFinished);
	if (bFinished) { MarkCorridorsDirty(); }
}

void ATerSlumRoadWidthVolume::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	if (Event.ChangeType != EPropertyChangeType::Interactive) { MarkCorridorsDirty(); }
}

void ATerSlumRoadWidthVolume::PostEditUndo()
{
	Super::PostEditUndo();
	MarkCorridorsDirty();
}

void ATerSlumRoadWidthVolume::Destroyed()
{
	Super::Destroyed();
	MarkCorridorsDirty();
}
#endif

namespace TerSlumRoadWidth
{
	void FField::Gather(const UWorld* World)
	{
		Volumes.Reset();
		if (!World) { return; }
		for (TActorIterator<ATerSlumRoadWidthVolume> It(World); It; ++It)
		{
			if (IsValid(*It) && It->Box) { Volumes.Add(*It); }
		}
		// Stable order keeps generation deterministic regardless of actor iteration order.
		Volumes.Sort([](const ATerSlumRoadWidthVolume& A, const ATerSlumRoadWidthVolume& B) { return A.GetPathName() < B.GetPathName(); });
	}

	double FField::Width(const FVector2D& Point, double Default) const
	{
		const ATerSlumRoadWidthVolume* Best = nullptr;
		double BestWeight = 0;
		for (const ATerSlumRoadWidthVolume* Volume : Volumes)
		{
			const double Weight = Volume->GetWeight(Point);
			if (Weight <= 0) { continue; }
			if (!Best || Volume->Priority > Best->Priority || (Volume->Priority == Best->Priority && Weight > BestWeight))
			{
				Best = Volume; BestWeight = Weight;
			}
		}
		return Best ? FMath::Lerp(Default, Best->RoadWidth, BestWeight) : Default;
	}
}
