#include "Character/BodyPart/TerWingAnimInstance.h"
#include "Character/BodyPart/TerWingActor.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "FABRIK.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerTags.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerWing, Log, All);

namespace TerWing
{
	const TCHAR* Suffix[2] = {TEXT("_l"), TEXT("_r")};
	const TCHAR* ClipName[] = {TEXT("Open"), TEXT("Close"), TEXT("Transform"), TEXT("Return"), TEXT("Dash")};
	constexpr float TeleportDistance = 200.f;  // cm per update -> reset the sway
	constexpr double MaxUpdateGap = 0.2;       // s without an update -> reset
	constexpr float SubStep = 1.f / 120.f;
	constexpr float SampleRate = 60.f;
	constexpr float AffectsCm = 0.05f;
	constexpr float AffectsDeg = 0.1f;

	FName Bone(const TCHAR* Base, const int32 Side)
	{
		return FName(*FString::Printf(TEXT("%s%s"), Base, Suffix[Side]));
	}

	FTransform Blend(const FTransform& A, const FTransform& B, const float W)
	{
		if (W <= 0.f)
		{
			return A;
		}
		if (W >= 1.f)
		{
			return B;
		}
		return FTransform(FQuat::Slerp(A.GetRotation(), B.GetRotation(), W).GetNormalized(),
			FMath::Lerp(A.GetTranslation(), B.GetTranslation(), W), FMath::Lerp(A.GetScale3D(), B.GetScale3D(), W));
	}
}

// ---------------------------------------------------------------- proxy (worker thread)

void FTerWingAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, const float DeltaSeconds)
{
	// PreUpdate runs BEFORE NativeUpdateAnimation: copying here would show last frame's pose. The instance pushes its
	// result with PushToProxy() at the end of NativeUpdateAnimation (still on the game thread, before the worker).
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
}

bool FTerWingAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	const FBoneContainer& Container = Output.Pose.GetBoneContainer();
	auto Compact = [&Container](const int32 MeshIndex)
	{
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Container.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};

	// 1) the clip pose: the ABP AnimGraph, or the per-wing Open/Close + body clip composed on the game thread
	if (bUseAnimGraph)
	{
		EvaluateAnimationNode(Output);
	}
	else
	{
		Output.ResetToRefPose();
		for (int32 MeshIndex = 0; MeshIndex < Locals.Num(); ++MeshIndex)
		{
			const FCompactPoseBoneIndex Index = Compact(MeshIndex);
			if (Index.IsValid())
			{
				Output.Pose[Index] = Locals[MeshIndex];
			}
		}
	}
	if (!bEnableIK)
	{
		return true;
	}

	// 2) sway: FABRIK on upper/mid/lower, the chain end (blade head) moved by the offset (zero offset = clip pose untouched)
	FCSPose<FCompactPose> CS;
	CS.InitPose(Output.Pose);
	bool bChanged = false;
	for (int32 S = 0; S < 2; ++S)
	{
		const FSideBones& B = Bones[S];
		if (!B.IsValid() || Offset[S].SizeSquared() < 1e-4)
		{
			continue;
		}
		const FCompactPoseBoneIndex Index[4] = {Compact(B.Upper), Compact(B.Mid), Compact(B.Lower), Compact(B.Blade)};
		if (!Index[0].IsValid() || !Index[1].IsValid() || !Index[2].IsValid() || !Index[3].IsValid())
		{
			continue;
		}
		FTransform Old[4];
		TArray<FFABRIKChainLink> Chain;
		double Reach = 0.0;
		for (int32 I = 0; I < 4; ++I)
		{
			Old[I] = CS.GetComponentSpaceTransform(Index[I]);
			const double Length = I == 0 ? 0.0 : FVector::Dist(Old[I].GetLocation(), Old[I - 1].GetLocation());
			Reach += Length;
			Chain.Add(FFABRIKChainLink(Old[I].GetLocation(), Length, Index[I], I));
		}
		const FVector Target = Old[3].GetLocation() + Offset[S];
		if (!AnimationCore::SolveFabrik(Chain, Target, Reach, 0.01, FabrikIterations))
		{
			continue;
		}
		TArray<FBoneTransform> Out;
		FQuat Delta = FQuat::Identity;
		for (int32 I = 0; I < 4; ++I)
		{
			if (I < 3)
			{
				const FVector OldDir = (Old[I + 1].GetLocation() - Old[I].GetLocation()).GetSafeNormal();
				const FVector NewDir = (Chain[I + 1].Position - Chain[I].Position).GetSafeNormal();
				Delta = FQuat::FindBetweenNormals(OldDir, NewDir);
			}
			FTransform New = Old[I];
			New.SetRotation((Delta * Old[I].GetRotation()).GetNormalized());  // the blade keeps its offset to the lower bone
			New.SetTranslation(Chain[I].Position);
			Out.Add(FBoneTransform(Index[I], New));
		}
		CS.SafeSetCSBoneTransforms(Out);
		bChanged = true;
	}
	if (bChanged)
	{
		FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
	}
	return true;
}

