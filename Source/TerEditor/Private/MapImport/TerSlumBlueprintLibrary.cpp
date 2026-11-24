#include "MapImport/TerSlumBlueprintLibrary.h"
#include "Map/TerShantyHouse.h"
#include "Map/PCGTerSlumCorridor.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/DecalComponent.h"
#include "Components/LightComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/SavePackage.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGPin.h"
#include "Elements/PCGTypedGetter.h"
#include "Elements/PCGSpawnActor.h"
#include "Data/PCGSplineData.h"
#include "Data/PCGBasePointData.h"
#include "PCGContext.h"

namespace TerSlumAuthoring
{
	static const FString Destination = TEXT("/Game/Ter/Map/M1_OldCity/Shanty/Houses/");
	static FString ReportJson(const TSharedRef<FJsonObject>& Object)
	{
		FString Text; FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Text)); return Text;
	}
	static bool Save(UObject* Asset)
	{
		FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone; Args.SaveFlags = SAVE_NoError;
		const FString File = FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		return UPackage::SavePackage(Asset->GetOutermost(), Asset, *File, Args);
	}
	static USCS_Node* Add(UBlueprint* BP, UClass* Class, FName Name, USCS_Node* Parent = nullptr)
	{
		auto* Node = BP->SimpleConstructionScript->CreateNode(Class, Name);
		if (Parent) { Parent->AddChildNode(Node); }
		else
		{
			BP->SimpleConstructionScript->AddNode(Node);
			Node->SetParent(CastChecked<ATerShantyHouse>(BP->GeneratedClass->GetDefaultObject())->Root);
		}
		return Node;
	}
	static FName Group(const FString& Name, double Z, double Height)
	{
		const FString N = Name.ToLower();
		if (N.StartsWith(TEXT("sm_b")) || N.Contains(TEXT("wall")) || N.Contains(TEXT("door")) || N.Contains(TEXT("window")) || N.Contains(TEXT("frame"))) { return TEXT("Walls"); }
		if (N.Contains(TEXT("roof")) || N.Contains(TEXT("antenn")) || (N.Contains(TEXT("metal")) && Z > Height * .75)) { return TEXT("Roof"); }
		if (N.Contains(TEXT("floor"))) { return TEXT("Floor"); }
		return TEXT("Other");
	}
	static int32 FolderNumber(const AActor* Actor)
	{
		FString Tail;
		const FString Folder = Actor->GetFolderPath().ToString();
		if (!Folder.Split(TEXT("SlumBase/"), nullptr, &Tail, ESearchCase::CaseSensitive, ESearchDir::FromStart)) { return 0; }
		FString First, Rest;
		if (Tail.Split(TEXT("/"), &First, &Rest)) { Tail = First; }
		return Tail.IsNumeric() ? FCString::Atoi(*Tail) : 0;
	}
	static UWorld* World()
	{
		UWorld* W = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		return W && W->GetOutermost()->GetName() == TEXT("/Game/Ter/Map/M1_OldCity/L_M1_OldCity_P") ? W : nullptr;
	}
}

