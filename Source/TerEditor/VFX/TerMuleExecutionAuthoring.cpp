#include "TerArmorVFXEditorLibrary.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/MorphTarget.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SkeletalMeshAttributes.h"
#include "Animation/AnimBlueprint.h"
#include "Factories/AnimBlueprintFactory.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/CompilerResultsLog.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_LocalRefPose.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_TerMuleRider.h"
#include "AssetRegistry/AssetRegistryModule.h"

bool UTerArmorVFXEditorLibrary::ConfigureMuleExecutionSeat(USkeletalMesh* Mesh, const FTransform BoneRelative)
{
	if (!Mesh || Mesh->GetPathName() != TEXT("/Game/Ter/Enemy/MULE/Mesh/SK_MULE_Reviewed.SK_MULE_Reviewed")) return false;
	Mesh->Modify();
	USkeletalMeshSocket* Socket = const_cast<USkeletalMeshSocket*>(Mesh->FindSocket(TEXT("MuleExecutionSeat")));
	if (!Socket)
	{
		Socket = NewObject<USkeletalMeshSocket>(Mesh, NAME_None, RF_Transactional);
		Socket->SocketName = TEXT("MuleExecutionSeat");
		Socket->BoneName = TEXT("Head");
		Mesh->AddSocket(Socket);
	}
	Socket->Modify();
	Socket->RelativeLocation = BoneRelative.GetLocation();
	Socket->RelativeRotation = BoneRelative.Rotator();
	Socket->RelativeScale = FVector::OneVector;
	Socket->bForceAlwaysAnimated = true;
	Mesh->MarkPackageDirty();
	return true;
}

bool UTerArmorVFXEditorLibrary::ConfigureMuleExecutionGrip(USkeletalMesh* Mesh, const FTransform BoneRelative)
{
	if (!Mesh || Mesh->GetPathName() != TEXT("/Game/Ter/Enemy/MULE/Mesh/SK_MULE_Reviewed.SK_MULE_Reviewed")) return false;
	Mesh->Modify();
	USkeletalMeshSocket* Socket = const_cast<USkeletalMeshSocket*>(Mesh->FindSocket(TEXT("MuleCoverGrip")));
	if (!Socket)
	{
		Socket = NewObject<USkeletalMeshSocket>(Mesh, NAME_None, RF_Transactional);
		Socket->SocketName = TEXT("MuleCoverGrip");
		Socket->BoneName = TEXT("Head");
		Mesh->AddSocket(Socket);
	}
	Socket->Modify();
	Socket->RelativeLocation = BoneRelative.GetLocation();
	Socket->RelativeRotation = BoneRelative.Rotator();
	Socket->RelativeScale = FVector::OneVector;
	Socket->bForceAlwaysAnimated = true;
	Mesh->MarkPackageDirty();
	return true;
}

bool UTerArmorVFXEditorLibrary::ConfigureMulePerformanceMontage(UAnimMontage* Montage, UAnimSequence* Animation, const float LandTime)
{
	if (!Montage || !Animation || !Montage->GetPathName().StartsWith(TEXT("/Game/Ter/Player/Animation/MuleExecution/AM_Player_Mule"))) return false;
	const FString Name = Montage->GetName();
	if (Name != TEXT("AM_Player_MuleCall") && Name != TEXT("AM_Player_MuleRip") && Name != TEXT("AM_Player_MuleHack")
		&& Name != TEXT("AM_Player_MuleGraceBackflip") && Name != TEXT("AM_Player_MuleDoubleClimb")
		&& Name != TEXT("AM_Player_MuleBrace") && Name != TEXT("AM_Player_MuleHackDefense")
		&& Name != TEXT("AM_Player_MuleHackStandingDefense")
		&& Name != TEXT("AM_Player_MuleHackBladeDefense")) return false;
	Montage->Modify();
	Montage->SetSkeleton(Animation->GetSkeleton());
	Montage->SlotAnimTracks.SetNum(1);
	FSlotAnimationTrack& Track = Montage->SlotAnimTracks[0];
	Track.SlotName = TEXT("DefaultSlot");
	Track.AnimTrack.AnimSegments.SetNum(1);
	FAnimSegment& Segment = Track.AnimTrack.AnimSegments[0];
	Segment.SetAnimReference(Animation, true);
	Segment.StartPos = Segment.AnimStartTime = 0;
	Segment.AnimEndTime = Animation->GetPlayLength();
	Segment.AnimPlayRate = 1;
	Segment.LoopingCount = 1;
	Montage->SetCompositeLength(Animation->GetPlayLength());
	Montage->CompositeSections.Reset();
	Montage->Notifies.Reset();
	Montage->AddAnimCompositeSection(TEXT("Default"), 0);
	if (LandTime > 0 && LandTime < Animation->GetPlayLength())
	{
		Montage->AddAnimCompositeSection(TEXT("Land"), LandTime);
		Montage->CompositeSections[0].NextSectionName = TEXT("Land");
	}
	Montage->BlendIn.SetBlendTime(0.10f);
	Montage->BlendOut.SetBlendTime(0.18f);
	// Intermediate performances hold their last pose until the next beat takes over.
	Montage->bEnableAutoBlendOut = Name == TEXT("AM_Player_MuleGraceBackflip");
	Montage->PostEditChange();
	Montage->MarkPackageDirty();
	return true;
}

