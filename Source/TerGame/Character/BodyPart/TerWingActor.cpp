#include "Character/BodyPart/TerWingActor.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/BodyPart/TerWingMotionData.h"
#include "Character/BodyPart/TerWingMurielAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#if WITH_EDITOR
#include "AnimationRuntime.h"
#include "AnimGraphNode_TransitionResult.h"
#include "AnimStateNodeBase.h"
#include "AnimStateTransitionNode.h"
#include "AnimationStateMachineGraph.h"
#include "AnimationTransitionGraph.h"
#include "Animation/AnimBlueprint.h"
#include "EdGraph/EdGraph.h"
#include "K2Node_CallFunction.h"
#include "K2Node_EnumEquality.h"
#include "K2Node_VariableGet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#endif

ATerWingActor::ATerWingActor()
{
	PrimaryActorTick.bCanEverTick = true;
	WingMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WingMesh"));
	SetRootComponent(WingMesh);
	WingMesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	WingMesh->SetGenerateOverlapEvents(false);
	WingMesh->SetCanEverAffectNavigation(false);
	WingMesh->AddTickPrerequisiteActor(this);
}

void ATerWingActor::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (const AActor* Character = GetOwner())
	{
		CustomTimeDilation = Character->CustomTimeDilation;
		if (IsHidden() != Character->IsHidden())
		{
			SetActorHiddenInGame(Character->IsHidden());
		}
	}
	if (const UTerWingMurielAnimInstance* Anim = Cast<UTerWingMurielAnimInstance>(WingMesh->GetAnimInstance()))
	{
		UpdateStateMachine(*Anim, DeltaSeconds);
	}
}

void ATerWingActor::RequestPoseState(const ETerWingPoseTarget State)
{
	RequestedPoseState = State;
	bHasPoseRequest = true;
}

void ATerWingActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindTagEvents();
	if (bStateInitialized)
	{
		OnPoseStateExited(PoseState);
		OnBodyStateExited(BodyState);
		bStateInitialized = false;
	}
	Super::EndPlay(EndPlayReason);
}

void ATerWingActor::ClearPoseStateRequest()
{
	bHasPoseRequest = false;
}

void ATerWingActor::RequestBodyState(const ETerWingBodyState State)
{
	RequestedBodyState = State;
	bHasBodyRequest = true;
}

void ATerWingActor::ClearBodyStateRequest()
{
	bHasBodyRequest = false;
}

void ATerWingActor::CompleteCharge()
{
	if (BodyState == ETerWingBodyState::Transform)
	{
		bRequestedChargeComplete = true;
		UpdateChargePhase();
	}
}

void ATerWingActor::BindTagEvents(const UTerWingMotionData& Data)
{
	UnbindTagEvents();
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	if (!ASC)
	{
		return;  // the player's ASC may not be ready yet: retried next tick
	}
	FGameplayTagContainer Observed;
	Data.GetObservedTags(Observed);
	for (const FGameplayTag& Tag : Observed)
	{
		TagHandles.Emplace(Tag, ASC->RegisterGameplayTagEvent(Tag, EGameplayTagEventType::AnyCountChange)
			.AddUObject(this, &ThisClass::OnObservedTagChanged));
	}
	BoundAbilitySystem = ASC;
	BoundData = &Data;
	bTagsDirty = true;
	// equip time: the rule montages (small assets, loaded once per wing actor)
	RuleMontages.Reset();
	for (const FTerWingTagRule& R : Data.Rules)
	{
		RuleMontages.Add(R.Montage.IsNull() ? nullptr : R.Montage.LoadSynchronous());
	}
	ActiveRule = INDEX_NONE;
}

void ATerWingActor::UnbindTagEvents()
{
	if (UAbilitySystemComponent* ASC = BoundAbilitySystem.Get())
	{
		for (const TPair<FGameplayTag, FDelegateHandle>& Pair : TagHandles)
		{
			ASC->UnregisterGameplayTagEvent(Pair.Value, Pair.Key, EGameplayTagEventType::AnyCountChange);
		}
	}
	TagHandles.Reset();
	BoundAbilitySystem.Reset();
	BoundData.Reset();
}

void ATerWingActor::OnObservedTagChanged(FGameplayTag Tag, int32 NewCount)
{
	bTagsDirty = true;
}