// ---------------------------------------------------------------- anim instance (game thread)

FAnimInstanceProxy* UTerWingAnimInstance::CreateAnimInstanceProxy()
{
	return new FTerWingAnimInstanceProxy(this);
}

void UTerWingAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}

AActor* UTerWingAnimInstance::GetWingCharacter() const
{
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	AActor* Owner = Comp ? Comp->GetOwner() : nullptr;
	return Cast<ATerWingActor>(Owner) ? Owner->GetOwner() : Owner;
}

ATerWingActor* UTerWingAnimInstance::GetWingActor() const
{
	return Cast<ATerWingActor>(GetOwningActor());
}

void UTerWingAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	bSetup = false;
	Setup();
}

ETerWingClip UTerWingAnimInstance::ClipFor(const ETerWingBodyState State)
{
	switch (State)
	{
	case ETerWingBodyState::Transform: return ETerWingClip::Transform;
	case ETerWingBodyState::Return: return ETerWingClip::Return;
	case ETerWingBodyState::Dash: return ETerWingClip::Dash;
	default: return ETerWingClip::Count;
	}
}

const FTerWingClipTable* UTerWingAnimInstance::Table(const ETerWingClip Clip) const
{
	const int32 I = static_cast<int32>(Clip);
	return I >= 0 && I < static_cast<int32>(ETerWingClip::Count) && Tables[I].IsValid() ? &Tables[I] : nullptr;
}

void UTerWingAnimInstance::BuildTable(const UAnimSequence* Anim, FTerWingClipTable& Out) const
{
	Out = FTerWingClipTable();
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const USkeletalMesh* Mesh = Comp ? Comp->GetSkeletalMeshAsset() : nullptr;
	const USkeleton* Skeleton = Anim ? Anim->GetSkeleton() : nullptr;
	if (!Anim || !Mesh || !Skeleton)
	{
		return;
	}
	const FReferenceSkeleton& MeshRef = Mesh->GetRefSkeleton();
	TArray<int32> SkeletonIndex;
	for (int32 B = 0; B < BoneCount; ++B)
	{
		SkeletonIndex.Add(Skeleton->GetReferenceSkeleton().FindBoneIndex(MeshRef.GetBoneName(B)));
	}
	Out.Length = Anim->GetPlayLength();
	Out.Samples = FMath::Max(2, FMath::RoundToInt(Out.Length * TerWing::SampleRate) + 1);
	Out.Step = Out.Length / (Out.Samples - 1);
	Out.Locals.SetNum(Out.Samples * BoneCount);
	Out.Affects.Init(false, BoneCount);
	for (int32 I = 0; I < Out.Samples; ++I)
	{
		const FAnimExtractContext Context(static_cast<double>(Out.Step * I));
		for (int32 B = 0; B < BoneCount; ++B)
		{
			FTransform Local = RefLocals[B];
			if (SkeletonIndex[B] != INDEX_NONE)
			{
				Anim->GetBoneTransform(Local, FSkeletonPoseBoneIndex(SkeletonIndex[B]), Context, false);
				Local.NormalizeRotation();
			}
			Out.Locals[I * BoneCount + B] = Local;
			const bool bMoved = FVector::Dist(Local.GetTranslation(), RefLocals[B].GetTranslation()) > TerWing::AffectsCm ||
				FMath::RadiansToDegrees(static_cast<float>(Local.GetRotation().AngularDistance(RefLocals[B].GetRotation()))) > TerWing::AffectsDeg;
			Out.Affects[B] = Out.Affects[B] || bMoved;
		}
	}
}

void UTerWingAnimInstance::SampleLocal(const FTerWingClipTable& T, const float Time, const int32 Bone, FTransform& Out) const
{
	const float F = FMath::Clamp(Time / FMath::Max(T.Step, KINDA_SMALL_NUMBER), 0.f, static_cast<float>(T.Samples - 1));
	const int32 I0 = FMath::Min(FMath::FloorToInt(F), T.Samples - 2);
	const float A = F - I0;
	Out = TerWing::Blend(T.Locals[I0 * BoneCount + Bone], T.Locals[(I0 + 1) * BoneCount + Bone], A);
}

float UTerWingAnimInstance::SampleOpenness(const FTerWingClipTable& T, const int32 S, const float Time) const
{
	const TArray<float>& O = T.BladeOpenness[S];
	if (O.Num() < 2)
	{
		return 0.f;
	}
	const float F = FMath::Clamp(Time / FMath::Max(T.Step, KINDA_SMALL_NUMBER), 0.f, static_cast<float>(O.Num() - 1));
	const int32 I0 = FMath::Min(FMath::FloorToInt(F), O.Num() - 2);
	return FMath::Lerp(O[I0], O[I0 + 1], F - I0);
}

