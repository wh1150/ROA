// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/PCGTerShantyClusters.h"

#include "Map/TerShantyDebugDraw.h"
#include "Map/TerShantyAreaInfrastructure.h"
#include "Map/TerShantyLayout.h"
#include "Map/TerSplineActor.h"
#include "Map/TerShantyHouse.h"
#include "Map/TerPCGTypes.h"
#include "LandscapeProxy.h"

#include "Components/SplineComponent.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGPolyLineData.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Metadata/PCGMetadata.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGPin.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Dom/JsonObject.h"
#if WITH_EDITOR
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogTerShanty, Log, All);

namespace TerShantyPins
{
	static const FName Zone(TEXT("Zone"));
	static const FName Roads(TEXT("Roads"));
	static const FName DetailZones(TEXT("DetailZones"));
	static const FName Blocks(TEXT("Blocks"));
	static const FName BlockOutlines(TEXT("BlockOutlines"));
	static const FName AlleyData(TEXT("AlleyData"));
	static const FName Houses(TEXT("Houses"));
	static const FName HouseAnchors(TEXT("HouseAnchors"));
}

#if WITH_EDITOR
FText UPCGTerShantyClustersSettings::GetNodeTooltipText() const
{
	return NSLOCTEXT("TerShantyClusters", "Tooltip", "Irregular shanty blocks and alleys inside the Zone spline, cut by Roads, skipping Detail Zones and manual houses.");
}
#endif

TArray<FPCGPinProperties> UPCGTerShantyClustersSettings::InputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(TerShantyPins::Zone, FPCGDataTypeIdentifier{ EPCGDataType::PolyLine });
	Pins.Emplace(TerShantyPins::Roads, FPCGDataTypeIdentifier{ EPCGDataType::PolyLine });
	Pins.Emplace(TerShantyPins::DetailZones, FPCGDataTypeIdentifier{ EPCGDataType::PolyLine });
	return Pins;
}

TArray<FPCGPinProperties> UPCGTerShantyClustersSettings::OutputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(TerShantyPins::Blocks, FPCGDataTypeIdentifier{ EPCGDataType::Point });
	Pins.Emplace(TerShantyPins::BlockOutlines, FPCGDataTypeIdentifier{ EPCGDataType::Point });
	Pins.Emplace(TerShantyPins::AlleyData, FPCGDataTypeIdentifier{ EPCGDataType::Point });
	Pins.Emplace(TerShantyPins::Houses, FPCGDataTypeIdentifier{ EPCGDataType::Point });
	Pins.Emplace(TerShantyPins::HouseAnchors, FPCGDataTypeIdentifier{ EPCGDataType::Point });
	return Pins;
}

FPCGElementPtr UPCGTerShantyClustersSettings::CreateElement() const
{
	return MakeShared<FPCGTerShantyClustersElement>();
}

namespace
{
	TerShanty::FPolygon2 SamplePolygon(const UPCGPolyLineData* Line, double Step)
	{
		TerShanty::FPolygon2 P;
		const double Len = Line->GetLength();
		const int32 N = FMath::Clamp(FMath::CeilToInt(Len / Step), 8, 4096);
		for (int32 i = 0; i < N; ++i)
		{
			const FVector L = Line->GetLocationAtAlpha((float)i / N);
			P.Points.Add(FVector2D(L.X, L.Y));
		}
		return P;
	}

	TArray<FVector> SampleLine(const UPCGPolyLineData* Line, double Step)
	{
		TArray<FVector> Out;
		const double Len = Line->GetLength();
		const int32 N = FMath::Clamp(FMath::CeilToInt(Len / Step), 1, 8192);
		for (int32 i = 0; i <= N; ++i) Out.Add(Line->GetLocationAtAlpha((float)i / N));
		return Out;
	}

	/** Road width of the Ter spline road whose spline starts where this data starts (0 if not found). */
	double FindRoadWidth(UWorld* World, const FVector& FirstPoint)
	{
		for (TActorIterator<ATerSplineActor> It(World); It; ++It)
		{
			const ATerSplineActor* A = *It;
			if (!A->Spline || A->Spline->GetNumberOfSplinePoints() == 0) continue;
			if (FVector::Dist2D(A->Spline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::World), FirstPoint) > 50.0) continue;
			const FTerSplineSegmentStyle& S = A->DefaultSegment;
			if (!S.Mesh) return 0.0;
			const FVector Size = S.Mesh->GetBoundingBox().GetSize();
			const double Across = S.ForwardAxis == ESplineMeshAxis::X ? Size.Y : Size.X;
			return Across * S.CrossScale.X * A->GetActorScale3D().Y;
		}
		return 0.0;
	}

	template <typename T>
	FPCGMetadataAttribute<T>* Attr(UPCGBasePointData* D, const TCHAR* Name, const T& Default)
	{
		return D->Metadata->CreateAttribute<T>(FName(Name), Default, false, true);
	}

	UPCGBasePointData* NewPoints(FPCGContext* Context, int32 Num)
	{
		UPCGBasePointData* D = FPCGContext::NewPointData_AnyThread(Context);
		D->SetNumPoints(Num);
		D->AllocateProperties(EPCGPointNativeProperties::Transform | EPCGPointNativeProperties::BoundsMin | EPCGPointNativeProperties::BoundsMax
			| EPCGPointNativeProperties::Seed | EPCGPointNativeProperties::MetadataEntry);
		return D;
	}
}

