#include "Boss/Animation/TerAnimNode_ProceduralGait.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "GameFramework/Actor.h"
#include "TwoBoneIK.h"

void FTerAnimNode_ProceduralGait::UpdateInternal(const FAnimationUpdateContext& Context)
{
	Super::UpdateInternal(Context);
	DeltaTime = Context.GetDeltaTime();
}

void FTerAnimNode_ProceduralGait::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	PelvisBone.Initialize(RequiredBones);
	for (FTerGaitLeg& Leg : Legs)
	{
		Leg.ThighBone.Initialize(RequiredBones);
		Leg.CalfBone.Initialize(RequiredBones);
		Leg.FootBone.Initialize(RequiredBones);
	}
}

void FTerAnimNode_ProceduralGait::PreUpdate(const UAnimInstance* InAnimInstance)
{
	if (!bLookedUpStateComponent)
	{
		bLookedUpStateComponent = true;
		const AActor* Owner = InAnimInstance ? InAnimInstance->GetOwningActor() : nullptr;
		StateComponent = Owner ? Owner->FindComponentByClass<UTerGaitStateComponent>() : nullptr;
	}
	if (UTerGaitStateComponent* Component = StateComponent.Get(); Component && !PublishedStates.IsEmpty())
	{
		Component->PublishLegStates(PublishedStates);
	}
	if (UTerGaitStateComponent* Component = StateComponent.Get())
	{
		AttackLeg = Component->GetAttackLeg();
		AttackTargetWorld = Component->GetAttackTarget();
		AttackSerial = Component->GetAttackSerial();
		ReturnLegs.Append(Component->TakeReturnRequests());
	}
}

bool FTerAnimNode_ProceduralGait::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	if (Legs.IsEmpty()) { return false; }
	for (const FTerGaitLeg& Leg : Legs)
	{
		if (!Leg.ThighBone.IsValidToEvaluate(RequiredBones) || !Leg.CalfBone.IsValidToEvaluate(RequiredBones)
			|| !Leg.FootBone.IsValidToEvaluate(RequiredBones))
		{
			return false;
		}
	}
	return true;
}