float UTerWingAnimInstance::TimeForOpenness(const FTerWingClipTable& T, const int32 S, const float Openness) const
{
	// first crossing of this openness along the table; else the closest sample
	const TArray<float>& O = T.BladeOpenness[S];
	int32 Best = 0;
	float BestErr = TNumericLimits<float>::Max();
	for (int32 I = 0; I < O.Num(); ++I)
	{
		if (I + 1 < O.Num())
		{
			const float A = O[I];
			const float B = O[I + 1];
			if ((Openness - A) * (Openness - B) <= 0.f && !FMath::IsNearlyEqual(A, B))
			{
				return T.Step * (I + (Openness - A) / (B - A));
			}
		}
		const float Err = FMath::Abs(O[I] - Openness);
		if (Err < BestErr)
		{
			BestErr = Err;
			Best = I;
		}
	}
	return T.Step * Best;
}

void UTerWingAnimInstance::Setup()
{
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const USkeletalMesh* Mesh = Comp ? Comp->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh)
	{
		return;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	bSetup = true;
	BoneCount = Ref.GetNum();
	RefLocals = Ref.GetRefBonePose();
	ComposedLocals = RefLocals;
	BoneSide.Init(-1, BoneCount);
	for (int32 B = 0; B < BoneCount; ++B)
	{
		const FString Name = Ref.GetBoneName(B).ToString();
		BoneSide[B] = Name.EndsWith(TerWing::Suffix[0]) ? 0 : Name.EndsWith(TerWing::Suffix[1]) ? 1 : -1;
	}
	// chain per layout: 0 = Wing_Block (upper-mid-lower-blade), 1 = Wing_Mech (humerus-forearm-hand-tip, 2026-11-20)
	const TCHAR* Chains[2][4] = {
		{TEXT("wing_upper"), TEXT("wing_mid"), TEXT("wing_lower"), TEXT("wing_blade")},
		{TEXT("wing_humerus"), TEXT("wing_forearm"), TEXT("wing_hand"), TEXT("wing_tip")}};
	for (int32 S = 0; S < 2; ++S)
	{
		FTerWingAnimInstanceProxy::FSideBones& B = SideBones[S];
		int32 Layout = INDEX_NONE;
		for (int32 L = 0; L < 2 && Layout == INDEX_NONE; ++L)
		{
			B.Upper = Ref.FindBoneIndex(TerWing::Bone(Chains[L][0], S));
			B.Mid = Ref.FindBoneIndex(TerWing::Bone(Chains[L][1], S));
			B.Lower = Ref.FindBoneIndex(TerWing::Bone(Chains[L][2], S));
			B.Blade = Ref.FindBoneIndex(TerWing::Bone(Chains[L][3], S));
			Layout = B.IsValid() ? L : INDEX_NONE;
		}
		BladeBone[S] = B.Blade;
		// the mech tip never turns locally (its parent hand does): openness reads the forearm, which folds 155 deg
		OpennessBone[S] = Layout == 1 ? B.Mid : B.Blade;
		if (Layout == INDEX_NONE)
		{
			UE_LOG(LogTerWing, Warning, TEXT("%s: wing bones%s missing on %s"), *GetNameSafe(GetClass()), TerWing::Suffix[S], *Mesh->GetName());
		}
		else
		{
			UE_LOG(LogTerWing, Log, TEXT("%s: wing%s chain %s-%s-%s-%s (openness %s)"), *GetNameSafe(GetClass()), TerWing::Suffix[S],
				Chains[Layout][0], Chains[Layout][1], Chains[Layout][2], Chains[Layout][3], Layout == 1 ? Chains[Layout][1] : Chains[Layout][3]);
		}
		Side[S] = FSideState();
	}

	const TSoftObjectPtr<UAnimSequence>* Sources[] = {&OpenAnim, &CloseAnim, &TransformAnim, &ReturnAnim, &DashAnim};
	ClipAffectedBones.Reset();
	FString Summary;
	for (int32 C = 0; C < static_cast<int32>(ETerWingClip::Count); ++C)
	{
		BuildTable(Sources[C]->LoadSynchronous(), Tables[C]);
		int32 Count = 0;
		for (const bool bA : Tables[C].Affects)
		{
			Count += bA ? 1 : 0;
		}
		ClipAffectedBones.Add(Tables[C].IsValid() ? Count : -1);
		Summary += FString::Printf(TEXT(" %s %.3fs/%d bones"), TerWing::ClipName[C], Tables[C].Length, Tables[C].IsValid() ? Count : -1);
		FString Names;
		for (int32 B = 0; B < Tables[C].Affects.Num(); ++B)
		{
			if (Tables[C].Affects[B])
			{
				Names += Ref.GetBoneName(B).ToString() + TEXT(" ");
			}
		}
		UE_LOG(LogTerWing, Log, TEXT("%s clip %s moves: %s"), *GetNameSafe(GetClass()), TerWing::ClipName[C], *Names);
		if (!Tables[C].IsValid())
		{
			UE_LOG(LogTerWing, Warning, TEXT("%s: clip %s missing (%s)"), *GetNameSafe(GetClass()), TerWing::ClipName[C], *Sources[C]->ToString());
		}
	}

	// openness per side: 0 = folded (Close end), 1 = open (Open end), by blade angle along the arc between them
	BladeArcErrorDeg = 0.f;
	FTerWingClipTable& Open = Tables[static_cast<int32>(ETerWingClip::Open)];
	FTerWingClipTable& Close = Tables[static_cast<int32>(ETerWingClip::Close)];
	for (int32 S = 0; S < 2; ++S)
	{
		if (!Open.IsValid() || !Close.IsValid() || OpennessBone[S] == INDEX_NONE)
		{
			continue;
		}
		const int32 Bb = OpennessBone[S];
		const FQuat Folded = Close.Locals[(Close.Samples - 1) * BoneCount + Bb].GetRotation();
		const FQuat Opened = Open.Locals[(Open.Samples - 1) * BoneCount + Bb].GetRotation();
		const float Total = FMath::Max(static_cast<float>(Folded.AngularDistance(Opened)), KINDA_SMALL_NUMBER);
		for (FTerWingClipTable* T : {&Open, &Close})
		{
			T->BladeOpenness[S].Reset();
			for (int32 I = 0; I < T->Samples; ++I)
			{
				const FQuat Q = T->Locals[I * BoneCount + Bb].GetRotation();
				const float O = FMath::Clamp(static_cast<float>(Folded.AngularDistance(Q)) / Total, 0.f, 1.f);
				T->BladeOpenness[S].Add(O);
				BladeArcErrorDeg = FMath::Max(BladeArcErrorDeg,
					FMath::RadiansToDegrees(static_cast<float>(FQuat::Slerp(Folded, Opened, O).AngularDistance(Q))));
			}
		}
		// start closed: the end of Close
		Side[S].bOpening = false;
		Side[S].TableTime = Close.Length;
		Side[S].Openness = 0.f;
	}
	BodyState = ETerWingBodyState::Idle;
	Current = FClipRef();
	Previous = FClipRef();
	BodyWeight = 0.f;
	BodyFade = 1.f;
	ComposeLocals();
	UE_LOG(LogTerWing, Log, TEXT("%s on %s: %d bones, clips%s, blade arc error %.2f deg"), *GetNameSafe(GetClass()), *Mesh->GetName(),
		BoneCount, *Summary, BladeArcErrorDeg);
	OnSetupExtra();
}