FString UTerSlumBlueprintLibrary::BuildSlumHouses(bool bDryRun)
{
	using namespace TerSlumAuthoring;
	auto Report = MakeShared<FJsonObject>();
	UWorld* W = World();
	if (!W) { Report->SetStringField(TEXT("error"), TEXT("Open L_M1_OldCity_P first")); return ReportJson(Report); }
	TArray<TArray<AActor*>> Folders; Folders.SetNum(31);
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		const int32 N = FolderNumber(*It);
		if (N >= 1 && N <= 30) { Folders[N].Add(*It); }
	}
	UClass* Base = LoadClass<ATerShantyHouse>(nullptr, *(Destination + TEXT("BP_ShantyHouseBase.BP_ShantyHouseBase_C")));
	TArray<TSharedPtr<FJsonValue>> Rows;
	bool Success = Base != nullptr;
	for (int32 N = 1; N <= 30; ++N)
	{
		auto Row = MakeShared<FJsonObject>(); Row->SetNumberField(TEXT("number"), N); Row->SetNumberField(TEXT("sourceActors"), Folders[N].Num());
		Rows.Add(MakeShared<FJsonValueObject>(Row));
		if (!Folders[N].Num() || !Base) { Row->SetStringField(TEXT("error"), TEXT("Missing source folder or parent class")); Success = false; continue; }
		Folders[N].Sort([](const AActor& A, const AActor& B) { return A.GetPathName() < B.GetPathName(); });
		FBox WorldBounds(ForceInit); FVector DoorSum = FVector::ZeroVector; int32 Doors = 0;
		for (const AActor* Actor : Folders[N])
		{
			if (Actor->GetClass()->GetName().Contains(TEXT("ElectricalWire"))) { continue; }
			TInlineComponentArray<UStaticMeshComponent*> Meshes; Actor->GetComponents(Meshes);
			for (const auto* Mesh : Meshes)
			{
				if (!Mesh->GetStaticMesh()) { continue; }
				const FBox B = Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Mesh->GetComponentTransform());
				WorldBounds += B;
				if (Mesh->GetStaticMesh()->GetName().Contains(TEXT("door"), ESearchCase::IgnoreCase)) { DoorSum += B.GetCenter(); ++Doors; }
			}
		}
		if (!WorldBounds.IsValid) { Row->SetStringField(TEXT("error"), TEXT("No structural meshes")); Success = false; continue; }
		const FVector Center = WorldBounds.GetCenter();
		FVector2D Front = Doors ? FVector2D(DoorSum / Doors - Center).GetSafeNormal() : FVector2D(1, 0);
		if (Front.IsNearlyZero()) { Front = FVector2D(1, 0); }
		// Axis-aligned source frontage keeps measurements stable and preserves all world transforms.
		Front = FMath::Abs(Front.X) > FMath::Abs(Front.Y) ? FVector2D(FMath::Sign(Front.X), 0) : FVector2D(0, FMath::Sign(Front.Y));
		const FTransform Origin(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(Front.Y, Front.X)), 0), FVector(Center.X, Center.Y, WorldBounds.Min.Z));
		const FString Name = FString::Printf(TEXT("BP_SlumHouse_%02d"), N);
		const FString Path = Destination + Name;
		Row->SetStringField(TEXT("asset"), Path); Row->SetStringField(TEXT("origin"), Origin.ToString()); Row->SetNumberField(TEXT("doorMeshes"), Doors);
		if (bDryRun) { continue; }
		if (UBlueprint* Existing = LoadObject<UBlueprint>(nullptr, *Path, nullptr, LOAD_NoWarn))
		{
			const auto* Defaults = Cast<ATerShantyHouse>(Existing->GeneratedClass->GetDefaultObject());
			const bool Ours = Defaults && Defaults->Tags.Contains(FName(*FString::Printf(TEXT("SlumSource_%02d"), N)));
			Row->SetStringField(Ours ? TEXT("status") : TEXT("error"), Ours ? TEXT("already-created") : TEXT("Existing asset has a different source"));
			Success &= Ours; continue;
		}
		UPackage* Package = CreatePackage(*Path);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(Base, Package, *Name, BPTYPE_Normal);
		FAssetRegistryModule::AssetCreated(BP);
		TMap<FName, USCS_Node*> Groups;
		for (FName Category : {FName(TEXT("Walls")), FName(TEXT("Roof")), FName(TEXT("Floor")), FName(TEXT("Other"))})
		{
			auto* Node = Add(BP, USceneComponent::StaticClass(), Category);
			Node->ComponentTemplate->ComponentTags.Add(TEXT("ShantyPieceGroup")); Groups.Add(Category, Node);
		}
		FBox LocalBounds(ForceInit); int32 MeshCount = 0, ExtraCount = 0;
		for (AActor* Actor : Folders[N])
		{
			const bool IsPlainMesh = Actor->IsA<AStaticMeshActor>();
			const bool IsScriptActor = Actor->GetClass()->ClassGeneratedBy != nullptr;
			if (IsScriptActor)
			{
				auto* Node = Add(BP, UChildActorComponent::StaticClass(), *FString::Printf(TEXT("SourceActor_%d"), ExtraCount++), Groups[TEXT("Other")]);
				auto* Child = CastChecked<UChildActorComponent>(Node->ComponentTemplate);
				Child->SetChildActorClass(Actor->GetClass(), Actor);
				Child->SetRelativeTransform(Actor->GetActorTransform().GetRelativeTransform(Origin));
				TInlineComponentArray<UStaticMeshComponent*> Meshes; Actor->GetComponents(Meshes);
				for (const auto* Mesh : Meshes) { if (Mesh->GetStaticMesh() && !Actor->GetClass()->GetName().Contains(TEXT("ElectricalWire"))) { LocalBounds += Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Mesh->GetComponentTransform().GetRelativeTransform(Origin)); } }
				continue;
			}
			for (UActorComponent* Component : Actor->GetComponents())
			{
				USceneComponent* Scene = Cast<USceneComponent>(Component);
				if (!Scene || (!IsPlainMesh && !Scene->IsA<UDecalComponent>() && !Scene->IsA<ULightComponent>())) { continue; }
				auto* Mesh = Cast<UStaticMeshComponent>(Scene);
				if (IsPlainMesh && (!Mesh || !Mesh->GetStaticMesh())) { continue; }
				const FTransform Relative = Scene->GetComponentTransform().GetRelativeTransform(Origin);
				const FName Category = Mesh ? Group(Mesh->GetStaticMesh()->GetName(), Relative.GetLocation().Z, WorldBounds.GetSize().Z) : FName(TEXT("Other"));
				const FString ComponentName = FString::Printf(TEXT("%s_%d"), Mesh ? *Mesh->GetStaticMesh()->GetName() : *Scene->GetClass()->GetName(), MeshCount + ExtraCount);
				auto* Node = Add(BP, Scene->GetClass(), *ComponentName, Groups[Category]);
				auto* Copy = CastChecked<USceneComponent>(Node->ComponentTemplate);
				UEngine::CopyPropertiesForUnrelatedObjects(Scene, Copy);
				Copy->SetupAttachment(nullptr); Copy->SetRelativeTransform(Relative);
				if (Mesh)
				{
					Copy->ComponentTags.AddUnique(TEXT("ShantyPiece"));
					LocalBounds += Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Relative); ++MeshCount;
				}
				else { ++ExtraCount; }
			}
		}
		auto* Box = CastChecked<UBoxComponent>(Add(BP, UBoxComponent::StaticClass(), TEXT("HouseBounds"))->ComponentTemplate);
		Box->SetRelativeLocation(LocalBounds.GetCenter()); Box->SetBoxExtent(LocalBounds.GetExtent()); Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->ComponentTags.Add(TEXT("ShantyBounds")); Box->SetHiddenInGame(true);
		auto* Door = CastChecked<UArrowComponent>(Add(BP, UArrowComponent::StaticClass(), TEXT("DoorAnchor"))->ComponentTemplate);
		Door->ComponentTags.Add(TEXT("ShantyDoor")); Door->SetRelativeLocation(FVector(LocalBounds.Max.X, 0, 0));
		auto* Wire = CastChecked<USceneComponent>(Add(BP, USceneComponent::StaticClass(), TEXT("DropWireAnchor"))->ComponentTemplate);
		Wire->ComponentTags.Add(TEXT("ShantyDropWire")); Wire->SetRelativeLocation(FVector(LocalBounds.Max.X, 0, LocalBounds.Max.Z * .85));
		auto* Defaults = CastChecked<ATerShantyHouse>(BP->GeneratedClass->GetDefaultObject());
		Defaults->bUseBlueprintPieces = true; Defaults->HouseType = nullptr; Defaults->SmallPieceSize = 0;
		Defaults->Tags.AddUnique(*FString::Printf(TEXT("SlumSource_%02d"), N));
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP);
		FBox CheckBounds; FVector2D CheckFront; FVector CheckDoor, CheckWire;
		const bool Valid = BP->Status != BS_Error && ATerShantyHouse::GetBlueprintLayout(BP->GeneratedClass.Get(), CheckBounds, CheckFront, CheckDoor, CheckWire);
		const bool Saved = Valid && Save(BP);
		Row->SetNumberField(TEXT("meshComponents"), MeshCount); Row->SetNumberField(TEXT("extraComponents"), ExtraCount);
		Row->SetStringField(TEXT("bounds"), LocalBounds.ToString()); Row->SetBoolField(TEXT("saved"), Saved);
		Success &= Saved;
	}
	Report->SetBoolField(TEXT("success"), Success); Report->SetBoolField(TEXT("dryRun"), bDryRun); Report->SetArrayField(TEXT("houses"), Rows);
	const FString Text = ReportJson(Report);
	FFileHelper::SaveStringToFile(Text, *(FPaths::ProjectSavedDir() / TEXT("SlumPlan/numbered_houses_") + (bDryRun ? TEXT("plan.json") : TEXT("result.json"))));
	return Text;
}