FString UTerArmorVFXEditorLibrary::ExportMuleExecutionFace(USkeletalMesh* Mesh)
{
	if (!Mesh || Mesh->GetPathName() != TEXT("/Game/Ter/Ellie/SKM_Ellie_Head.SKM_Ellie_Head")) return TEXT("Wrong face mesh");
	const FSkeletalMeshModel* Model = Mesh->GetImportedModel();
	if (!Model || Model->LODModels.IsEmpty()) return TEXT("Missing imported vertices");
	const FSkeletalMeshLODModel& LOD = Model->LODModels[0];
	FString CSV(TEXT("index,material,x,y,z,u,v\n"));
	for (const FSkelMeshSection& Section : LOD.Sections)
		for (int32 Index = 0; Index < Section.SoftVertices.Num(); ++Index)
		{
			const FSoftSkinVertex& Vertex = Section.SoftVertices[Index];
			CSV += FString::Printf(TEXT("%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f\n"), Section.BaseVertexIndex + Index,
				Section.MaterialIndex, Vertex.Position.X, Vertex.Position.Y, Vertex.Position.Z, Vertex.UVs[0].X, Vertex.UVs[0].Y);
		}
	const FString Path = FPaths::ProjectSavedDir() / TEXT("MuleCarrier/HackingExecution/face-vertices.csv");
	if (!FFileHelper::SaveStringToFile(CSV, *Path)) return TEXT("Could not export face vertices");
	return FString::Printf(TEXT("%d vertices, %d LODs exported"), LOD.NumVertices, Model->LODModels.Num());
}

int32 UTerArmorVFXEditorLibrary::BakeMuleExecutionEyeClose(USkeletalMesh* Mesh, const TArray<FVector>& Positions)
{
	if (!Mesh || Mesh->GetPathName() != TEXT("/Game/Ter/Ellie/SKM_Ellie_Head.SKM_Ellie_Head")) return -1;
	const FSkeletalMeshModel* Model = Mesh->GetImportedModel();
	if (!Model || Model->LODModels.IsEmpty() || Positions.Num() != Model->LODModels[0].NumVertices) return -1;
	const FSkeletalMeshLODModel& LOD = Model->LODModels[0];
	TArray<FMorphTargetDelta> Deltas;
	for (const FSkelMeshSection& Section : LOD.Sections)
		for (int32 Index = 0; Index < Section.SoftVertices.Num(); ++Index)
		{
			const int32 VertexIndex = Section.BaseVertexIndex + Index;
			const FVector3f Delta = FVector3f(Positions[VertexIndex]) - Section.SoftVertices[Index].Position;
			if (Delta.SizeSquared() < 0.000001f) continue;
			FMorphTargetDelta& Target = Deltas.AddDefaulted_GetRef();
			Target.SourceIdx = VertexIndex;
			Target.PositionDelta = Delta;
			Target.TangentZDelta = FVector3f::ZeroVector;
		}
	if (Deltas.IsEmpty()) return 0;
	Mesh->Modify();
	FMeshDescription* Description = Mesh->GetMeshDescription(0);
	if (!Description) return -2;
	FSkeletalMeshAttributes Attributes(*Description);
	Attributes.RegisterMorphTargetAttribute(TEXT("execution_eye_close"), false);
	TVertexAttributesRef<FVector3f> MorphPositions = Attributes.GetVertexMorphPositionDelta(TEXT("execution_eye_close"));
	const TVertexAttributesRef<FVector3f> BasePositions = Attributes.GetVertexPositions();
	for (const FVertexID Vertex : Description->Vertices().GetElementIDs()) MorphPositions[Vertex] = FVector3f::ZeroVector;
	int32 Mapped = 0;
	for (const FMorphTargetDelta& Delta : Deltas)
	{
		if (!LOD.MeshToImportVertexMap.IsValidIndex(Delta.SourceIdx)) continue;
		const FVertexID Vertex(LOD.MeshToImportVertexMap[Delta.SourceIdx]);
		if (!Description->Vertices().IsValid(Vertex)) continue;
		const FVector3f Original = FVector3f(Positions[Delta.SourceIdx]) - Delta.PositionDelta;
		if (!BasePositions[Vertex].Equals(Original, 0.001f)) continue;
		MorphPositions[Vertex] = Delta.PositionDelta;
		++Mapped;
	}
	if (Mapped < Deltas.Num() * 0.95) return -3;
	Mesh->CommitMeshDescription(0);
	UMorphTarget* Morph = Mesh->FindMorphTarget(TEXT("execution_eye_close"));
	if (!Morph) Morph = NewObject<UMorphTarget>(Mesh, TEXT("execution_eye_close"), RF_Public | RF_Transactional);
	Morph->PopulateDeltas(Deltas, 0, LOD.Sections, false, false, 0.0001f);
	Mesh->RegisterMorphTarget(Morph, false);
	Mesh->InitMorphTargetsAndRebuildRenderData();
	Mesh->MarkPackageDirty();
	return Deltas.Num();
}