void UTerWingAnimInstance::UpdateWingPose(const float DeltaSeconds)
{
	UpdateBody(DeltaSeconds, bCharging, bDashing);
	for (int32 S = 0; S < 2; ++S)
	{
		UpdateOpenClose(S, DeltaSeconds);
	}
	ComposeLocals();
}

void UTerWingAnimInstance::UpdateOpenClose(const int32 S, const float DeltaSeconds)
{
	FSideState& State = Side[S];
	const FTerWingClipTable* Open = Table(ETerWingClip::Open);
	const FTerWingClipTable* Close = Table(ETerWingClip::Close);
	if (!Open || !Close || Open->BladeOpenness[S].Num() < 2)
	{
		return;
	}
	if (State.bDrawn != State.bOpening)
	{
		// switch clips at the same openness: no pop when a draw/stow flips mid-way
		State.bOpening = State.bDrawn;
		State.TableTime = TimeForOpenness(State.bOpening ? *Open : *Close, S, State.Openness);
	}
	const FTerWingClipTable& T = State.bOpening ? *Open : *Close;
	State.TableTime = FMath::Min(State.TableTime + DeltaSeconds * PlayRate, T.Length);
	State.Openness = SampleOpenness(T, S, State.TableTime);
}

void UTerWingAnimInstance::EnterBody(const ETerWingBodyState State, const float StartTime, bool bFadeFromCurrent)
{
	bFadeFromCurrent = bFadeFromCurrent && Current.Clip != ETerWingClip::Count && BodyWeight > 0.f;
	if (bFadeFromCurrent)
	{
		Previous = Current;  // frozen at its time during the fade
		BodyFade = 0.f;
	}
	else
	{
		Previous = FClipRef();
		BodyFade = 1.f;
	}
	Current.Clip = ClipFor(State);
	Current.Time = StartTime;
	BodyState = State;
}

void UTerWingAnimInstance::UpdateBody(const float DeltaSeconds, const bool bChargeTag, const bool bDashTag)
{
	const FTerWingClipTable* TransformT = Table(ETerWingClip::Transform);
	const FTerWingClipTable* ReturnT = Table(ETerWingClip::Return);
	const FTerWingClipTable* DashT = Table(ETerWingClip::Dash);
	const bool bDashRise = bDashTag && !bPrevDash;
	bPrevCharge = bChargeTag;
	bPrevDash = bDashTag;

	// transitions (one rule set; Transform is level-triggered)
	if (bChargeTag && TransformT && BodyState != ETerWingBodyState::Transform)
	{
		float Start = FMath::Clamp(GetTransformStartTime(), 0.f, TransformT->Length);
		if (BodyState == ETerWingBodyState::Return && ReturnT && !bBodyClipsFromStart)
		{
			Start = TransformT->Length * (1.f - FMath::Clamp(Current.Time / FMath::Max(ReturnT->Length, KINDA_SMALL_NUMBER), 0.f, 1.f));
		}
		EnterBody(ETerWingBodyState::Transform, Start, true);
	}
	else if (!bChargeTag && BodyState == ETerWingBodyState::Transform)
	{
		if (ReturnT && TransformT)
		{
			const float Done = FMath::Clamp(Current.Time / FMath::Max(TransformT->Length, KINDA_SMALL_NUMBER), 0.f, 1.f);
			EnterBody(ETerWingBodyState::Return, bBodyClipsFromStart ? 0.f : ReturnT->Length * (1.f - Done), true);
		}
		else
		{
			BodyState = ETerWingBodyState::Idle;
		}
	}
	else if (bDashRise && DashT && BodyState == ETerWingBodyState::Idle)
	{
		EnterBody(ETerWingBodyState::Dash, 0.f, true);
	}

	AdvanceBody(DeltaSeconds);
}

