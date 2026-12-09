#include "Map/PCGTerSlumCorridor.h"
#include "Map/TerShantyHouse.h"
#include "Map/TerSlumRoadGround.h"
#include "Map/TerSlumRoadWidthVolume.h"
#include "Misc/Paths.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGPolyLineData.h"
#include "Metadata/PCGMetadata.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGPin.h"
#include "LandscapeProxy.h"
#include "Engine/World.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Components/BoxComponent.h"
#include "Components/ArrowComponent.h"
#include "Misc/FileHelper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

TArray<FPCGPinProperties> UPCGTerSlumCorridorSettings::InputPinProperties() const
{
	return {FPCGPinProperties(PCGPinConstants::DefaultInputLabel, EPCGDataType::PolyLine),
		FPCGPinProperties(TEXT("Occupied"), EPCGDataType::Point),
		// Roads that houses must stay off but that get no houses or road ground of their own (e.g. arterials).
		FPCGPinProperties(TEXT("Obstacles"), EPCGDataType::PolyLine)};
}
FPCGElementPtr UPCGTerSlumCorridorSettings::CreateElement() const { return MakeShared<FPCGTerSlumCorridorElement>(); }

namespace TerSlumCorridor
{
	struct FRect
	{
		FVector2D Center, X, Y, Extent;
	};
	static bool Overlap(const FRect& A, const FRect& B, double Gap = 0)
	{
		const FVector2D D = B.Center - A.Center;
		for (FVector2D Axis : {A.X, A.Y, B.X, B.Y})
		{
			const double RA = FMath::Abs(Axis | A.X) * A.Extent.X + FMath::Abs(Axis | A.Y) * A.Extent.Y;
			const double RB = FMath::Abs(Axis | B.X) * B.Extent.X + FMath::Abs(Axis | B.Y) * B.Extent.Y;
			if (FMath::Abs(D | Axis) >= RA + RB + Gap - .01) { return false; }
		}
		return true;
	}
	struct FHouse { UClass* Class; FBox Bounds; FVector2D Front; double Width, Depth; bool bCombine = false; };

	/** Reads the ShantyBounds box and ShantyDoor arrow of any Blueprint actor class (no ATerShantyHouse parent needed). */
	static bool GetMarkerLayout(UClass* Class, FBox& OutBounds, FVector2D& OutFront)
	{
		UBlueprintGeneratedClass* Generated = Cast<UBlueprintGeneratedClass>(Class);
		if (!Generated) { return false; }
		bool bBounds = false, bDoor = false;
		UBlueprintGeneratedClass::ForEachGeneratedClassInHierarchy(Generated, [&](const UBlueprintGeneratedClass* Owner)
		{
			const USimpleConstructionScript* Script = Owner->SimpleConstructionScript;
			if (!Script) { return true; }
			for (USCS_Node* Node : Script->GetAllNodes())
			{
				const USceneComponent* Component = Cast<USceneComponent>(Node->GetActualComponentTemplate(Generated));
				const bool bIsBounds = Component && Component->ComponentHasTag(TEXT("ShantyBounds")) && Component->IsA<UBoxComponent>();
				const bool bIsDoor = Component && Component->ComponentHasTag(TEXT("ShantyDoor"));
				if (!bIsBounds && !bIsDoor) { continue; }
				FTransform Local = Component->GetRelativeTransform();
				for (USCS_Node* Parent = Script->FindParentNode(Node); Parent; Parent = Script->FindParentNode(Parent))
				{
					if (const USceneComponent* P = Cast<USceneComponent>(Parent->GetActualComponentTemplate(Generated))) { Local *= P->GetRelativeTransform(); }
				}
				if (bIsBounds)
				{
					const FVector Extent = Cast<UBoxComponent>(Component)->GetUnscaledBoxExtent() * Local.GetScale3D().GetAbs();
					OutBounds = FBox(Local.GetLocation() - Extent, Local.GetLocation() + Extent);
					bBounds = true;
				}
				if (bIsDoor)
				{
					const FVector Forward = Local.GetRotation().GetForwardVector();
					OutFront = FVector2D(Forward.X, Forward.Y).GetSafeNormal();
					bDoor = !OutFront.IsNearlyZero();
				}
			}
			return true;
		});
		return bBounds && bDoor;
	}
	struct FPlaced { const FHouse* House; FTransform Transform; FRect Rect; int Side; const UPCGPolyLineData* Line; double Distance; };
	static FVector Position(const UPCGPolyLineData* Line, double Distance)
	{
		double Remaining = FMath::Clamp(Distance, 0., Line->GetLength());
		for (int32 Segment = 0; Segment < Line->GetNumSegments(); ++Segment)
		{
			const double Length = Line->GetSegmentLength(Segment);
			if (Remaining <= Length || Segment == Line->GetNumSegments() - 1) { return Line->GetLocationAtDistance(Segment, FMath::Min(Remaining, Length)); }
			Remaining -= Length;
		}
		return FVector::ZeroVector;
	}
	static FVector2D Tangent(const UPCGPolyLineData* Line, double Distance)
	{
		return FVector2D(Position(Line, Distance + 25) - Position(Line, Distance - 25)).GetSafeNormal();
	}
}