UAnimBlueprint* UTerArmorVFXEditorLibrary::CreateMuleExecutionAnimBlueprint(UAnimSequence* Animation)
{
	if (!Animation || !Animation->GetSkeleton()) return nullptr;
	const TCHAR* PackageName = TEXT("/Game/Ter/Player/Animation/MuleExecution/ABP_Player_MuleExecution");
	UAnimBlueprint* Blueprint = LoadObject<UAnimBlueprint>(nullptr,
		TEXT("/Game/Ter/Player/Animation/MuleExecution/ABP_Player_MuleExecution.ABP_Player_MuleExecution"));
	const bool bNew = !Blueprint;
	if (bNew)
	{
		UPackage* Package = CreatePackage(PackageName);
		UAnimBlueprintFactory* Factory = NewObject<UAnimBlueprintFactory>();
		Factory->TargetSkeleton = Animation->GetSkeleton();
		Factory->ParentClass = UAnimInstance::StaticClass();
		Blueprint = Cast<UAnimBlueprint>(Factory->FactoryCreateNew(UAnimBlueprint::StaticClass(), Package,
			TEXT("ABP_Player_MuleExecution"), RF_Public | RF_Standalone, nullptr, GWarn));
	}
	if (!Blueprint) return nullptr;
	TArray<UEdGraph*> Graphs; Blueprint->GetAllGraphs(Graphs);
	for (UEdGraph* Graph : Graphs)
	{
		UAnimGraphNode_Root* Root = nullptr;
		UAnimGraphNode_Slot* Slot = nullptr;
		bool bHasRider = false;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (auto* N = Cast<UAnimGraphNode_Root>(Node)) Root = N;
			if (auto* N = Cast<UAnimGraphNode_Slot>(Node)) Slot = N;
			bHasRider |= Node->IsA<UAnimGraphNode_TerMuleRider>();
		}
		if (!Root || bHasRider) continue;
		Blueprint->Modify(); Graph->Modify();
		const auto Pin = [](UEdGraphNode* Node, EEdGraphPinDirection Direction)
		{
			for (UEdGraphPin* Candidate : Node->Pins) if (Candidate->Direction == Direction) return Candidate;
			return static_cast<UEdGraphPin*>(nullptr);
		};
		if (!Slot)
		{
			FGraphNodeCreator<UAnimGraphNode_LocalRefPose> RefCreator(*Graph);
			UAnimGraphNode_LocalRefPose* Ref = RefCreator.CreateNode(); RefCreator.Finalize();
			FGraphNodeCreator<UAnimGraphNode_Slot> Creator(*Graph);
			Slot = Creator.CreateNode(); Slot->Node.SlotName = TEXT("DefaultSlot"); Creator.Finalize();
			if (!Graph->GetSchema()->TryCreateConnection(Pin(Ref, EGPD_Output), Pin(Slot, EGPD_Input))) return nullptr;
			Ref->NodePosX = -650; Slot->NodePosX = -450;
		}
		Slot->NodePosX = -450;
		FGraphNodeCreator<UAnimGraphNode_TerMuleRider> Creator(*Graph);
		UAnimGraphNode_TerMuleRider* Rider = Creator.CreateNode(); Creator.Finalize(); Rider->NodePosX = -200;
		Pin(Root, EGPD_Input)->BreakAllPinLinks();
		if (!Graph->GetSchema()->TryCreateConnection(Pin(Slot, EGPD_Output), Pin(Rider, EGPD_Input))
			|| !Graph->GetSchema()->TryCreateConnection(Pin(Rider, EGPD_Output), Pin(Root, EGPD_Input))) return nullptr;
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FCompilerResultsLog Results;
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None, &Results);
	UE_LOG(LogTemp, Display, TEXT("MULE execution animation compile: %d errors, %d warnings, status %d"),
		Results.NumErrors, Results.NumWarnings, static_cast<int32>(Blueprint->Status));
	for (const auto& Message : Results.Messages)
	{
		UE_LOG(LogTemp, Display, TEXT("MULE execution animation compile: %s"), *Message->ToText().ToString());
	}
	Blueprint->MarkPackageDirty();
	if (bNew) FAssetRegistryModule::AssetCreated(Blueprint);
	return Blueprint->Status == BS_UpToDate || Blueprint->Status == BS_UpToDateWithWarnings ? Blueprint : nullptr;
}