void UTerWingAnimInstance::AdvanceBody(const float DeltaSeconds)
{
	// advance the current clip (Idle keeps the last clip frozen while it fades out)
	const FTerWingClipTable* CurT = Table(Current.Clip);
	if (BodyState != ETerWingBodyState::Idle && CurT)
	{
		Current.Time = FMath::Min(Current.Time + DeltaSeconds * GetBodyPlayRate(Current.Clip), CurT->Length);
		if (Current.Time >= CurT->Length && BodyState != ETerWingBodyState::Transform)  // Transform holds its last frame
		{
			if (BodyState == ETerWingBodyState::Return)
			{
				// Return ends open (== Open end): hand both wings over open; the drawn one stays, the other plays Close
				if (const FTerWingClipTable* Open = Table(ETerWingClip::Open))
				{
					for (int32 S = 0; S < 2; ++S)
					{
						Side[S].Openness = 1.f;
						Side[S].bOpening = true;
						Side[S].TableTime = Open->Length;
					}
				}
			}
			const ETerWingBodyState Finished = BodyState;
			BodyState = ETerWingBodyState::Idle;
			OnBodyClipFinished(Finished);
		}
	}
	// Current.Clip is the playing clip, or the last one while Idle fades it out
	const float Fade = GetBodyFadeTime(Current.Clip);
	const float Rate = Fade > 0.f ? DeltaSeconds / Fade : 1.f;
	if (Previous.Clip != ETerWingClip::Count)
	{
		BodyFade = FMath::Min(1.f, BodyFade + Rate);
		if (BodyFade >= 1.f)
		{
			Previous = FClipRef();
		}
	}
	BodyWeight = FMath::Clamp(BodyWeight + (BodyState != ETerWingBodyState::Idle ? Rate : -Rate), 0.f, 1.f);
	if (BodyState == ETerWingBodyState::Idle && BodyWeight <= 0.f)
	{
		Current = FClipRef();
		Previous = FClipRef();
		BodyFade = 1.f;
	}
	BodyTime = Current.Time;
}

void UTerWingAnimInstance::ComposeLocals()
{
	if (ComposedLocals.Num() != BoneCount)
	{
		ComposedLocals = RefLocals;
	}
	const FTerWingClipTable* Open = Table(ETerWingClip::Open);
	const FTerWingClipTable* Close = Table(ETerWingClip::Close);
	const FTerWingClipTable* CurT = Table(Current.Clip);
	const FTerWingClipTable* PrevT = Table(Previous.Clip);
	for (int32 B = 0; B < BoneCount; ++B)
	{
		// layer 1: per wing Open/Close (absolute clip pose of that wing's bones)
		FTransform L1 = RefLocals[B];
		const int32 S = BoneSide[B];
		if (S >= 0 && Open && Close)
		{
			const FTerWingClipTable& T = Side[S].bOpening ? *Open : *Close;
			SampleLocal(T, Side[S].TableTime, B, L1);
		}
		// layer 2: body clip overrides the bones it moves
		FTransform Final = L1;
		if (BodyWeight > 0.f && (CurT || PrevT))
		{
			FTransform Cur = L1;
			if (CurT && CurT->Affects[B])
			{
				SampleLocal(*CurT, Current.Time, B, Cur);
			}
			FTransform Body = Cur;
			if (PrevT && BodyFade < 1.f)
			{
				FTransform Prev = L1;
				if (PrevT->Affects[B])
				{
					SampleLocal(*PrevT, Previous.Time, B, Prev);
				}
				Body = TerWing::Blend(Prev, Cur, BodyFade);
			}
			Final = TerWing::Blend(L1, Body, BodyWeight);
		}
		ComposedLocals[B] = Final;
	}
}