FString UTerSlumBlueprintLibrary::ConfigureCorridorGraphs(bool bDryRun)
{
	using namespace TerSlumAuthoring;
	auto Report = MakeShared<FJsonObject>(); TArray<TSubclassOf<ATerShantyHouse>> Classes;
	for (int32 I = 0; I <= 30; ++I)
	{
		const FString Name = I ? FString::Printf(TEXT("BP_SlumHouse_%02d"), I) : TEXT("BP_BP_Compact");
		UClass* Class = LoadClass<ATerShantyHouse>(nullptr, *(Destination + Name + TEXT(".") + Name + TEXT("_C")));
		FBox Bounds; FVector2D Front; FVector Door, Wire;
		if (!Class || !ATerShantyHouse::GetBlueprintLayout(Class, Bounds, Front, Door, Wire))
		{
			Report->SetStringField(TEXT("error"), TEXT("Invalid house layout: ") + Name); return ReportJson(Report);
		}
		Classes.Add(Class);
	}
	TArray<TSharedPtr<FJsonValue>> Rows;
	for (bool Curve : {false, true})
	{
		const FString Name = Curve ? TEXT("PCG_SlumCorridor_Curve") : TEXT("PCG_SlumCorridor");
		UPCGGraph* Graph = LoadObject<UPCGGraph>(nullptr, *(Destination + Name));
		if (!Graph) { Report->SetStringField(TEXT("error"), TEXT("Missing graph: ") + Name); return ReportJson(Report); }
		auto Row = MakeShared<FJsonObject>(); Row->SetStringField(TEXT("graph"), Graph->GetPathName()); Row->SetNumberField(TEXT("candidateClasses"), Classes.Num());
		Rows.Add(MakeShared<FJsonValueObject>(Row));
		if (bDryRun) { continue; }
		const FString Backup = FPaths::ProjectSavedDir() / TEXT("SlumPlan/BeforeNumberedHouses/") + Name + TEXT(".uasset");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup), true);
		if (!IFileManager::Get().FileExists(*Backup))
		{
			const FString Source = FPackageName::LongPackageNameToFilename(Graph->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
			if (IFileManager::Get().Copy(*Backup, *Source) != COPY_OK) { Report->SetStringField(TEXT("error"), TEXT("Graph backup failed")); return ReportJson(Report); }
		}
		UPCGNode* Spline = nullptr;
		TArray<UPCGNode*> Remove, ExistingSpawners;
		for (UPCGNode* Node : Graph->GetNodes())
		{
			if (Node->GetSettings()->IsA<UPCGGetSplineSettings>()) { Spline = Node; }
			else if (auto* Spawn = Cast<UPCGSpawnActorSettings>(Node->GetSettings()))
			{
				if (!Spawn->GetTemplateActorClass() || Spawn->bSpawnByAttribute) { Remove.Add(Node); }
				else { ExistingSpawners.Add(Node); }
			}
			else if (Node->GetSettings()->IsA<UPCGTerSlumCorridorSettings>() || Node->GetAuthoredTitleName().ToString().StartsWith(TEXT("ShortPoint_"))) { Remove.Add(Node); }
		}
		Graph->Modify(); Graph->DisableNotificationsForEditor(); Graph->RemoveNodes(Remove);
		if (!Spline) { UPCGGetSplineSettings* Getter; Spline = Graph->AddNodeOfType(Getter); }
		UPCGTerSlumCorridorSettings* Layout; UPCGNode* LayoutNode = Graph->AddNodeOfType(Layout);
		Layout->HouseClasses = Classes; Layout->bAllowCurves = Curve;
		Layout->DebugExportPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SlumPlan/") + Name + TEXT("_placements.json"));
		LayoutNode->SetNodePosition(350, 0);
		UPCGSpawnActorSettings* Spawn; UPCGNode* SpawnNode = Graph->AddNodeOfType(Spawn);
		Spawn->SetTemplateActorClass(ATerShantyHouse::StaticClass()); Spawn->bSpawnByAttribute = true; Spawn->SpawnAttribute = TEXT("ActorClass");
		Spawn->Option = EPCGSpawnActorOption::NoMerging; Spawn->AttachOptions = EPCGAttachOptions::InFolder; Spawn->bForceDisableActorParsing = true;
		SpawnNode->SetNodePosition(700, 0);
		Graph->AddEdge(Spline, PCGPinConstants::DefaultOutputLabel, LayoutNode, PCGPinConstants::DefaultInputLabel);
		Graph->AddEdge(LayoutNode, PCGPinConstants::DefaultOutputLabel, SpawnNode, PCGPinConstants::DefaultInputLabel);
		for (UPCGNode* Existing : ExistingSpawners) { Graph->AddEdge(Existing, PCGPinConstants::DefaultOutputLabel, LayoutNode, TEXT("Occupied")); }
		Row->SetNumberField(TEXT("retainedLongPartSpawners"), ExistingSpawners.Num());
		Graph->AddEdge(SpawnNode, PCGPinConstants::DefaultOutputLabel, Graph->GetOutputNode(), PCGPinConstants::DefaultOutputLabel);
		Graph->PostEditChange();
		Graph->MarkPackageDirty();
		Graph->EnableNotificationsForEditor();
		const bool Saved = Save(Graph);
		Row->SetBoolField(TEXT("saved"), Saved);
		if (!Saved) { Report->SetStringField(TEXT("error"), TEXT("Graph save failed: ") + Name); return ReportJson(Report); }
	}
	Report->SetBoolField(TEXT("success"), true); Report->SetBoolField(TEXT("dryRun"), bDryRun); Report->SetArrayField(TEXT("graphs"), Rows);
	return ReportJson(Report);
}