bool FPCGTerSlumCorridorElement::ExecuteInternal(FPCGContext* Context) const
{
	using namespace TerSlumCorridor;
	const auto* Settings = Context->GetInputSettings<UPCGTerSlumCorridorSettings>();
	TArray<FHouse> Houses;
	for (const auto& Class : Settings->HouseClasses)
	{
		FBox Bounds; FVector2D Front; FVector Door, Wire;
		if (!Class || !ATerShantyHouse::GetBlueprintLayout(Class, Bounds, Front, Door, Wire)) { continue; }
		const FVector Size = Bounds.GetSize();
		const FVector2D Across(-Front.Y, Front.X);
		Houses.Add({Class, Bounds, Front, FMath::Abs(Across.X) * Size.X + FMath::Abs(Across.Y) * Size.Y,
			FMath::Abs(Front.X) * Size.X + FMath::Abs(Front.Y) * Size.Y});
	}
	int32 NumCombines = 0;
	for (const auto& Class : Settings->CombineClasses)
	{
		FBox Bounds; FVector2D Front;
		if (!Class || !GetMarkerLayout(Class, Bounds, Front)) { continue; }
		const FVector Size = Bounds.GetSize();
		const FVector2D Across(-Front.Y, Front.X);
		Houses.Add({Class, Bounds, Front, FMath::Abs(Across.X) * Size.X + FMath::Abs(Across.Y) * Size.Y,
			FMath::Abs(Front.X) * Size.X + FMath::Abs(Front.Y) * Size.Y, true});
		++NumCombines;
	}
	UObject* Target = Context->GetExecutionTarget();
	UWorld* World = Target ? Target->GetWorld() : nullptr;
	// Road width per centerline point: the node's RoadWidth, overridden by ATerSlumRoadWidthVolume.
	TerSlumRoadWidth::FField WidthField;
	WidthField.Gather(World);
	auto RoadWidthAt = [&](const FVector2D& Point) { return WidthField.Width(Point, Settings->RoadWidth); };
	TArray<const UPCGPolyLineData*> Lines;
	TArray<FRect> Roads;
	TArray<FPCGTaggedData> RoadInputs = Context->InputData.GetInputsByPin(PCGPinConstants::DefaultInputLabel);
	const int32 NumHouseRoads = RoadInputs.Num();
	RoadInputs.Append(Context->InputData.GetInputsByPin(TEXT("Obstacles")));
	for (int32 InputIndex = 0; InputIndex < RoadInputs.Num(); ++InputIndex)
	{
		const auto* Line = Cast<UPCGPolyLineData>(RoadInputs[InputIndex].Data);
		if (!Line || Line->GetLength() < 100) { continue; }
		if (InputIndex < NumHouseRoads) { Lines.Add(Line); }
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Line->GetLength() / 100), 1, 10000);
		for (int32 I = 0; I < Steps; ++I)
		{
			const FVector2D A(Position(Line, Line->GetLength() * I / Steps));
			const FVector2D B(Position(Line, Line->GetLength() * (I + 1) / Steps));
			const FVector2D Axis = (B - A).GetSafeNormal();
			if (!Axis.IsNearlyZero()) { Roads.Add({(A + B) / 2, Axis, FVector2D(-Axis.Y, Axis.X), FVector2D((B - A).Size() / 2 + 5, RoadWidthAt((A + B) / 2) / 2 + Settings->RoadSetback)}); }
		}
	}
	FString RoadReport;
