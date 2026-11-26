#include "TerArmorVFXEditorLibrary.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "Character/TerMuleCarrier.h"
#include "Components/StaticMeshComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "K2Node_Variable.h"
#include "EdGraphSchema_K2.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/DataValidation.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeOp.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#include "NiagaraScript.h"
#include "NiagaraSystem.h"
#include "EdGraphSchema_Niagara.h"
#include "PhysicsEngine/BodySetup.h"
#include "Sound/SoundBase.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "SkeletalMeshAttributes.h"
#include "SkeletalMeshOperations.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectIterator.h"
#include "VFX/TerAnimNotify_ArmorDeathExplosion.h"
#include "VFX/TerArmorVFXComponent.h"
#include "VFX/TerArmorVFXProfile.h"

namespace TerArmorBake
{
static const TCHAR* BlueprintPaths[] = {
	TEXT("/Game/Ter/Enemy/Walker/SwordWalker/Blueprint/BP_SwordWalker_Armor_A"),
	TEXT("/Game/Ter/Enemy/Walker/SwordWalker/Blueprint/BP_SwordWalker_Armor_B"),
	TEXT("/Game/Ter/Enemy/Walker/SpearWalker/Blueprint/BP_SpearWalker_Armor_A"),
	TEXT("/Game/Ter/Enemy/Walker/SpearWalker/Blueprint/BP_SpearWalker_Armor_B") };
static const TCHAR* ProfileNames[] = { TEXT("Sword_A"), TEXT("Sword_B"), TEXT("Spear_A"), TEXT("Spear_B") };
static const TCHAR* Regions[] = { TEXT("Body"), TEXT("Head"), TEXT("Left_Arm"), TEXT("Right_Arm"), TEXT("Left_Leg"), TEXT("Right_Leg") };
static const FString MeshRoot(TEXT("/Game/Ter/Enemy/Walker/Mesh/ArmorParts/"));
static const FString VFXRoot(TEXT("/Game/Ter/VFX/Enemy/ArmoredWalker/"));
static const FString DeathRoot(TEXT("/Game/Ter/Enemy/Walker/Death/"));

TArray<UActorComponent*> Templates(UBlueprint* BP)
{
	TArray<UActorComponent*> Result;
	if (BP->GeneratedClass)
	{
		if (AActor* CDO=Cast<AActor>(BP->GeneratedClass->GetDefaultObject()))
			CDO->GetComponents(Result);
	}
	if (BP->SimpleConstructionScript)
		for (USCS_Node* Node : BP->SimpleConstructionScript->GetAllNodes()) Result.AddUnique(Node->ComponentTemplate);
	return Result;
}

struct FWork
{
	FString Error;
	FString BackupDir;
	TSet<UPackage*> Changed;
	TSet<UPackage*> BackedUp;
	TArray<UBlueprint*> Blueprints;
	TArray<UTerArmorVFXProfile*> Profiles;
	UMaterialInterface* Opaque[2] = {};
	UMaterialInterface* Dissolve[2] = {};
	UAnimSequence* Sequence = nullptr;
	UAnimMontage* Montage = nullptr;
	UNiagaraSystem* Explosion = nullptr;
	UMaterial* CorpseMaterial = nullptr;
	TMap<USkeletalMesh*, TArray<FTerArmorDebrisPiece>> BakedPieces;
	TMap<FString, USkeletalMesh*> Merged;

	bool Fail(const FString& Message) { Error = Message; return false; }
	void Touch(UObject* Object)
	{
		if (!Object || !Object->GetOutermost()->GetName().StartsWith(TEXT("/Game/Ter/")))
		{ Error=TEXT("Refusing to modify a template outside /Game/Ter/. "); return; }
		UPackage* Package = Object->GetOutermost();
		if (!BackedUp.Contains(Package))
		{
			const FString Extension = Package->ContainsMap() ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension();
			const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), Extension);
			if (IFileManager::Get().FileExists(*Filename))
			{
				const FString Relative = Package->GetName().RightChop(6) + Extension;
				const FString Destination = BackupDir / Relative;
				IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
				if (IFileManager::Get().Copy(*Destination, *Filename, false) != COPY_OK) { Error = TEXT("Could not back up ") + Filename; return; }
			}
			BackedUp.Add(Package);
		}
		Object->Modify(); Changed.Add(Package);
	}

	int32 MaterialIndex(UMaterialInterface* Material) const
	{
		for (int32 Index = 0; Index < 2; ++Index) if (Material == Opaque[Index] || Material == Dissolve[Index]) return Index;
		return INDEX_NONE;
	}

	bool Preflight()
	{
		if (!GEditor || GEditor->PlayWorld) return Fail(TEXT("Stop PIE before the bake."));
		for (int32 Index = 0; Index < 4; ++Index)
		{
			UBlueprint* BP = LoadObject<UBlueprint>(nullptr, BlueprintPaths[Index]);
			UTerArmorVFXProfile* Profile = LoadObject<UTerArmorVFXProfile>(nullptr, *(VFXRoot + TEXT("DA_WalkerArmorVFX_") + ProfileNames[Index]));
			if (!BP || !BP->GeneratedClass || !BP->SimpleConstructionScript || !Profile || !Profile->Effects) return Fail(TEXT("Missing armored BP/profile/effects."));
			if (!BP->ParentClass || !BP->ParentClass->HasAnyClassFlags(CLASS_Native)) return Fail(TEXT("Migration expects the four native armored walker parents."));
			if (BP->GetOutermost()->IsDirty() || Profile->GetOutermost()->IsDirty()) return Fail(TEXT("Save the four armored BPs and profiles before migrating."));
			Blueprints.Add(BP); Profiles.Add(Profile);
			if (Profile->Parts.Num() != UE_ARRAY_COUNT(Regions)) return Fail(TEXT("Expected six authored armor parts."));
			TSet<FName> UniqueParts;
			for (const auto& Part : Profile->Parts)
			{
				if (UniqueParts.Contains(Part.EntryId)) return Fail(TEXT("Duplicate armor EntryId."));
				UniqueParts.Add(Part.EntryId);
				if (!TArray<FString>({ TEXT("Body"), TEXT("Head"), TEXT("Left_Arm"), TEXT("Right_Arm"), TEXT("Left_Leg"), TEXT("Right_Leg") }).Contains(Part.EntryId.ToString()))
					return Fail(TEXT("Unknown armor EntryId."));
			}
			for (UActorComponent* Component : Templates(BP))
				if (auto* Skeletal = Cast<USkeletalMeshComponent>(Component); Skeletal && Skeletal->ComponentHasTag(TEXT("ArmorVisual")))
				{
					USkeletalMesh* Source = Skeletal->GetSkeletalMeshAsset();
					if (Source && Source->GetOutermost()->IsDirty()) return Fail(TEXT("Save exterior meshes before baking."));
					if (!Source || !Source->GetPathName().StartsWith(MeshRoot) || !Source->GetResourceForRendering()
						|| Source->GetResourceForRendering()->LODRenderData.IsEmpty()) return Fail(TEXT("Missing exterior render data."));
					const auto& LOD = Source->GetResourceForRendering()->LODRenderData[0];
					if (!LOD.StaticVertexBuffers.PositionVertexBuffer.GetVertexData() || !LOD.StaticVertexBuffers.StaticMeshVertexBuffer.GetTangentData() || !LOD.StaticVertexBuffers.StaticMeshVertexBuffer.GetTexCoordData())
						return Fail(TEXT("Editor source geometry is unavailable; reload source meshes before baking."));
					if (!Skeletal->GetRelativeTransform().Equals(FTransform::Identity)) return Fail(TEXT("Exterior must align with the leader mesh before baking."));
				}
		}
		Opaque[0] = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Ter/Enemy/Walker/Material/MI_Walker_Armor"));
		Opaque[1] = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Ter/Enemy/Walker/Material/MI_Walker_Base"));
		Dissolve[0] = LoadObject<UMaterialInterface>(nullptr, *(DeathRoot + TEXT("MI_ArmoredWalker_Corpse_Armor")));
		Dissolve[1] = LoadObject<UMaterialInterface>(nullptr, *(DeathRoot + TEXT("MI_ArmoredWalker_Corpse_Base")));
		CorpseMaterial = LoadObject<UMaterial>(nullptr, *(DeathRoot + TEXT("M_ArmoredWalker_Corpse")));
		Sequence = LoadObject<UAnimSequence>(nullptr, *(DeathRoot + TEXT("AS_ArmoredWalker_MalfunctionDeath")));
		Montage = LoadObject<UAnimMontage>(nullptr, *(DeathRoot + TEXT("AM_ArmoredWalker_MalfunctionDeath")));
		Explosion = LoadObject<UNiagaraSystem>(nullptr, *(VFXRoot + TEXT("Death/NS_ArmoredWalker_DeathMissileImpact")));
		if (!Opaque[0] || !Opaque[1] || !Dissolve[0] || !Dissolve[1] || !CorpseMaterial || !Sequence || !Montage || !Explosion)
			return Fail(TEXT("Missing shared death assets."));
		for (UBlueprint* BP : Blueprints)
			for (UActorComponent* Component : Templates(BP))
				if (auto* Skeletal=Cast<USkeletalMeshComponent>(Component))
				{
					if (!Skeletal->GetOutermost()->GetName().StartsWith(TEXT("/Game/Ter/"))) return Fail(TEXT("Unexpected native template ownership; refusing to modify the parent class."));
					for (int32 Slot=0; Slot<Skeletal->GetNumMaterials(); ++Slot)
						if (MaterialIndex(Skeletal->GetMaterial(Slot))==INDEX_NONE) return Fail(TEXT("Unexpected skeletal material; preserve it explicitly before migration."));
				}
		for (UObject* Object : { static_cast<UObject*>(CorpseMaterial), static_cast<UObject*>(Sequence), static_cast<UObject*>(Explosion), static_cast<UObject*>(Dissolve[0]), static_cast<UObject*>(Dissolve[1]) })
			if (Object->GetOutermost()->IsDirty()) return Fail(TEXT("Save shared death assets before migrating."));
		for (const TCHAR* Variant : { TEXT("A"), TEXT("B") })
			for (const TCHAR* Region : Regions)
			{
				USkeletalMesh* Source = LoadObject<USkeletalMesh>(nullptr, *(MeshRoot + TEXT("SK_Walker_ARMOR_") + Variant + TEXT("_") + Region + TEXT("_Retained")));
				if (!Source || !Source->GetMeshDescription(0)) return Fail(TEXT("Missing retained source mesh description."));
				if (Source->GetOutermost()->IsDirty()) return Fail(TEXT("Save retained source meshes before baking."));
			}
		return true;
	}

	/** ExcludedRoots/ExcludedMaterials drop those subtrees and material slots; any exclusion bypasses the whole-mesh cache.
	 * OutTriangles, when set, receives the number of triangles assigned to the returned pieces. */
	TArray<FTerArmorDebrisPiece> BakePieces(USkeletalMesh* Source, bool bSplitFrontBack,
		FName RootBone = NAME_None, const FString& Destination = FString(), bool bPreview = false, int32 RequiredMaterial = INDEX_NONE,
		const TArray<FName>& ExcludedRoots = TArray<FName>(), const TArray<int32>& ExcludedMaterials = TArray<int32>(), int32* OutTriangles = nullptr);
	bool SaveChanged();
	USkeletalMesh* MergeRetained(const FString& Variant);
	bool ConfigureNiagara();
	bool ConfigureDissolve();
	bool ConfigureBlueprint(int32 Index);
	bool Execute();
};