void UTerWingAnimInstance::UpdateSway(const int32 S, const float DeltaSeconds, const FTransform& ComponentToWorld)
{
	FSideState& State = Side[S];
	// the chain end's rest point in the world: its acceleration is what the wing tip feels (move, turn, bob)
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const FVector RestCS = Comp && BladeBone[S] != INDEX_NONE
		? FAnimationRuntime::GetComponentSpaceTransformRefPose(Comp->GetSkeletalMeshAsset()->GetRefSkeleton(), BladeBone[S]).GetLocation()
		: FVector::ZeroVector;
	const FVector Point = ComponentToWorld.TransformPosition(RestCS);
	FVector Accel = FVector::ZeroVector;
	if (State.History > 0 && FVector::Dist(Point, State.PrevPoint) > TerWing::TeleportDistance)
	{
		State.History = 0;
		State.Offset = State.Spring = State.Velocity = FVector::ZeroVector;
		++ResetCount;
	}
	if (State.History > 0)
	{
		const FVector Velocity = (Point - State.PrevPoint) / DeltaSeconds;
		if (State.History > 1)
		{
			Accel = ((Velocity - State.PrevVelocity) / DeltaSeconds).GetClampedToMaxSize(MaxAcceleration);
		}
		State.PrevVelocity = Velocity;
	}
	State.PrevPoint = Point;
	State.History = FMath::Min(State.History + 1, 2);

	(S == 0 ? AccelL : AccelR) = Accel.Size();
	FVector A = ComponentToWorld.InverseTransformVectorNoScale(Accel) * InertiaScale;
	A.Z *= VerticalScale;
	const float W = 2.f * PI * SwayFrequency;
	float Remaining = DeltaSeconds;
	while (Remaining > KINDA_SMALL_NUMBER)
	{
		const float H = FMath::Min(Remaining, TerWing::SubStep);
		Remaining -= H;
		// underdamped spring on the target offset, driven by the opposite of the body's acceleration (inertia)
		const FVector Force = -W * W * State.Spring - 2.f * SwayDampingRatio * W * State.Velocity - A;
		State.Velocity += Force * H;
		State.Spring += State.Velocity * H;
		const float Hard = 2.f * MaxOffset;
		if (State.Spring.SizeSquared() > FMath::Square(Hard))
		{
			const FVector N = State.Spring.GetSafeNormal();
			State.Spring = N * Hard;
			State.Velocity -= N * FMath::Max(0.f, FVector::DotProduct(State.Velocity, N));
		}
	}
	// soft saturation: small swings pass almost unchanged, large ones ease into MaxOffset instead of hitting a wall
	const float Size = State.Spring.Size();
	State.Offset = Size > KINDA_SMALL_NUMBER && MaxOffset > 0.f
		? State.Spring * (MaxOffset * (1.f - 2.f / (FMath::Exp(2.f * Size / MaxOffset) + 1.f)) / Size) : FVector::ZeroVector;
}

void UTerWingAnimInstance::ReadControlState()
{
	AActor* Owner = GetWingCharacter();
	const UTerWeaponPresentationComponent* Weapons = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
	const UAbilitySystemComponent* ASC = Owner ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Owner) : nullptr;
	bCharging = ASC && ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Charge);
	const ACharacter* Player = Cast<ACharacter>(Owner);
	const UTerCharacterMovementComponent* Movement = Player
		? Cast<UTerCharacterMovementComponent>(Player->GetCharacterMovement()) : nullptr;
	bDashWingEnabled = !Movement || Movement->GetEffectiveDashSpeed() >= MinDashSpeed;
	bDashing = bDashWingEnabled && ASC && ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Dash);

	const FName Sockets[2] = {StowedSocket_L, StowedSocket_R};
	for (int32 S = 0; S < 2; ++S)
	{
		Side[S].bDrawn = Weapons && Weapons->IsStowedTargetDrawn(Sockets[S]);
	}
}

void UTerWingAnimInstance::NativeUpdateAnimation(const float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (!bSetup)
	{
		Setup();
	}
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	if (!bSetup || !Comp || DeltaSeconds <= 0.f)
	{
		return;
	}
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (LastUpdateTime >= 0.0 && Now - LastUpdateTime > TerWing::MaxUpdateGap)
	{
		for (FSideState& State : Side)
		{
			State.History = 0;
			State.Offset = State.Spring = State.Velocity = FVector::ZeroVector;
		}
		++ResetCount;
	}
	LastUpdateTime = Now;

	ReadControlState();
	UpdateWingPose(DeltaSeconds);
	const FTransform ComponentToWorld = Comp->GetComponentTransform();
	for (int32 S = 0; S < 2; ++S)
	{
		if (SideBones[S].IsValid() && bEnableSway)
		{
			UpdateSway(S, DeltaSeconds, ComponentToWorld);
		}
	}
	FTerWingAnimInstanceProxy& Proxy = GetProxyOnGameThread<FTerWingAnimInstanceProxy>();
	Proxy.bEnableIK = bEnableIK;
	Proxy.bUseAnimGraph = UsesAnimGraph();
	Proxy.Locals = ComposedLocals;
	for (int32 S = 0; S < 2; ++S)
	{
		Proxy.Bones[S] = SideBones[S];
		Proxy.Offset[S] = bEnableSway ? Side[S].Offset : FVector::ZeroVector;
	}
	OpennessL = Side[0].Openness;
	OpennessR = Side[1].Openness;
	SwayOffsetL = Side[0].Offset;
	SwayOffsetR = Side[1].Offset;
	bDrawnL = Side[0].bDrawn;
	bDrawnR = Side[1].bDrawn;
}

