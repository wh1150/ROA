#include "MapImport/TerLandscapeTools.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeConfigHelper.h"
#include "LandscapeStreamingProxy.h"
#include "LandscapeComponent.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeWeightmapUsage.h"
#include "Engine/Texture2D.h"
#include "ComponentReregisterContext.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryWriter.h"

namespace TerLandscapeTools
{
	static bool FindPair(const FString& Label, float SourceScaleXY, ALandscape*& Source, ALandscape*& Target)
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		Source = Target = nullptr;
		for (TActorIterator<ALandscape> It(World); World && It; ++It)
		{
			if (It->GetActorLabel() != Label) { continue; }
			(FMath::IsNearlyEqual(It->GetActorScale3D().X, SourceScaleXY, 0.5) ? Source : Target) = *It;
		}
		return Source && Target && Source->GetLandscapeInfo() && Target->GetLandscapeInfo();
	}
}

FString UTerLandscapeTools::ExportLandscapeData(const FString& ActorLabel, const TArray<FName>& LayerNames, const FString& OutputFile)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	ALandscape* Landscape = nullptr;
	for (TActorIterator<ALandscape> It(World); World && It; ++It) { if (It->GetActorLabel() == ActorLabel) { Landscape = *It; break; } }
	ULandscapeInfo* Info = Landscape ? Landscape->GetLandscapeInfo() : nullptr;
	int32 MinX, MinY, MaxX, MaxY;
	if (!Info || !Info->GetLandscapeExtent(MinX, MinY, MaxX, MaxY)) { return TEXT("error: landscape"); }
	const int32 W = MaxX - MinX + 1, H = MaxY - MinY + 1;
	TArray<uint16> Heights; Heights.SetNumZeroed(W * H);
	TArray<uint8> Bytes;
	FMemoryWriter Ar(Bytes);
	{
		FLandscapeEditDataInterface Edit(Info);
		Edit.GetHeightDataFast(MinX, MinY, MaxX, MaxY, Heights.GetData(), 0);
		const FTransform T = Landscape->GetActorTransform();
		int32 IW = W, IH = H, NL = LayerNames.Num();
		float SX = T.GetScale3D().X, SY = T.GetScale3D().Y, SZ = T.GetScale3D().Z;
		FVector Origin = T.TransformPosition(FVector(MinX, MinY, 0));
		float LX = Origin.X, LY = Origin.Y, LZ = T.GetLocation().Z, Yaw = T.Rotator().Yaw;
		Ar << IW << IH << SX << SY << SZ << LX << LY << LZ << Yaw << NL;
		Ar.Serialize(Heights.GetData(), Heights.Num() * sizeof(uint16));
		for (const FName& Name : LayerNames)
		{
			TArray<uint8> Weights; Weights.SetNumZeroed(W * H);
			const FLandscapeTargetLayerSettings* Settings = Landscape->GetTargetLayers().Find(Name);
			if (Settings && Settings->LayerInfoObj) { Edit.GetWeightDataFast(Settings->LayerInfoObj, MinX, MinY, MaxX, MaxY, Weights.GetData(), 0); }
			Ar.Serialize(Weights.GetData(), Weights.Num());
		}
	}
	if (!FFileHelper::SaveArrayToFile(Bytes, *OutputFile)) { return TEXT("error: write"); }
	return FString::Printf(TEXT("ok %dx%d bytes=%d"), W, H, Bytes.Num());
}