TArray<FTerArmorDebrisPiece> FWork::BakePieces(USkeletalMesh* Source, const bool bSplitFrontBack,
	const FName RootBone, const FString& Destination, const bool bPreview, const int32 RequiredMaterial,
	const TArray<FName>& ExcludedRoots, const TArray<int32>& ExcludedMaterials, int32* OutTriangles)
{
	const bool bWholeMesh = RootBone.IsNone() && RequiredMaterial == INDEX_NONE && ExcludedRoots.IsEmpty() && ExcludedMaterials.IsEmpty();
	if (bWholeMesh)
		if (const auto* Existing = BakedPieces.Find(Source)) return *Existing;
	TArray<int32> ExcludedRootIndices;
	for (const FName Excluded : ExcludedRoots)
	{
		const int32 Index = Source->GetRefSkeleton().FindBoneIndex(Excluded);
		if (Index == INDEX_NONE) { Fail(TEXT("Missing excluded fragment root bone.")); return {}; }
		ExcludedRootIndices.Add(Index);
	}
	const int32 RootIndex = Source->GetRefSkeleton().FindBoneIndex(RootBone);
	if (!RootBone.IsNone() && RootIndex == INDEX_NONE) { Fail(TEXT("Missing fragment root bone.")); return {}; }
	TArray<FTerArmorDebrisPiece> Result;
	const auto& LOD = Source->GetResourceForRendering()->LODRenderData[0];
	const auto& Vertices = LOD.StaticVertexBuffers.PositionVertexBuffer;
	const auto& Attributes = LOD.StaticVertexBuffers.StaticMeshVertexBuffer;
	const auto& Weights = LOD.SkinWeightVertexBuffer;
	const auto* Indices = LOD.MultiSizeIndexContainer.GetIndexBuffer();
	if (!Indices) { Fail(TEXT("Missing exterior index buffer.")); return {}; }
	struct FTriangle { FIntVector Vertices; int32 Material; };
	TArray<FTriangle> Triangles;
	TMap<int32, TArray<int32>> Groups;
	for (const auto& Section : LOD.RenderSections)
	{
		if (RequiredMaterial != INDEX_NONE && Section.MaterialIndex != RequiredMaterial) continue;
		if (ExcludedMaterials.Contains(Section.MaterialIndex)) continue;
		for (uint32 Triangle = 0; Triangle < Section.NumTriangles; ++Triangle)
		{
			const uint32 Start = Section.BaseIndex + Triangle*3;
			FIntVector V(Indices->Get(Start), Indices->Get(Start+1), Indices->Get(Start+2));
			TMap<int32, uint32> Totals;
			for (int32 Corner = 0; Corner < 3; ++Corner)
				for (uint32 Influence = 0; Influence < Weights.GetMaxBoneInfluences(); ++Influence)
				{
					const uint16 Weight = Weights.GetBoneWeight(V[Corner], Influence);
					if (Weight) Totals.FindOrAdd(Section.BoneMap[Weights.GetBoneIndex(V[Corner], Influence)]) += Weight;
				}
			int32 Bone = INDEX_NONE; uint32 Best = 0;
			for (const auto& Pair : Totals) if (Pair.Value > Best || (Pair.Value == Best && Pair.Key < Bone)) { Best=Pair.Value; Bone=Pair.Key; }
			if (Bone == INDEX_NONE) { Fail(TEXT("Exterior contains an unweighted triangle.")); return {}; }
			if (RootIndex != INDEX_NONE)
			{
				int32 Ancestor = Bone;
				while (Ancestor != INDEX_NONE && Ancestor != RootIndex)
					Ancestor = Source->GetRefSkeleton().GetParentIndex(Ancestor);
				if (Ancestor != RootIndex) continue;
			}
			if (!ExcludedRootIndices.IsEmpty())
			{
				int32 Ancestor = Bone;
				while (Ancestor != INDEX_NONE && !ExcludedRootIndices.Contains(Ancestor))
					Ancestor = Source->GetRefSkeleton().GetParentIndex(Ancestor);
				if (Ancestor != INDEX_NONE) continue;
			}
			Groups.FindOrAdd(Bone).Add(Triangles.Add({ V, Section.MaterialIndex }));
		}
	}
	if (OutTriangles) *OutTriangles = Triangles.Num();
	TArray<FTransform> RefPose = Source->GetRefSkeleton().GetRefBonePose();
	for (int32 Bone=0; Bone<RefPose.Num(); ++Bone)
		if (const int32 Parent=Source->GetRefSkeleton().GetParentIndex(Bone); Parent != INDEX_NONE) RefPose[Bone] *= RefPose[Parent];
	TArray<int32> Bones; Groups.GetKeys(Bones); Bones.Sort();
	// A torso bone group wraps around the body; split it into front and back plates so each falls away on its own side.
	struct FCluster { int32 Bone; TArray<int32> Triangles; const TCHAR* Suffix; };
	TArray<FCluster> Clusters;
	constexpr int32 MinSplitTriangles = 12;
	for (int32 Bone : Bones)
	{
		if (!bSplitFrontBack)
		{
			Clusters.Add({ Bone, Groups[Bone], TEXT("") });
			continue;
		}
		const double BoneForward = RefPose[Bone].GetLocation().Y;   // the skeleton faces +Y
		TArray<int32> Front, Back;
		for (int32 Index : Groups[Bone])
		{
			double CentroidForward = 0.0;
			for (int32 C=0; C<3; ++C) CentroidForward += Vertices.VertexPosition(Triangles[Index].Vertices[C]).Y / 3.0;
			(CentroidForward >= BoneForward ? Front : Back).Add(Index);
		}
		if (Front.Num() < MinSplitTriangles || Back.Num() < MinSplitTriangles) Clusters.Add({ Bone, Groups[Bone], TEXT("") });
		else { Clusters.Add({ Bone, MoveTemp(Front), TEXT("_Front") }); Clusters.Add({ Bone, MoveTemp(Back), TEXT("_Back") }); }
	}
	for (const FCluster& Cluster : Clusters)
	{
		const int32 Bone = Cluster.Bone;
		if (bPreview)
		{
			Result.AddDefaulted_GetRef().Bone = Source->GetRefSkeleton().GetBoneName(Bone);
			continue;
		}

		FBox Bounds(ForceInit);
		for (int32 Index : Cluster.Triangles) for (int32 C=0; C<3; ++C)
			Bounds += RefPose[Bone].InverseTransformPosition(FVector(Vertices.VertexPosition(Triangles[Index].Vertices[C])));
		const FVector Center = Bounds.GetCenter();
		FMeshDescription Description;
		FStaticMeshAttributes Attr(Description); Attr.Register();
		Attr.GetVertexInstanceUVs().SetNumChannels(Attributes.GetNumTexCoords());
		TArray<FPolygonGroupID> MaterialGroups;
		for (int32 Index=0; Index<Source->GetMaterials().Num(); ++Index)
		{
			const FPolygonGroupID Group = Description.CreatePolygonGroup(); MaterialGroups.Add(Group);
			Attr.GetPolygonGroupMaterialSlotNames()[Group] = FName(*FString::Printf(TEXT("Slot_%d"), Index));
		}
		for (int32 Index : Cluster.Triangles)
		{
			TArray<FVertexInstanceID, TInlineAllocator<3>> Corners;
			for (int32 Corner=0; Corner<3; ++Corner)
			{
				const int32 Original=Triangles[Index].Vertices[Corner];
				const FVertexID Vertex=Description.CreateVertex();
				Attr.GetVertexPositions()[Vertex] = FVector3f(RefPose[Bone].InverseTransformPosition(FVector(Vertices.VertexPosition(Original))) - Center);
				const FVertexInstanceID Instance=Description.CreateVertexInstance(Vertex); Corners.Add(Instance);
				const FVector Normal=RefPose[Bone].ToMatrixWithScale().GetTransposed().TransformVector(FVector(Attributes.VertexTangentZ(Original))).GetSafeNormal();
				const FVector Tangent=RefPose[Bone].InverseTransformVector(FVector(Attributes.VertexTangentX(Original))).GetSafeNormal();
				const FVector Bitangent=RefPose[Bone].InverseTransformVector(FVector(Attributes.VertexTangentY(Original)));
				Attr.GetVertexInstanceNormals()[Instance]=FVector3f(Normal);
				Attr.GetVertexInstanceTangents()[Instance]=FVector3f(Tangent);
				Attr.GetVertexInstanceBinormalSigns()[Instance]=FVector::DotProduct(FVector::CrossProduct(Normal,Tangent),Bitangent)<0 ? -1 : 1;
				const auto& Colors=LOD.StaticVertexBuffers.ColorVertexBuffer;
				const FLinearColor Color=Colors.GetNumVertices()>0 && Colors.GetVertexData() ? Colors.VertexColor(Original).ReinterpretAsLinear() : FLinearColor::White;
				Attr.GetVertexInstanceColors()[Instance]=FVector4f(Color.R,Color.G,Color.B,Color.A);
				for (uint32 UV=0; UV<Attributes.GetNumTexCoords(); ++UV) Attr.GetVertexInstanceUVs().Set(Instance,UV,Attributes.GetVertexUV(Original,UV));
			}
			Description.CreatePolygon(MaterialGroups[Triangles[Index].Material], Corners);
		}
		const FString Name=TEXT("SM_")+Source->GetName()+TEXT("_")+Source->GetRefSkeleton().GetBoneName(Bone).ToString()+Cluster.Suffix;
		UPackage* Package=CreatePackage(*((Destination.IsEmpty() ? MeshRoot+TEXT("Optimized/Debris/") : Destination)+Name));
		UStaticMesh* Fragment=LoadObject<UStaticMesh>(nullptr,*(Package->GetName()+TEXT(".")+Name),nullptr,LOAD_NoWarn);
		if (Fragment && Package->IsDirty()) { Fail(TEXT("Save generated fragments before rebaking.")); return {}; }
		if (!Fragment) { Fragment=NewObject<UStaticMesh>(Package,*Name,RF_Public|RF_Standalone|RF_Transactional); FAssetRegistryModule::AssetCreated(Fragment); }
		Touch(Fragment); if (!Error.IsEmpty()) return {};
		Fragment->SetNumSourceModels(1);
		Fragment->GetSourceModel(0).BuildSettings.bRecomputeNormals=false;
		Fragment->GetSourceModel(0).BuildSettings.bRecomputeTangents=false;
		Fragment->GetStaticMaterials().Reset();
		for (int32 Index=0; Index<Source->GetMaterials().Num(); ++Index)
			Fragment->GetStaticMaterials().Add(FStaticMaterial(Source->GetMaterials()[Index].MaterialInterface,
				FName(*FString::Printf(TEXT("Slot_%d"),Index)),FName(*FString::Printf(TEXT("Slot_%d"),Index))));
		UStaticMesh::FBuildMeshDescriptionsParams Params; Params.bBuildSimpleCollision=false;
		if (!Fragment->BuildFromMeshDescriptions({ &Description },Params)) { Fail(TEXT("Failed to build baked fragment.")); return {}; }
		Fragment->CreateBodySetup();
		UBodySetup* Body=Fragment->GetBodySetup(); Body->AggGeom.EmptyElements();
		const FVector Size=Bounds.GetSize().ComponentMax(FVector(1));
		Body->AggGeom.BoxElems.Add(FKBoxElem(Size.X,Size.Y,Size.Z)); Body->CollisionTraceFlag=CTF_UseSimpleAsComplex;
		Body->InvalidatePhysicsData(); Body->CreatePhysicsMeshes();
		FTerArmorDebrisPiece& Piece=Result.AddDefaulted_GetRef(); Piece.Mesh=Fragment;
		Piece.Bone=Source->GetRefSkeleton().GetBoneName(Bone); Piece.BoneLocalTransform=FTransform(Center);
		if (*Cluster.Suffix)   // split plates fly off on their own side of the body
			Piece.LaunchDirection=RefPose[Bone].InverseTransformVectorNoScale(FVector(0, FCString::Strcmp(Cluster.Suffix, TEXT("_Front"))==0 ? 1 : -1, 0));
	}
	if (bWholeMesh && !bPreview) BakedPieces.Add(Source,Result);
	return Result;
}