#if WITH_EDITOR
	if (Settings->bApplyRoadGround && World && !World->IsGameWorld() && Lines.Num())
	{
		FTerSlumRoadGroundOptions Road;
		Road.StampFile = FPaths::IsRelative(Settings->RoadStampFile) ? FPaths::Combine(FPaths::ProjectDir(), Settings->RoadStampFile) : Settings->RoadStampFile;
		Road.LandscapeLabel = Settings->RoadLandscapeLabel;
		const AActor* Owner = Cast<AActor>(Target) ? Cast<AActor>(Target) : (Target ? Target->GetTypedOuter<AActor>() : nullptr);
		Road.OwnerName = Owner ? Owner->GetActorLabel() : TEXT("Corridor");
		Road.StartOffset = Settings->RoadStampStartOffset;
		Road.DepthScale = Settings->RoadDepthScale;
		if (!WidthField.IsEmpty()) { Road.WidthScale = [&](const FVector2D& Point) { return RoadWidthAt(Point) / Settings->RoadWidth; }; }
		RoadReport = TerSlumRoadGround::Apply(World, Lines, Road);
		UE_LOG(LogTemp, Log, TEXT("%s"), *RoadReport);
	}
#endif
	TArray<FRect> ExistingBuildings;
	for (const auto& Input : Context->InputData.GetInputsByPin(TEXT("Occupied")))
	{
		const auto* Data = Cast<UPCGBasePointData>(Input.Data);
		const auto* References = Data ? Data->Metadata->GetConstTypedAttribute<FSoftObjectPath>(TEXT("ActorReference")) : nullptr;
		if (!References) { continue; }
		const auto Entries = Data->GetConstMetadataEntryValueRange();
		for (int32 I = 0; I < Data->GetNumPoints(); ++I)
		{
			const auto* Actor = Cast<AActor>(References->GetValueFromItemKey(Entries[I]).ResolveObject());
			if (!Actor) { continue; }
			const FBox Box = Actor->GetComponentsBoundingBox(true, true);
			if (Box.IsValid) { ExistingBuildings.Add({FVector2D(Box.GetCenter()), FVector2D(1, 0), FVector2D(0, 1), FVector2D(Box.GetExtent())}); }
		}
	}
	// Keep the denser search local: road rectangles are immutable during this execution.
	constexpr double RoadCellSize = 2000;
	auto CellRange = [](const FRect& R)
	{
		const FVector2D E(FMath::Abs(R.X.X) * R.Extent.X + FMath::Abs(R.Y.X) * R.Extent.Y,
			FMath::Abs(R.X.Y) * R.Extent.X + FMath::Abs(R.Y.Y) * R.Extent.Y);
		return FIntRect(FMath::FloorToInt((R.Center.X - E.X) / RoadCellSize), FMath::FloorToInt((R.Center.Y - E.Y) / RoadCellSize),
			FMath::FloorToInt((R.Center.X + E.X) / RoadCellSize) + 1, FMath::FloorToInt((R.Center.Y + E.Y) / RoadCellSize) + 1);
	};
	TMap<FIntPoint, TArray<int32>> RoadGrid;
	for (int32 I = 0; I < Roads.Num(); ++I)
	{
		const FIntRect Cells = CellRange(Roads[I]);
		for (int32 Y = Cells.Min.Y; Y < Cells.Max.Y; ++Y)
		{
			for (int32 X = Cells.Min.X; X < Cells.Max.X; ++X) { RoadGrid.FindOrAdd(FIntPoint(X, Y)).Add(I); }
		}
	}
	auto HitsRoad = [&](const FRect& Rect)
	{
		const FIntRect Cells = CellRange(Rect);
		for (int32 Y = Cells.Min.Y; Y < Cells.Max.Y; ++Y)
		{
			for (int32 X = Cells.Min.X; X < Cells.Max.X; ++X)
			{
				if (const TArray<int32>* Indices = RoadGrid.Find(FIntPoint(X, Y)))
				{
					for (int32 I : *Indices) { if (Overlap(Rect, Roads[I])) { return true; } }
				}
			}
		}
		return false;
	};
	TArray<FPlaced> Placed;
	int32 CurveRejected = 0, RoadRejected = 0, OccupiedRejected = 0, CombineCurveRejected = 0;
	int32 GapFilled = 0, RepeatRejected = 0;
	// Preserve the authored block pass, then revisit skipped intervals with the smallest houses.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
		{
			const UPCGPolyLineData* Line = Lines[LineIndex];
			for (int Side : {-1, 1})
			{
				// One stream per road side: a local change (e.g. a width volume) does not reshuffle the other roads.
				FRandomStream Random((int32)HashCombine(HashCombine(GetTypeHash(Context->GetSeed()), GetTypeHash(LineIndex)), GetTypeHash(Side * 2 + Pass)));
				// Track final road order, including houses inserted by the gap-filling pass.
				TArray<int32> AlongSide;
				for (int32 I = 0; I < Placed.Num(); ++I)
				{
					if (Placed[I].Line == Line && Placed[I].Side == Side) { AlongSide.Add(I); }
				}
				AlongSide.Sort([&](int32 A, int32 B) { return Placed[A].Distance < Placed[B].Distance; });
				const bool bClosed = Position(Line, 0).Equals(Position(Line, Line->GetLength()), 1.0);
				double Cursor = Pass == 0 ? Settings->HouseSpacing : 0;
				while (Cursor + 100 < Line->GetLength() && Placed.Num() < 4096 && Houses.Num())
				{
					// Combines (stored after houses) are tried first in shuffled order, then houses.
					TArray<int32, TInlineAllocator<64>> Order, HouseOrder;
					for (int32 I = 0; I < Houses.Num(); ++I) { (Houses[I].bCombine ? Order : HouseOrder).Add(I); }
					for (int32 I = Order.Num() - 1; I > 0; --I) { Order.Swap(I, Random.RandRange(0, I)); }
					for (int32 I = HouseOrder.Num() - 1; I > 0; --I) { HouseOrder.Swap(I, Random.RandRange(0, I)); }
					if (Pass == 1)
					{
						// Smaller widths can recover short intervals left beside combines and junctions.
						Order.Reset();
						HouseOrder.StableSort([&](int32 A, int32 B) { return Houses[A].Width < Houses[B].Width; });
					}
					Order.Append(HouseOrder);
					bool Accepted = false;
					for (int32 Index : Order)
					{
						const FHouse& H = Houses[Index];
						if (Cursor + H.Width + Settings->HouseSpacing > Line->GetLength()) { continue; }
						const double Mid = Cursor + H.Width / 2;
						int32 NeighborSlot = 0, Upper = AlongSide.Num();
						while (NeighborSlot < Upper)
						{
							const int32 Probe = (NeighborSlot + Upper) / 2;
							if (Placed[AlongSide[Probe]].Distance < Mid) { NeighborSlot = Probe + 1; }
							else { Upper = Probe; }
						}
						const int32 Before = NeighborSlot > 0 ? NeighborSlot - 1 : (bClosed && AlongSide.Num() ? AlongSide.Num() - 1 : INDEX_NONE);
						const int32 After = NeighborSlot < AlongSide.Num() ? NeighborSlot : (bClosed && AlongSide.Num() ? 0 : INDEX_NONE);
						if ((Before != INDEX_NONE && Placed[AlongSide[Before]].House->Class == H.Class)
							|| (After != INDEX_NONE && Placed[AlongSide[After]].House->Class == H.Class))
						{
							++RepeatRejected;
							continue;
						}
						const FVector2D T = Tangent(Line, Mid);
						if (T.IsNearlyZero()) { continue; }
						const FVector2D Start = Tangent(Line, Cursor), End = Tangent(Line, Cursor + H.Width);
						const double Turn = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Start | End, -1., 1.)));
						if (Turn > (Settings->bAllowCurves ? Settings->MaxHouseTurnDegrees : 8.)) { ++CurveRejected; continue; }
						if (H.bCombine)
						{
							// A combine needs a straight stretch over its whole length, not just matching end tangents.
							const double CosLimit = FMath::Cos(FMath::DegreesToRadians(Settings->MaxCombineTurnDegrees));
							bool bStraight = (Start | End) >= CosLimit;
							for (double D = Cursor; D <= Cursor + H.Width && bStraight; D += 250) { bStraight = (Start | Tangent(Line, D)) >= CosLimit; }
							if (!bStraight) { ++CombineCurveRejected; continue; }
						}
						const FVector2D Out(-T.Y * Side, T.X * Side);
						const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Out.Y, -Out.X) - FMath::Atan2(H.Front.Y, H.Front.X));
						const FQuat Rotation = FRotator(0, Yaw, 0).Quaternion();
						const FVector P = Position(Line, Mid);
						// The widest road along the frontage sets the setback, so a width change under the house cannot push it onto the road.
						double SpanRoadWidth = Settings->RoadWidth;
						if (!WidthField.IsEmpty())
						{
							SpanRoadWidth = 0;
							for (double D = Cursor; D < Cursor + H.Width + 100; D += 100) { SpanRoadWidth = FMath::Max(SpanRoadWidth, RoadWidthAt(FVector2D(Position(Line, FMath::Min(D, Cursor + H.Width))))); }
						}
						// A rotated footprint can clip a bend even when its front center clears the road.
						// Retry up to 2 m outward; every trial still checks all roads and buildings.
						for (double Outset = 0; Outset <= 200 && !Accepted; Outset += 50)
						{
							const FVector2D Center = FVector2D(P) + Out * (SpanRoadWidth / 2 + Settings->RoadSetback + H.Depth / 2 + Outset);
							const FVector2D Axis(Rotation.RotateVector(FVector::ForwardVector));
							const FRect Rect{Center, Axis, FVector2D(-Axis.Y, Axis.X), FVector2D(H.Bounds.GetExtent())};
							bool Blocked = HitsRoad(Rect);
							if (Blocked) { ++RoadRejected; continue; }
							for (const FRect& Existing : ExistingBuildings)
							{
								if (Overlap(Rect, Existing, Settings->HouseSpacing)) { Blocked = true; break; }
							}
							if (Blocked) { ++OccupiedRejected; continue; }
							for (const FPlaced& Other : Placed)
							{
								if (FVector2D::DistSquared(Center, Other.Rect.Center) > FMath::Square(Rect.Extent.Size() + Other.Rect.Extent.Size() + Settings->HouseSpacing)) { continue; }
								if (Overlap(Rect, Other.Rect, Settings->HouseSpacing)) { Blocked = true; break; }
							}
							if (Blocked) { ++OccupiedRejected; continue; }
							FVector Origin = FVector(Center, P.Z) - Rotation.RotateVector(FVector(H.Bounds.GetCenter().X, H.Bounds.GetCenter().Y, H.Bounds.Min.Z));
							if (Settings->bProjectToLandscape && World)
							{
								TArray<FHitResult> Hits;
								const FVector Ground(Center, P.Z);
								World->LineTraceMultiByObjectType(Hits, Ground + FVector(0, 0, 100000), Ground - FVector(0, 0, 100000), FCollisionObjectQueryParams(ECC_WorldStatic));
								for (const FHitResult& Hit : Hits)
								{
									if (Cast<ALandscapeProxy>(Hit.GetActor())) { Origin.Z = Hit.ImpactPoint.Z - H.Bounds.Min.Z; break; }
								}
							}
							const int32 PlacedIndex = Placed.Add({&H, FTransform(Rotation, Origin), Rect, Side, Line, Mid});
							AlongSide.Insert(PlacedIndex, NeighborSlot);
							if (Pass == 1) { ++GapFilled; }
							Cursor += H.Width + Settings->HouseSpacing;
							Accepted = true;
						}
						if (Accepted) { break; }
					}
					if (!Accepted) { Cursor += Pass == 0 ? 100 : 25; }
				}
			}
		}
	}
	if (UPCGComponent* Component = Cast<UPCGComponent>(Context->ExecutionSource.Get()); Component && World)
	{
		AActor* Owner = Component->GetOwner();
#if WITH_EDITOR
		FName FolderPath;
		if (!World->IsGameWorld() && Owner)
		{
			const FString OwnerFolder = Owner->GetFolderPath().IsNone() ? FString() : Owner->GetFolderPath().ToString();
			FolderPath = FName(*(OwnerFolder.IsEmpty()
				? (Owner->GetActorLabel() + TEXT("_Generated"))
				: (OwnerFolder / (Owner->GetActorLabel() + TEXT("_Generated")))));
		}
#endif
		for (const FPlaced& P : Placed)
		{
			if (!P.House || !P.House->Class) { continue; }
			FActorSpawnParameters Params;
			Params.Owner = nullptr;
			Params.ObjectFlags = RF_Transactional;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
#if WITH_EDITOR
			Params.bCreateActorPackage = !World->IsGameWorld();
#endif
			AActor* House = World->SpawnActor(P.House->Class, &P.Transform, Params);
			if (ATerShantyHouse* ShantyHouse = Cast<ATerShantyHouse>(House))
			{
				ShantyHouse->Rebuild();
			}
#if WITH_EDITOR
			if (House && !World->IsGameWorld() && !FolderPath.IsNone())
			{
				House->SetFolderPath(FolderPath);
			}
#endif
		}
	}
	UPCGBasePointData* Output = FPCGContext::NewPointData_AnyThread(Context);
	Output->SetNumPoints(Placed.Num());
	Output->AllocateProperties(EPCGPointNativeProperties::Transform | EPCGPointNativeProperties::BoundsMin | EPCGPointNativeProperties::BoundsMax | EPCGPointNativeProperties::Seed | EPCGPointNativeProperties::MetadataEntry);
	auto* ClassAttribute = Output->Metadata->CreateAttribute<FString>(TEXT("ActorClass"), FString(), false, true);
	auto* SideAttribute = Output->Metadata->CreateAttribute<int32>(TEXT("RoadSide"), 0, false, true);
	auto Transforms = Output->GetTransformValueRange(); auto Min = Output->GetBoundsMinValueRange(); auto Max = Output->GetBoundsMaxValueRange();
	auto Seeds = Output->GetSeedValueRange(); auto Entries = Output->GetMetadataEntryValueRange();
	TArray<TSharedPtr<FJsonValue>> Report;
	for (int32 I = 0; I < Placed.Num(); ++I)
	{
		const FPlaced& P = Placed[I];
		Transforms[I] = P.Transform; Min[I] = P.House->Bounds.Min; Max[I] = P.House->Bounds.Max;
		Seeds[I] = I; Entries[I] = Output->Metadata->AddEntry();
		ClassAttribute->SetValue(Entries[I], P.House->Class->GetPathName()); SideAttribute->SetValue(Entries[I], P.Side);
#if WITH_EDITOR
		if (!Settings->DebugExportPath.IsEmpty())
		{
			auto Row = MakeShared<FJsonObject>();
			Row->SetStringField(TEXT("class"), P.House->Class->GetPathName());
			Row->SetStringField(TEXT("transform"), P.Transform.ToString());
			Row->SetNumberField(TEXT("side"), P.Side);
			Row->SetNumberField(TEXT("roadIndex"), Lines.IndexOfByKey(P.Line));
			Row->SetNumberField(TEXT("distance"), P.Distance);
			Row->SetNumberField(TEXT("roadWidth"), RoadWidthAt(FVector2D(Position(P.Line, P.Distance))));
			Row->SetNumberField(TEXT("x"), P.Rect.Center.X); Row->SetNumberField(TEXT("y"), P.Rect.Center.Y);
			Row->SetNumberField(TEXT("extentX"), P.Rect.Extent.X); Row->SetNumberField(TEXT("extentY"), P.Rect.Extent.Y);
			Row->SetNumberField(TEXT("yaw"), P.Transform.Rotator().Yaw);
			Report.Add(MakeShared<FJsonValueObject>(Row));
		}
#endif
	}
	Context->OutputData.TaggedData.Emplace_GetRef().Data = Output;
	Context->OutputData.TaggedData.Last().Pin = PCGPinConstants::DefaultOutputLabel;
#if WITH_EDITOR
	if (!Settings->DebugExportPath.IsEmpty())
	{
		auto Root = MakeShared<FJsonObject>();
		Root->SetArrayField(TEXT("placements"), Report);
		Root->SetNumberField(TEXT("candidateClasses"), Houses.Num());
		Root->SetNumberField(TEXT("existingBuildings"), ExistingBuildings.Num());
		Root->SetNumberField(TEXT("roadWidthVolumes"), WidthField.Volumes.Num());
		Root->SetNumberField(TEXT("curveRejected"), CurveRejected);
		Root->SetNumberField(TEXT("roadRejected"), RoadRejected);
		Root->SetNumberField(TEXT("occupiedRejected"), OccupiedRejected);
		Root->SetNumberField(TEXT("combineClasses"), NumCombines);
		Root->SetNumberField(TEXT("gapFilled"), GapFilled);
		Root->SetNumberField(TEXT("repeatRejected"), RepeatRejected);
		Root->SetStringField(TEXT("road"), RoadReport);
		Root->SetNumberField(TEXT("combineCurveRejected"), CombineCurveRejected);
		FString Text; FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Text));
		FFileHelper::SaveStringToFile(Text, *Settings->DebugExportPath);
	}
#endif
	return true;
}