// ---------------------------------------------------------------- mech wing: locomotion poses (2026-11-20)

void UTerWingMechAnimInstance::OnSetupExtra()
{
	const TSoftObjectPtr<UAnimSequence>* Sources[PoseCount] = {&RunPose, &GlidePose, &DashPose, &TurnInPose, &TurnOutPose};
	const TCHAR* Names[PoseCount] = {TEXT("Run"), TEXT("Glide"), TEXT("Dash"), TEXT("TurnIn"), TEXT("TurnOut")};
	PoseAffectedBones.Reset();
	FString Summary;
	for (int32 P = 0; P < PoseCount; ++P)
	{
		BuildTable(Sources[P]->LoadSynchronous(), PoseTables[P]);
		int32 Count = 0;
		for (const bool bA : PoseTables[P].Affects)
		{
			Count += bA ? 1 : 0;
		}
		PoseAffectedBones.Add(PoseTables[P].IsValid() ? Count : -1);
		Summary += FString::Printf(TEXT(" %s %d"), Names[P], PoseTables[P].IsValid() ? Count : -1);
		if (!PoseTables[P].IsValid())
		{
			UE_LOG(LogTerWing, Warning, TEXT("%s: pose %s missing (%s)"), *GetNameSafe(GetClass()), Names[P], *Sources[P]->ToString());
		}
	}
	for (float& W : Weights)
	{
		W = 0.f;
	}
	Weights[PoseGlide] = 1.f;  // the pose a fold starts from before any state was seen
	Openness = 0.f;
	CloseTimer = 0.f;
	bHasYaw = false;
	YawRateDeg = 0.f;
	LateralAmount = 0.f;
	ComposeMech();
	UE_LOG(LogTerWing, Log, TEXT("%s mech poses (bones moved):%s"), *GetNameSafe(GetClass()), *Summary);
}

ETerWingMechState UTerWingMechAnimInstance::ReadState(bool& bOutSprint) const
{
	bOutSprint = false;
	const AActor* Owner = GetWingCharacter();
	const UCharacterMovementComponent* Move = Owner ? Owner->FindComponentByClass<UCharacterMovementComponent>() : nullptr;
	const UTerCharacterMovementComponent* TerMove = Cast<UTerCharacterMovementComponent>(Move);
	if (bDashWingEnabled && (bDashing || (TerMove && TerMove->IsDashing())))
	{
		return ETerWingMechState::Dash;
	}
	if (Move && Move->IsFalling())
	{
		return ETerWingMechState::Air;
	}
	const ETerLocomotionGait Gait = TerMove ? TerMove->GetLocomotionGait() : ETerLocomotionGait::Run;
	if (Move && Move->IsMovingOnGround() && Gait != ETerLocomotionGait::Walk && Move->Velocity.Size2D() > MinRunSpeed)
	{
		bOutSprint = Gait == ETerLocomotionGait::Sprint || (TerMove && TerMove->IsSprintStateActive());
		return bOutSprint ? ETerWingMechState::Sprint : ETerWingMechState::Run;
	}
	return ETerWingMechState::Folded;
}

void UTerWingMechAnimInstance::UpdateTurn(const float DeltaSeconds)
{
	const AActor* Owner = GetWingCharacter();
	if (Owner)
	{
		const float Yaw = Owner->GetActorRotation().Yaw;
		float Rate = 0.f;
		if (bHasYaw && DeltaSeconds > KINDA_SMALL_NUMBER)
		{
			// unwound delta; a one-frame snap (respawn, camera reset) is clamped instead of read as a spin
			Rate = FMath::Clamp(FMath::FindDeltaAngleDegrees(PrevYaw, Yaw) / DeltaSeconds, -1080.f, 1080.f);
		}
		PrevYaw = Yaw;
		bHasYaw = true;
		const float Alpha = TurnSmoothTime > 0.f ? 1.f - FMath::Exp(-DeltaSeconds / TurnSmoothTime) : 1.f;
		YawRateDeg += (Rate - YawRateDeg) * Alpha;
		// sideways movement against a facing that does not follow the movement (strafe, aim, lock-on, fixed-facing dash):
		// straight ahead = 0. With orient-to-movement the facing leads the velocity in a turn, so the sideways part has the
		// opposite sign of the turn; the yaw rate alone reads those turns.
		const FVector Velocity = Owner->GetVelocity();
		const float Speed = Velocity.Size2D();
		const UCharacterMovementComponent* Move = Owner->FindComponentByClass<UCharacterMovementComponent>();
		float Lateral = 0.f;
		if (Speed > MinRunSpeed * 0.5f && (!Move || !Move->bOrientRotationToMovement))
		{
			const float Right = FVector::DotProduct(Velocity, Owner->GetActorRightVector()) / Speed;
			Lateral = FMath::Clamp(Right / FMath::Sin(FMath::DegreesToRadians(LateralFullAngle)), -1.f, 1.f);
		}
		LateralAmount += (Lateral - LateralAmount) * Alpha;
	}
	TurnAmount = bDebugOverrideTurn ? FMath::Clamp(DebugTurn, -1.f, 1.f)
		: FMath::Clamp(YawRateDeg / TurnRateFull + LateralAmount, -1.f, 1.f);
}