USkeletalMesh* FWork::MergeRetained(const FString& Variant)
{
	if (auto* const* Found=Merged.Find(Variant)) return *Found;
	TArray<USkeletalMesh*> Sources;
	for (const TCHAR* Region : Regions)
		Sources.Add(LoadObject<USkeletalMesh>(nullptr, *(MeshRoot+TEXT("SK_Walker_ARMOR_")+Variant+TEXT("_")+Region+TEXT("_Retained"))));
	FMeshDescription Combined;
	USkeletalMesh* Leader=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Ter/Enemy/Walker/Mesh/SK_Walker_Base"));
	if (!Leader) { Fail(TEXT("Missing walker leader mesh.")); return nullptr; }
	const FReferenceSkeleton& TargetSkeleton=Leader->GetRefSkeleton();
	FSkeletalMeshAttributes CombinedSkin(Combined); CombinedSkin.Register();
	for (int32 Bone=0; Bone<TargetSkeleton.GetNum(); ++Bone)
	{
		const FBoneID Id=CombinedSkin.CreateBone();
		CombinedSkin.GetBoneNames()[Id]=TargetSkeleton.GetBoneName(Bone);
		CombinedSkin.GetBoneParentIndices()[Id]=TargetSkeleton.GetParentIndex(Bone);
		CombinedSkin.GetBonePoses()[Id]=TargetSkeleton.GetRefBonePose()[Bone];
	}
	auto NormalizeMaterials=[&](USkeletalMesh* Source,FMeshDescription& Desc)
	{
		FStaticMeshAttributes Attr(Desc);
		for (FPolygonGroupID Group : Desc.PolygonGroups().GetElementIDs())
		{
			const FName Slot=Attr.GetPolygonGroupMaterialSlotNames()[Group];
			int32 Index=Source->GetMaterials().IndexOfByPredicate([Slot](const FSkeletalMaterial& Mat) { return Mat.MaterialSlotName==Slot || Mat.ImportedMaterialSlotName==Slot; });
			if (Index==INDEX_NONE && Source->GetMaterials().IsValidIndex(Group.GetValue())) Index=Group.GetValue();
			if (Index==INDEX_NONE) return Fail(TEXT("Cannot resolve retained polygon material."));
			const int32 Canonical=MaterialIndex(Source->GetMaterials()[Index].MaterialInterface);
			if (Canonical==INDEX_NONE) return Fail(TEXT("Unexpected retained material; bake would change its appearance."));
			Attr.GetPolygonGroupMaterialSlotNames()[Group]=FName(*FString::Printf(TEXT("ArmorMat_%d"),Canonical));
		}
		return true;
	};
	int32 ExpectedVertices=0,ExpectedTriangles=0;
	for (int32 Index=0; Index<Sources.Num(); ++Index)
	{
		USkeletalMesh* Source=Sources[Index];
		FMeshDescription Description=*Source->GetMeshDescription(0);
		FElementIDRemappings Remappings; Description.Compact(Remappings);
		if (!NormalizeMaterials(Source,Description)) return nullptr;
		ExpectedVertices+=Description.Vertices().Num(); ExpectedTriangles+=Description.Triangles().Num();
		FSkeletalMeshOperations::FSkeletalMeshAppendSettings SkinSettings;
		SkinSettings.SourceVertexIDOffset=Combined.Vertices().GetArraySize();
		FSkeletalMeshConstAttributes SourceSkin(Description);
		const bool bHasBoneNames=SourceSkin.HasBoneNameAttribute() && SourceSkin.GetNumBones()>0;
		SkinSettings.SourceRemapBoneIndex.SetNum(bHasBoneNames ? SourceSkin.GetNumBones() : Source->GetRefSkeleton().GetNum());
		for (int32 Bone=0; Bone<SkinSettings.SourceRemapBoneIndex.Num(); ++Bone)
		{
			const FName Name=bHasBoneNames ? SourceSkin.GetBoneNames()[FBoneID(Bone)] : Source->GetRefSkeleton().GetBoneName(Bone);
			const int32 Target=TargetSkeleton.FindBoneIndex(Name);
			if (Target==INDEX_NONE) { Fail(TEXT("Retained bone mapping is incomplete.")); return nullptr; }
			SkinSettings.SourceRemapBoneIndex[Bone]=Target;
		}
		FStaticMeshOperations::FAppendSettings Settings;
		for (bool& UV : Settings.bMergeUVChannels) UV=true;
		Settings.PolygonGroupsDelegate.BindLambda([](const FMeshDescription& From,FMeshDescription& To,PolygonGroupMap& Map)
		{
			FStaticMeshConstAttributes FromAttr(From); FStaticMeshAttributes ToAttr(To);
			for (FPolygonGroupID Group : From.PolygonGroups().GetElementIDs())
			{
				const FName Slot=FromAttr.GetPolygonGroupMaterialSlotNames()[Group];
				FPolygonGroupID Match(INDEX_NONE);
				for (FPolygonGroupID Existing : To.PolygonGroups().GetElementIDs())
					if (ToAttr.GetPolygonGroupMaterialSlotNames()[Existing]==Slot) { Match=Existing; break; }
				if (Match.GetValue()==INDEX_NONE) { Match=To.CreatePolygonGroup(); ToAttr.GetPolygonGroupMaterialSlotNames()[Match]=Slot; }
				Map.Add(Group,Match);
			}
		});
		FStaticMeshOperations::AppendMeshDescription(Description,Combined,Settings);
		FSkeletalMeshOperations::AppendSkinWeight(Description,Combined,SkinSettings);
	}
	if (Combined.Vertices().Num()!=ExpectedVertices || Combined.Triangles().Num()!=ExpectedTriangles || Combined.PolygonGroups().Num()>2)
	{ Fail(TEXT("Retained merge failed geometry/material preservation checks.")); return nullptr; }
	const FString Name=TEXT("SK_Walker_Armor_")+Variant+TEXT("_RetainedMerged");
	UPackage* Package=CreatePackage(*(MeshRoot+TEXT("Optimized/")+Name));
	USkeletalMesh* Target=LoadObject<USkeletalMesh>(nullptr,*(Package->GetName()+TEXT(".")+Name),nullptr,LOAD_NoWarn);
	if (Target && Package->IsDirty()) { Fail(TEXT("Save the generated retained mesh before rebaking.")); return nullptr; }
	if (!Target) { Target=DuplicateObject<USkeletalMesh>(Sources[0],Package,*Name); FAssetRegistryModule::AssetCreated(Target); }
	Touch(Target); if (!Error.IsEmpty()) return nullptr;
	Target->SetRefSkeleton(TargetSkeleton);
	Target->SetSkeleton(Leader->GetSkeleton());
	Target->GetMaterials().Reset();
	for (int32 Index=0; Index<2; ++Index)
	{
		FSkeletalMaterial Material; Material.MaterialInterface=Opaque[Index];
		Material.MaterialSlotName=Material.ImportedMaterialSlotName=FName(*FString::Printf(TEXT("ArmorMat_%d"),Index));
		Target->GetMaterials().Add(Material);
	}
	FBox Bounds(ForceInit); FStaticMeshConstAttributes CombinedAttributes(Combined);
	for (FVertexID Vertex : Combined.Vertices().GetElementIDs()) Bounds+=FVector(CombinedAttributes.GetVertexPositions()[Vertex]);
	Target->SetImportedBounds(FBoxSphereBounds(Bounds));
	Target->CreateMeshDescription(0,MoveTemp(Combined));
	if (!Target->CommitMeshDescription(0)) { Fail(TEXT("Could not commit merged retained geometry.")); return nullptr; }
	Target->SetPhysicsAsset(nullptr);
	Target->Build();
	Merged.Add(Variant,Target);
	return Target;
}

