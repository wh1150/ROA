#include "Character/BodyPart/TerWingActor.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/Character.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerTags.h"
#include "Animation/AnimMontage.h"
#include "Character/BodyPart/TerWingFxPointComponent.h"
#include "Character/BodyPart/TerWingMotionData.h"
#include "Character/BodyPart/TerWingMurielAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogTerWingActor, Log, All);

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
		UpdateStateMachine(*Anim);
	}
}

void ATerWingActor::RequestPoseState(const ETerWingPoseTarget State)
{
	RequestedPoseState = State;
	bHasPoseRequest = true;
}

void ATerWingActor::ClearPoseStateRequest()
{
	bHasPoseRequest = false;
}

void ATerWingActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindTagEvents();
	DestroyAllVfx();
	if (bStateInitialized)
	{
		OnPoseStateExited(PoseState);
		bStateInitialized = false;
	}
	Super::EndPlay(EndPlayReason);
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

	// equip time: the rule montages and the VFX systems (small assets, loaded once per wing actor)
	DestroyAllVfx();
	RuleMontages.Reset();
	for (const FTerWingTagRule& R : Data.Rules)
	{
		RuleMontages.Add(R.Montage.IsNull() ? nullptr : R.Montage.LoadSynchronous());
	}
	LoadedVfx.Reset();
	for (const FTerWingVfx& V : Data.Vfx)
	{
		if (!V.Tag.IsValid())
		{
			continue;
		}
		auto Load = [&V](const ETerWingVfxTarget Target) -> UNiagaraSystem*
		{
			const TSoftObjectPtr<UNiagaraSystem>* System = V.Effects.Find(Target);
			return System && !System->IsNull() ? System->LoadSynchronous() : nullptr;
		};
		FTerWingLoadedVfx& Loaded = LoadedVfx.FindOrAdd(V.Tag);
		Loaded.All = Load(ETerWingVfxTarget::All);
		Loaded.Large = Load(ETerWingVfxTarget::LargeBlades);
		Loaded.Small = Load(ETerWingVfxTarget::SmallBlades);
	}
	const int32 N = Data.Rules.Num();
	RuleExact.Init(false, N);
	RuleVfxOn.Init(false, N);
	RuleVfx.SetNum(N);
	ActiveRule = INDEX_NONE;
	HeldRule = INDEX_NONE;
	MontageRule = INDEX_NONE;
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
		// 실제 대쉬 속도가 기준 미만이면 대쉬에 날개가 반응하지 않는다.
		const ACharacter* Player = Cast<ACharacter>(ASC->GetAvatarActor());
		const UTerCharacterMovementComponent* Movement = Player
			? Cast<UTerCharacterMovementComponent>(Player->GetCharacterMovement()) : nullptr;
		if (Movement && Movement->GetEffectiveDashSpeed() < Data.MinDashSpeed)
		{
			Leaf.RemoveTag(TerPlayerTags::State_Action_Dash);
		}
	}
	// requests: the highest Priority first, then the rule that started matching most recently (same moment: array order), else Default
	RuleStartStamps.SetNumZeroed(Data.Rules.Num());
	RuleExact.SetNumZeroed(Data.Rules.Num());
	++RuleStampCounter;
	const int32 PreviousRule = ActiveRule;
	// matched by its own tags last time (a rule already being held does not start a new hold)
	const bool bPreviousMatched = RuleExact.IsValidIndex(PreviousRule) && RuleExact[PreviousRule] && PreviousRule != HeldRule;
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
		const int32 Priority = Data.Rules[I].Priority;
		if (Priority != Best.Priority ? Priority > Best.Priority : RuleStartStamps[I] > RuleStartStamps[ActiveRule])
		{
			ActiveRule = I;
		}
	}

	// hold: the winner whose tags just left stays for its target's hold time, but only toward a target with a shorter
	// hold (closing) and against rules of no higher Priority; opening and higher-priority rules go through at once
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (Data.Rules.IsValidIndex(PreviousRule) && bPreviousMatched && !Leaf.HasAnyExact(Data.Rules[PreviousRule].Tags))
	{
		HeldRule = PreviousRule;
		HeldUntil = Now + Data.GetHoldTime(Data.Rules[PreviousRule].Target);
	}
	if (Data.Rules.IsValidIndex(HeldRule) && Now < HeldUntil && HeldRule != ActiveRule && !Leaf.HasAnyExact(Data.Rules[HeldRule].Tags))
	{
		const FTerWingTagRule& Held = Data.Rules[HeldRule];
		const FTerWingTagRule* Winner = Data.Rules.IsValidIndex(ActiveRule) ? &Data.Rules[ActiveRule] : nullptr;
		const ETerWingPoseTarget NewTarget = Winner ? Winner->Target : Data.DefaultTarget;
		if ((!Winner || Winner->Priority <= Held.Priority) && Data.GetHoldTime(NewTarget) < Data.GetHoldTime(Held.Target))
		{
			ActiveRule = HeldRule;
		}
		else
		{
			HeldRule = INDEX_NONE;
		}
	}
	else
	{
		HeldRule = INDEX_NONE;
	}

	const FTerWingTagRule* Rule = Data.Rules.IsValidIndex(ActiveRule) ? &Data.Rules[ActiveRule] : nullptr;
	RulePoseTarget = Rule ? Rule->Target : Data.DefaultTarget;
	ActiveRuleTitle = Rule ? (HeldRule == ActiveRule ? Rule->Title + TEXT(" (유지)") : Rule->Title) : FString();
	bBodyClipsBlocked = Rule && Rule->bBlockBodyClips;
	bRuleChanged |= ActiveRule != PreviousRule;

	const int32 N = Data.Rules.Num();
	for (int32 I = 0; I < N; ++I)
	{
		// a held rule still counts as on: its Loop VFX and state-bound notify VFX go on
		RuleExact[I] = Leaf.HasAnyExact(Data.Rules[I].Tags) || I == HeldRule;
	}
}