void FTerAnimNode_ProceduralGait::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FTransform& ToWorld = Output.AnimInstanceProxy->GetComponentTransform();
	const FBoneContainer& BoneContainer = Output.Pose.GetPose().GetBoneContainer();
	States.SetNum(Legs.Num());

	const bool bTeleported = bHasLastComponent
		&& FVector::DistSquared(ToWorld.GetLocation(), LastComponentTransform.GetLocation()) > FMath::Square(TeleportDistance);
	if (!bHasLastComponent || bTeleported)
	{
		for (FLegState& State : States) { State = FLegState(); }
		SwingingGroup = INDEX_NONE;
		SmoothedVelocity = FVector::ZeroVector;
		SmoothedYawRate = 0.0f;
		bMovingLatched = false;
		LastComponentTransform = ToWorld;
	}

	// 한 번의 업데이트 시간은 한 번만 쓴다. 같은 프레임에 다시 평가되면(Dt 0) 상태를 진행하지 않고 자세만 낸다.
	const float Dt = DeltaTime;
	DeltaTime = 0.0f;
	const bool bAdvance = Dt > UE_KINDA_SMALL_NUMBER;
	if (bAdvance)
	{
		// 몸의 평면 속도와 회전 속도를 걸러서 쓴다. 프레임마다 튀는 값이 착지 목표를 앞뒤로 흔들지 않게 한다.
		FVector Velocity = (ToWorld.GetLocation() - LastComponentTransform.GetLocation()) / Dt;
		Velocity.Z = 0.0f;
		const float YawRate = FMath::FindDeltaAngleDegrees(LastComponentTransform.Rotator().Yaw, ToWorld.Rotator().Yaw) / Dt;
		const float Blend = 1.0f - FMath::Exp(-Dt / VelocitySmoothingTime);
		SmoothedVelocity = FMath::Lerp(SmoothedVelocity, Velocity, Blend);
		SmoothedYawRate = FMath::Lerp(SmoothedYawRate, YawRate, Blend);
	}

	// 기본 발 위치. GatherCurve 값만큼 몸 중심 쪽으로 당긴다(높이는 그대로). 커브가 없으면 0.
	const float Gather = GatherCurve.IsNone() ? 0.0f : FMath::Clamp(Output.Curve.Get(GatherCurve), 0.0f, 0.8f);
	TArray<FVector, TInlineAllocator<8>> Home;
	Home.SetNum(Legs.Num());
	for (int32 Index = 0; Index < Legs.Num(); ++Index)
	{
		const FVector& Base = Legs[Index].HomeLocation;
		Home[Index] = FVector(Base.X * (1.0f - Gather), Base.Y * (1.0f - Gather), Base.Z);
	}
	// 앞다리 한 쌍의 기본 위치 이동(메시 공간 Y가 앞, X가 옆).
	const float FrontForward = FrontForwardCurve.IsNone() ? 0.0f : Output.Curve.Get(FrontForwardCurve);
	const float FrontInward = FrontInwardCurve.IsNone() ? 0.0f : Output.Curve.Get(FrontInwardCurve);
	if (FrontForward != 0.0f || FrontInward != 0.0f)
	{
		for (const double Side : {1.0, -1.0})
		{
			int32 Front = INDEX_NONE;
			for (int32 Index = 0; Index < Legs.Num(); ++Index)
			{
				if (Legs[Index].HomeLocation.X * Side > 0.0 && (Front == INDEX_NONE || Legs[Index].HomeLocation.Y > Legs[Front].HomeLocation.Y)) { Front = Index; }
			}
			if (Front != INDEX_NONE)
			{
				Home[Front].Y += FrontForward;
				Home[Front].X -= Side * FrontInward;
			}
		}
	}

	// 지금 몸의 이동/회전이 이어진다고 보고, Time초 뒤 이 다리의 기본 위치를 월드로 예측한다.
	auto HomeAt = [&](int32 Index, float Time)
	{
		const FVector Offset = ToWorld.TransformVector(Home[Index]);
		return ToWorld.GetLocation() + SmoothedVelocity * Time + FRotator(0.0f, SmoothedYawRate * Time, 0.0f).RotateVector(Offset);
	};

	struct FLegFrame
	{
		FCompactPoseBoneIndex Thigh = FCompactPoseBoneIndex(INDEX_NONE), Calf = FCompactPoseBoneIndex(INDEX_NONE), Foot = FCompactPoseBoneIndex(INDEX_NONE);
		float AnimWeight = 0.0f;
		float AttackWeight = 0.0f;
	};
	TArray<FLegFrame, TInlineAllocator<8>> Frames;
	Frames.SetNum(Legs.Num());
	float FastestHomeSpeed = 0.0f;   // 메시 공간 cm/s
	const float Scale = FMath::Max(static_cast<float>(ToWorld.GetMaximumAxisScale()), UE_KINDA_SMALL_NUMBER);
	// 찍기가 거둬지기 전에 끝나면(몽타주 블렌드아웃이 커브보다 먼저 끝나는 등) 지금 발 자리를 바닥 높이로 디딤 위치로 삼는다.
	// 이미 거두는 중이었다면(Holding) 디딤 위치가 정해져 있으므로 그대로 둔다.
	auto PlantAtLastFoot = [](FLegState& State)
	{
		if (State.bAttackHolding || !State.bHasLastOutput) { return; }
		const double GroundZ = State.PlantedWorld.Z;
		State.PlantedWorld = State.LastFootWorld;
		State.PlantedWorld.Z = GroundZ;
	};
	// 공격 다리가 해제된 적이 있으면(새 패턴) 같은 다리라도 새 찍기로 시작한다.
	const bool bNewAttack = AttackSerial != SeenAttackSerial;
	SeenAttackSerial = AttackSerial;
	for (int32 Index = 0; Index < Legs.Num(); ++Index)
	{
		const FTerGaitLeg& Leg = Legs[Index];
		FLegFrame& Frame = Frames[Index];
		FLegState& State = States[Index];
		Frame.Thigh = Leg.ThighBone.GetCompactPoseIndex(BoneContainer);
		Frame.Calf = Leg.CalfBone.GetCompactPoseIndex(BoneContainer);
		Frame.Foot = Leg.FootBone.GetCompactPoseIndex(BoneContainer);
		Frame.AnimWeight = Leg.AnimWeightCurveName.IsNone() ? 0.0f : FMath::Clamp(Output.Curve.Get(Leg.AnimWeightCurveName), 0.0f, 1.0f);
		if (!State.bInitialized)
		{
			State.PlantedWorld = ToWorld.TransformPosition(Home[Index]);
			State.bInitialized = true;
		}
		// 커브가 갑자기 크게 떨어지면(몽타주 중단 등) 직전 출력 자세에서 이어 붙인다.
		if (State.LastAnimWeight - Frame.AnimWeight > ReleaseSnapThreshold && State.bHasLastOutput)
		{
			for (int32 Bone = 0; Bone < 3; ++Bone) { State.ReleaseFrom[Bone] = State.LastOutput[Bone]; }
			State.ReleaseElapsed = 0.0f;
		}
		// 반대로 애니메이션이 다리를 넘겨받기 시작할 때도(걸음 중 공격 시작 등) 직전 출력 자세에서 이어 붙인다.
		// 디딤 위치가 바로 애니메이션 발로 바뀌므로, 이게 없으면 발이 한 프레임에 애니메이션 위치로 튄다.
		else if (!State.bAnimated && Frame.AnimWeight > UE_KINDA_SMALL_NUMBER && State.bHasLastOutput)
		{
			for (int32 Bone = 0; Bone < 3; ++Bone) { State.ReleaseFrom[Bone] = State.LastOutput[Bone]; }
			State.ReleaseElapsed = 0.0f;
		}
		State.LastAnimWeight = Frame.AnimWeight;
		if (bAdvance) { State.ReleaseElapsed += Dt; }
		Frame.AttackWeight = Index == AttackLeg && !AttackWeightCurve.IsNone()
			? FMath::Clamp(Output.Curve.Get(AttackWeightCurve), 0.0f, 1.0f) : 0.0f;
		if (ReturnLegs.Contains(Index) && Frame.AttackWeight <= UE_KINDA_SMALL_NUMBER && !State.bReturning)
		{
			// 요청받은 다리가 기본 위치에서 멀면 지금 발 자리(걸음 중이면 그 아래 바닥)에서 바닥을 끌며 돌려보낸다.
			// 가까우면 그대로 두고 평소 걸음에 맡긴다.
			FVector Start = State.SwingAlpha < 1.0f && State.bHasLastOutput ? State.LastFootWorld : State.PlantedWorld;
			Start.Z = State.PlantedWorld.Z;
			if (FVector::Dist2D(Start, ToWorld.TransformPosition(Home[Index])) / Scale > ReturnHomeMinDistance)
			{
				State.bReturning = true;
				State.ReturnAlpha = 0.0f;
				State.ReturnStartWorld = Start;
				State.PlantedWorld = Start;
				State.SwingAlpha = 1.0f;
			}
		}
		if (Frame.AttackWeight > UE_KINDA_SMALL_NUMBER)
		{
			// 다리 찍기는 걸음보다 우선한다. 걸음 중이었다면 지금 발 위치에서 출발하고, 걸음 그룹에서는 빠진다.
			if (State.bAttacking && bNewAttack)
			{
				// 이전 찍기가 끝나기 전에(업데이트 사이에 공격 다리가 해제됐다가 다시 지정됨) 새 찍기가 시작되면
				// 이전 찍기를 끊긴 것으로 보고 지금 발 자리에서 새로 시작한다.
				State.bAttacking = false;
				PlantAtLastFoot(State);
			}
			if (!State.bAttacking)
			{
				State.bAttacking = true;
				State.bReturning = false;
				State.bAttackHolding = false;
				State.bAttackLanded = false;
				State.LastAttackWeight = 0.0f;
				State.AttackStartWorld = State.SwingAlpha < 1.0f && State.bHasLastOutput ? State.LastFootWorld : State.PlantedWorld;
				State.AttackStartWorld.Z = State.PlantedWorld.Z;
				State.PlantedWorld = State.AttackStartWorld;
				State.SwingAlpha = 1.0f;
			}
			State.bAnimated = false;
			continue;
		}
		if (State.bAttacking)
		{
			// 몽타주가 끊겨 찍기가 갑자기 끝나면 직전 자세에서 이어 붙인다.
			// 디딤 위치도 다리를 뗀 옛 월드 자리(그동안 몸이 돌고 나아갔으면 몸 아래 등 엉뚱한 곳)가 아니라 지금 발 자리로 한다.
			State.bAttacking = false;
			PlantAtLastFoot(State);
			if (State.bHasLastOutput)
			{
				for (int32 Bone = 0; Bone < 3; ++Bone) { State.ReleaseFrom[Bone] = State.LastOutput[Bone]; }
				State.ReleaseElapsed = 0.0f;
			}
		}
		if (Frame.AnimWeight > UE_KINDA_SMALL_NUMBER)
		{
			// 애니메이션이 다리를 맡는 동안 걸음은 멈추고, 디딤 위치는 애니메이션 발을 바닥 높이로 따라간다.
			// 커브가 0으로 내려가면 그 자리에 디딘 채로 절차적 걸음이 이어받는다.
			State.bAnimated = true;
			State.SwingAlpha = 1.0f;
			FVector AnimFoot = Output.Pose.GetComponentSpaceTransform(Frame.Foot).GetLocation();
			AnimFoot.Z = Home[Index].Z;
			State.PlantedWorld = ToWorld.TransformPosition(AnimFoot);
			continue;
		}
		State.bAnimated = false;
		if (State.bReturning)
		{
			if (bAdvance) { State.ReturnAlpha = FMath::Min(1.0f, State.ReturnAlpha + Dt / ReturnHomeTime); }
			if (State.ReturnAlpha >= 1.0f)
			{
				State.PlantedWorld = ToWorld.TransformPosition(Home[Index]);
				State.bReturning = false;
			}
		}
		const FVector Offset = ToWorld.TransformVector(Home[Index]);
		const FVector HomeVelocity = SmoothedVelocity + FMath::DegreesToRadians(SmoothedYawRate) * FVector(-Offset.Y, Offset.X, 0.0f);
		FastestHomeSpeed = FMath::Max(FastestHomeSpeed, static_cast<float>(HomeVelocity.Size2D()) / Scale);
	}
	ReturnLegs.Reset();
	// 발이 빨리 움직여야 할수록 걸음이 짧아진다(걷기 -> 질주). 제자리 회전도 바깥 발이 그만큼 빨리 가야 하므로 포함한다.
	const float StepSpeed = FMath::Max(static_cast<float>(SmoothedVelocity.Size2D()), FastestHomeSpeed * Scale);
	const float Duration = FMath::Lerp(StepDuration, SprintStepDuration, FMath::Clamp(StepSpeed / SprintSpeed, 0.0f, 1.0f));
	const float Lead = LeadScale * Duration;
	// 움직임 판정에 여유를 둬서 걷기/정지 기준이 경계에서 깜빡이지 않게 한다.
	bMovingLatched = bMovingLatched ? FastestHomeSpeed > MovingSpeedThreshold * 0.5f : FastestHomeSpeed > MovingSpeedThreshold;

	if (bAdvance)
	{
		// 진행 중인 걸음을 옮긴다. 착지 목표는 뗄 때 정해 두고, 예측이 바뀌면 천천히만 따라간다.
		if (SwingingGroup != INDEX_NONE)
		{
			bool bLanded = true;
			const float Follow = 1.0f - FMath::Exp(-Dt / 0.1f);
			for (int32 Index = 0; Index < Legs.Num(); ++Index)
			{
				FLegState& State = States[Index];
				if (Legs[Index].Group != SwingingGroup || State.bAnimated || State.bAttacking || State.bReturning || State.SwingAlpha >= 1.0f) { continue; }
				State.SwingAlpha = FMath::Min(1.0f, State.SwingAlpha + Dt / Duration);
				const FVector Desired = bMovingLatched ? HomeAt(Index, (1.0f - State.SwingAlpha) * Duration + Lead)
					: ToWorld.TransformPosition(Home[Index]);
				State.SwingTargetWorld += (Desired - State.SwingTargetWorld) * Follow;
				if (State.SwingAlpha >= 1.0f) { State.PlantedWorld = State.SwingTargetWorld; }
				else { bLanded = false; }
			}
			if (bLanded)
			{
				LastSteppedGroup = SwingingGroup;
				SwingingGroup = INDEX_NONE;
				DipElapsed = 0.0f;
			}
		}
		// 한 그룹이 땅을 딛고 있을 때만 다른 그룹이 발을 뗀다. 그룹은 번갈아 딛고, 같은 그룹이 연달아
		// 딛는 건 그 그룹이 훨씬 멀리 처졌을 때(또는 멈춰서 자리를 정리할 때)뿐이다.
		if (SwingingGroup == INDEX_NONE)
		{
			const float Threshold = bMovingLatched ? StepTriggerDistance : SettleDistance;
			float GroupError[2] = { 0.0f, 0.0f };
			for (int32 Index = 0; Index < Legs.Num(); ++Index)
			{
				if (States[Index].bAnimated || States[Index].bAttacking || States[Index].bReturning) { continue; }
				// 지금 발을 뗀다면 놓을 자리와 지금 디딘 자리의 차이. 막 착지한 발은 0에 가깝고 몸이 갈수록 커진다.
				const FVector Ideal = bMovingLatched ? HomeAt(Index, Duration + Lead) : ToWorld.TransformPosition(Home[Index]);
				const float Error = static_cast<float>(FVector::Dist2D(Ideal, States[Index].PlantedWorld)) / Scale;
				GroupError[Legs[Index].Group & 1] = FMath::Max(GroupError[Legs[Index].Group & 1], Error);
			}
			const int32 Next = 1 - LastSteppedGroup;
			const float RepeatThreshold = bMovingLatched ? Threshold * 1.6f : Threshold;
			const int32 Group = GroupError[Next] > Threshold ? Next
				: (GroupError[LastSteppedGroup] > RepeatThreshold ? LastSteppedGroup : INDEX_NONE);
			if (Group != INDEX_NONE)
			{
				SwingingGroup = Group;
				for (int32 Index = 0; Index < Legs.Num(); ++Index)
				{
					FLegState& State = States[Index];
					if (Legs[Index].Group != Group || State.bAnimated || State.bAttacking || State.bReturning) { continue; }
					State.SwingStartWorld = State.PlantedWorld;
					State.SwingTargetWorld = bMovingLatched ? HomeAt(Index, Duration + Lead) : ToWorld.TransformPosition(Home[Index]);
					State.SwingAlpha = 0.0f;
				}
			}
		}
		DipElapsed += Dt;
	}

	// 착지할 때 몸이 무게를 받으며 살짝 가라앉는다.
	const float Dip = LandingDip * FMath::Sin(PI * FMath::Clamp(DipElapsed / LandingDipTime, 0.0f, 1.0f));
	FVector DipOffset(0.0f, 0.0f, -Dip);
	// 다리 찍기 중에는 몸이 목표 쪽으로 쏠리고(Lean > 0이면 내려앉으며) 무게를 싣는다.
	const float AttackWeight = Frames.IsValidIndex(AttackLeg) ? Frames[AttackLeg].AttackWeight : 0.0f;
	if (AttackWeight > UE_KINDA_SMALL_NUMBER && !AttackLeanCurve.IsNone())
	{
		const float Lean = Output.Curve.Get(AttackLeanCurve) * AttackWeight;
		const FVector ToTarget = ToWorld.InverseTransformPosition(AttackTargetWorld) * FVector(1.0f, 1.0f, 0.0f);
		DipOffset += ToTarget.GetSafeNormal() * AttackLeanDistance * Lean + FVector(0.0f, 0.0f, -AttackLeanDrop * FMath::Max(Lean, 0.0f));
	}
	const bool bApplyDip = !DipOffset.IsNearlyZero(UE_KINDA_SMALL_NUMBER) && PelvisBone.IsValidToEvaluate(BoneContainer);
	if (bApplyDip)
	{
		const FCompactPoseBoneIndex PelvisIndex = PelvisBone.GetCompactPoseIndex(BoneContainer);
		FTransform Pelvis = Output.Pose.GetComponentSpaceTransform(PelvisIndex);
		Pelvis.AddToTranslation(DipOffset);
		OutBoneTransforms.Add(FBoneTransform(PelvisIndex, Pelvis));
	}

	PublishedStates.SetNum(Legs.Num());
	for (int32 Index = 0; Index < Legs.Num(); ++Index)
	{
		const FLegFrame& Frame = Frames[Index];
		FLegState& State = States[Index];
		FTransform InThigh = Output.Pose.GetComponentSpaceTransform(Frame.Thigh);
		FTransform InCalf = Output.Pose.GetComponentSpaceTransform(Frame.Calf);
		FTransform InFoot = Output.Pose.GetComponentSpaceTransform(Frame.Foot);
		if (bApplyDip)
		{
			InThigh.AddToTranslation(DipOffset);
			InCalf.AddToTranslation(DipOffset);
			InFoot.AddToTranslation(DipOffset);
		}

		FVector FootWorld = State.PlantedWorld;
		if (State.bReturning)
		{
			// 들지 않고 바닥에 댄 채 기본 위치로 끈다. 몸이 움직이면 도착점도 따라간다.
			FootWorld = FMath::Lerp(State.ReturnStartWorld, ToWorld.TransformPosition(Home[Index]),
				FMath::SmoothStep(0.0f, 1.0f, State.ReturnAlpha));
		}
		if (State.SwingAlpha < 1.0f)
		{
			// 빨리 들고 천천히 내려놓아 무게감을 준다.
			const float Swing = State.SwingAlpha;
			const float Travel = FMath::SmoothStep(0.0f, 1.0f, Swing);
			const float Lift = FMath::Sin(PI * FMath::Pow(Swing, 0.8f));
			FootWorld = FMath::Lerp(State.SwingStartWorld, State.SwingTargetWorld, Travel)
				+ ToWorld.TransformVector(FVector(0.0f, 0.0f, StepHeight * Lift));
		}
		if (Frame.AttackWeight > 0.0f)
		{
			// 뗀 자리에서 목표(바닥 높이)까지 Reach만큼 가고 Lift만큼 든다.
			FVector TargetLocal = ToWorld.InverseTransformPosition(AttackTargetWorld);
			TargetLocal.Z = Home[Index].Z;
			const FVector Target = ToWorld.TransformPosition(TargetLocal);
			const float Reach = AttackReachCurve.IsNone() ? 0.0f : Output.Curve.Get(AttackReachCurve);
			const float Lift = AttackLiftCurve.IsNone() ? 0.0f : Output.Curve.Get(AttackLiftCurve);
			// 꽂힌 뒤(Reach가 한 번 1에 닿은 뒤) 거둘 때는 뗀 월드 자리가 아니라 지금 몸 기준 기본 위치로 돌아온다.
			// 찍는 동안 몸이 돌고 나아가면 뗀 자리는 몸 기준으로 엉뚱한 곳(반대편 등)이 되기 때문이다.
			if (Reach >= 0.99f) { State.bAttackLanded = true; }
			const FVector Base = State.bAttackLanded ? ToWorld.TransformPosition(Home[Index]) : State.AttackStartWorld;
			const FVector Attack = Base + (Target - Base) * Reach
				+ ToWorld.TransformVector(FVector(0.0f, 0.0f, Lift));
			if (!State.bAttackHolding && Frame.AttackWeight < State.LastAttackWeight - UE_KINDA_SMALL_NUMBER)
			{
				// 가중치가 내려가기 시작하면(다리를 거두는 중) 지금 발 자리를 바닥 높이로 디딤 위치로 삼는다.
				// 찍은 자리에서 그대로 거두면 발이 거기 남고, 기본 위치로 되돌아온 뒤 거두면 그 자리에 딛는다.
				FVector HoldLocal = ToWorld.InverseTransformPosition(Attack);
				HoldLocal.Z = Home[Index].Z;
				State.AttackHoldWorld = ToWorld.TransformPosition(HoldLocal);
				State.PlantedWorld = State.AttackHoldWorld;
				State.bAttackHolding = true;
			}
			if (bAdvance) { State.LastAttackWeight = Frame.AttackWeight; }
			FootWorld = State.bAttackHolding ? State.AttackHoldWorld : FMath::Lerp(FootWorld, Attack, Frame.AttackWeight);
		}
		State.LastFootWorld = FootWorld;
		const FVector FootTarget = ToWorld.InverseTransformPosition(FootWorld);

		FTransform Thigh = InThigh, Calf = InCalf, Foot = InFoot;
		FVector KneeTarget = InCalf.GetLocation();
		if (Frame.AttackWeight > 0.0f && AttackKneeHeight > 0.0f)
		{
			// 찍는 다리는 무릎을 엉덩이 위로 세워 다리가 옆으로 벌어지지 않게 한다.
			const FVector Hip = InThigh.GetLocation();
			const FVector Raised = Hip + FVector(0.0f, 0.0f, AttackKneeHeight)
				+ ((FootTarget - Hip) * FVector(1.0f, 1.0f, 0.0f)).GetSafeNormal() * AttackKneeForward;
			KneeTarget = FMath::Lerp(KneeTarget, Raised, Frame.AttackWeight);
		}
		AnimationCore::SolveTwoBoneIK(Thigh, Calf, Foot, KneeTarget, FootTarget, false, 1.0, 1.0);
		Foot.SetRotation(InFoot.GetRotation());
		if (Frame.AttackWeight > 0.0f && bKeepAttackFootAngle)
		{
			// 찍는 다리는 IK로 돌아간 종아리에 평소 발 각도(입력 자세의 종아리 기준 회전)를 그대로 붙인다.
			const FQuat FootInCalf = InCalf.GetRotation().Inverse() * InFoot.GetRotation();
			const FQuat Kept = (Calf.GetRotation() * FootInCalf).GetNormalized();
			Foot.SetRotation(FQuat::Slerp(Foot.GetRotation(), Kept, Frame.AttackWeight).GetNormalized());
		}
		if (Frame.AnimWeight > 0.0f)
		{
			Thigh.BlendWith(InThigh, Frame.AnimWeight);
			Calf.BlendWith(InCalf, Frame.AnimWeight);
			Foot.BlendWith(InFoot, Frame.AnimWeight);
		}
		FTransform* const Result[3] = { &Thigh, &Calf, &Foot };
		if (State.ReleaseElapsed < ReleaseBlendTime)
		{
			const float ReleaseAlpha = FMath::SmoothStep(0.0f, 1.0f, State.ReleaseElapsed / ReleaseBlendTime);
			for (int32 Bone = 0; Bone < 3; ++Bone)
			{
				const FTransform Target = *Result[Bone];
				Result[Bone]->Blend(State.ReleaseFrom[Bone], Target, ReleaseAlpha);
			}
		}
		for (int32 Bone = 0; Bone < 3; ++Bone) { State.LastOutput[Bone] = *Result[Bone]; }
		State.bHasLastOutput = true;

		FTerGaitLegState& Published = PublishedStates[Index];
		Published.FootBone = Legs[Index].FootBone.BoneName;
		Published.AnimWeight = Frame.AnimWeight;
		Published.SwingAlpha = State.SwingAlpha;
		// 몽타주가 끊겨 직전 자세에서 이어 붙이는 동안에도 아직 애니메이션이 놓고 간 자세라 Animated로 본다.
		Published.Phase = State.bAnimated || State.bAttacking || State.bReturning || State.ReleaseElapsed < ReleaseBlendTime ? ETerGaitLegPhase::Animated
			: (State.SwingAlpha < 1.0f ? ETerGaitLegPhase::Swinging : ETerGaitLegPhase::Planted);
		Published.FootLocation = State.bAnimated ? ToWorld.TransformPosition(InFoot.GetLocation()) : FootWorld;
		OutBoneTransforms.Add(FBoneTransform(Frame.Thigh, Thigh));
		OutBoneTransforms.Add(FBoneTransform(Frame.Calf, Calf));
		OutBoneTransforms.Add(FBoneTransform(Frame.Foot, Foot));
	}
	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
	if (bAdvance)
	{
		LastComponentTransform = ToWorld;
	}
	bHasLastComponent = true;
}