void ATerWingActor::EvaluateTags(const UTerWingMotionData& Data)
{
	bTagsDirty = false;
	const UAbilitySystemComponent* ASC = BoundAbilitySystem.Get();
	bChargeCompleteTag = ASC && Data.ChargeCompleteTag.IsValid() && ASC->HasMatchingGameplayTag(Data.ChargeCompleteTag);

	// exact match against the most specific owned tags: a tag is dropped when a child of it is also owned
	// (a strong attack owns Attack + Attack.Strong, so only Attack.Strong rules match)
	FGameplayTagContainer Leaf;
	if (ASC)
	{
		const FGameplayTagContainer Owned = ASC->GetOwnedGameplayTags();
		for (const FGameplayTag& Tag : Owned)
		{
			bool bHasChild = false;
			for (const FGameplayTag& Other : Owned)
			{
				if (Other != Tag && Other.MatchesTag(Tag))
				{
					bHasChild = true;
					break;
				}
			}
			if (!bHasChild)
			{
				Leaf.AddTagFast(Tag);
			}
		}
	}
	// requests: an "always wins" rule first, then the rule that started matching most recently, else Default
	RuleStartStamps.SetNumZeroed(Data.Rules.Num());
	++RuleStampCounter;
	const int32 PreviousRule = ActiveRule;
	ActiveRule = INDEX_NONE;
	for (int32 I = 0; I < Data.Rules.Num(); ++I)
	{
		if (!Leaf.HasAnyExact(Data.Rules[I].Tags))
		{
			RuleStartStamps[I] = 0;
			continue;
		}
		if (RuleStartStamps[I] == 0)
		{
			RuleStartStamps[I] = RuleStampCounter;
		}
		if (ActiveRule == INDEX_NONE)
		{
			ActiveRule = I;
			continue;
		}
		const FTerWingTagRule& Best = Data.Rules[ActiveRule];
		const bool bAlways = Data.Rules[I].bAlwaysWin;
		if (bAlways != Best.bAlwaysWin ? bAlways : RuleStartStamps[I] > RuleStartStamps[ActiveRule])
		{
			ActiveRule = I;
		}
	}
	const FTerWingTagRule* Rule = Data.Rules.IsValidIndex(ActiveRule) ? &Data.Rules[ActiveRule] : nullptr;
	RulePoseTarget = Rule ? Rule->Target : Data.DefaultTarget;
	ActiveRuleTitle = Rule ? Rule->Title : FString();
	bCloseImmediately = Rule && Rule->bCloseImmediately;
	bBodyClipsBlocked = Rule && Rule->bBlockBodyClips;
	bFireOnOpen = Rule && Rule->bFireOnOpen;
	RuleBodyState = Rule ? Rule->VfxBody : ETerWingBodyState::Idle;
	bRuleChanged |= ActiveRule != PreviousRule;
}

void ATerWingActor::UpdateRuleMontage(UAnimInstance& Anim)
{
	if (ActiveMontage && !Anim.Montage_IsPlaying(ActiveMontage))
	{
		ActiveMontage = nullptr;
	}
	// the montage ends (with its own Blend Out) on a blocking rule (guard, hit, ...) or once the player no longer has any tag
	// of the rule that started it (a child counts: Charge.Complete keeps a Charge montage); the loop below is already the
	// new rule's
	const UAbilitySystemComponent* ASC = BoundAbilitySystem.Get();
	if (ActiveMontage && (bBodyClipsBlocked || !ASC || !ASC->HasAnyMatchingGameplayTags(MontageTags)))
	{
		Anim.Montage_Stop(ActiveMontage->GetDefaultBlendOutTime(), ActiveMontage);
		ActiveMontage = nullptr;
	}
	if (bBodyClipsBlocked)
	{
		bRuleChanged = false;
		return;
	}
	if (!bRuleChanged)
	{
		return;
	}
	bRuleChanged = false;
	// a newly active rule with a montage plays it once over its loop; without one, a montage still playing goes on while
	// its tags stay
	UAnimMontage* Montage = RuleMontages.IsValidIndex(ActiveRule) ? RuleMontages[ActiveRule].Get() : nullptr;
	const UTerWingMotionData* Data = BoundData.Get();
	if (Montage && Data && Anim.Montage_Play(Montage) > 0.f)
	{
		ActiveMontage = Montage;
		MontageTags = Data->Rules[ActiveRule].Tags;
	}
}

void ATerWingActor::UpdateStateMachine(const UTerWingMurielAnimInstance& Anim, const float DeltaSeconds)
{
	const UTerWingMotionData& Data = Anim.GetMotionData();
	if (!BoundAbilitySystem.IsValid() || BoundData.Get() != &Data)
	{
		BindTagEvents(Data);
	}
	if (bTagsDirty)
	{
		EvaluateTags(Data);
	}
	if (UAnimInstance* MeshAnim = WingMesh->GetAnimInstance())
	{
		UpdateRuleMontage(*MeshAnim);
	}
	bDebugChargeComplete = Anim.bDebugChargeComplete;

	SetPoseState(bHasPoseRequest ? RequestedPoseState : (Anim.bDebugForceState ? Anim.DebugState : EvaluatePoseState()));
	SetBodyState(bHasBodyRequest ? RequestedBodyState : EvaluateBodyState());
	UpdateChargePhase();
	if (!bStateInitialized)
	{
		bStateInitialized = true;
		OnPoseStateEntered(PoseState);
		OnBodyStateEntered(BodyState);
	}
}