bool FWork::ConfigureDissolve()
{
	Touch(CorpseMaterial); if (!Error.IsEmpty()) return false;
	UMaterialExpressionCustom* Custom=nullptr;
	UMaterialExpressionScalarParameter* Start=nullptr;
	UMaterialExpressionScalarParameter* Duration=nullptr;
	for (UMaterialExpression* Expression : CorpseMaterial->GetExpressions())
	{
		if (auto* Scalar=Cast<UMaterialExpressionScalarParameter>(Expression))
		{
			if (Scalar->ParameterName==TEXT("CorpseDissolveStart")) Start=Scalar;
			if (Scalar->ParameterName==TEXT("CorpseDissolveDuration")) Duration=Scalar;
		}
		if (auto* Hlsl=Cast<UMaterialExpressionCustom>(Expression)) Custom=Hlsl;
	}
	if (!Start || !Custom) return Fail(TEXT("Unexpected corpse material graph."));
	if (!Duration)
		Duration=Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(CorpseMaterial,UMaterialExpressionScalarParameter::StaticClass(),-600,2050));
	Start->bUseCustomPrimitiveData=true; Start->PrimitiveDataIndex=TerArmorPresentation::DissolveStartIndex;
	Duration->ParameterName=TEXT("CorpseDissolveDuration"); Duration->DefaultValue=1;
	Duration->bUseCustomPrimitiveData=true; Duration->PrimitiveDataIndex=TerArmorPresentation::DissolveDurationIndex;
	if (!Custom->Inputs.ContainsByPredicate([](const FCustomInput& Input) { return Input.InputName==TEXT("Duration"); }))
	{
		FCustomInput Input; Input.InputName=TEXT("Duration"); Custom->Inputs.Add(Input);
	}
	Custom->Code=TEXT("float n = frac(sin(dot(floor(UV * 64.0), float2(12.9898,78.233))) * 43758.5453); return Start <= 0.0 ? 1.0 : n + 0.01 - 1.02 * saturate((Clock - Start) / max(Duration, 0.001));");
	if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Duration,TEXT(""),Custom,TEXT("Duration"))) return Fail(TEXT("Could not connect dissolve duration."));
	UMaterialEditingLibrary::ConnectMaterialProperty(Custom,TEXT(""),MP_OpacityMask);
	auto* Mask=static_cast<FScalarMaterialInput*>(CorpseMaterial->GetExpressionInputForProperty(MP_OpacityMask));
	Mask->UseConstant=false;
	CorpseMaterial->BlendMode=BLEND_Masked;
	const TArray<FString> Errors=UMaterialEditingLibrary::RecompileMaterial(CorpseMaterial);
	if (!Errors.IsEmpty()) return Fail(FString::Join(Errors,TEXT("\n")));
	for (UMaterialInterface* Material : Dissolve)
	{
		auto* Instance=Cast<UMaterialInstanceConstant>(Material);
		if (!Instance) return Fail(TEXT("Expected constant corpse material instances."));
		Touch(Instance); if (!Error.IsEmpty()) return false;
		UMaterialEditingLibrary::UpdateMaterialInstance(Instance);
	}
	return true;
}