FString UTerSlumBlueprintLibrary::ValidateSlumHouses()
{
	using namespace TerSlumAuthoring;
	auto Report = MakeShared<FJsonObject>(); TArray<TSharedPtr<FJsonValue>> Rows; bool Success = true;
	FString SourceText; TSharedPtr<FJsonObject> SourceReport;
	FFileHelper::LoadFileToString(SourceText, *(FPaths::ProjectSavedDir() / TEXT("SlumPlan/numbered_houses_result.json")));
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SourceText), SourceReport);
	for (int32 N = 0; N <= 30; ++N)
	{
		const FString Name = N ? FString::Printf(TEXT("BP_SlumHouse_%02d"), N) : TEXT("BP_BP_Compact");
		UClass* Class = LoadClass<ATerShantyHouse>(nullptr, *(Destination + Name + TEXT(".") + Name + TEXT("_C")));
		FBox Bounds; FVector2D Front; FVector Door, Wire;
		const bool Valid = Class && ATerShantyHouse::GetBlueprintLayout(Class, Bounds, Front, Door, Wire);
		auto Row = MakeShared<FJsonObject>(); Row->SetStringField(TEXT("name"), Name); Row->SetBoolField(TEXT("valid"), Valid);
		if (Valid) { Row->SetStringField(TEXT("bounds"), Bounds.ToString()); Row->SetStringField(TEXT("front"), Front.ToString()); }
		if (Valid && N && SourceReport.IsValid() && World())
		{
			FTransform Origin;
			for (const auto& Item : SourceReport->GetArrayField(TEXT("houses")))
			{
				const auto Source = Item->AsObject();
				if (Source->GetIntegerField(TEXT("number")) == N) { Origin.InitFromString(Source->GetStringField(TEXT("origin"))); break; }
			}
			TArray<FTerShantyPiece> Pieces;
			ATerShantyHouse::GetBlueprintLayout(Class, Bounds, Front, Door, Wire, &Pieces);
			TArray<const UStaticMeshComponent*> Sources;
			for (TActorIterator<AStaticMeshActor> It(World()); It; ++It)
			{
				if (FolderNumber(*It) == N && It->GetStaticMeshComponent()->GetStaticMesh()) { Sources.Add(It->GetStaticMeshComponent()); }
			}
			int32 Matched = 0;
			for (const FTerShantyPiece& Piece : Pieces)
			{
				const FTransform Restored = Piece.Transform * Origin;
				const int32 Index = Sources.IndexOfByPredicate([&](const UStaticMeshComponent* Source)
				{
					return Source->GetStaticMesh() == Piece.Mesh && Source->GetComponentTransform().Equals(Restored, .01) && Source->OverrideMaterials == Piece.Materials;
				});
				if (Index != INDEX_NONE) { ++Matched; Sources.RemoveAtSwap(Index); }
			}
			const bool SourceMatch = Matched == Pieces.Num() && Sources.Num() == 0;
			Row->SetNumberField(TEXT("matchedSourceMeshes"), Matched); Row->SetBoolField(TEXT("sourceTransformsAndMaterialsMatch"), SourceMatch);
			Success &= SourceMatch;
		}
		Rows.Add(MakeShared<FJsonValueObject>(Row)); Success &= Valid;
	}
	Report->SetBoolField(TEXT("success"), Success); Report->SetArrayField(TEXT("houses"), Rows); return ReportJson(Report);
}