void ATerWingActor::UpdateMontages(const UTerWingMotionData& Data, UAnimInstance& Anim)
{
	if (ActiveMontage && !Anim.Montage_IsPlaying(ActiveMontage))
	{
		ActiveMontage = nullptr;
	}
	// an entry montage ends (with its own Blend Out) once the player has none of its rule's tags (a child counts:
	// Charge.Complete keeps a Charge montage); any montage ends on a blocking rule (guard, hit, ...)
	const UAbilitySystemComponent* ASC = BoundAbilitySystem.Get();
	const bool bMontageRuleHeld = MontageRule != INDEX_NONE && MontageRule == HeldRule;
	if (ActiveMontage && (bBodyClipsBlocked || !ASC || (!ASC->HasAnyMatchingGameplayTags(MontageTags) && !bMontageRuleHeld)))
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
	// a newly active rule with a montage plays it once over its loop; without one, a montage still playing goes on
	UAnimMontage* Montage = RuleMontages.IsValidIndex(ActiveRule) ? RuleMontages[ActiveRule].Get() : nullptr;
	if (Montage && Anim.Montage_Play(Montage) > 0.f)
	{
		ActiveMontage = Montage;
		MontageTags = Data.Rules[ActiveRule].Tags;
		MontageRule = ActiveRule;
	}
}

bool ATerWingActor::CanSpawnVfx() const
{
	const UTerWingMotionData* Data = BoundData.Get();
	const UWorld* World = GetWorld();
	return Data && Data->bEnableVfx && World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
}

void ATerWingActor::GatherFxPoints()
{
	// the points are construction-script components of this actor
	FxPoints.Reset();
	TArray<UTerWingFxPointComponent*> Points;
	GetComponents(Points);
	for (UTerWingFxPointComponent* Point : Points)
	{
		FxPoints.Add(Point);
	}
	if (FxPoints.IsEmpty() && !bWarnedNoFxPoints)
	{
		UE_LOG(LogTerWingActor, Warning, TEXT("%s: no UTerWingFxPointComponent: wing VFX have nowhere to play"), *GetName());
		bWarnedNoFxPoints = true;
	}
}