bool FPCGTerShantyClustersElement::ExecuteInternal(FPCGContext* Context) const
{
	const UPCGTerShantyClustersSettings* Settings = Context->GetInputSettings<UPCGTerShantyClustersSettings>();
	check(Settings);
	UPCGComponent* PCGComp = Cast<UPCGComponent>(Context->ExecutionSource.Get());
	AActor* Owner = PCGComp ? PCGComp->GetOwner() : nullptr;
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;

	TerShanty::FLayoutInput In;
	double ZSum = 0; int32 ZN = 0;
	for (const FPCGTaggedData& D : Context->InputData.GetInputsByPin(TerShantyPins::Zone))
	{
		if (const UPCGPolyLineData* L = Cast<UPCGPolyLineData>(D.Data))
		{
			TerShanty::FPolygon2 P = SamplePolygon(L, 100.0);
			if (P.Points.Num() >= 3) In.Zones.Add(MoveTemp(P));
			for (const FVector& V : SampleLine(L, 1000.0)) { ZSum += V.Z; ++ZN; }
		}
	}
	In.ZoneZ = ZN ? ZSum / ZN : 0.0;
	for (const FPCGTaggedData& D : Context->InputData.GetInputsByPin(TerShantyPins::DetailZones))
	{
		if (const UPCGPolyLineData* L = Cast<UPCGPolyLineData>(D.Data))
		{
			TerShanty::FPolygon2 P = SamplePolygon(L, 100.0);
			if (P.Points.Num() >= 3) In.DetailZones.Add(MoveTemp(P));
		}
	}
	FBox2D ZoneBox(ForceInit);
	for (const TerShanty::FPolygon2& Z : In.Zones) ZoneBox += Z.Bounds();
	for (const FPCGTaggedData& D : Context->InputData.GetInputsByPin(TerShantyPins::Roads))
	{
		if (const UPCGPolyLineData* L = Cast<UPCGPolyLineData>(D.Data))
		{
			const TArray<FVector> Pts = SampleLine(L, 100.0);
			if (Pts.Num() < 2) continue;
			double Width = World ? FindRoadWidth(World, Pts[0]) : 0.0;
			if (Width <= 0.0) Width = Settings->RoadDefaultWidth;
			TerShanty::FPolyline2 R;
			R.HalfWidth = Width * 0.5 + Settings->RoadClearance;
			for (const FVector& V : Pts) R.Points.Add(FVector2D(V.X, V.Y));
			In.Roads.Add(MoveTemp(R));
		}
	}

	// Manual houses: World Partition descriptors carry the bounds of unloaded actors too, so nothing is force-loaded
	// and the mask does not depend on what happens to be loaded (same input -> same result).
	int32 NumOccupied = 0;
#if WITH_EDITOR
	if (World && ZoneBox.bIsValid && Settings->OccupiedLabelPrefixes.Num())
	{
		const FBox2D Query = ZoneBox.ExpandBy(2000.0);
		auto Wanted = [Settings](const FString& Label)
		{
			for (const FString& P : Settings->OccupiedLabelPrefixes) if (Label.StartsWith(P)) return true;
			return false;
		};
		if (UWorldPartition* WP = World->GetWorldPartition())
		{
			FWorldPartitionHelpers::ForEachActorDescInstance(WP, AActor::StaticClass(), [&](const FWorldPartitionActorDescInstance* Desc)
			{
				const FBox B = Desc->GetEditorBounds();
				if (!B.IsValid) return true;
				const FBox2D B2(FVector2D(B.Min), FVector2D(B.Max));
				if (!B2.Intersect(Query)) return true;
				if (!Wanted(Desc->GetActorLabelString())) return true;
				In.Occupied.Add(B2);
				return true;
			});
		}
		else
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (!Wanted(It->GetActorLabel())) continue;
				const FBox B = It->GetComponentsBoundingBox(true);
				const FBox2D B2(FVector2D(B.Min), FVector2D(B.Max));
				if (B.IsValid && B2.Intersect(Query)) In.Occupied.Add(B2);
			}
		}
		NumOccupied = In.Occupied.Num();
	}