FString UTerSlumBlueprintLibrary::TestCorridorPlacement()
{
	using namespace TerSlumAuthoring;
	auto Report = MakeShared<FJsonObject>(); bool Success = true;
	UPCGGraph* Graph = LoadObject<UPCGGraph>(nullptr, *(Destination + TEXT("PCG_SlumCorridor_Curve")));
	UPCGTerSlumCorridorSettings* Catalog = nullptr;
	if (Graph) { for (UPCGNode* N : Graph->GetNodes()) { if ((Catalog = Cast<UPCGTerSlumCorridorSettings>(N->GetSettings()))) { break; } } }
	if (!Catalog) { Report->SetStringField(TEXT("error"), TEXT("Configure graphs first")); return ReportJson(Report); }
	TArray<TSharedPtr<FJsonValue>> Cases;
	for (int32 Case = 0; Case < 3; ++Case)
	{
		UPCGSplineData* Spline = NewObject<UPCGSplineData>();
		TArray<FSplinePoint> Points;
		Points.Emplace(0, FVector(0, 0, 0), ESplinePointType::Linear);
		Points.Emplace(1, FVector(15000, 0, 0), ESplinePointType::Linear);
		if (Case == 1)
		{
			Points.Emplace(2, FVector(20000, 5000, 0), ESplinePointType::Curve);
			Points.Emplace(3, FVector(20000, 18000, 0), ESplinePointType::Curve);
		}
		Spline->Initialize(Points, false, FTransform::Identity);
		UPCGGraph* TestGraph = NewObject<UPCGGraph>();
		UPCGNode* Node = NewObject<UPCGNode>(TestGraph);
		auto* Settings = DuplicateObject<UPCGTerSlumCorridorSettings>(Catalog, Node);
		Settings->bProjectToLandscape = false;
		Settings->bAllowCurves = Case == 1;
		if (Case == 2) { Settings->HouseClasses = {Catalog->HouseClasses[0]}; }
		Settings->DebugExportPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("SlumPlan/corridor_test_%d.json"), Case));
		Node->SetSettingsInterface(Settings);
		FPCGDataCollection Input; Input.TaggedData.Emplace_GetRef().Data = Spline;
		Input.TaggedData.Last().Pin = PCGPinConstants::DefaultInputLabel;
		TArray<FTransform> First;
		bool Deterministic = true; int32 Count = 0;
		for (int Pass = 0; Pass < 2; ++Pass)
		{
			FPCGTerSlumCorridorElement Element;
			TUniquePtr<FPCGContext> Context(Element.Initialize(FPCGInitializeElementParams(&Input, {}, Node)));
			Context->AsyncState.NumAvailableTasks = 1;
			Context->AsyncState.bIsRunningOnMainThread = true;
			bool Done = false;
			for (int Step = 0; Step < 64 && !Done; ++Step) { Done = Element.Execute(Context.Get()); }
			const auto* Output = Context->OutputData.TaggedData.Num() ? Cast<UPCGBasePointData>(Context->OutputData.TaggedData[0].Data) : nullptr;
			if (!Done || !Output) { Success = false; break; }
			const auto Values = Output->GetConstTransformValueRange(); Count = Output->GetNumPoints();
			if (Pass == 0) { for (int32 I = 0; I < Count; ++I) { First.Add(Values[I]); } }
			else
			{
				Deterministic &= Count == First.Num();
				for (int32 I = 0; I < FMath::Min(Count, First.Num()); ++I) { Deterministic &= First[I].Equals(Values[I], .0001); }
			}
		}
		auto Row = MakeShared<FJsonObject>(); Row->SetNumberField(TEXT("case"), Case); Row->SetNumberField(TEXT("placements"), Count);
		Row->SetBoolField(TEXT("deterministic"), Deterministic); Cases.Add(MakeShared<FJsonValueObject>(Row)); Success &= Count > 0 && Deterministic;
	}
	Report->SetBoolField(TEXT("success"), Success); Report->SetArrayField(TEXT("cases"), Cases); return ReportJson(Report);
}