FString UTerLandscapeTools::CopyLandscapeLayers(const FString& TargetPath, const FString& ReferenceLabel, FName FillLayer, bool bDryRun)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	ALandscape* Target = FindObject<ALandscape>(nullptr, *TargetPath);
	ALandscape* Reference = nullptr;
	for (TActorIterator<ALandscape> It(World); World && It; ++It) { if (It->GetActorLabel() == ReferenceLabel) { Reference = *It; break; } }
	if (!Target || !Reference || !Target->GetLandscapeInfo()) { return TEXT("error: landscape not found"); }
	ULandscapeInfo* Info = Target->GetLandscapeInfo();

	FString Report = FString::Printf(TEXT("material=%s refLayers="), *GetNameSafe(Target->LandscapeMaterial));
	ULandscapeLayerInfoObject* FillInfo = nullptr;
	for (const auto& Pair : Reference->GetTargetLayers())
	{
		Report += FString::Printf(TEXT("%s(%s) "), *Pair.Key.ToString(), *GetNameSafe(Pair.Value.LayerInfoObj));
		if (Pair.Key == FillLayer) { FillInfo = Pair.Value.LayerInfoObj; }
	}
	Report += FString::Printf(TEXT("| targetLayersBefore=%d components=%d fill=%s"), Target->GetTargetLayers().Num(), Info->XYtoComponentMap.Num(), *GetNameSafe(FillInfo));
	if (bDryRun) { return Report; }
	if (!FillInfo) { return Report + TEXT(" | error: fill layer missing on reference"); }

	Target->Modify();
	for (const auto& Pair : Reference->GetTargetLayers())
	{
		if (!Target->GetTargetLayers().Contains(Pair.Key)) { Target->AddTargetLayer(Pair.Key, Pair.Value, true); }
	}
	Info->UpdateLayerInfoMap();

	const TArray<const ULandscapeEditLayerBase*> Layers = Target->GetEditLayersConst();
	if (Layers.Num() == 0) { return Report + TEXT(" | error: no edit layer"); }
	int32 Filled = 0;
	{
		FScopedSetLandscapeEditingLayer Scope(Target, Layers[0]->GetGuid(), [Target] { Target->RequestLayersContentUpdateForceAll(); });
		FLandscapeEditDataInterface Edit(Info);
		for (const auto& Pair : Info->XYtoComponentMap)
		{
			// Clear every other layer first so the fill layer ends at full weight.
			for (const auto& Layer : Target->GetTargetLayers())
			{
				if (Layer.Value.LayerInfoObj && Layer.Value.LayerInfoObj != FillInfo) { Pair.Value->DeleteLayer(Layer.Value.LayerInfoObj, Edit); }
			}
			Pair.Value->FillLayer(FillInfo, Edit);
			++Filled;
		}
	}
	return Report + FString::Printf(TEXT(" | done: targetLayers=%d filled=%d"), Target->GetTargetLayers().Num(), Filled);
}