void ATerWingActor::SpawnVfx(const FGameplayTag VfxTag, TArray<TWeakObjectPtr<UNiagaraComponent>>& Out)
{
	const FTerWingLoadedVfx* Loaded = LoadedVfx.Find(VfxTag);
	if (!Loaded || (!Loaded->All && !Loaded->Large && !Loaded->Small))
	{
		return;
	}
	if (FxPoints.IsEmpty() || !FxPoints[0].IsValid())
	{
		GatherFxPoints();
	}
	for (const TWeakObjectPtr<UTerWingFxPointComponent>& Weak : FxPoints)
	{
		UTerWingFxPointComponent* Point = Weak.Get();
		// one effect per point: the blade size's own effect, else the one for all blades
		UNiagaraSystem* Specific = Point ? (Point->bLargeBlade ? Loaded->Large : Loaded->Small) : nullptr;
		UNiagaraSystem* Template = Specific ? Specific : (Point ? Loaded->All.Get() : nullptr);
		if (!Template)
		{
			continue;
		}
		// the point carries the blade's place, direction and size; one-shot systems destroy themselves when done
		if (UNiagaraComponent* P = UNiagaraFunctionLibrary::SpawnSystemAttached(Template, Point, NAME_None, FVector::ZeroVector,
			FRotator::ZeroRotator, FVector(1.f), EAttachLocation::SnapToTargetIncludingScale, /*bAutoDestroy*/ true, ENCPoolMethod::None))
		{
			Out.Add(P);
		}
	}
}

void ATerWingActor::StopVfx(TArray<TWeakObjectPtr<UNiagaraComponent>>& Comps)
{
	for (const TWeakObjectPtr<UNiagaraComponent>& Weak : Comps)
	{
		if (UNiagaraComponent* P = Weak.Get(); IsValid(P))
		{
			P->Deactivate();  // bAutoDestroy: the component goes once its particles are gone
		}
	}
	Comps.Reset();
}

void ATerWingActor::StopAllVfx()
{
	// rule Loop entries stay marked on, so they come back only after their tag leaves and returns
	for (TArray<TWeakObjectPtr<UNiagaraComponent>>& Comps : RuleVfx)
	{
		Comps.Reset();
	}
	NotifyVfx.Reset();
	OnceVfx.Reset();
	// every wing effect, also the ones already stopped and still fading out (no longer tracked)
	TInlineComponentArray<UNiagaraComponent*> Effects(this);
	int32 Cleared = 0;
	for (UNiagaraComponent* P : Effects)
	{
		if (IsValid(P) && Cast<UTerWingFxPointComponent>(P->GetAttachParent()))
		{
			P->DeactivateImmediate();
			++Cleared;
		}
	}
	UE_LOG(LogTerWingActor, Log, TEXT("%s: VFX.Off cleared %d wing effects"), *GetName(), Cleared);
}

void ATerWingActor::DestroyAllVfx()
{
	auto Destroy = [](TArray<TWeakObjectPtr<UNiagaraComponent>>& Comps)
	{
		for (const TWeakObjectPtr<UNiagaraComponent>& Weak : Comps)
		{
			if (UNiagaraComponent* P = Weak.Get(); IsValid(P))
			{
				P->DestroyComponent();
			}
		}
		Comps.Reset();
	};
	for (TArray<TWeakObjectPtr<UNiagaraComponent>>& Comps : RuleVfx)
	{
		Destroy(Comps);
	}
	for (FNotifyVfx& V : NotifyVfx)
	{
		Destroy(V.Comps);
	}
	NotifyVfx.Reset();
	Destroy(OnceVfx);
	for (bool& bOn : RuleVfxOn)
	{
		bOn = false;
	}
	ActiveVfxCount = 0;
}

bool ATerWingActor::IsLoopVfx(const FGameplayTag& VfxTag)
{
	return VfxTag.MatchesTag(TerWingTags::VFX_Loop);
}

void ATerWingActor::PlayVfx(const FGameplayTag VfxTag)
{
	if (VfxTag == TerWingTags::VFX_Off)
	{
		StopAllVfx();
		return;
	}
	if (IsLoopVfx(VfxTag))
	{
		UE_LOG(LogTerWingActor, Warning, TEXT("%s: PlayVfx(%s) is for Once VFX; a Loop VFX needs something to end it (rule Vfx or Ter Wing VFX notify)"), *GetName(), *VfxTag.ToString());
		return;
	}
	if (!CanSpawnVfx() || bBodyClipsBlocked)
	{
		return;
	}
	SpawnVfx(VfxTag, OnceVfx);  // one-shots end by themselves; kept only so VFX.Off can cut them
}