#endif

	if (Settings->bGenerateAreaInfrastructure && World)
    {
        for (TActorIterator<ATerShantyHouse> It(World); It; ++It)
        {
            if (It->GetOwner() == Owner) continue;
            FBox Local(ForceInit); FVector2D Front; FVector Door,Wire;
            if (!ATerShantyHouse::GetBlueprintLayout(It->GetClass(),Local,Front,Door,Wire)) continue;
            const FBox Bounds=Local.TransformBy(It->GetActorTransform());
            FBox2D XY(FVector2D(Bounds.Min),FVector2D(Bounds.Max));
            if (XY.Intersect(ZoneBox)) In.Occupied.Add(XY);
        }
    }

    // Resolve the footprint and anchors in DataTable row order to preserve seeded placement.
	struct FRowInfo { FString ActorClass; FString HouseType; bool bActor = false; FBox Bounds; };
	TArray<FRowInfo> Rows; TArray<UClass*> Classes;
	if (Settings->bPlaceHouses)
	{
		{
			int32 Index = 0;
			auto AddRow = [&](const FName&, const FTerPCGBuildingRow& Row)
			{
				UClass* Cls = Row.ActorClass.TryLoadClass<ATerShantyHouse>();
				const ATerShantyHouse* Cdo = Cls ? Cls->GetDefaultObject<ATerShantyHouse>() : nullptr;
				const UTerShantyHouseType* Type = Cdo ? Cdo->HouseType.Get() : nullptr;
				if (!Cdo || Row.Weight <= 0.0) return;
				FBox Bounds(ForceInit);
				FVector2D Front;
				FVector Door, Wire;
				if (!ATerShantyHouse::GetBlueprintLayout(Cls, Bounds, Front, Door, Wire))
				{
					if (!Type || !Type->LocalBounds.IsValid) return;
					Bounds = Type->LocalBounds;
					Type->ResolveAnchors(Front, Door, Wire);
				}
				TerShanty::FHouseTypeInfo Info;
				Info.Index = Index++;
				Info.Footprint = FBox2D(FVector2D(Bounds.Min), FVector2D(Bounds.Max));
				Info.Front = Front; Info.Door = Door; Info.DropWire = Wire; Info.Weight = Row.Weight;
				In.HouseTypes.Add(Info);
				Classes.Add(Cls);
                Rows.Add({ Row.ActorClass.ToString(), Type ? FSoftObjectPath(Type).ToString() : FString(), Row.bSpawnAsActor, Bounds });
            };
            if (!Settings->AreaHouses.IsEmpty())
            {
                for (const auto& Class : Settings->AreaHouses)
                {
                    FTerPCGBuildingRow Row;
                    Row.ActorClass = FSoftClassPath(Class.Get()); Row.Weight = 1; Row.bSpawnAsActor=true;
                    AddRow(NAME_None,Row);
                }
            }
            else if (const UDataTable* Table = Settings->HouseTable.LoadSynchronous())
                Table->ForeachRow<FTerPCGBuildingRow>(TEXT("TerShantyClusters"),AddRow);
		}
		if (World)
		{
			// Landscape height under a point: the first landscape hit of a vertical trace (houses and props are ignored).
			In.GroundZ = [World](double X, double Y) -> TOptional<double>
			{
				TArray<FHitResult> Hits;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(TerShantyGround), true);
				World->LineTraceMultiByObjectType(Hits, FVector(X, Y, 200000.0), FVector(X, Y, -200000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
				for (const FHitResult& H : Hits)
				{
					if (H.GetActor() && H.GetActor()->IsA<ALandscapeProxy>()) return H.ImpactPoint.Z;
				}
				return TOptional<double>();
			};
		}
	}

	TerShanty::FLayoutParams P;
	P.bGenerateAreaInfrastructure = Settings->bGenerateAreaInfrastructure;
	P.Seed = Settings->LayoutSeed;
	P.CellSize = Settings->CellSize;
	P.ClusterSpacing = Settings->ClusterSpacing;
	P.ClusterSizeJitter = Settings->ClusterSizeJitter;
	P.BlockShapeIrregularity = Settings->BlockShapeIrregularity;
	P.AlleyWidth = Settings->AlleyWidth;
	P.MinimumAlleyWidth = Settings->MinimumAlleyWidth;
	P.MinimumBlockArea = Settings->MinimumBlockArea * 1e4;
	P.MinimumBlockWidth = Settings->MinimumBlockWidth;
	P.EdgeAlley = Settings->bEdgeAlley ? 1.0 : 0.0;
	P.bPlaceHouses = Settings->bPlaceHouses && In.HouseTypes.Num() > 0;
	P.HouseCountMin = FMath::Min(Settings->HouseCountMin, Settings->HouseCountMax);
	P.HouseCountMax = FMath::Max(Settings->HouseCountMin, Settings->HouseCountMax);
	P.MinimumHouseSpacing = Settings->MinimumHouseSpacing;
	P.HouseRoadSetback = Settings->HouseRoadSetback;
	P.HouseRotationJitter = Settings->HouseRotationJitter;
	P.FenceOffset = Settings->FenceOffset;
	P.DoorClearance = Settings->DoorClearance;
	P.MaxHouseSlope = Settings->MaxHouseSlope;
	P.MaxFoundationHeight = Settings->MaxFoundationHeight;
	P.AccessMode = Settings->AccessMode;

	const int32 Debug = Settings->DebugDrawMode;
	const TerShanty::FLayoutResult R = TerShanty::BuildLayout(In, P, (Debug & (int32)ETerShantyDebug::Mask) != 0);
	if (Settings->bGenerateAreaInfrastructure && PCGComp && World) TerShanty::SpawnAreaInfrastructure(*PCGComp, *Settings, In, R, Classes);
    const double Z = In.ZoneZ;

	// ---- Blocks
	{
		UPCGBasePointData* D = NewPoints(Context, R.Blocks.Num());
		auto ClusterId = Attr<int32>(D, TEXT("ClusterId"), 0);
		auto AreaId = Attr<int32>(D, TEXT("AreaId"), 0);
		auto AreaM2 = Attr<double>(D, TEXT("AreaM2"), 0.0);
		auto Inscribed = Attr<double>(D, TEXT("InscribedRadius"), 0.0);
		auto Access = Attr<bool>(D, TEXT("bAccessible"), false);
		auto Verts = Attr<int32>(D, TEXT("OutlineVertices"), 0);
		auto Tr = D->GetTransformValueRange(); auto Mn = D->GetBoundsMinValueRange(); auto Mx = D->GetBoundsMaxValueRange();
		auto Sd = D->GetSeedValueRange(); auto Ek = D->GetMetadataEntryValueRange();
		for (int32 i = 0; i < R.Blocks.Num(); ++i)
		{
			const TerShanty::FBlock& B = R.Blocks[i];
			Tr[i] = FTransform(FVector(B.Centroid, Z));
			Mn[i] = FVector(-B.InscribedRadius, -B.InscribedRadius, -100); Mx[i] = FVector(B.InscribedRadius, B.InscribedRadius, 100);
			Sd[i] = B.ClusterId;
			Ek[i] = D->Metadata->AddEntry();
			ClusterId->SetValue(Ek[i], B.ClusterId); AreaId->SetValue(Ek[i], B.AreaId); AreaM2->SetValue(Ek[i], B.AreaCm2 / 1e4);
			Inscribed->SetValue(Ek[i], B.InscribedRadius); Access->SetValue(Ek[i], B.bAccessible); Verts->SetValue(Ek[i], B.Outline.Points.Num());
		}
		Context->OutputData.TaggedData.Emplace_GetRef().Data = D;
		Context->OutputData.TaggedData.Last().Pin = TerShantyPins::Blocks;
	}
	// ---- BlockOutlines
	{
		int32 Num = 0;
		for (const TerShanty::FBlock& B : R.Blocks) Num += B.Outline.Points.Num();
		UPCGBasePointData* D = NewPoints(Context, Num);
		auto ClusterId = Attr<int32>(D, TEXT("ClusterId"), 0);
		auto Index = Attr<int32>(D, TEXT("VertexIndex"), 0);
		auto Tr = D->GetTransformValueRange(); auto Mn = D->GetBoundsMinValueRange(); auto Mx = D->GetBoundsMaxValueRange();
		auto Sd = D->GetSeedValueRange(); auto Ek = D->GetMetadataEntryValueRange();
		int32 k = 0;
		for (const TerShanty::FBlock& B : R.Blocks)
		{
			for (int32 v = 0; v < B.Outline.Points.Num(); ++v, ++k)
			{
				Tr[k] = FTransform(FVector(B.Outline.Points[v], Z));
				Mn[k] = FVector(-25); Mx[k] = FVector(25);
				Sd[k] = (int32)TerShanty::HashCell(B.ClusterId, v, 0, 41);
				Ek[k] = D->Metadata->AddEntry();
				ClusterId->SetValue(Ek[k], B.ClusterId); Index->SetValue(Ek[k], v);
			}
		}
		Context->OutputData.TaggedData.Emplace_GetRef().Data = D;
		Context->OutputData.TaggedData.Last().Pin = TerShantyPins::BlockOutlines;
	}
	// ---- AlleyData
	{
		UPCGBasePointData* D = NewPoints(Context, R.AlleyCenters.Num());
		auto AlleyId = Attr<int32>(D, TEXT("AlleyId"), 0);
		auto RoadConn = Attr<bool>(D, TEXT("bRoadConnected"), false);
		auto Junction = Attr<bool>(D, TEXT("bJunction"), false);
		auto Width = Attr<double>(D, TEXT("Width"), 0.0);
		auto Tr = D->GetTransformValueRange(); auto Mn = D->GetBoundsMinValueRange(); auto Mx = D->GetBoundsMaxValueRange();
		auto Sd = D->GetSeedValueRange(); auto Ek = D->GetMetadataEntryValueRange();
		const double HW = FMath::Max(Settings->AlleyWidth, Settings->MinimumAlleyWidth) * 0.5;
		for (int32 i = 0; i < R.AlleyCenters.Num(); ++i)
		{
			const TerShanty::FAlleyCell& A = R.AlleyCenters[i];
			Tr[i] = FTransform(FVector(A.Position, Z));
			Mn[i] = FVector(-HW, -HW, -50); Mx[i] = FVector(HW, HW, 50);
			Sd[i] = i;
			Ek[i] = D->Metadata->AddEntry();
			AlleyId->SetValue(Ek[i], A.AlleyId); RoadConn->SetValue(Ek[i], A.bRoadConnected); Junction->SetValue(Ek[i], A.bJunction);
			Width->SetValue(Ek[i], HW * 2.0);
		}
		Context->OutputData.TaggedData.Emplace_GetRef().Data = D;
		Context->OutputData.TaggedData.Last().Pin = TerShantyPins::AlleyData;
	}
	// ---- Houses (one point per house: transform, footprint bounds, type, door, drop wire anchor)
	{
		UPCGBasePointData* D = NewPoints(Context, R.Houses.Num());
		auto HouseId = Attr<int32>(D, TEXT("HouseId"), 0);
		auto ClusterId = Attr<int32>(D, TEXT("ClusterId"), 0);
		auto HouseType = Attr<FString>(D, TEXT("HouseType"), FString());
		auto ActorClass = Attr<FString>(D, TEXT("ActorClass"), FString());
		auto SpawnAsActor = Attr<bool>(D, TEXT("bSpawnAsActor"), false);
		auto Foundation = Attr<double>(D, TEXT("FoundationDepth"), 0.0);
		auto Door = Attr<FVector>(D, TEXT("DoorLocation"), FVector::ZeroVector);
		auto Wire = Attr<FVector>(D, TEXT("DropWireAnchor"), FVector::ZeroVector);
		auto Access = Attr<bool>(D, TEXT("bAccessible"), false);
		auto Tr = D->GetTransformValueRange(); auto Mn = D->GetBoundsMinValueRange(); auto Mx = D->GetBoundsMaxValueRange();
		auto Sd = D->GetSeedValueRange(); auto Ek = D->GetMetadataEntryValueRange();
		for (int32 i = 0; i < R.Houses.Num(); ++i)
		{
			const TerShanty::FHouse& Hs = R.Houses[i];
			const FRowInfo& Row = Rows[Hs.TypeIndex];
			Tr[i] = FTransform(FRotator(0, Hs.Yaw, 0), Hs.Location);
			Mn[i] = Row.Bounds.Min; Mx[i] = Row.Bounds.Max;
			Sd[i] = Hs.HouseId;
			Ek[i] = D->Metadata->AddEntry();
			HouseId->SetValue(Ek[i], Hs.HouseId); ClusterId->SetValue(Ek[i], Hs.ClusterId);
			HouseType->SetValue(Ek[i], Row.HouseType); ActorClass->SetValue(Ek[i], Row.ActorClass); SpawnAsActor->SetValue(Ek[i], Row.bActor);
			Foundation->SetValue(Ek[i], Hs.Foundation); Door->SetValue(Ek[i], Hs.Door); Wire->SetValue(Ek[i], Hs.DropWire);
			Access->SetValue(Ek[i], Hs.bAccessible);
		}
		Context->OutputData.TaggedData.Emplace_GetRef().Data = D;
		Context->OutputData.TaggedData.Last().Pin = TerShantyPins::Houses;
	}
	// ---- HouseAnchors (one point per house at its drop wire anchor; for the wire generator)
	{
		UPCGBasePointData* D = NewPoints(Context, R.Houses.Num());
		auto HouseId = Attr<int32>(D, TEXT("HouseId"), 0);
		auto ClusterId = Attr<int32>(D, TEXT("ClusterId"), 0);
		auto Tr = D->GetTransformValueRange(); auto Mn = D->GetBoundsMinValueRange(); auto Mx = D->GetBoundsMaxValueRange();
		auto Sd = D->GetSeedValueRange(); auto Ek = D->GetMetadataEntryValueRange();
		for (int32 i = 0; i < R.Houses.Num(); ++i)
		{
			const TerShanty::FHouse& Hs = R.Houses[i];
			Tr[i] = FTransform(FRotator(0, Hs.Yaw, 0), Hs.DropWire);
			Mn[i] = FVector(-10); Mx[i] = FVector(10);
			Sd[i] = Hs.HouseId;
			Ek[i] = D->Metadata->AddEntry();
			HouseId->SetValue(Ek[i], Hs.HouseId); ClusterId->SetValue(Ek[i], Hs.ClusterId);
		}
		Context->OutputData.TaggedData.Emplace_GetRef().Data = D;
		Context->OutputData.TaggedData.Last().Pin = TerShantyPins::HouseAnchors;
	}

	const TerShanty::FLayoutStats& S = R.Stats;
	UE_LOG(LogTerShanty, Log, TEXT("%s: grid %dx%d, free %d road %d detail %d occupied %d (%d boxes), areas %d, centres %d, blocks %d (dropped %d, merged %d), alley cells %d in %d networks (%d without road), inaccessible blocks %d, %.1f ms; houses %d / target %d (blocks met %d of %d with houses), fails fit %d slope %d foundation %d ground %d access %d, %.1f ms"),
		Owner ? *Owner->GetActorNameOrLabel() : TEXT("?"), S.GridW, S.GridH, S.FreeCells, S.RoadCells, S.DetailCells, S.OccupiedCells, NumOccupied,
		S.Areas, S.Centers, S.Blocks, S.DroppedBlocks, S.MergedClusters, S.AlleyCells, S.AlleyComponents, S.IsolatedAlleyComponents, S.InaccessibleBlocks, S.Milliseconds,
		S.Houses, S.HouseTargetSum, S.BlocksTargetMet, S.BlocksWithHouses, S.FailFit, S.FailSlope, S.FailFoundation, S.FailNoGround, S.FailAccess, S.HouseMilliseconds);

#if WITH_EDITOR
	if (!Settings->DebugExportPath.IsEmpty())
	{
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		auto PolyJson = [](const TerShanty::FPolygon2& Pg)
		{
			TArray<TSharedPtr<FJsonValue>> A;
			for (const FVector2D& V : Pg.Points) { TArray<TSharedPtr<FJsonValue>> XY{ MakeShared<FJsonValueNumber>(V.X), MakeShared<FJsonValueNumber>(V.Y) }; A.Add(MakeShared<FJsonValueArray>(XY)); }
			return MakeShared<FJsonValueArray>(A);
		};
		TArray<TSharedPtr<FJsonValue>> Blocks;
		for (const TerShanty::FBlock& B : R.Blocks)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("ClusterId"), B.ClusterId); O->SetNumberField(TEXT("AreaId"), B.AreaId);
			O->SetNumberField(TEXT("AreaM2"), B.AreaCm2 / 1e4); O->SetNumberField(TEXT("Inscribed"), B.InscribedRadius);
			O->SetBoolField(TEXT("Accessible"), B.bAccessible);
			O->SetArrayField(TEXT("Center"), { MakeShared<FJsonValueNumber>(B.Center.X), MakeShared<FJsonValueNumber>(B.Center.Y) });
			O->SetField(TEXT("Outline"), PolyJson(B.Outline));
			Blocks.Add(MakeShared<FJsonValueObject>(O));
		}
		Root->SetArrayField(TEXT("Blocks"), Blocks);
		TArray<TSharedPtr<FJsonValue>> Al;
		for (const TerShanty::FAlleyCell& A : R.AlleyCenters)
		{
			Al.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(A.Position.X), MakeShared<FJsonValueNumber>(A.Position.Y),
				MakeShared<FJsonValueNumber>(A.AlleyId), MakeShared<FJsonValueNumber>(A.bRoadConnected ? 1 : 0), MakeShared<FJsonValueNumber>(A.bJunction ? 1 : 0) }));
		}
		Root->SetArrayField(TEXT("Alleys"), Al);
		auto Polys = [&](const TCHAR* Name, const TArray<TerShanty::FPolygon2>& L)
		{
			TArray<TSharedPtr<FJsonValue>> A; for (const auto& Pg : L) A.Add(PolyJson(Pg)); Root->SetArrayField(Name, A);
		};
		Polys(TEXT("Zones"), In.Zones); Polys(TEXT("Detail"), In.DetailZones);
		Polys(TEXT("RoadMask"), R.RoadMaskOutlines); Polys(TEXT("DetailMask"), R.DetailMaskOutlines); Polys(TEXT("OccupiedMask"), R.OccupiedMaskOutlines);
		TArray<TSharedPtr<FJsonValue>> Roads;
		for (const auto& Rd : In.Roads)
		{
			TerShanty::FPolygon2 Tmp; Tmp.Points = Rd.Points; TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("HalfWidth"), Rd.HalfWidth); O->SetField(TEXT("Points"), PolyJson(Tmp)); Roads.Add(MakeShared<FJsonValueObject>(O));
		}
		Root->SetArrayField(TEXT("Roads"), Roads);
		TArray<TSharedPtr<FJsonValue>> Occ;
		for (const FBox2D& Bx : In.Occupied) Occ.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(Bx.Min.X), MakeShared<FJsonValueNumber>(Bx.Min.Y), MakeShared<FJsonValueNumber>(Bx.Max.X), MakeShared<FJsonValueNumber>(Bx.Max.Y) }));
		Root->SetArrayField(TEXT("OccupiedBoxes"), Occ);
		TArray<TSharedPtr<FJsonValue>> Dr;
		for (const FVector2D& V : R.DroppedCenters) Dr.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(V.X), MakeShared<FJsonValueNumber>(V.Y) }));
		Root->SetArrayField(TEXT("Dropped"), Dr);
		TArray<TSharedPtr<FJsonValue>> Hj;
		for (const TerShanty::FHouse& Hs : R.Houses)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("Id"), Hs.HouseId); O->SetNumberField(TEXT("Cluster"), Hs.ClusterId); O->SetNumberField(TEXT("Type"), Hs.TypeIndex);
			O->SetNumberField(TEXT("Yaw"), Hs.Yaw); O->SetNumberField(TEXT("Z"), Hs.Location.Z); O->SetNumberField(TEXT("Foundation"), Hs.Foundation);
			O->SetBoolField(TEXT("Access"), Hs.bAccessible); O->SetNumberField(TEXT("Steps"), Hs.AccessSteps);
			TerShanty::FPolygon2 Fp; for (const FVector2D& V : Hs.Corners) Fp.Points.Add(V);
			O->SetField(TEXT("Footprint"), PolyJson(Fp));
			O->SetArrayField(TEXT("Door"), { MakeShared<FJsonValueNumber>(Hs.Door.X), MakeShared<FJsonValueNumber>(Hs.Door.Y) });
			O->SetArrayField(TEXT("DoorOut"), { MakeShared<FJsonValueNumber>(Hs.DoorOutside.X), MakeShared<FJsonValueNumber>(Hs.DoorOutside.Y) });
			O->SetArrayField(TEXT("Wire"), { MakeShared<FJsonValueNumber>(Hs.DropWire.X), MakeShared<FJsonValueNumber>(Hs.DropWire.Y), MakeShared<FJsonValueNumber>(Hs.DropWire.Z) });
			Hj.Add(MakeShared<FJsonValueObject>(O));
		}
		Root->SetArrayField(TEXT("Houses"), Hj);
		TArray<TSharedPtr<FJsonValue>> Fj;
		for (const TerShanty::FFailedHouse& Fh : R.FailedHouses)
			Fj.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(Fh.P.X), MakeShared<FJsonValueNumber>(Fh.P.Y), MakeShared<FJsonValueNumber>((int32)Fh.Reason) }));
		Root->SetArrayField(TEXT("FailedHouses"), Fj);
		TArray<TSharedPtr<FJsonValue>> Bt;
		for (const TerShanty::FBlock& B : R.Blocks)
			Bt.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(B.ClusterId), MakeShared<FJsonValueNumber>(B.HouseTarget), MakeShared<FJsonValueNumber>(B.HousesPlaced), MakeShared<FJsonValueNumber>(B.AreaCm2 / 1e4) }));
		Root->SetArrayField(TEXT("BlockHouses"), Bt);
		TSharedRef<FJsonObject> St = MakeShared<FJsonObject>();
		St->SetNumberField(TEXT("Blocks"), S.Blocks); St->SetNumberField(TEXT("Dropped"), S.DroppedBlocks); St->SetNumberField(TEXT("Merged"), S.MergedClusters);
		St->SetNumberField(TEXT("Centers"), S.Centers); St->SetNumberField(TEXT("Areas"), S.Areas); St->SetNumberField(TEXT("AlleyNetworks"), S.AlleyComponents);
		St->SetNumberField(TEXT("IsolatedAlleyNetworks"), S.IsolatedAlleyComponents); St->SetNumberField(TEXT("Inaccessible"), S.InaccessibleBlocks);
		St->SetNumberField(TEXT("Ms"), S.Milliseconds); St->SetNumberField(TEXT("HouseMs"), S.HouseMilliseconds);
		St->SetNumberField(TEXT("Houses"), S.Houses); St->SetNumberField(TEXT("HouseTarget"), S.HouseTargetSum); St->SetNumberField(TEXT("BlocksTargetMet"), S.BlocksTargetMet);
		St->SetNumberField(TEXT("BlocksWithHouses"), S.BlocksWithHouses); St->SetNumberField(TEXT("FailFit"), S.FailFit); St->SetNumberField(TEXT("FailSlope"), S.FailSlope);
		St->SetNumberField(TEXT("FailFoundation"), S.FailFoundation); St->SetNumberField(TEXT("FailNoGround"), S.FailNoGround); St->SetNumberField(TEXT("FailAccess"), S.FailAccess); St->SetNumberField(TEXT("FreeCells"), S.FreeCells); St->SetNumberField(TEXT("AlleyCells"), S.AlleyCells);
		Root->SetObjectField(TEXT("Stats"), St);
		FString Text;
		const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Text);
		FJsonSerializer::Serialize(Root, W);
		FFileHelper::SaveStringToFile(Text, *Settings->DebugExportPath);
	}