FString UTerLandscapeTools::CopyLandscapeHeights(const FString& ActorLabel, float SourceScaleXY, bool bDryRun)
{
	ALandscape* Source; ALandscape* Target;
	if (!TerLandscapeTools::FindPair(ActorLabel, SourceScaleXY, Source, Target)) { return TEXT("error: need both landscapes"); }
	ULandscapeInfo* SrcInfo = Source->GetLandscapeInfo();
	ULandscapeInfo* DstInfo = Target->GetLandscapeInfo();
	int32 SMinX, SMinY, SMaxX, SMaxY, DMinX, DMinY, DMaxX, DMaxY;
	if (!SrcInfo->GetLandscapeExtent(SMinX, SMinY, SMaxX, SMaxY) || !DstInfo->GetLandscapeExtent(DMinX, DMinY, DMaxX, DMaxY)) { return TEXT("error: extent"); }

	// Final (merged) source heights: no editing layer scope.
	const int32 SW = SMaxX - SMinX + 1, SH = SMaxY - SMinY + 1;
	TArray<uint16> Src; Src.SetNumZeroed(SW * SH);
	{
		FLandscapeEditDataInterface Edit(SrcInfo);
		int32 X1 = SMinX, Y1 = SMinY, X2 = SMaxX, Y2 = SMaxY;
		Edit.GetHeightDataFast(X1, Y1, X2, Y2, Src.GetData(), 0);
	}
	TSet<FIntPoint> SrcComponents;
	for (const auto& Pair : SrcInfo->XYtoComponentMap) { SrcComponents.Add(Pair.Key); }

	const FTransform SrcT = Source->GetActorTransform();
	const FTransform DstT = Target->GetActorTransform();
	const double ZRatio = DstT.GetScale3D().Z / SrcT.GetScale3D().Z;
	const int32 DW = DMaxX - DMinX + 1, DH = DMaxY - DMinY + 1;
	TArray<uint16> Dst; Dst.SetNumUninitialized(DW * DH);
	int64 Written = 0, Outside = 0;
	for (int32 Y = 0; Y < DH; ++Y)
	{
		for (int32 X = 0; X < DW; ++X)
		{
			const FVector World = DstT.TransformPosition(FVector(DMinX + X, DMinY + Y, 0));
			const FVector L = SrcT.InverseTransformPosition(World);
			const double FX = FMath::Clamp(L.X - SMinX, 0.0, SW - 1.0), FY = FMath::Clamp(L.Y - SMinY, 0.0, SH - 1.0);
			const int32 X0 = FMath::FloorToInt(FX), Y0 = FMath::FloorToInt(FY);
			const int32 X1 = FMath::Min(X0 + 1, SW - 1), Y1 = FMath::Min(Y0 + 1, SH - 1);
			const double H = FMath::BiLerp<double>(Src[Y0 * SW + X0], Src[Y0 * SW + X1], Src[Y1 * SW + X0], Src[Y1 * SW + X1], FX - X0, FY - Y0);
			// Keep the same world height: raw is centred on 32768 and scaled by Z.
			Dst[Y * DW + X] = (uint16)FMath::Clamp(FMath::RoundToInt(32768.0 + (H - 32768.0) / ZRatio), 0, 65535);
			const FIntPoint Comp(FMath::FloorToInt((FX + SMinX) / SrcInfo->ComponentSizeQuads), FMath::FloorToInt((FY + SMinY) / SrcInfo->ComponentSizeQuads));
			SrcComponents.Contains(Comp) ? ++Written : ++Outside;
		}
	}
	FString Report = FString::Printf(TEXT("src extent (%d,%d)-(%d,%d) | dst extent (%d,%d)-(%d,%d) verts=%d zRatio=%.3f inside=%lld outside=%lld"),
		SMinX, SMinY, SMaxX, SMaxY, DMinX, DMinY, DMaxX, DMaxY, DW * DH, ZRatio, Written, Outside);
	if (bDryRun) { return Report; }

	const TArray<const ULandscapeEditLayerBase*> Layers = Target->GetEditLayersConst();
	if (Layers.Num() == 0) { return Report + TEXT(" | error: no edit layer"); }
	{
		FScopedSetLandscapeEditingLayer Scope(Target, Layers[0]->GetGuid(), [Target] { Target->RequestLayersContentUpdateForceAll(); });
		FLandscapeEditDataInterface Edit(DstInfo);
		Edit.SetHeightData(DMinX, DMinY, DMaxX, DMaxY, Dst.GetData(), 0, true);
	}
	return Report + FString::Printf(TEXT(" | written to layer %s"), *Layers[0]->GetName().ToString());
}

