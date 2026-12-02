#include "Map/TerShantyAreaInfrastructure.h"
#include "Components/SplineComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Map/PCGTerShantyClusters.h"
#include "Map/TerShantyHouse.h"
#include "Map/TerShantyLayout.h"
#include "Map/TerSplineActor.h"
#include "PCGComponent.h"
#include "PCGManagedResource.h"

#include "Landscape.h"
#include "Misc/Paths.h"
#if WITH_EDITOR
#include "Data/PCGSplineData.h"
#include "LandscapeEditLayer.h"
#include "Map/TerSlumRoadGround.h"
#endif

bool UTerSlumAreaRoadLayer::Release(bool bHardRelease, TSet<TSoftObjectPtr<AActor>> &OutActorsToDelete)
{
#if WITH_EDITOR
	if (bHardRelease && LayerGuid.IsValid())
		if (ALandscape *Target = Landscape.Get())
		{
			const int32 Index = Target->GetLayerIndex(LayerGuid);
			if (Index != INDEX_NONE)
				Target->DeleteLayer(Index);
		}
#endif
	return Super::Release(bHardRelease, OutActorsToDelete);
}

void TerShanty::SpawnAreaInfrastructure(UPCGComponent &Component, const UPCGTerShantyClustersSettings &Settings,
                                        const FLayoutInput &Input, const FLayoutResult &Layout,
                                        const TArray<UClass *> &Classes)
{
	AActor *Owner = Component.GetOwner();
	UWorld *World = Owner->GetWorld();
	auto *Managed = NewObject<UPCGManagedActors>(&Component);
	Component.AddToManagedResources(Managed);
	auto Spawn = [&](UClass *Class, const FTransform &Transform) -> AActor *
	{
		if (!Class)
			return nullptr;
		FActorSpawnParameters Params;
		Params.Owner = Owner;
		Params.bDeferConstruction = true;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor *Actor = World->SpawnActor(Class, &Transform, Params);
		if (Actor)
			Managed->GetMutableGeneratedActors().Add(Actor);
		return Actor;
	};
	auto Ground = [&](FVector2D Point) -> TOptional<FVector>
	{
		if (Input.GroundZ)
			if (auto Z = Input.GroundZ(Point.X, Point.Y); Z.IsSet())
				return FVector(Point, Z.GetValue());
		return {};
	};
	auto AddSpline = [&](UClass *Class, const TArray<FVector> &Points, bool Road)
	{
		if (Points.IsEmpty() || (Road && Points.Num() < 2))
			return;
		const FTransform Origin(Points[0]);
		auto *Actor = Cast<ATerSplineActor>(Spawn(Class, Origin));
		if (!Actor)
			return;
		Actor->bStraightSegments = true;
		Actor->Spline->ClearSplinePoints(false);
		bool Closed = Points.Num() > 2 && Points[0].Equals(Points.Last(), 1);
		for (int32 I = 0; I < Points.Num() - int32(Closed); ++I)
		{
			Actor->Spline->AddSplinePoint(Points[I] - Points[0], ESplineCoordinateSpace::Local, false);
			Actor->Spline->SetSplinePointType(I, ESplinePointType::Linear, false);
		}
		Actor->Spline->SetClosedLoop(Closed, true);
		Actor->Spline->bSplineHasBeenEdited = true;
		if (Road && Actor->DefaultSegment.Mesh)
		{
			const FVector Size = Actor->DefaultSegment.Mesh->GetBoundingBox().GetSize();
			const double Width = Actor->DefaultSegment.ForwardAxis == ESplineMeshAxis::X ? Size.Y : Size.X;
			if (Width > 1)
				Actor->DefaultSegment.CrossScale.X =
				    FMath::Max(Settings.AlleyWidth, Settings.MinimumAlleyWidth) / Width;
		}
		Actor->FinishSpawning(Origin);
	};
	const double HalfWidth = FMath::Max(Settings.AlleyWidth, Settings.MinimumAlleyWidth) * .5;
	TArray<FVector2D> PolePositions;
	for (TActorIterator<ATerSplineActor> It(World); It; ++It)
	{
		if (!Settings.PoleLineClass || !It->IsA(Settings.PoleLineClass) || It->GetOwner() == Owner || !It->Spline)
			continue;
		for (int32 I = 0; I < It->Spline->GetNumberOfSplinePoints(); ++I)
			PolePositions.Add(FVector2D(It->Spline->GetLocationAtSplinePoint(I, ESplineCoordinateSpace::World)));
	}
	auto Clear = [&](FVector2D P, double Radius)
	{
		const double Cell = FMath::Max(1., Settings.CellSize);
		const FIntPoint Key(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell));
		for (int32 Dy = -1; Dy <= 1; ++Dy)
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				const FIntPoint K = Key + FIntPoint(Dx, Dy);
				if (Layout.AccessCells.Contains(K) &&
				    FBox2D(FVector2D(K.X, K.Y) * Cell, FVector2D(K.X + 1, K.Y + 1) * Cell).ExpandBy(Radius).IsInside(P))
					return false;
			}
		if (!Input.Zones.ContainsByPredicate([&](const FPolygon2 &Z) { return Z.Contains(P); }))
			return false;
		for (const auto &Z : Input.DetailZones)
			if (Z.Contains(P))
				return false;
		for (const auto &B : Input.Occupied)
			if (B.ExpandBy(Radius).IsInside(P))
				return false;
		for (const auto &H : Layout.Houses)
		{
			FPolygon2 Poly;
			for (auto Q : H.Corners)
				Poly.Points.Add(Q);
			if (Poly.Contains(P))
				return false;
			for (int32 I = 0; I < 4; ++I)
				if (FMath::PointDistToSegmentSquared(FVector(P, 0), FVector(H.Corners[I], 0),
				                                     FVector(H.Corners[(I + 1) % 4], 0)) < Radius * Radius)
					return false;
			if (FMath::PointDistToSegmentSquared(FVector(P, 0), FVector(H.Door.X, H.Door.Y, 0),
			                                     FVector(H.DoorOutside.X, H.DoorOutside.Y, 0)) <
			    FMath::Square(Settings.DoorClearance + Radius))
				return false;
		}
		for (const auto &R : Input.Roads)
			for (int32 I = 1; I < R.Points.Num(); ++I)
				if (FMath::PointDistToSegmentSquared(FVector(P, 0), FVector(R.Points[I - 1], 0),
				                                     FVector(R.Points[I], 0)) < FMath::Square(R.HalfWidth + Radius))
					return false;
		return true;
	};
	TArray<TArray<FVector>> Roads;
	for (const auto &Path : Layout.AlleyPaths)
	{
		TArray<FVector> Road, Poles;
		for (auto P : Path)
		{
			auto V = Ground(P);
			if (!V.IsSet())
			{
				Road.Reset();
				break;
			}
			Road.Add(V.GetValue());
		}
		if (Road.Num() < 2)
			continue;
		// Bridge the classifier setback to the road surface at open branch ends.
		auto JoinRoad = [&](bool AtStart)
		{
			const FVector End = AtStart ? Road[0] : Road.Last();
			const FVector Other = AtStart ? Road[1] : Road[Road.Num() - 2];
			const FVector2D Outward = FVector2D(End - Other).GetSafeNormal();
			double Best = DBL_MAX;
			TOptional<FVector> Join;
			for (const auto &R : Input.Roads)
				for (int32 J = 1; J < R.Points.Num(); ++J)
				{
					const FVector Q = FMath::ClosestPointOnSegment(
					    FVector(FVector2D(End), 0), FVector(R.Points[J - 1], 0), FVector(R.Points[J], 0));
					const FVector2D Delta = FVector2D(Q - End);
					const double D = Delta.Size();
					if (D > R.HalfWidth + Settings.CellSize * 1.5 || D >= Best ||
					    (Delta.GetSafeNormal() | Outward) < .45)
						continue;
					const double Step = D - FMath::Max(0., R.HalfWidth - Settings.RoadClearance) + 10.;
					if (Step <= 0)
						continue;
					Join = Ground(FVector2D(End) + Delta.GetSafeNormal() * Step);
					Best = D;
				}
			if (Join.IsSet())
			{
				if (AtStart)
					Road.Insert(Join.GetValue(), 0);
				else
					Road.Add(Join.GetValue());
			}
		};
		if (!Road[0].Equals(Road.Last(), 1))
		{
			JoinRoad(true);
			JoinRoad(false);
		}
		Roads.Add(MoveTemp(Road));
		double Next = Settings.PoleSpacing * .3, Distance = 0;
		for (int32 I = 1; I < Path.Num(); ++I)
		{
			const FVector2D Axis = (Path[I] - Path[I - 1]).GetSafeNormal(), Normal(-Axis.Y, Axis.X);
			const double Length = (Path[I] - Path[I - 1]).Size();
			while (Next <= Distance + Length)
			{
				const FVector2D Base = Path[I - 1] + Axis * (Next - Distance);
				Next += FMath::Max(500., Settings.PoleSpacing);
				for (double Side : {1., -1.})
				{
					const FVector2D P = Base + Side * (HalfWidth + 40) * Normal;
					if (!Clear(P, 35) || PolePositions.ContainsByPredicate(
					                         [&](FVector2D Q) { return (P - Q).Size() < Settings.PoleSpacing * .45; }))
						continue;
					auto V = Ground(P);
					if (V.IsSet())
					{
						Poles.Add(V.GetValue());
						PolePositions.Add(P);
						break;
					}
				}
			}
			Distance += Length;
		}
		AddSpline(Settings.PoleLineClass, Poles, false);
	}
	bool bStamped = false;