bool FWork::ConfigureNiagara()
{
	Touch(Explosion); if (!Error.IsEmpty()) return false;
	TArray<UNiagaraGraph*> Graphs;
	ForEachObjectWithOuter(Explosion,[&](UObject* Object) { if (auto* Graph=Cast<UNiagaraGraph>(Object)) Graphs.Add(Graph); },EGetObjectsFlags::IncludeNestedObjects);
	for (UNiagaraGraph* Graph : Graphs)
		for (UEdGraphNode* Node : Graph->Nodes)
			if (Node->NodeComment==TEXT("TerExplosionScale v1")) return true;
	const UEdGraphSchema_Niagara* Schema=GetDefault<UEdGraphSchema_Niagara>();
	int32 Wrapped=0;
	for (UNiagaraGraph* Graph : Graphs)
	{
		auto Original=Graph->Nodes;
		for (UEdGraphNode* Node : Original)
		{
			// Map-get's concrete class is private to NiagaraEditor. Use its exported
			// stack utility (which accepts the opaque map-base type) to add the pin.
			if (Node->GetClass()->GetFName()!=TEXT("NiagaraNodeParameterMapGet")) continue;
			auto* Get=Cast<UNiagaraNode>(Node); if (!Get) continue;
			TArray<UEdGraphPin*> Outputs; Get->GetOutputPins(Outputs);
			TArray<UEdGraphPin*> Inputs; Get->GetInputPins(Inputs);
			for (UEdGraphPin* Output : Outputs)
			{
				if (Output->PinName!=TEXT("Engine.Owner.Scale") || Output->LinkedTo.IsEmpty()) continue;
				if (Inputs.IsEmpty() || Inputs[0]->LinkedTo.IsEmpty()) return Fail(TEXT("Owner scale has no parameter-map source."));
				const TArray<UEdGraphPin*> Consumers=Output->LinkedTo;
				UEdGraphPin* Value=Get->FindPin(TEXT("User.ExplosionScale"),EGPD_Output);
				if (!Value)
				{
					FNiagaraStackGraphUtilities::AddNewVariableToParameterMapNode(
						reinterpret_cast<UNiagaraNodeParameterMapBase*>(Get),false,
						FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.ExplosionScale")));
					Value=Get->FindPin(TEXT("User.ExplosionScale"),EGPD_Output);
				}
				if (!Value) return Fail(TEXT("Could not add Niagara user scale read."));
				FGraphNodeCreator<UNiagaraNodeOp> OpCreator(*Graph);
				auto* Multiply=OpCreator.CreateNode(); Multiply->OpName=FName(TEXT("Numeric::Mul"));
				Multiply->NodeComment=TEXT("TerExplosionScale v1"); OpCreator.Finalize();
				TArray<UEdGraphPin*> A; Multiply->GetInputPins(A); TArray<UEdGraphPin*> R; Multiply->GetOutputPins(R);
				if (A.Num()<2 || R.IsEmpty()) return Fail(TEXT("Could not allocate Niagara multiply pins."));
				A[0]->PinType=Output->PinType; A[1]->PinType=Value->PinType; R[0]->PinType=Output->PinType;
				if (!Schema->TryCreateConnection(Output,A[0]) || !Schema->TryCreateConnection(Value,A[1])) return Fail(TEXT("Could not link Niagara scale multiplier."));
				for (UEdGraphPin* Consumer : Consumers)
				{
					Output->BreakLinkTo(Consumer);
					if (!Schema->TryCreateConnection(R[0],Consumer)) return Fail(TEXT("Could not reconnect owner scale consumer."));
				}
				Multiply->MarkNodeRequiresSynchronization(TEXT("TerExplosionScale"),true);
				++Wrapped;
			}
		}
	}
	if (!Wrapped) return Fail(TEXT("No owner-scale reads found; refusing to create an unused user parameter."));
	const FNiagaraVariable Variable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.ExplosionScale"));
	if (Explosion->GetExposedParameters().IndexOf(Variable)==INDEX_NONE) return Fail(TEXT("Missing User.ExplosionScale."));
	const float Previous=Explosion->GetExposedParameters().GetParameterValue<float>(Variable);
	// Replace the legacy BP multiplier with a real Niagara parameter, preserving the visible size.
	Explosion->GetExposedParameters().SetParameterValue<float>(Previous*3.2f,Variable,true);
	Explosion->RequestCompile(false); Explosion->WaitForCompilationComplete();
	return Explosion->IsValid() && Explosion->IsReadyToRun() ? true : Fail(TEXT("Monster death Niagara compilation failed."));
}

bool FWork::ConfigureBlueprint(int32 Index)
{
	UBlueprint* BP=Blueprints[Index]; UTerArmorVFXProfile* Profile=Profiles[Index];
	Touch(BP); Touch(Profile); if (!Error.IsEmpty()) return false;
	const FString Variant=(Index%2)==0 ? TEXT("A") : TEXT("B");
	USkeletalMesh* Retained=MergeRetained(Variant); if (!Retained) return false;
	Profile->RetainedMesh=Retained;
	if (Profile->PresentationVersion!=TerArmorPresentation::DataVersion)
	{
		Profile->Death.Montage=Montage; Profile->Death.Explosion=Explosion;
		Profile->Death.ExplosionSound=LoadObject<USoundBase>(nullptr,TEXT("/Game/Ter/Boss/Crunch/Sound/SC/SC_Explode"));
		Profile->Death.ExplosionSocket=TEXT("spine_03"); Profile->Death.ExplosionOffset=FTransform::Identity;
		Profile->Death.MaxMalfunctionDuration=FMath::Max(3.0f,Montage->GetPlayLength()+0.2f);
		Profile->Death.Materials.Reset();
		for (int32 Material=0; Material<2; ++Material)
		{
			FTerArmorDissolveMaterial Pair; Pair.Intact=Opaque[Material]; Pair.Dissolving=Dissolve[Material]; Profile->Death.Materials.Add(Pair);
		}
	}
	if (Profile->Death.Impulses.IsEmpty())
	{
		const FName Bones[]={ TEXT("head"),TEXT("upperarm_l"),TEXT("upperarm_r"),TEXT("thigh_l"),TEXT("thigh_r") };
		const FVector Velocities[]={ {49,0,465.5},{-58.8,-416.5,220.5},{73.5,416.5,245},{98,-294,171.5},{-88.2,294,196} };
		for (int32 Part=0; Part<UE_ARRAY_COUNT(Bones); ++Part)
		{
			FTerArmorDeathImpulse Impulse; Impulse.Bone=Bones[Part]; Impulse.Velocity=Velocities[Part];
			Impulse.AngularVelocity=FVector(300+Part*40,-450+Part*80,650-Part*90)*0.49;
			Profile->Death.Impulses.Add(Impulse);
		}
	}
	const TArray<UActorComponent*> Components=Templates(BP);
	for (auto& Part : Profile->Parts)
	{
		Part.Debris.Reset();
		for (UActorComponent* Component : Components)
			if (auto* Source=Cast<USkeletalMeshComponent>(Component); Source && Source->ComponentHasTag(TEXT("ArmorVisual")) && Source->ComponentHasTag(Part.EntryId))
			{
				Part.Debris.Append(BakePieces(Source->GetSkeletalMeshAsset(), Part.EntryId == TEXT("Body")));
				if (!Error.IsEmpty()) return false;
			}
		if (Part.Debris.IsEmpty()) return Fail(TEXT("No exterior fragments found for ")+Part.EntryId.ToString());
	}
	TSet<FName> RemovedVariables;
	TArray<USCS_Node*> RemoveComponents;
	for (USCS_Node* Node : BP->SimpleConstructionScript->GetAllNodes())
	{
		const FString Name=Node->GetVariableName().ToString();
		if (Name==TEXT("AndroidDeath") || (Name.StartsWith(TEXT("ArmorRemnant_")) && Name!=TEXT("ArmorRemnant_Body")))
		{ RemovedVariables.Add(Node->GetVariableName()); RemoveComponents.Add(Node); }
		if (Name==TEXT("ArmorRemnant_Body"))
		{
			auto* Body=CastChecked<USkeletalMeshComponent>(Node->ComponentTemplate);
			Touch(Body); if (!Error.IsEmpty()) return false;
			Body->SetSkeletalMeshAsset(Retained); Body->OverrideMaterials.Reset();
		}
	}
	TArray<UEdGraph*> Graphs; BP->GetAllGraphs(Graphs);
	for (UEdGraph* Graph : Graphs)
	{
		TSet<UEdGraphNode*> RemoveNodes;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (Node->GetName().StartsWith(TEXT("AndroidDeathActor_"))) RemoveNodes.Add(Node);
			if (auto* Variable=Cast<UK2Node_Variable>(Node); Variable && RemovedVariables.Contains(Variable->GetVarName()))
			{
				RemoveNodes.Add(Node);
				for (UEdGraphPin* Pin : Node->Pins)
					if (Pin->Direction==EGPD_Output)
						for (UEdGraphPin* Linked : Pin->LinkedTo) RemoveNodes.Add(Linked->GetOwningNode());
			}
		}
		// Resolve full removed chains before breaking any edges (adjacent setup calls are common).
		TArray<TPair<UEdGraphPin*,UEdGraphPin*>> Bypass;
		TFunction<void(UEdGraphNode*,TSet<UEdGraphNode*>&,TArray<UEdGraphPin*>&)> FindSurvivors;
		FindSurvivors=[&](UEdGraphNode* Node,TSet<UEdGraphNode*>& Visited,TArray<UEdGraphPin*>& Targets)
		{
			if (Visited.Contains(Node)) return;
			Visited.Add(Node);
			if (UEdGraphPin* Out=Node->FindPin(UEdGraphSchema_K2::PN_Then))
				for (UEdGraphPin* Linked : Out->LinkedTo)
					if (RemoveNodes.Contains(Linked->GetOwningNode())) FindSurvivors(Linked->GetOwningNode(),Visited,Targets);
					else Targets.AddUnique(Linked);
		};
		for (UEdGraphNode* Node : RemoveNodes)
		{
			UEdGraphPin* In=Node->FindPin(UEdGraphSchema_K2::PN_Execute);
			if (!In) continue;
			TArray<UEdGraphPin*> Targets; TSet<UEdGraphNode*> Visited; FindSurvivors(Node,Visited,Targets);
			for (UEdGraphPin* From : In->LinkedTo)
				if (!RemoveNodes.Contains(From->GetOwningNode())) for (UEdGraphPin* To : Targets) Bypass.Emplace(From,To);
		}
		for (UEdGraphNode* Node : RemoveNodes) Node->BreakAllNodeLinks();
		for (const auto& Edge : Bypass) if (!Graph->GetSchema()->TryCreateConnection(Edge.Key,Edge.Value)) return Fail(TEXT("Could not preserve a construction-script execution chain."));
		for (UEdGraphNode* Node : RemoveNodes) FBlueprintEditorUtils::RemoveNode(BP,Node,true);
	}
	for (USCS_Node* Node : RemoveComponents) BP->SimpleConstructionScript->RemoveNodeAndPromoteChildren(Node);
	for (UActorComponent* Component : Templates(BP))
	{
		if (auto* Skeletal=Cast<USkeletalMeshComponent>(Component))
		{
			const FString Name=Skeletal->GetName();
			if (!Name.StartsWith(TEXT("CharacterMesh0")) && !Name.StartsWith(TEXT("HeadMesh")) && !Name.StartsWith(TEXT("ArmorMesh")) && !Name.StartsWith(TEXT("ArmorRemnant_"))) continue;
			Touch(Skeletal); if (!Error.IsEmpty()) return false;
			Skeletal->ComponentTags.AddUnique(TEXT("CorpseDissolve"));
			for (int32 Slot=0; Slot<Skeletal->GetNumMaterials(); ++Slot)
				if (const int32 Material=MaterialIndex(Skeletal->GetMaterial(Slot)); Material!=INDEX_NONE) Skeletal->SetMaterial(Slot,Opaque[Material]);
			if (!Name.StartsWith(TEXT("CharacterMesh0")))
			{
				Skeletal->SetLeaderPoseComponent(Skeletal->LeaderPoseComponent.Get(),true,false);
				Skeletal->PrimaryComponentTick.bStartWithTickEnabled=false;
				Skeletal->SetComponentTickEnabled(false);
			}
		}
		if (auto* Weapon=Cast<UStaticMeshComponent>(Component); Weapon && Weapon->GetName().StartsWith(TEXT("SM_")))
		{ Touch(Weapon); if (!Error.IsEmpty()) return false; Weapon->ComponentTags.AddUnique(TEXT("ArmorDeathWeapon")); }
	}
	Profile->PresentationVersion=TerArmorPresentation::DataVersion;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
	FKismetEditorUtilities::CompileBlueprint(BP);
	if (BP->Status!=BS_UpToDate) return Fail(TEXT("Blueprint failed to compile: ")+BP->GetName());
	FDataValidationContext Context;
	if (Profile->IsDataValid(Context)==EDataValidationResult::Invalid)
	{
		FString Details;
		for (const auto& Issue : Context.GetIssues()) Details+=TEXT("\n")+Issue.Message.ToString();
		return Fail(TEXT("Profile semantic validation failed: ")+Profile->GetName()+Details);
	}
	return Error.IsEmpty();
}