#endif

	// ---- Debug overlay (editor only, transient, replaced on every run)
	if (UTerShantyDebugDrawComponent* Dbg = UTerShantyDebugDrawComponent::FindOrCreate(Owner))
	{
		TArray<UTerShantyDebugDrawComponent::FLine> Lines;
		TArray<UTerShantyDebugDrawComponent::FText> Texts;
		const double LZ = Z + 60.0;
		auto Poly = [&](const TerShanty::FPolygon2& Pg, const FColor& C, float Th)
		{
			for (int32 i = 0, j = Pg.Points.Num() - 1; i < Pg.Points.Num(); j = i++)
				Lines.Add({ FVector(Pg.Points[j], LZ), FVector(Pg.Points[i], LZ), C, Th });
		};
		if (Debug & (int32)ETerShantyDebug::Mask)
		{
			for (const auto& Pg : R.UsableOutlines) Poly(Pg, FColor(60, 200, 60), 6.f);
			for (const auto& Pg : R.RoadMaskOutlines) Poly(Pg, FColor(150, 150, 150), 6.f);
			for (const auto& Pg : R.DetailMaskOutlines) Poly(Pg, FColor(230, 40, 40), 6.f);
			for (const auto& Pg : R.OccupiedMaskOutlines) Poly(Pg, FColor(255, 140, 0), 6.f);
		}
		if (Debug & (int32)ETerShantyDebug::Blocks)
		{
			for (const TerShanty::FBlock& B : R.Blocks) Poly(B.Outline, B.bAccessible ? FColor(40, 120, 255) : FColor(255, 0, 255), 14.f);
		}
		if (Debug & (int32)ETerShantyDebug::Centers)
		{
			for (const TerShanty::FBlock& B : R.Blocks)
			{
				const FVector C(B.Center, LZ);
				Lines.Add({ C - FVector(80, 0, 0), C + FVector(80, 0, 0), FColor::White, 10.f });
				Lines.Add({ C - FVector(0, 80, 0), C + FVector(0, 80, 0), FColor::White, 10.f });
				Lines.Add({ C, C + FVector(0, 0, 300), FColor::White, 6.f });
			}
			for (const FVector2D& Dc : R.DroppedCenters)
			{
				const FVector C(Dc, LZ);
				Lines.Add({ C - FVector(60, 60, 0), C + FVector(60, 60, 0), FColor(255, 60, 60), 8.f });
				Lines.Add({ C - FVector(60, -60, 0), C + FVector(60, -60, 0), FColor(255, 60, 60), 8.f });
			}
		}
		if (Debug & (int32)ETerShantyDebug::Alleys)
		{
			for (const TerShanty::FAlleyCell& A : R.AlleyCenters)
			{
				const FVector C(A.Position, LZ);
				const FColor Col = A.bJunction ? FColor(0, 255, 255) : (A.bRoadConnected ? FColor(255, 220, 0) : FColor(255, 40, 40));
				const double H = A.bJunction ? 70.0 : 35.0;
				Lines.Add({ C - FVector(H, 0, 0), C + FVector(H, 0, 0), Col, 8.f });
				Lines.Add({ C - FVector(0, H, 0), C + FVector(0, H, 0), Col, 8.f });
			}
		}
		if (Debug & (int32)ETerShantyDebug::Houses)
		{
			for (const TerShanty::FHouse& Hs : R.Houses)
			{
				const double HZ = Hs.Location.Z + 40.0;
				for (int32 k = 0; k < 4; ++k) Lines.Add({ FVector(Hs.Corners[k], HZ), FVector(Hs.Corners[(k + 1) % 4], HZ), FColor(255, 255, 255), 8.f });
				Lines.Add({ FVector(FVector2D(Hs.Door), HZ), FVector(FVector2D(Hs.DoorOutside), HZ), FColor(0, 255, 0), 12.f });
				Lines.Add({ Hs.DropWire, Hs.DropWire + FVector(0, 0, 120), FColor(0, 200, 255), 10.f });
			}
			for (const TerShanty::FFailedHouse& Fh : R.FailedHouses)
			{
				const FColor Col = Fh.Reason == TerShanty::EHouseFail::Access ? FColor(255, 0, 255) : FColor(255, 60, 0);
				const FVector C(Fh.P, LZ);
				Lines.Add({ C - FVector(120, 120, 0), C + FVector(120, 120, 0), Col, 10.f });
				Lines.Add({ C - FVector(120, -120, 0), C + FVector(120, -120, 0), Col, 10.f });
			}
		}
		if (Debug & (int32)ETerShantyDebug::Ids)
		{
			for (const TerShanty::FBlock& B : R.Blocks)
			{
				Texts.Add({ FString::Printf(TEXT("C%d A%d\n%.0f m2  %d/%d"), B.ClusterId % 100000, B.AreaId % 1000, B.AreaCm2 / 1e4, B.HousesPlaced, B.HouseTarget), FVector(B.Centroid, LZ + 350.0),
					B.bAccessible ? FColor::White : FColor(255, 0, 255) });
			}
			if (In.Zones.Num())
			{
				const FBox2D ZB = In.Zones[0].Bounds();
				Texts.Add({ FString::Printf(TEXT("blocks %d  dropped %d  merged %d  alley nets %d (isolated %d)  no-access %d  %.0f ms"),
					S.Blocks, S.DroppedBlocks, S.MergedClusters, S.AlleyComponents, S.IsolatedAlleyComponents, S.InaccessibleBlocks, S.Milliseconds),
					FVector(ZB.GetCenter().X, ZB.Max.Y, LZ + 800.0), FColor::Yellow });
			}
		}
		Dbg->SetOverlay(MoveTemp(Lines), MoveTemp(Texts));
	}
	return true;
}