#if WITH_EDITOR
	if (!World->IsGameWorld() && !Roads.IsEmpty())
	{
		FTerSlumRoadGroundOptions Options;
		Options.StampFile =
		    FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Ter/Map/M1_OldCity/Shanty/PCG/SlumRoadStamp.bin"));
		Options.LandscapeLabel = Settings.RoadLandscapeLabel;
		Options.DepthScale = .35;
		Options.EdgeFade = 25;
		Options.EndFade = 25;
		Options.WidthScale = [HalfWidth](const FVector2D &) { return HalfWidth / 1200.; };
		TArray<const UPCGPolyLineData *> Lines;
		for (const auto &Road : Roads)
		{
			TArray<FSplinePoint> Points;
			for (const FVector &V : Road)
				Points.Emplace(float(Points.Num()), V, ESplinePointType::Linear);
			auto *Line = NewObject<UPCGSplineData>();
			Line->Initialize(Points, false, FTransform::Identity);
			Lines.Add(Line);
		}
		ALandscape *Target = nullptr;
		for (TActorIterator<ALandscape> It(World); It; ++It)
			if (It->GetActorLabel() == Options.LandscapeLabel && !It->IsHidden() && !It->IsTemporarilyHiddenInEditor())
			{
				Target = *It;
				break;
			}
		if (Target)
		{
			UTerSlumAreaRoadLayer *Resource = nullptr;
			TArray<TObjectPtr<UPCGManagedResource>> Resources;
			Component.ForEachManagedResource([&](UPCGManagedResource *Resource) { Resources.Add(Resource); });
			for (auto Entry : Resources)
			{
				auto *Candidate = Cast<UTerSlumAreaRoadLayer>(Entry.Get());
				if (Candidate && Candidate->Landscape.Get() == Target &&
				    Target->GetLayerIndex(Candidate->LayerGuid) != INDEX_NONE)
				{
					Resource = Candidate;
					break;
				}
			}
			const FString Prefix = TEXT("SlumRoad_");
			Options.OwnerName = Resource ? Target->GetEditLayer(Resource->LayerGuid)->GetName().ToString() : FString();
			if (Resource)
				Options.OwnerName.RightChopInline(Prefix.Len());
			else
				Options.OwnerName = TEXT("Area_") + FGuid::NewGuid().ToString();
			const FString Report = TerSlumRoadGround::Apply(World, Lines, Options);
			bStamped = Report.StartsWith(TEXT("road: layer=")) && !Report.Contains(TEXT("touched=0 "));
			if (auto *Layer = Target->GetEditLayer(FName(*(Prefix + Options.OwnerName))))
			{
				if (!Resource)
				{
					Resource = NewObject<UTerSlumAreaRoadLayer>(&Component);
					Component.AddToManagedResources(Resource);
				}
				Resource->Landscape = Target;
				Resource->LayerGuid = Layer->GetGuid();
				if (bStamped)
					Resource->MarkAsUsed();
			}
			UE_LOG(LogTemp, Display, TEXT("Slum House Area %s"), *Report);
		}
	}