ETerWingPoseTarget ATerWingActor::EvaluatePoseState_Implementation() const
{
	return RulePoseTarget;
}

ETerWingBodyState ATerWingActor::EvaluateBodyState_Implementation() const
{
	// the charge rule ending: one update of Return so the release burst plays, then the next rule's body state
	if (BodyState == ETerWingBodyState::Transform && RuleBodyState != ETerWingBodyState::Transform)
	{
		return ETerWingBodyState::Return;
	}
	return RuleBodyState;
}

void ATerWingActor::SetPoseState(const ETerWingPoseTarget State)
{
	if (PoseState == State)
	{
		return;
	}
	if (bStateInitialized)
	{
		OnPoseStateExited(PoseState);
	}
	PoseState = State;
	if (bStateInitialized)
	{
		OnPoseStateEntered(PoseState);
	}
}

void ATerWingActor::SetBodyState(const ETerWingBodyState State)
{
	if (BodyState == State)
	{
		return;
	}
	if (bStateInitialized)
	{
		OnBodyStateExited(BodyState);
	}
	BodyState = State;
	bRequestedChargeComplete = false;
	if (bStateInitialized)
	{
		OnBodyStateEntered(BodyState);
	}
}

void ATerWingActor::UpdateChargePhase()
{
	ETerWingChargePhase Phase = ETerWingChargePhase::None;
	if (BodyState == ETerWingBodyState::Transform)
	{
		// the player's Charge.Complete tag (or CompleteCharge / the wing AnimInstance debug toggle)
		bChargeComplete = bRequestedChargeComplete || bDebugChargeComplete || bChargeCompleteTag;
		Phase = bChargeComplete ? ETerWingChargePhase::Charged : ETerWingChargePhase::Charging;
	}
	else
	{
		bChargeComplete = false;
	}
	if (Phase != ChargePhase)
	{
		const ETerWingChargePhase Previous = ChargePhase;
		ChargePhase = Phase;
		OnChargePhaseChanged(Previous, Phase);
	}
}

#if WITH_EDITOR
bool ATerWingActor::AttachBlueprintComponentToBone(UBlueprint* Blueprint, const FName ComponentName, const FName BoneName,
	const bool bFromMeshSpace)
{
	USimpleConstructionScript* SCS = Blueprint ? Blueprint->SimpleConstructionScript.Get() : nullptr;
	USCS_Node* Node = SCS ? SCS->FindSCSNode(ComponentName) : nullptr;
	USceneComponent* Template = Node ? Cast<USceneComponent>(Node->ComponentTemplate) : nullptr;
	const ATerWingActor* WingCDO = Blueprint && Blueprint->GeneratedClass ? Cast<ATerWingActor>(Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
	const USkeletalMeshComponent* Wing = WingCDO ? WingCDO->GetWingMesh() : nullptr;
	const USkeletalMesh* Mesh = Wing ? Wing->GetSkeletalMeshAsset() : nullptr;
	if (!Template || !Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("AttachBlueprintComponentToBone: %s.%s not found (component %s, wing mesh %s)"), *GetNameSafe(Blueprint),
			*ComponentName.ToString(), Template ? TEXT("ok") : TEXT("missing"), Mesh ? TEXT("ok") : TEXT("missing"));
		return false;
	}
	if (Node->AttachToName == BoneName)
	{
		return true;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	const int32 Bone = Ref.FindBoneIndex(BoneName);
	if (Bone == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("AttachBlueprintComponentToBone: bone %s not on %s"), *BoneName.ToString(), *Mesh->GetName());
		return false;
	}
	Blueprint->Modify();
	Node->Modify();
	Template->Modify();
	Node->AttachToName = BoneName;
	if (bFromMeshSpace)
	{
		// the current relative transform is in the wing mesh space at the reference pose: keep the same place under the bone
		const FTransform BoneSpace = Template->GetRelativeTransform() * FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone).Inverse();
		Template->SetRelativeLocation_Direct(BoneSpace.GetLocation());
		Template->SetRelativeRotation_Direct(BoneSpace.Rotator());
		Template->SetRelativeScale3D_Direct(BoneSpace.GetScale3D());
	}
	return true;
}

