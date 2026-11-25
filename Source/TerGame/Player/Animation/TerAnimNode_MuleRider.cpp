#include "Player/Animation/TerAnimNode_MuleRider.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Combat/Execution/TerExecutionTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "TwoBoneIK.h"

namespace TerMuleRider
{
// Parents are deliberately included for both contact chains, including the shoulder girdle.
enum E : int32 { Root, Hip, S1, S2, S3, S4, S5, Neck, Skull, CL, UL, LL, HL, CR, UR, LR, HR, TL, KL, FL, TR, KR, FR, Count };
static const FName Names[] = {TEXT("root"), TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"),
	TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("head"), TEXT("clavicle_l"), TEXT("upperarm_l"),
	TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("clavicle_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"),
	TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")};
static const FName RightGripCurve(TEXT("MuleRightGrip"));
}

void FTerAnimNode_MuleRider::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
	ResetMotion();
}

void FTerAnimNode_MuleRider::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
	const FBoneContainer& Container = Context.AnimInstanceProxy->GetRequiredBones();
	Bones.Reset(TerMuleRider::Count);
	for (const FName Name : TerMuleRider::Names)
		Bones.Add(Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(Container.GetPoseBoneIndexForBoneName(Name))));
	Parents.SetNum(Container.GetCompactPoseNumBones());
	for (int32 Index = 0; Index < Parents.Num(); ++Index) Parents[Index] = Container.GetParentBoneIndex(FCompactPoseBoneIndex(Index));
	ResetMotion();
}

void FTerAnimNode_MuleRider::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	DeltaSeconds = Context.GetDeltaTime();
	Source.Update(Context);
}

void FTerAnimNode_MuleRider::PreUpdate(const UAnimInstance* Instance)
{
	const AActor* Owner = Instance ? Instance->GetOwningActor() : nullptr;
	const AActor* Parent = Owner ? Owner->GetAttachParentActor() : nullptr;
	const ITerExecutionTarget* Target = Cast<ITerExecutionTarget>(Parent);
	bMounted = Target && Target->UsesHackingExecution();
	if (bMounted) FrameWorld = Instance->GetSkelMeshComponent()->GetComponentTransform();
}

void FTerAnimNode_MuleRider::FSpring::Step(const FVector& Target, double Frequency, double Damping, double Dt, double Limit)
{
	const double Omega = 2.0 * UE_PI * Frequency;
	Velocity += ((Target - Position) * (Omega * Omega) - Velocity * (2.0 * Damping * Omega)) * Dt;
	Position += Velocity * Dt;
	const FVector Limited = Position.GetClampedToMaxSize(Limit);
	if (!Limited.Equals(Position)) Velocity *= 0.5;
	Position = Limited;
}

void FTerAnimNode_MuleRider::ResetMotion()
{
	bHasFrame = false;
	MountedTime = 0;
	LastVelocity = FVector::ZeroVector;
	Pelvis = Chest = Head = Displacement = FSpring();
}

void FTerAnimNode_MuleRider::Advance(const FTransform& Frame, const float Dt)
{
	if (!bHasFrame || Dt <= UE_SMALL_NUMBER || Dt > 0.25f || FVector::DistSquared(Frame.GetLocation(), LastFrame.GetLocation()) > 10000)
	{
		ResetMotion(); LastFrame = Frame; bHasFrame = true; return;
	}
	MountedTime += Dt;
	const FVector Velocity = ((Frame.GetLocation() - LastFrame.GetLocation()) / Dt).GetClampedToMaxSize(350);
	const FVector Acceleration = Frame.InverseTransformVectorNoScale((Velocity - LastVelocity) / Dt).GetClampedToMaxSize(2500);
	FQuat Delta = Frame.GetRotation() * LastFrame.GetRotation().Inverse();
	if (Delta.W < 0) Delta = Delta * -1.0;
	const FVector Angular = Frame.InverseTransformVectorNoScale(Delta.ToRotationVector() / Dt).GetClampedToMaxSize(6);
	const FVector LocalVelocity = Frame.InverseTransformVectorNoScale(Velocity);
	const float Fade = FMath::SmoothStep(0.0f, 0.25f, MountedTime);
	const FVector Load(Acceleration.Y, -Acceleration.X, 0);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt * 120), 1, 32);
	const double H = Dt / Steps;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		Pelvis.Step((-Angular * 0.045 + Load * 0.000045) * Fade, 6.0, 0.78, H, FMath::DegreesToRadians(5.5));
		Chest.Step(Pelvis.Position * 0.7 - Angular * (0.065 * Fade) + Load * (0.000065 * Fade), 3.8, 0.73, H, FMath::DegreesToRadians(8.0));
		Head.Step(Chest.Position * 0.65 - Angular * (0.045 * Fade), 2.7, 0.82, H, FMath::DegreesToRadians(7.0));
		Displacement.Step((-LocalVelocity * 0.025 - Acceleration * 0.0005) * Fade, 5.5, 0.8, H, 3.5);
	}
	LastFrame = Frame; LastVelocity = Velocity;
}