bool FWork::Execute()
{
	BackupDir=FPaths::ProjectSavedDir()/TEXT("CodexBackups")/(TEXT("ArmorOptimization_")+FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
	IFileManager::Get().MakeDirectory(*BackupDir,true);
	// Preserve the current level before BP reinstancing updates its placed actors.
	if (UWorld* World=GEditor->GetEditorWorldContext().World())
	{
		bool bContainsTarget=false;
		for (TActorIterator<AActor> It(World); It; ++It)
			for (UBlueprint* BP : Blueprints) bContainsTarget|=It->GetClass()==BP->GeneratedClass;
		if (bContainsTarget)
		{
			if (World->GetOutermost()->IsDirty()) return Fail(TEXT("Save the current test map before upgrading placed actors."));
			Touch(World);
		}
	}
	if (!ConfigureDissolve() || !ConfigureNiagara()) return false;
	Touch(Sequence); if (!Error.IsEmpty()) return false;
	USoundBase* ExplosionSound=LoadObject<USoundBase>(nullptr,TEXT("/Game/Ter/Boss/Crunch/Sound/SC/SC_Explode"));
	Sequence->Notifies.RemoveAll([ExplosionSound](const FAnimNotifyEvent& Event)
	{
		const auto* Sound=Cast<UAnimNotify_PlaySound>(Event.Notify);
		return Sound && Sound->Sound==ExplosionSound;
	});
	if (!Sequence->Notifies.ContainsByPredicate([](const FAnimNotifyEvent& Event) { return Event.Notify && Event.Notify->IsA<UTerAnimNotify_ArmorDeathExplosion>(); }))
	{
		FAnimNotifyEvent& Event=Sequence->Notifies.AddDefaulted_GetRef();
		Event.Notify=NewObject<UTerAnimNotify_ArmorDeathExplosion>(Sequence);
		Event.NotifyName=TEXT("ArmoredWalkerExplosion"); Event.Guid=FGuid::NewGuid(); Event.Link(Sequence,1.65f);
	}
	Sequence->RefreshCacheData(); Sequence->PostEditChange();
	for (int32 Index=0; Index<4; ++Index) if (!ConfigureBlueprint(Index)) return false;
	// CPU-accessible exterior buffers are no longer a runtime dependency.
	for (const auto& Pair : BakedPieces)
	{
		USkeletalMesh* Source=Pair.Key; Touch(Source); if (!Error.IsEmpty()) return false;
		for (int32 LOD=0; LOD<Source->GetLODNum(); ++LOD) Source->GetLODInfo(LOD)->bAllowCPUAccess=false;
		Source->PostEditChange();
	}
	if (UWorld* World=GEditor->GetEditorWorldContext().World())
		for (TActorIterator<AActor> It(World); It; ++It)
			for (int32 Index=0; Index<4; ++Index)
				if (It->GetClass()==Blueprints[Index]->GeneratedClass)
				{
					It->Modify();
					TInlineComponentArray<USkeletalMeshComponent*> Meshes(*It);
					for (USkeletalMeshComponent* Mesh : Meshes)
					{
						if (Mesh->GetFName()==TEXT("ArmorRemnant_Body")) Mesh->SetSkeletalMeshAsset(Profiles[Index]->RetainedMesh);
						if (!Mesh->ComponentHasTag(TEXT("CorpseDissolve"))) continue;
						for (int32 Slot=0; Slot<Mesh->GetNumMaterials(); ++Slot)
							if (const int32 Material=MaterialIndex(Mesh->GetMaterial(Slot)); Material!=INDEX_NONE) Mesh->SetMaterial(Slot,Opaque[Material]);
					}
				}
	return SaveChanged();
}

bool FWork::SaveChanged()
{
	for (UPackage* Package : Changed)
	{
		const FString Extension=Package->ContainsMap() ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension();
		const FString Filename=FPackageName::LongPackageNameToFilename(Package->GetName(),Extension);
		FSavePackageArgs Args; Args.TopLevelFlags=RF_Public|RF_Standalone; Args.SaveFlags=SAVE_NoError;
		Package->MarkPackageDirty();
		if (!UPackage::SavePackage(Package,nullptr,*Filename,Args)) return Fail(TEXT("Could not save ")+Package->GetName());
	}
	return true;
}
}