bool ATerWingActor::SetWingTransitionCondition(UAnimBlueprint* AnimBlueprint, const FName StateMachine, const FName FromState,
	const FName ToState, const FName Variable, const TArray<ETerWingPoseTarget>& Values)
{
	if (!AnimBlueprint || Values.IsEmpty())
	{
		return false;
	}
	// the state machine graph is named after its state machine node
	UAnimationStateMachineGraph* Machine = nullptr;
	TArray<UEdGraph*> Graphs;
	AnimBlueprint->GetAllGraphs(Graphs);
	for (UEdGraph* Graph : Graphs)
	{
		if (Graph && Graph->GetFName() == StateMachine && Graph->IsA<UAnimationStateMachineGraph>())
		{
			Machine = CastChecked<UAnimationStateMachineGraph>(Graph);
			break;
		}
	}
	UAnimStateTransitionNode* Transition = nullptr;
	for (UEdGraphNode* Node : Machine ? Machine->Nodes : TArray<TObjectPtr<UEdGraphNode>>())
	{
		UAnimStateTransitionNode* T = Cast<UAnimStateTransitionNode>(Node);
		if (T && T->GetPreviousState() && T->GetNextState() && T->GetPreviousState()->GetStateName() == FromState.ToString() &&
			T->GetNextState()->GetStateName() == ToState.ToString())
		{
			Transition = T;
			break;
		}
	}
	UAnimationTransitionGraph* Graph = Transition ? Cast<UAnimationTransitionGraph>(Transition->BoundGraph) : nullptr;
	UAnimGraphNode_TransitionResult* Result = Graph ? Graph->GetResultNode() : nullptr;
	UEdGraphPin* ResultPin = Result ? Result->FindPin(TEXT("bCanEnterTransition")) : nullptr;
	if (!ResultPin)
	{
		UE_LOG(LogTemp, Warning, TEXT("SetWingTransitionCondition: %s %s -> %s not found in %s"), *StateMachine.ToString(),
			*FromState.ToString(), *ToState.ToString(), *GetNameSafe(AnimBlueprint));
		return false;
	}
	AnimBlueprint->Modify();
	Graph->Modify();
	for (int32 I = Graph->Nodes.Num() - 1; I >= 0; --I)
	{
		if (Graph->Nodes[I] && Graph->Nodes[I] != Result)
		{
			FBlueprintEditorUtils::RemoveNode(AnimBlueprint, Graph->Nodes[I], /*bDontRecompile*/ true);
		}
	}
	const UEdGraphSchema* Schema = Graph->GetSchema();
	const UEnum* Enum = StaticEnum<ETerWingPoseTarget>();
	const int32 X = Result->NodePosX;
	const int32 Y = Result->NodePosY;

	FGraphNodeCreator<UK2Node_VariableGet> GetCreator(*Graph);
	UK2Node_VariableGet* Get = GetCreator.CreateNode();
	const FName VariableName = Variable.IsNone() ? GET_MEMBER_NAME_CHECKED(UTerWingMurielAnimInstance, PoseTarget) : Variable;
	Get->VariableReference.SetSelfMember(VariableName);
	Get->NodePosX = X - 700;
	Get->NodePosY = Y;
	GetCreator.Finalize();
	UEdGraphPin* PosePin = Get->FindPin(VariableName);
	if (!PosePin)
	{
		UE_LOG(LogTemp, Warning, TEXT("SetWingTransitionCondition: variable %s not found on %s"), *VariableName.ToString(), *GetNameSafe(AnimBlueprint));
		FBlueprintEditorUtils::RemoveNode(AnimBlueprint, Get, /*bDontRecompile*/ true);
		return false;
	}

	// Variable == Values[0] OR Variable == Values[1] ...
	UEdGraphPin* Condition = nullptr;
	for (int32 I = 0; I < Values.Num(); ++I)
	{
		FGraphNodeCreator<UK2Node_EnumEquality> EqCreator(*Graph);
		UK2Node_EnumEquality* Eq = EqCreator.CreateNode();
		Eq->NodePosX = X - 450;
		Eq->NodePosY = Y + I * 120;
		EqCreator.Finalize();
		Schema->TryCreateConnection(PosePin, Eq->GetInput1Pin());
		Schema->TrySetDefaultValue(*Eq->GetInput2Pin(), Enum->GetNameStringByValue(static_cast<int64>(Values[I])));
		if (!Condition)
		{
			Condition = Eq->GetReturnValuePin();
			continue;
		}
		FGraphNodeCreator<UK2Node_CallFunction> OrCreator(*Graph);
		UK2Node_CallFunction* Or = OrCreator.CreateNode();
		Or->SetFromFunction(UKismetMathLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UKismetMathLibrary, BooleanOR)));
		Or->NodePosX = X - 220;
		Or->NodePosY = Y + I * 120;
		OrCreator.Finalize();
		Schema->TryCreateConnection(Condition, Or->FindPin(TEXT("A")));
		Schema->TryCreateConnection(Eq->GetReturnValuePin(), Or->FindPin(TEXT("B")));
		Condition = Or->GetReturnValuePin();
	}
	const bool bLinked = Schema->TryCreateConnection(Condition, ResultPin);
	FBlueprintEditorUtils::MarkBlueprintAsModified(AnimBlueprint);
	return bLinked;
}
#endif