#endif
	if (!bStamped)
		for (const auto &Road : Roads)
			AddSpline(Settings.AlleyRoadClass, Road, true);
	UClass *Fence = Settings.FenceClass.Get();
	auto *LengthProperty = Fence ? FindFProperty<FNumericProperty>(Fence, TEXT("Length")) : nullptr;
	if (LengthProperty && LengthProperty->IsFloatingPoint())
	{
		const double Tile =
		    FMath::Max(25., LengthProperty->GetFloatingPointPropertyValue(
		                        LengthProperty->ContainerPtrToValuePtr<void>(Fence->GetDefaultObject())));
		for (const auto &Gap : Layout.FrontageGaps)
		{
			const int32 Count = FMath::Max(1, FMath::CeilToInt((Gap.Value - Gap.Key).Size() / Tile));
			for (int32 I = 0; I < Count; ++I)
			{
				FVector2D A = FMath::Lerp(Gap.Key, Gap.Value, double(I) / Count),
				          B = FMath::Lerp(Gap.Key, Gap.Value, double(I + 1) / Count);
				const int32 Samples = FMath::Max(1, FMath::CeilToInt((B - A).Size() / 25.));
				bool Fits = true;
				for (int32 K = 0; K <= Samples && Fits; ++K)
				{
					const auto P = FMath::Lerp(A, B, double(K) / Samples);
					Fits = Clear(P, 28) &&
					       !PolePositions.ContainsByPredicate([&](FVector2D Q) { return (P - Q).Size() < 70; });
					for (const auto &Path : Layout.AlleyPaths)
						for (int32 J = 1; Fits && J < Path.Num(); ++J)
							Fits =
							    FMath::PointDistToSegmentSquared(FVector(P, 0), FVector(Path[J - 1], 0),
							                                     FVector(Path[J], 0)) > FMath::Square(HalfWidth + 28);
				}
				if (!Fits)
					continue;
				auto V = Ground((A + B) * .5);
				if (!V.IsSet())
					continue;
				const FTransform T(FVector(B - A, 0).Rotation(), V.GetValue());
				if (AActor *F = Spawn(Fence, T))
				{
					LengthProperty->SetFloatingPointPropertyValue(LengthProperty->ContainerPtrToValuePtr<void>(F),
					                                              (B - A).Size());
					F->FinishSpawning(T);
				}
			}
		}
	}
	for (const auto &H : Layout.Houses)
	{
		if (!Classes.IsValidIndex(H.TypeIndex))
			continue;
		const FTransform T(FRotator(0, H.Yaw, 0), H.Location);
		if (auto *House = Cast<ATerShantyHouse>(Spawn(Classes[H.TypeIndex], T)))
		{
			House->FoundationDepth = H.Foundation;
			House->FinishSpawning(T);
		}
	}
}