FString UTerLandscapeTools::FixResampledLandscape(const FString& ActorLabel, float SourceScaleXY, bool bDryRun)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	ALandscape* Source = nullptr;
	ALandscape* Target = nullptr;
	for (TActorIterator<ALandscape> It(World); World && It; ++It)
	{
		if (It->GetActorLabel() != ActorLabel) { continue; }
		(FMath::IsNearlyEqual(It->GetActorScale3D().X, SourceScaleXY, 0.5) ? Source : Target) = *It;
	}
	if (!Source || !Target) { return TEXT("error: need both source and resampled landscape with this label"); }
	ULandscapeInfo* SourceInfo = Source->GetLandscapeInfo();
	ULandscapeInfo* TargetInfo = Target->GetLandscapeInfo();
	if (!SourceInfo || !TargetInfo) { return TEXT("error: missing landscape info"); }

	// Source component footprints in world XY.
	TArray<FBox2D> SourceRects;
	for (const auto& Pair : SourceInfo->XYtoComponentMap)
	{
		const FBox Box = Pair.Value->Bounds.GetBox();
		SourceRects.Add(FBox2D(FVector2D(Box.Min), FVector2D(Box.Max)));
	}

	const double SourceZ = Source->GetActorScale3D().Z;
	const FTransform SourceTransform = Source->GetActorTransform();
	TSet<ULandscapeComponent*> ToDelete;
	int32 SharedHeightmaps = 0;
	const int32 ComponentVerts = TargetInfo->ComponentNumSubsections * (TargetInfo->SubsectionSizeQuads + 1);
	for (const auto& Pair : TargetInfo->XYtoComponentMap)
	{
		ULandscapeComponent* Component = Pair.Value;
		// Component centre from its section base, using the target transform with the source Z (Z does not matter here).
		const FVector LocalCenter(Component->GetSectionBase().X + Component->ComponentSizeQuads * 0.5, Component->GetSectionBase().Y + Component->ComponentSizeQuads * 0.5, 0);
		const FVector2D Center(Target->GetActorTransform().TransformPosition(LocalCenter));
		bool bInside = false;
		for (const FBox2D& Rect : SourceRects) { if (Rect.ExpandBy(-1).IsInside(Center)) { bInside = true; break; } }
		if (!bInside)
		{
			ToDelete.Add(Component);
			if (UTexture2D* Heightmap = Component->GetHeightmap()) { SharedHeightmaps += Heightmap->Source.GetSizeX() > (int64(1) << FMath::CeilLogTwo(ComponentVerts)) ? 1 : 0; }
		}
	}
	FString Report = FString::Printf(TEXT("source components=%d scaleZ=%.2f | target components=%d scale=%s | outside source=%d sharedHeightmaps=%d"),
		SourceInfo->XYtoComponentMap.Num(), SourceZ, TargetInfo->XYtoComponentMap.Num(), *Target->GetActorScale3D().ToString(), ToDelete.Num(), SharedHeightmaps);
	if (bDryRun) { return Report; }
	if (SharedHeightmaps > 0) { return Report + TEXT(" | error: shared heightmaps, not deleting"); }

	// 1) Z scale back to the source value (heights were copied as raw values).
	FVector Scale = Target->GetActorScale3D();
	Scale.Z = SourceZ;
	Target->Modify();
	Target->SetActorScale3D(Scale);
	TargetInfo->FixupProxiesTransform(true);

	// 2) Delete the filler components (same steps as the landscape editor's delete tool; heightmaps are per component).
	TargetInfo->Modify();
	TArray<UActorComponent*> Neighbors;
	for (ULandscapeComponent* Component : ToDelete)
	{
		Component->Modify();
		const FIntPoint Base = Component->GetSectionBase() / Component->ComponentSizeQuads;
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				ULandscapeComponent* Neighbor = TargetInfo->XYtoComponentMap.FindRef(Base + FIntPoint(DX, DY));
				if (Neighbor && !ToDelete.Contains(Neighbor)) { Neighbor->Modify(); Neighbors.AddUnique(Neighbor); }
			}
		}
		TArray<UTexture2D*> Textures;
		Textures.Add(Component->GetHeightmap(FGuid()));
		Textures.Append(Component->GetWeightmapTextures(FGuid()));
		TArray<ULandscapeWeightmapUsage*> Usages = Component->GetWeightmapTexturesUsage(FGuid());
		Component->ForEachLayer([&](const FGuid& LayerGuid, FLandscapeLayerComponentData&)
		{
			Textures.Add(Component->GetHeightmap(LayerGuid));
			Textures.Append(Component->GetWeightmapTextures(LayerGuid));
			Usages.Append(Component->GetWeightmapTexturesUsage(LayerGuid));
		});
		for (UTexture2D* Texture : Textures)
		{
			if (!Texture) { continue; }
			Texture->SetFlags(RF_Transactional);
			Texture->Modify();
			Texture->MarkPackageDirty();
			Texture->ClearFlags(RF_Standalone);
		}
		for (ULandscapeWeightmapUsage* Usage : Usages) { if (Usage) { Usage->ClearUsage(Component); } }
		if (ULandscapeHeightfieldCollisionComponent* Collision = Component->GetCollisionComponent()) { Collision->DestroyComponent(); }
		ALandscapeProxy* Proxy = Component->GetLandscapeProxy();
		Component->DestroyComponent();
		if (Proxy) { Proxy->MarkPackageDirty(); }
	}
	{
		FMultiComponentReregisterContext Reregister(Neighbors);
	}
	TargetInfo->RecreateCollisionComponents();
	GEngine->BroadcastLevelActorListChanged();
	return Report + FString::Printf(TEXT(" | done: scale=%s components=%d"), *Target->GetActorScale3D().ToString(), TargetInfo->XYtoComponentMap.Num());
}