void ATerWingActor::PlayNotifyVfx(const FGameplayTag VfxTag, UAnimMontage* Montage, const bool bStopWithMontage)
{
	if (!IsLoopVfx(VfxTag))
	{
		PlayVfx(VfxTag);  // Once, or Off
		return;
	}
	if (!CanSpawnVfx() || bBodyClipsBlocked)
	{
		return;
	}
	if (ActiveRule == INDEX_NONE && !Montage)
	{
		UE_LOG(LogTerWingActor, Warning, TEXT("%s: Loop VFX %s from a non-montage clip with no active rule has nothing to end it: skipped"),
			*GetName(), *VfxTag.ToString());
		return;
	}
	FNotifyVfx& Entry = NotifyVfx.AddDefaulted_GetRef();
	Entry.Rule = ActiveRule;
	Entry.Montage = Montage;
	Entry.bStopWithMontage = bStopWithMontage || ActiveRule == INDEX_NONE;  // no state to end it: the montage does
	SpawnVfx(VfxTag, Entry.Comps);
}

void ATerWingActor::UpdateVfx(const UTerWingMotionData& Data, const UAnimInstance& Anim)
{
	// rule VFX start when the rule's tag is exactly on the player (not under a child tag) and no rule blocks; the Loop ones
	// stay while it does, the Once ones are left to finish
	const bool bSpawn = CanSpawnVfx();
	const int32 N = Data.Rules.Num();
	RuleVfxOn.SetNumZeroed(N);
	RuleExact.SetNumZeroed(N);
	RuleVfx.SetNum(N);
	for (int32 I = 0; I < N; ++I)
	{
		const bool bOn = RuleExact[I] && !bBodyClipsBlocked && !Data.Rules[I].Vfx.IsEmpty();
		if (bOn && !RuleVfxOn[I] && bSpawn)
		{
			for (const FGameplayTag& Tag : Data.Rules[I].Vfx)
			{
				SpawnVfx(Tag, IsLoopVfx(Tag) ? RuleVfx[I] : OnceVfx);
			}
		}
		else if (!bOn && RuleVfxOn[I])
		{
			StopVfx(RuleVfx[I]);
		}
		RuleVfxOn[I] = bOn;
	}
	// notify Loop VFX: off when their state's tag is gone, when their montage ends (if asked), or on a blocking rule
	for (int32 I = NotifyVfx.Num() - 1; I >= 0; --I)
	{
		FNotifyVfx& V = NotifyVfx[I];
		const UAnimMontage* Montage = V.Montage.Get();
		const bool bStateLeft = V.Rule != INDEX_NONE && !(RuleExact.IsValidIndex(V.Rule) && RuleExact[V.Rule]);
		const bool bMontageEnded = V.bStopWithMontage && (!Montage || !Anim.Montage_IsPlaying(Montage));
		if (bBodyClipsBlocked || bStateLeft || bMontageEnded)
		{
			StopVfx(V.Comps);
			NotifyVfx.RemoveAtSwap(I);
		}
	}
	int32 Alive = 0;
	auto Count = [&Alive](TArray<TWeakObjectPtr<UNiagaraComponent>>& Comps)
	{
		Comps.RemoveAll([](const TWeakObjectPtr<UNiagaraComponent>& Weak) { return !IsValid(Weak.Get()); });
		Alive += Comps.Num();
	};
	for (TArray<TWeakObjectPtr<UNiagaraComponent>>& Comps : RuleVfx)
	{
		Count(Comps);
	}
	for (FNotifyVfx& V : NotifyVfx)
	{
		Count(V.Comps);
	}
	Count(OnceVfx);
	ActiveVfxCount = Alive;
}

void ATerWingActor::UpdateStateMachine(const UTerWingMurielAnimInstance& Anim)
{
	const UTerWingMotionData& Data = Anim.GetMotionData();
	if (!BoundAbilitySystem.IsValid() || BoundData.Get() != &Data)
	{
		BindTagEvents(Data);
	}
	// a held rule's time ran out: judge again
	if (HeldRule != INDEX_NONE && GetWorld() && GetWorld()->GetTimeSeconds() >= HeldUntil)
	{
		bTagsDirty = true;
	}
	if (bTagsDirty)
	{
		EvaluateTags(Data);
	}
	if (UAnimInstance* MeshAnim = WingMesh->GetAnimInstance())
	{
		UpdateMontages(Data, *MeshAnim);
		UpdateVfx(Data, *MeshAnim);
	}
	SetPoseState(bHasPoseRequest ? RequestedPoseState : (Anim.bDebugForceState ? Anim.DebugState : EvaluatePoseState()));
	if (!bStateInitialized)
	{
		bStateInitialized = true;
		OnPoseStateEntered(PoseState);
	}
}

ETerWingPoseTarget ATerWingActor::EvaluatePoseState_Implementation() const
{
	return RulePoseTarget;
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