FString UTerArmorVFXEditorLibrary::BakeMuleLegDebris(UBlueprint* Blueprint, const bool bDryRun)
{
	if (!GEditor || GEditor->PlayWorld) return TEXT("PRECHECK FAILED: Stop PIE before baking MULE debris.");
	if (!Blueprint || Blueprint->GetPathName() != TEXT("/Game/Ter/Enemy/MULE/Blueprint/BP_MuleCarrier.BP_MuleCarrier")
		|| !Blueprint->GeneratedClass || Blueprint->GetOutermost()->IsDirty())
		return TEXT("PRECHECK FAILED: A saved BP_MuleCarrier is required.");
	ATerMuleCarrier* Carrier = Cast<ATerMuleCarrier>(Blueprint->GeneratedClass->GetDefaultObject());
	USkeletalMesh* Source = Carrier && Carrier->GetMesh() ? Carrier->GetMesh()->GetSkeletalMeshAsset() : nullptr;
	const auto* RenderData = Source ? Source->GetResourceForRendering() : nullptr;
	if (!RenderData || RenderData->LODRenderData.IsEmpty()
		|| !RenderData->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer.GetVertexData()
		|| !RenderData->LODRenderData[0].StaticVertexBuffers.StaticMeshVertexBuffer.GetTangentData())
		return TEXT("PRECHECK FAILED: MULE editor source geometry is unavailable.");
	TerArmorBake::FWork Work;
	Work.BackupDir = FPaths::ProjectSavedDir() / TEXT("CodexBackups") / (TEXT("MuleLegDebris_") + FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
	TArray<FTerMuleLegDebris> Parts;
	FString Report;
	for (const TCHAR* Leg : {TEXT("FL"), TEXT("FR"), TEXT("BL"), TEXT("BR")})
	{
		FTerMuleLegDebris& Part = Parts.AddDefaulted_GetRef();
		Part.EntryId = FName(*FString::Printf(TEXT("Leg_%s"), Leg));
		const FName Root(*FString::Printf(TEXT("Leg_%s_Lower05"), Leg));
		Part.Pieces = Work.BakePieces(Source, false, Root, TEXT("/Game/Ter/Enemy/MULE/Debris/"), bDryRun);
		if (!Work.Error.IsEmpty() || Part.Pieces.IsEmpty())
			return TEXT("BAKE INCOMPLETE: ") + Work.Error + TEXT(" Missing pieces for ") + Part.EntryId.ToString();
		Report += FString::Printf(TEXT("%s: %d fragments\n"), *Part.EntryId.ToString(), Part.Pieces.Num());
	}
	if (bDryRun) return TEXT("DRY RUN: Only MULE Lower05 subtrees; source mesh and walkers unchanged.\n") + Report;
	Work.Touch(Blueprint);
	Carrier->Modify();
	Carrier->LegDebris = MoveTemp(Parts);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	if (!Work.Error.IsEmpty() || !Work.SaveChanged()) return TEXT("BAKE INCOMPLETE: ") + Work.Error + TEXT(" Backup: ") + Work.BackupDir;
	return TEXT("BAKE COMPLETE\n") + Report + TEXT("Backup: ") + Work.BackupDir;
}

FString UTerArmorVFXEditorLibrary::BakeMuleReviewedParts(UBlueprint* Blueprint, const bool bDryRun)
{
	if (!GEditor || GEditor->PlayWorld || !Blueprint || Blueprint->GetOutermost()->IsDirty()
		|| Blueprint->GetPathName() != TEXT("/Game/Ter/Enemy/MULE/Blueprint/BP_MuleCarrier.BP_MuleCarrier"))
		return TEXT("PRECHECK FAILED: A saved carrier Blueprint and stopped PIE are required.");
	ATerMuleCarrier* Carrier = Blueprint->GeneratedClass ? Cast<ATerMuleCarrier>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
	USkeletalMesh* Source = Carrier ? Carrier->GetMesh()->GetSkeletalMeshAsset() : nullptr;
	if (!Source || Source->GetPathName() != TEXT("/Game/Ter/Enemy/MULE/Mesh/SK_MULE_Reviewed.SK_MULE_Reviewed")
		|| Source->GetOutermost()->IsDirty() || !Source->GetResourceForRendering())
		return TEXT("PRECHECK FAILED: The saved review-partitioned carrier mesh is required.");
	TerArmorBake::FWork Work;
	Work.BackupDir = FPaths::ProjectSavedDir() / TEXT("CodexBackups") / (TEXT("MuleReviewedParts_") + FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
	TArray<FTerMuleLegDebris> Parts;
	FString Report;
	for (const TCHAR* Leg : {TEXT("FL"), TEXT("FR"), TEXT("BL"), TEXT("BR")})
	{
		FTerMuleLegDebris& Part = Parts.AddDefaulted_GetRef();
		Part.EntryId = FName(*FString::Printf(TEXT("Leg_%s"), Leg));
		const FName Slot(*FString::Printf(TEXT("MuleDetach_%s"), Leg));
		Part.HiddenMaterialSlot = Source->GetMaterials().IndexOfByPredicate([Slot](const FSkeletalMaterial& Material)
			{ return Material.MaterialSlotName == Slot; });
		if (Part.HiddenMaterialSlot != INDEX_NONE)
		{
			Part.Pieces = Work.BakePieces(Source, false, NAME_None, TEXT("/Game/Ter/Enemy/MULE/Debris/Reviewed/"), bDryRun, Part.HiddenMaterialSlot);
			if (!Work.Error.IsEmpty() || Part.Pieces.IsEmpty()) return TEXT("BAKE INCOMPLETE: ") + Work.Error;
		}
		Report += FString::Printf(TEXT("%s: slot %d, %d fragments\n"), *Part.EntryId.ToString(), Part.HiddenMaterialSlot, Part.Pieces.Num());
	}
	if (Parts[0].Pieces.IsEmpty() || Parts[1].Pieces.IsEmpty()) return TEXT("PRECHECK FAILED: Both front selections are required.");
	// First mine landing: the parts mapped from the review's rear-leg deletions (optional MuleDetach_<Leg>_Damaged slots).
	TArray<FTerMuleLegDebris> DamageParts;
	for (const TCHAR* Leg : {TEXT("FL"), TEXT("FR")})
	{
		const FName Slot(*FString::Printf(TEXT("MuleDetach_%s_Damaged"), Leg));
		const int32 SlotIndex = Source->GetMaterials().IndexOfByPredicate([Slot](const FSkeletalMaterial& Material)
			{ return Material.MaterialSlotName == Slot; });
		if (SlotIndex == INDEX_NONE) continue;
		FTerMuleLegDebris& Part = DamageParts.AddDefaulted_GetRef();
		Part.EntryId = FName(*FString::Printf(TEXT("Leg_%s"), Leg));
		Part.HiddenMaterialSlot = SlotIndex;
		Part.Pieces = Work.BakePieces(Source, false, NAME_None, TEXT("/Game/Ter/Enemy/MULE/Debris/Reviewed/Damaged/"), bDryRun, SlotIndex);
		if (!Work.Error.IsEmpty() || Part.Pieces.IsEmpty()) return TEXT("BAKE INCOMPLETE: ") + Work.Error;
		Report += FString::Printf(TEXT("%s damaged: slot %d, %d fragments\n"), *Part.EntryId.ToString(), SlotIndex, Part.Pieces.Num());
	}
	if (bDryRun) return TEXT("DRY RUN: Only explicitly deleted review polygons become fragments.\n") + Report;
	UWorld* EditorWorld = GEditor->GetEditorWorldContext().World();
	bool bHasPlacedCarrier = false;
	if (EditorWorld)
		for (TActorIterator<ATerMuleCarrier> It(EditorWorld); It; ++It)
			bHasPlacedCarrier |= It->GetClass() == Blueprint->GeneratedClass;
	if (bHasPlacedCarrier) Work.Touch(EditorWorld);
	Work.Touch(Blueprint);
	if (!Work.Error.IsEmpty()) return TEXT("PRECHECK FAILED: ") + Work.Error;
	Carrier->Modify();
	Carrier->LegDebris = MoveTemp(Parts);
	Carrier->LegDamageDebris = MoveTemp(DamageParts);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	if (bHasPlacedCarrier)
		for (TActorIterator<ATerMuleCarrier> It(EditorWorld); It; ++It)
			if (It->GetClass() == Blueprint->GeneratedClass)
			{
				It->Modify();
				It->LegDebris = CastChecked<ATerMuleCarrier>(Blueprint->GeneratedClass->GetDefaultObject())->LegDebris;
				It->LegDamageDebris = CastChecked<ATerMuleCarrier>(Blueprint->GeneratedClass->GetDefaultObject())->LegDamageDebris;
				It->GetMesh()->Modify();
				It->GetMesh()->SetSkeletalMeshAsset(Source);
			}
	if (!Work.Error.IsEmpty() || !Work.SaveChanged()) return TEXT("BAKE INCOMPLETE: ") + Work.Error;
	return TEXT("BAKE COMPLETE\n") + Report + TEXT("Backup: ") + Work.BackupDir;
}

FString UTerArmorVFXEditorLibrary::BakeMuleExecutionDebris(UBlueprint* Blueprint, const bool bDryRun)
{
	if (!GEditor || GEditor->PlayWorld || !Blueprint || Blueprint->GetOutermost()->IsDirty()
		|| Blueprint->GetPathName() != TEXT("/Game/Ter/Enemy/MULE/Blueprint/BP_MuleCarrier.BP_MuleCarrier"))
		return TEXT("PRECHECK FAILED: A saved carrier Blueprint and stopped PIE are required.");
	ATerMuleCarrier* Carrier = Blueprint->GeneratedClass ? Cast<ATerMuleCarrier>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
	USkeletalMesh* Source = Carrier ? Carrier->GetMesh()->GetSkeletalMeshAsset() : nullptr;
	const auto* RenderData = Source ? Source->GetResourceForRendering() : nullptr;
	if (!RenderData || RenderData->LODRenderData.IsEmpty()
		|| !RenderData->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer.GetVertexData()
		|| !RenderData->LODRenderData[0].StaticVertexBuffers.StaticMeshVertexBuffer.GetTangentData())
		return TEXT("PRECHECK FAILED: MULE editor source geometry is unavailable.");
	// Front-leg polygons already flew off with the armor break; they must not reappear on the finale chunks.
	TArray<int32> DetachedSlots;
	for (int32 Slot = 0; Slot < Source->GetMaterials().Num(); ++Slot)
		if (Source->GetMaterials()[Slot].MaterialSlotName.ToString().StartsWith(TEXT("MuleDetach_"))) DetachedSlots.Add(Slot);
	int32 ExpectedTriangles = 0;
	for (const auto& Section : RenderData->LODRenderData[0].RenderSections)
		if (!DetachedSlots.Contains(Section.MaterialIndex)) ExpectedTriangles += Section.NumTriangles;
	TerArmorBake::FWork Work;
	Work.BackupDir = FPaths::ProjectSavedDir() / TEXT("CodexBackups") / (TEXT("MuleExecutionDebris_") + FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
	TArray<FTerMuleLegDebris> Parts;
	FString Report;
	// The finale splits the carrier at the hips and the neck: head, four whole legs, and the remaining body.
	const TPair<const TCHAR*, const TCHAR*> Roots[] = {{TEXT("Head"), TEXT("Head")},
		{TEXT("Leg_FL"), TEXT("Leg_FL_Upper")}, {TEXT("Leg_FR"), TEXT("Leg_FR_Upper")},
		{TEXT("Leg_BL"), TEXT("Leg_BL_Upper")}, {TEXT("Leg_BR"), TEXT("Leg_BR_Upper")}, {TEXT("Body"), nullptr}};
	TArray<FName> SplitRoots;
	for (const auto& Root : Roots) if (Root.Value) SplitRoots.Add(Root.Value);
	int32 CoveredTriangles = 0;
	for (const auto& Root : Roots)
	{
		FTerMuleLegDebris& Part = Parts.AddDefaulted_GetRef();
		Part.EntryId = Root.Key;
		int32 Triangles = 0;
		Part.Pieces = Work.BakePieces(Source, false, Root.Value ? FName(Root.Value) : NAME_None,
			TEXT("/Game/Ter/Enemy/MULE/Debris/Execution/"), bDryRun, INDEX_NONE,
			Root.Value ? TArray<FName>() : SplitRoots, DetachedSlots, &Triangles);
		if (!Work.Error.IsEmpty() || Part.Pieces.IsEmpty())
			return TEXT("BAKE INCOMPLETE: ") + Work.Error + TEXT(" Missing pieces for ") + Part.EntryId.ToString();
		CoveredTriangles += Triangles;
		Report += FString::Printf(TEXT("%s: %d fragments, %d triangles\n"), *Part.EntryId.ToString(), Part.Pieces.Num(), Triangles);
	}
	Report += FString::Printf(TEXT("Coverage: %d of %d triangles\n"), CoveredTriangles, ExpectedTriangles);
	if (CoveredTriangles != ExpectedTriangles) return TEXT("BAKE INCOMPLETE: parts do not cover the mesh exactly once.\n") + Report;
	if (bDryRun) return TEXT("DRY RUN: Head, hip-split legs and body; LegDebris and the source mesh are unchanged.\n") + Report;
	Work.Touch(Blueprint);
	if (!Work.Error.IsEmpty()) return TEXT("PRECHECK FAILED: ") + Work.Error;
	Carrier->Modify();
	Carrier->ExecutionDebris = MoveTemp(Parts);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	if (!Work.Error.IsEmpty() || !Work.SaveChanged()) return TEXT("BAKE INCOMPLETE: ") + Work.Error + TEXT(" Backup: ") + Work.BackupDir;
	return TEXT("BAKE COMPLETE\n") + Report + TEXT("Backup: ") + Work.BackupDir;
}

FString UTerArmorVFXEditorLibrary::RebakeBodyDebris(bool bDryRun)
{
	if (!GEditor || GEditor->PlayWorld) return TEXT("PRECHECK FAILED: Stop PIE before rebaking.");
	TerArmorBake::FWork Work;
	FString Report;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TerArmorBake::BlueprintPaths); ++Index)
	{
		UBlueprint* BP = LoadObject<UBlueprint>(nullptr, TerArmorBake::BlueprintPaths[Index]);
		UTerArmorVFXProfile* Profile = LoadObject<UTerArmorVFXProfile>(nullptr,
			*(TerArmorBake::VFXRoot + TEXT("DA_WalkerArmorVFX_") + TerArmorBake::ProfileNames[Index]));
		if (!BP || !Profile) return TEXT("PRECHECK FAILED: Missing armored BP or profile.");
		if (Profile->GetOutermost()->IsDirty()) return TEXT("PRECHECK FAILED: Save the armor profiles before rebaking.");
		FTerArmorVFXPart* Body = Profile->Parts.FindByPredicate([](const FTerArmorVFXPart& Part) { return Part.EntryId == TEXT("Body"); });
		USkeletalMesh* Source = nullptr;
		for (UActorComponent* Component : TerArmorBake::Templates(BP))
			if (auto* Skeletal = Cast<USkeletalMeshComponent>(Component); Skeletal && Skeletal->ComponentHasTag(TEXT("ArmorVisual")) && Skeletal->ComponentHasTag(TEXT("Body")))
				Source = Skeletal->GetSkeletalMeshAsset();
		const auto* RenderData = Source ? Source->GetResourceForRendering() : nullptr;
		if (!Body || !RenderData || RenderData->LODRenderData.IsEmpty()
			|| !RenderData->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer.GetVertexData())
			return TEXT("PRECHECK FAILED: Body exterior source geometry is unavailable for ") + BP->GetName();
		Report += FString::Printf(TEXT("%s: %s, %d pieces now\n"), *Profile->GetName(), *Source->GetName(), Body->Debris.Num());
		if (bDryRun) continue;
		if (Work.BackupDir.IsEmpty())
		{
			Work.BackupDir = FPaths::ProjectSavedDir() / TEXT("CodexBackups") / (TEXT("ArmorBodyDebris_") + FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
			IFileManager::Get().MakeDirectory(*Work.BackupDir, true);
		}
		Work.Touch(Profile);
		TArray<FTerArmorDebrisPiece> Pieces = Work.BakePieces(Source, true);
		if (!Work.Error.IsEmpty()) return TEXT("REBAKE INCOMPLETE: ") + Work.Error + TEXT("\nRestore modified packages from ") + Work.BackupDir;
		Body->Debris = MoveTemp(Pieces);
		for (const FTerArmorDebrisPiece& Piece : Body->Debris) Report += TEXT("  ") + Piece.Mesh->GetName() + TEXT("\n");
	}
	if (bDryRun) return TEXT("DRY RUN: Body debris of the four profiles will be split into front/back plates.\n") + Report;
	if (!Work.SaveChanged()) return TEXT("REBAKE INCOMPLETE: ") + Work.Error + TEXT("\nRestore modified packages from ") + Work.BackupDir;
	return TEXT("REBAKE COMPLETE\n") + Report + TEXT("Backup: ") + Work.BackupDir;
}

FString UTerArmorVFXEditorLibrary::OptimizeArmoredWalkers(bool bDryRun)
{
	TerArmorBake::FWork Work;
	if (!Work.Preflight()) return TEXT("PRECHECK FAILED: ")+Work.Error;
	if (bDryRun) return TEXT("DRY RUN: four armored BPs/profiles, A/B retained merges and bone fragments, shared dissolve material, death sequence and monster-only Niagara will change. Original Crunch assets and review selection assets are unchanged. Save all target assets before executing.");
	if (!Work.Execute()) return TEXT("MIGRATION INCOMPLETE: ")+Work.Error+TEXT("\nRestore modified packages from ")+Work.BackupDir;
	return TEXT("MIGRATION COMPLETE\n")+ValidateArmoredWalkers()+TEXT("\nBackup: ")+Work.BackupDir;
}

FString UTerArmorVFXEditorLibrary::ValidateArmoredWalkers()
{
	FString Errors;
	for (int32 Index=0; Index<4; ++Index)
	{
		UBlueprint* BP=LoadObject<UBlueprint>(nullptr,TerArmorBake::BlueprintPaths[Index]);
		UTerArmorVFXProfile* Profile=LoadObject<UTerArmorVFXProfile>(nullptr,*(TerArmorBake::VFXRoot+TEXT("DA_WalkerArmorVFX_")+TerArmorBake::ProfileNames[Index]));
		FDataValidationContext Context;
		if (!BP || !Profile || Profile->IsDataValid(Context)==EDataValidationResult::Invalid)
		{
			Errors+=TEXT("Invalid BP/profile: ")+FString(TerArmorBake::ProfileNames[Index])+TEXT("\n");
			for (const auto& Issue : Context.GetIssues()) Errors+=Issue.Message.ToString()+TEXT("\n");
			continue;
		}
		int32 Remnants=0,Tagged=0;
		for (UActorComponent* Component : TerArmorBake::Templates(BP))
		{
			if (Component->IsA<USkeletalMeshComponent>())
			{
				Remnants+=Component->GetName().StartsWith(TEXT("ArmorRemnant_"));
				Tagged+=Component->ComponentHasTag(TEXT("CorpseDissolve"));
			}
			if (Component->GetName().StartsWith(TEXT("AndroidDeath"))) Errors+=TEXT("Legacy death component remains.\n");
		}
		if (Remnants!=1 || Tagged!=8) Errors+=TEXT("Expected one merged remnant and eight tagged skeletal meshes.\n");
		if (BP->Status!=BS_UpToDate) Errors+=TEXT("Blueprint compile state is not up to date.\n");
	}
	UAnimSequence* Sequence=LoadObject<UAnimSequence>(nullptr,*(TerArmorBake::DeathRoot+TEXT("AS_ArmoredWalker_MalfunctionDeath")));
	if (!Sequence || !Sequence->Notifies.ContainsByPredicate([](const FAnimNotifyEvent& Event) { return Event.Notify && Event.Notify->IsA<UTerAnimNotify_ArmorDeathExplosion>(); }))
		Errors+=TEXT("Missing death explosion montage cue.\n");
	return Errors.IsEmpty() ? TEXT("VALID: four armored profiles/BPs, merged remnants and explosion cue.") : Errors;
}