void FTerAnimNode_MuleRider::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	if (!bMounted || Bones.Num() != TerMuleRider::Count) { ResetMotion(); return; }
	for (const FCompactPoseBoneIndex Bone : Bones) if (Bone == INDEX_NONE) { ResetMotion(); return; }
	Advance(FrameWorld, DeltaSeconds);
	using namespace TerMuleRider;
	const auto CS = [this, &Output](FCompactPoseBoneIndex Bone)
	{
		FTransform Result = Output.Pose[Bone];
		for (Bone = Parents[Bone.GetInt()]; Bone != INDEX_NONE; Bone = Parents[Bone.GetInt()]) Result *= Output.Pose[Bone];
		return Result;
	};
	const auto SetCS = [this, &Output, &CS](FCompactPoseBoneIndex Bone, const FTransform& Transform)
	{
		const FCompactPoseBoneIndex Parent = Parents[Bone.GetInt()];
		Output.Pose[Bone] = Parent == INDEX_NONE ? Transform : Transform.GetRelativeTransform(CS(Parent));
	};
	// The authored contacts are in the moving platform frame, not frozen in the world.
	const FTransform LeftFoot = CS(Bones[FL]), RightFoot = CS(Bones[FR]), LeftHand = CS(Bones[HL]), RightHand = CS(Bones[HR]);
	const FVector KneeL = CS(Bones[KL]).GetLocation(), KneeR = CS(Bones[KR]).GetLocation();
	const FVector ElbowL = CS(Bones[LL]).GetLocation(), ElbowR = CS(Bones[LR]).GetLocation();
	const auto Rotate = [&CS, &SetCS, this](E Bone, const FVector& Rotation, const FVector& Translation = FVector::ZeroVector)
	{
		FTransform T = CS(Bones[Bone]);
		T.SetRotation((FQuat::MakeFromRotationVector(Rotation) * T.GetRotation()).GetNormalized());
		T.AddToTranslation(Translation);
		SetCS(Bones[Bone], T);
	};
	Rotate(Hip, Pelvis.Position, Displacement.Position);
	for (int32 Index = S1; Index <= S5; ++Index) Rotate(static_cast<E>(Index), Chest.Position * 0.2);
	Rotate(Neck, Head.Position * 0.45); Rotate(Skull, Head.Position * 0.55);
	const auto Contact = [&CS, &SetCS, this](E Upper, E Lower, E End, const FVector& Pole, const FTransform& Target)
	{
		FTransform A = CS(Bones[Upper]), B = CS(Bones[Lower]), C = CS(Bones[End]);
		AnimationCore::SolveTwoBoneIK(A, B, C, Pole, Target.GetLocation(), false, 1.0, 1.0);
		C.SetRotation(Target.GetRotation());
		SetCS(Bones[Upper], A); SetCS(Bones[Lower], B); SetCS(Bones[End], C);
	};
	Contact(TL, KL, FL, KneeL, LeftFoot); Contact(TR, KR, FR, KneeR, RightFoot);
	Contact(UL, LL, HL, ElbowL, LeftHand);
	const float RightGrip = FMath::Clamp(Output.Curve.Get(RightGripCurve), 0.0f, 1.0f);
	if (RightGrip > UE_KINDA_SMALL_NUMBER)
	{
		FTransform Target; Target.Blend(CS(Bones[HR]), RightHand, RightGrip);
		Contact(UR, LR, HR, ElbowR, Target);
	}
}

void FTerAnimNode_MuleRider::GatherDebugData(FNodeDebugData& DebugData)
{
	DebugData.AddDebugItem(FString::Printf(TEXT("%s (Mounted: %d)"), *DebugData.GetNodeName(this), bMounted));
	Source.GatherDebugData(DebugData);
}
