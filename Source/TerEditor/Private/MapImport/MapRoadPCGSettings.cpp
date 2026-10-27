// Copyright Epic Games, Inc. All Rights Reserved.
#include "MapImport/MapRoadPCGSettings.h"

#include "Map/MapRoadSpline.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGManagedResource.h"
#include "Data/PCGPointData.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"

class FMapRoadPCGElement : public IPCGElement
{
public:
	virtual bool CanExecuteOnlyOnMainThread(FPCGContext* Context) const override { return true; }
	virtual bool IsCacheable(const UPCGSettings* Settings) const override { return false; }
protected:
	virtual bool ExecuteInternal(FPCGContext* Context) const override
	{
		const UMapRoadPCGSettings* Settings = Context->GetInputSettings<UMapRoadPCGSettings>();
		UPCGComponent* Component = Cast<UPCGComponent>(Context->ExecutionSource.GetObject());
		AActor* Generator = Component ? Component->GetOwner() : nullptr;
		if (!Settings || !Generator) { return true; }
		UPCGManagedActors* Resource = NewObject<UPCGManagedActors>(Component);
		Resource->bSupportsReset = false;
		Component->AddToManagedResources(Resource);
		UPCGPointData* Data = NewObject<UPCGPointData>();
		FPCGTaggedData& Output = Context->OutputData.TaggedData.Emplace_GetRef();
		Output.Pin = PCGPinConstants::DefaultOutputLabel;
		Output.Data = Data;
		TArray<TObjectPtr<UStaticMesh>> SegmentMeshes;
		for (int32 I = 0; I < FMath::Min(2, Settings->Meshes.Num()); ++I) { SegmentMeshes.Add(Settings->Meshes[I]); }
		struct FJunction
		{
			FVector Position;
			FVector Direction;
			float Width;
			TSet<int32> Paths;
		};
		TArray<FJunction> Junctions;
		for (int32 Index = 0; Index < Settings->Roads.Num(); ++Index)
		{
			const FMapRoadPath& Path = Settings->Roads[Index];
			if (Path.Points.Num() < 2) { continue; }
			FActorSpawnParameters Params;
			Params.OverrideLevel = Generator->GetLevel();
			Params.ObjectFlags = RF_Transactional;
			AMapRoadSpline* Road = Generator->GetWorld()->SpawnActor<AMapRoadSpline>(AMapRoadSpline::StaticClass(), Settings->MapTransform, Params);
			if (!Road) { continue; }
			Resource->GetMutableGeneratedActors().Add(Road);
			Road->SetActorLabel(FString::Printf(TEXT("MapRoad_PCG_%03d"), Index + 1));
			Road->Tags.Add(TEXT("MapGenerator_PCG_Road"));
			Road->Configure(Path.Points, Path.Widths, SegmentMeshes, Settings->RoadSeed + Index);
			for (int32 End = 0; End < 2; ++End)
			{
				const int32 I = End ? Path.Points.Num()-1 : 0;
				const FVector P = Path.Points[I];
				const float Width = Path.Widths.IsValidIndex(I) ? Path.Widths[I] : 400.f;
				FJunction* Junction = Junctions.FindByPredicate([&](const FJunction& J)
				{ return FVector::DistSquared(P,J.Position) <= FMath::Square(FMath::Max(100.f,FMath::Min(Width,J.Width)*0.25f)); });
				if (!Junction)
				{
					Junction = &Junctions.Emplace_GetRef();
					Junction->Position = P;
					Junction->Direction = (Path.Points[End ? I-1 : 1]-P).GetSafeNormal();
					Junction->Width = Width;
				}
				Junction->Paths.Add(Index);
			}
			for (const FVector& Point : Path.Points)
			{
				FPCGPoint& PCGPoint = Data->GetMutablePoints().Emplace_GetRef();
				PCGPoint.Transform.SetLocation(Settings->MapTransform.TransformPosition(Point));
			}
		}
		if (Settings->Meshes.Num() >= 3 && Settings->Meshes[0] && Settings->Meshes[2])
		{
			int32 Index = 0;
			for (const FJunction& J : Junctions)
			{
				if (J.Paths.Num() < 3) { continue; }
				const FVector Size = Settings->Meshes[2]->GetBoundingBox().GetSize();
				const double Scale = J.Width / Settings->Meshes[0]->GetBoundingBox().GetSize().Y;
				const FVector Half = J.Direction * Size.X * Scale * 0.5;
				FActorSpawnParameters Params;
				Params.OverrideLevel = Generator->GetLevel(); Params.ObjectFlags = RF_Transactional;
				AMapRoadSpline* Road = Generator->GetWorld()->SpawnActor<AMapRoadSpline>(AMapRoadSpline::StaticClass(), Settings->MapTransform, Params);
				if (!Road) { continue; }
				Resource->GetMutableGeneratedActors().Add(Road);
				Road->SetActorLabel(FString::Printf(TEXT("MapRoad_Junction_PCG_%03d"), ++Index));
				Road->Tags.Add(TEXT("MapGenerator_PCG_Road"));
				Road->Configure({J.Position-Half, J.Position+Half},
					{static_cast<float>(Size.Y*Scale),static_cast<float>(Size.Y*Scale)},
					{Settings->Meshes[2]}, Settings->RoadSeed);
			}
		}
		return true;
	}
};

FPCGElementPtr UMapRoadPCGSettings::CreateElement() const
{
	return MakeShared<FMapRoadPCGElement>();
}
