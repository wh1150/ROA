#include "TerAnimSlotLayerLibrary.h"

#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_SaveCachedPose.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_UseCachedPose.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/Skeleton.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"

FString UTerAnimSlotLayerLibrary::AddUpperBodySlotLayer(UAnimBlueprint* AnimBlueprint, FName UpperSlot, FName BlendBone, bool bMeshSpaceRotationBlend)
{
	if (!AnimBlueprint || !AnimBlueprint->TargetSkeleton)
	{
		return TEXT("ERROR: no anim blueprint / target skeleton");
	}
	USkeleton* Skeleton = AnimBlueprint->TargetSkeleton;
	if (Skeleton->GetReferenceSkeleton().FindBoneIndex(BlendBone) == INDEX_NONE)
	{
		return FString::Printf(TEXT("ERROR: bone %s not in skeleton"), *BlendBone.ToString());
	}

	UEdGraph* Graph = nullptr;
	UAnimGraphNode_Root* Root = nullptr;
	for (UEdGraph* Candidate : AnimBlueprint->FunctionGraphs)
	{
		if (Candidate && Candidate->GetFName() == UEdGraphSchema_K2::GN_AnimGraph)
		{
			Graph = Candidate;
			TArray<UAnimGraphNode_Root*> Roots;
			Graph->GetNodesOfClass(Roots);
			Root = Roots.Num() ? Roots[0] : nullptr;
			break;
		}
	}
	if (!Graph || !Root)
	{
		return TEXT("ERROR: AnimGraph / Output Pose node not found");
	}
	TArray<UAnimGraphNode_Slot*> Slots;
	Graph->GetNodesOfClass(Slots);
	for (const UAnimGraphNode_Slot* Slot : Slots)
	{
		if (Slot->Node.SlotName == UpperSlot)
		{
			return TEXT("SKIP: already has the upper body slot");
		}
	}

	UEdGraphPin* Result = Root->FindPin(TEXT("Result"));
	UEdGraphPin* Upstream = Result && Result->LinkedTo.Num() ? Result->LinkedTo[0] : nullptr;
	const UEdGraphSchema* Schema = Graph->GetSchema();
	const int32 X = Root->NodePosX, Y = Root->NodePosY;
	Graph->Modify();
	Root->Modify();

	// 시퀀서는 bStopAllMontages=false로 몽타주를 재생하므로 슬롯 그룹을 나눌 필요가 없다. 공유 스켈레톤은 건드리지 않는다.
	// (Slot 노드 컴파일이 스켈레톤에 슬롯 이름을 메모리상 등록하며 패키지를 더럽히므로, 원래 깨끗했다면 아래에서 되돌린다.)
	const bool bSkeletonWasDirty = Skeleton->GetPackage()->IsDirty();

	FGraphNodeCreator<UAnimGraphNode_Slot> BaseSlotCreator(*Graph);
	UAnimGraphNode_Slot* BaseSlot = BaseSlotCreator.CreateNode();
	BaseSlot->Node.SlotName = FAnimSlotGroup::DefaultSlotName;
	BaseSlot->NodePosX = X - 900; BaseSlot->NodePosY = Y;
	BaseSlotCreator.Finalize();

	FGraphNodeCreator<UAnimGraphNode_SaveCachedPose> SaveCreator(*Graph);
	UAnimGraphNode_SaveCachedPose* Save = SaveCreator.CreateNode();
	Save->CacheName = TEXT("SequencerBase");
	Save->NodePosX = X - 650; Save->NodePosY = Y;
	SaveCreator.Finalize();

	auto MakeUse = [&](int32 PosY)
	{
		FGraphNodeCreator<UAnimGraphNode_UseCachedPose> UseCreator(*Graph);
		UAnimGraphNode_UseCachedPose* Use = UseCreator.CreateNode();
		Use->SaveCachedPoseNode = Save;
		Use->NodePosX = X - 650; Use->NodePosY = PosY;
		UseCreator.Finalize();
		return Use;
	};
	UAnimGraphNode_UseCachedPose* UseBase = MakeUse(Y + 150);
	UAnimGraphNode_UseCachedPose* UseUpper = MakeUse(Y + 300);

	FGraphNodeCreator<UAnimGraphNode_Slot> UpperSlotCreator(*Graph);
	UAnimGraphNode_Slot* UpperSlotNode = UpperSlotCreator.CreateNode();
	UpperSlotNode->Node.SlotName = UpperSlot;
	UpperSlotNode->NodePosX = X - 450; UpperSlotNode->NodePosY = Y + 300;
	UpperSlotCreator.Finalize();

	FGraphNodeCreator<UAnimGraphNode_LayeredBoneBlend> BlendCreator(*Graph);
	UAnimGraphNode_LayeredBoneBlend* Blend = BlendCreator.CreateNode();
	FBranchFilter Filter;
	Filter.BoneName = BlendBone;
	Filter.BlendDepth = 0;
	Blend->Node.LayerSetup[0].BranchFilters.Add(Filter);
	Blend->Node.bMeshSpaceRotationBlend = bMeshSpaceRotationBlend;
	Blend->NodePosX = X - 220; Blend->NodePosY = Y + 150;
	BlendCreator.Finalize();

	auto Link = [Schema](UEdGraphPin* From, UEdGraphPin* To) { return From && To && Schema->TryCreateConnection(From, To); };
	if (Upstream)
	{
		Result->BreakLinkTo(Upstream);
		if (!Link(Upstream, BaseSlot->FindPin(TEXT("Source")))) return TEXT("ERROR: link upstream -> DefaultSlot");
	}
	if (!Link(BaseSlot->FindPin(TEXT("Pose"), EGPD_Output), Save->FindPin(TEXT("Pose")))) return TEXT("ERROR: link DefaultSlot -> cache");
	if (!Link(UseBase->FindPin(TEXT("Pose")), Blend->FindPin(TEXT("BasePose")))) return TEXT("ERROR: link cache -> BasePose");
	if (!Link(UseUpper->FindPin(TEXT("Pose")), UpperSlotNode->FindPin(TEXT("Source")))) return TEXT("ERROR: link cache -> upper slot");
	if (!Link(UpperSlotNode->FindPin(TEXT("Pose"), EGPD_Output), Blend->FindPin(TEXT("BlendPoses_0")))) return TEXT("ERROR: link upper slot -> blend");
	if (!Link(Blend->FindPin(TEXT("Pose"), EGPD_Output), Result)) return TEXT("ERROR: link blend -> output");

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(AnimBlueprint);
	FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);
	if (!bSkeletonWasDirty)
	{
		Skeleton->GetPackage()->SetDirtyFlag(false);
	}
	return FString::Printf(TEXT("OK: %s upstream=%s status=%d"), *AnimBlueprint->GetName(),
		Upstream ? *Upstream->GetOwningNode()->GetName() : TEXT("none"), static_cast<int32>(AnimBlueprint->Status));
}

bool UTerAnimSlotLayerLibrary::SetBlueprintComponentSocket(UBlueprint* Blueprint, FName ComponentName, FName SocketName)
{
	USCS_Node* Node = Blueprint && Blueprint->SimpleConstructionScript ? Blueprint->SimpleConstructionScript->FindSCSNode(ComponentName) : nullptr;
	if (!Node)
	{
		return false;
	}
	Node->Modify();
	Node->AttachToName = SocketName;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	return true;
}
