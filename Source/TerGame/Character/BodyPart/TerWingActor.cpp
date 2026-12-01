#include "Character/BodyPart/TerWingActor.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/BodyPart/TerWingMotionData.h"
#include "Character/BodyPart/TerWingMurielAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#if WITH_EDITOR
#include "AnimationRuntime.h"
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
		UpdateStateMachine(*Anim);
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
		TagHandles.Emplace(Tag, ASC->RegisterGameplayTagEvent(Tag, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::OnObservedTagChanged));
	}
	BoundAbilitySystem = ASC;
	BoundData = &Data;
	bTagsDirty = true;
}

void ATerWingActor::UnbindTagEvents()
{
	if (UAbilitySystemComponent* ASC = BoundAbilitySystem.Get())
	{
		for (const TPair<FGameplayTag, FDelegateHandle>& Pair : TagHandles)
		{
			ASC->UnregisterGameplayTagEvent(Pair.Value, Pair.Key, EGameplayTagEventType::NewOrRemoved);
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
	auto Has = [ASC](const FGameplayTag& Tag) { return ASC && Tag.IsValid() && ASC->HasMatchingGameplayTag(Tag); };
	bChargeTag = Has(Data.ChargeTag);
	bDashTag = Has(Data.DashTag);
	bUseChargeCompleteTag = Data.ChargeCompleteTag.IsValid();
	bChargeCompleteTag = Has(Data.ChargeCompleteTag);

	ActiveRule = INDEX_NONE;
	for (int32 I = 0; ASC && I < Data.Rules.Num(); ++I)
	{
		if (ASC->HasAnyMatchingGameplayTags(Data.Rules[I].Tags))
		{
			ActiveRule = I;
			break;
		}
	}
	const FTerWingTagRule* Rule = Data.Rules.IsValidIndex(ActiveRule) ? &Data.Rules[ActiveRule] : nullptr;
	RulePoseTarget = Rule ? Rule->Target : ETerWingPoseTarget::Folded;
	ActiveRuleLabel = Rule ? Rule->Label : FString();
	bCloseImmediately = Rule && Rule->bCloseImmediately;
	bFastOpen = Rule && Rule->bFastOpen;
	bBodyClipsBlocked = Rule && Rule->bBlockBodyClips;
	bFireOnOpen = Rule && Rule->bFireOnOpen;
}

void ATerWingActor::UpdateStateMachine(const UTerWingMurielAnimInstance& Anim)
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
	// debug inputs (wing AnimInstance Wing|Debug) are OR'd with the tags
	bCharging = Anim.bDebugCharge || bChargeTag;
	bDashing = Anim.bDebugDash || bDashTag;
	bDashStarted = bDashing && !bPreviousDash;
	bPreviousDash = bDashing;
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
	if (bBodyClipsBlocked)
	{
		return ETerWingBodyState::Idle;
	}
	if (bCharging)
	{
		return ETerWingBodyState::Transform;
	}
	if (BodyState == ETerWingBodyState::Transform)
	{
		return ETerWingBodyState::Return;
	}
	if (bDashStarted && BodyState == ETerWingBodyState::Idle)
	{
		return ETerWingBodyState::Dash;
	}
	return BodyState;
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
	bChargeAnimationComplete = false;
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
		// the player's Charge.Complete tag; without one configured, the charge clip reaching its held end
		bChargeComplete = bRequestedChargeComplete || bDebugChargeComplete ||
			(bUseChargeCompleteTag ? bChargeCompleteTag : bChargeAnimationComplete);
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

void ATerWingActor::NotifyBodyClipFinished(const ETerWingBodyState State)
{
	if (BodyState != State)
	{
		return;
	}
	if (bHasBodyRequest && RequestedBodyState == State)
	{
		bHasBodyRequest = false;
	}
	SetBodyState(ETerWingBodyState::Idle);
	UpdateChargePhase();
}

void ATerWingActor::NotifyChargeAnimationComplete()
{
	if (BodyState == ETerWingBodyState::Transform && !bChargeAnimationComplete)
	{
		bChargeAnimationComplete = true;
		UpdateChargePhase();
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
#endif