FString UTerLandscapeTools::ResampleLandscape(const FString& ActorLabel, int32 NumSubsections, int32 SubsectionSizeQuads, bool bDryRun)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	ALandscape* Landscape = nullptr;
	for (TActorIterator<ALandscape> It(World); World && It; ++It)
	{
		if (It->GetActorLabel() == ActorLabel) { Landscape = *It; break; }
	}
	if (!Landscape) { return TEXT("error: landscape not found"); }
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	if (!Info) { return TEXT("error: no landscape info"); }

	const FLandscapeConfig Old(Info);
	int32 MinX, MinY, MaxX, MaxY;
	const bool bExtent = Info->GetLandscapeExtent(MinX, MinY, MaxX, MaxY);
	int32 Proxies = 0;
	Info->ForEachLandscapeProxy([&Proxies](ALandscapeProxy*) { ++Proxies; return true; });
	FString Report = FString::Printf(TEXT("old: subsections=%d subsectionQuads=%d componentQuads=%d grid=%d scale=%s extent=%d (%d,%d)-(%d,%d) components=%d proxies=%d"),
		Old.ComponentNumSubsections, Old.SubsectionSizeQuads, Old.GetComponentSizeQuads(), Old.GridSizeInComponents,
		*Landscape->GetActorScale3D().ToString(), bExtent, MinX, MinY, MaxX, MaxY, Info->XYtoComponentMap.Num(), Proxies);

	const FLandscapeConfigChange Change(NumSubsections, SubsectionSizeQuads, Old.GridSizeInComponents, ELandscapeResizeMode::Resample, false);
	const float NewScale = Landscape->GetActorScale3D().X * Old.GetComponentSizeQuads() / float(Change.GetComponentSizeQuads());
	Report += FString::Printf(TEXT(" | new: componentQuads=%d scaleXY=%.4f valid=%d"), Change.GetComponentSizeQuads(), NewScale, Change.Validate());
	if (bDryRun || !Change.Validate()) { return Report; }

	TSet<AActor*> ToDelete, Modified;
	ULandscapeInfo* NewInfo = FLandscapeConfigHelper::ChangeConfiguration(Info, Change, ToDelete, Modified);
	for (AActor* Actor : ToDelete)
	{
		if (IsValid(Actor)) { World->EditorDestroyActor(Actor, true); }
	}
	if (!NewInfo) { return Report + TEXT(" | error: ChangeConfiguration failed"); }
	ALandscape* NewLandscape = NewInfo->LandscapeActor.Get();
	int32 NewProxies = 0;
	NewInfo->ForEachLandscapeProxy([&NewProxies](ALandscapeProxy*) { ++NewProxies; return true; });
	const FLandscapeConfig Now(NewInfo);
	return Report + FString::Printf(TEXT(" | done: label=%s scale=%s componentQuads=%d components=%d proxies=%d deleted=%d"),
		NewLandscape ? *NewLandscape->GetActorLabel() : TEXT("?"), NewLandscape ? *NewLandscape->GetActorScale3D().ToString() : TEXT("?"),
		Now.GetComponentSizeQuads(), NewInfo->XYtoComponentMap.Num(), NewProxies, ToDelete.Num());
}