void UTerWingMechAnimInstance::UpdateWingPose(const float DeltaSeconds)
{
	bool bSprint = false;
	MechState = bDebugForceState ? DebugState : ReadState(bSprint);  // bSprint: kept for readers, the state carries it

	// state pose weights follow their target; folded keeps the last pose so the wing folds from where it was
	if (MechState != ETerWingMechState::Folded)
	{
		float Target[3] = {0.f, 0.f, 0.f};
		switch (MechState)
		{
		case ETerWingMechState::Run:
			Target[PoseRun] = 1.f;
			break;
		case ETerWingMechState::Sprint:
			Target[PoseRun] = 1.f - SprintDashBlend;
			Target[PoseDash] = SprintDashBlend;
			break;
		case ETerWingMechState::Air:
			Target[PoseGlide] = 1.f;
			break;
		default:
			Target[PoseDash] = 1.f;
			break;
		}
		const float Step = DeltaSeconds / FMath::Max(StateBlendTime, KINDA_SMALL_NUMBER);
		// before the first opening, jump straight to the state pose (nothing visible to blend from)
		const bool bSnap = Openness <= 0.f;
		for (int32 I = 0; I < 3; ++I)
		{
			Weights[I] = bSnap ? Target[I] : FMath::FInterpConstantTo(Weights[I], Target[I], 1.f, Step);
		}
		CloseTimer = CloseDelay;
	}
	else
	{
		CloseTimer = FMath::Max(0.f, CloseTimer - DeltaSeconds);
	}
	const bool bOpen = MechState != ETerWingMechState::Folded || CloseTimer > 0.f;
	const float Time = bOpen ? (MechState == ETerWingMechState::Dash ? DashOpenTime : OpenTime) : CloseTime;
	Openness = FMath::FInterpConstantTo(Openness, bOpen ? 1.f : 0.f, 1.f, DeltaSeconds / FMath::Max(Time, KINDA_SMALL_NUMBER));
	MechOpenness = Openness;
	MechSpread = Openness * Openness * (3.f - 2.f * Openness);
	StateWeights = FVector(Weights[PoseRun], Weights[PoseGlide], Weights[PoseDash]);
	for (int32 S = 0; S < 2; ++S)
	{
		Side[S].Openness = MechSpread;
		Side[S].bOpening = bOpen;
	}
	UpdateTurn(DeltaSeconds);
	ComposeMech();
}

void UTerWingMechAnimInstance::ComposeMech()
{
	if (ComposedLocals.Num() != BoneCount)
	{
		ComposedLocals = RefLocals;
	}
	const FTerWingClipTable* Close = Table(ETerWingClip::Close);
	const FTerWingClipTable* Glide = PoseTable(PoseGlide);
	const float K = FMath::Clamp(FMath::Abs(TurnAmount) * TurnScale, 0.f, 1.f) * MechSpread;
	// t > 0 = turning right: the right wing (side 1) is the inner one
	const int32 Inner = TurnAmount > 0.f ? 1 : 0;
	TurnInWeight = FVector2D(Inner == 0 ? K : 0.f, Inner == 1 ? K : 0.f);
	TurnOutWeight = FVector2D(Inner == 1 ? K : 0.f, Inner == 0 ? K : 0.f);
	for (int32 B = 0; B < BoneCount; ++B)
	{
		const int32 S = BoneSide[B];
		if (S < 0)
		{
			ComposedLocals[B] = RefLocals[B];
			continue;
		}
		FTransform Folded = RefLocals[B];
		if (Close)
		{
			SampleLocal(*Close, Close->Length, B, Folded);
		}
		// state pose: sequential normalized blend in the fixed order Run, Glide, Dash
		FTransform P = Folded;
		float Total = 0.f;
		for (int32 I = 0; I < 3; ++I)
		{
			const FTerWingClipTable* T = PoseTable(I);
			if (!T || Weights[I] <= 0.f)
			{
				continue;
			}
			FTransform X;
			SampleLocal(*T, 0.f, B, X);
			Total += Weights[I];
			P = Total == Weights[I] ? X : TerWing::Blend(P, X, Weights[I] / Total);
		}
		// turn: local rotation delta from Glide to TurnIn (inner wing) / TurnOut (outer wing)
		const FTerWingClipTable* Turn = PoseTable(S == Inner ? PoseTurnIn : PoseTurnOut);
		if (K > 0.f && Turn && Glide && Total > 0.f)
		{
			FTransform G, Tn;
			SampleLocal(*Glide, 0.f, B, G);
			SampleLocal(*Turn, 0.f, B, Tn);
			const FQuat Delta = (G.GetRotation().Inverse() * Tn.GetRotation()).GetNormalized();
			P.SetRotation((P.GetRotation() * FQuat::Slerp(FQuat::Identity, Delta, K)).GetNormalized());
		}
		ComposedLocals[B] = TerWing::Blend(Folded, P, MechSpread);
	}
}
