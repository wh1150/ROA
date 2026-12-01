#include "Character/BodyPart/TerWingMurielAnimInstance.h"

#include "Character/BodyPart/TerWingActor.h"
#include "Character/BodyPart/TerWingFxPointComponent.h"
#include "Character/BodyPart/TerWingMotionData.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerWingMuriel, Log, All);

namespace TerWingMuriel
{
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

	float Smooth(const float X)
	{
		const float C = FMath::Clamp(X, 0.f, 1.f);
		return C * C * (3.f - 2.f * C);
	}

	template <typename T>
	T* Load(const TSoftObjectPtr<T>& Ptr)
	{
		return Ptr.IsNull() ? nullptr : Ptr.LoadSynchronous();
	}

	int32 CountAffected(const FTerWingClipTable& T)
	{
		int32 N = 0;
		for (const bool bA : T.Affects)
		{
			N += bA ? 1 : 0;
		}
		return T.IsValid() ? N : -1;
	}
}

UTerWingMurielAnimInstance::UTerWingMurielAnimInstance()
{
	// no weapon hinge layer (OpenAnim/CloseAnim stay empty): the base layer is fold/unfold/hover/sprint
	// body clips, their rates and fades come from MotionData (NativeInitializeAnimation copies the clips before Setup)
	bEnableSway = false;  // no FABRIK chain on these bones (the parent skips it anyway)
	bBodyClipsFromStart = true;

	// VFX and blade settings come from MotionData
}

const UTerWingMotionData& UTerWingMurielAnimInstance::GetMotionData() const
{
	return MotionData ? *MotionData : *GetDefault<UTerWingMotionData>();
}

const FTerWingBodyClip* UTerWingMurielAnimInstance::BodyClip(const ETerWingClip Clip) const
{
	const UTerWingMotionData& Data = GetMotionData();
	switch (Clip)
	{
	case ETerWingClip::Transform: return &Data.TransformClip;
	case ETerWingClip::Return: return &Data.ReturnClip;
	case ETerWingClip::Dash: return &Data.DashClip;
	default: return nullptr;
	}
}

float UTerWingMurielAnimInstance::GetBodyPlayRate(const ETerWingClip Clip) const
{
	const FTerWingBodyClip* C = BodyClip(Clip);
	return C ? C->PlayRate : 1.f;
}

float UTerWingMurielAnimInstance::GetBodyFadeTime(const ETerWingClip Clip) const
{
	const FTerWingBodyClip* C = BodyClip(Clip);
	return C ? C->FadeTime : GetMotionData().TransformClip.FadeTime;
}

void UTerWingMurielAnimInstance::NativeInitializeAnimation()
{
	// the parent Setup builds the body clip tables from these
	const UTerWingMotionData& Data = GetMotionData();
	TransformAnim = Data.TransformClip.Anim;
	ReturnAnim = Data.ReturnClip.Anim;
	DashAnim = Data.DashClip.Anim;
	Super::NativeInitializeAnimation();
}

void UTerWingMurielAnimInstance::OnSetupExtra()
{
	const UTerWingMotionData& Data = GetMotionData();
	BuildTable(Data.HoverLoop.Anim.LoadSynchronous(), HoverTable);
	BuildTable(Data.FoldLoop.Anim.LoadSynchronous(), FoldTable);
	BuildTable(Data.UnfoldAnim.LoadSynchronous(), UnfoldTable);
	BuildTable(Data.SprintLoop.Anim.LoadSynchronous(), SprintTable);
	HoverAffectedBones = TerWingMuriel::CountAffected(HoverTable);
	if (!HoverTable.IsValid())
	{
		UE_LOG(LogTerWingMuriel, Warning, TEXT("%s: hover clip missing (%s)"), *GetNameSafe(GetClass()), *Data.HoverLoop.Anim.ToString());
	}
	// without the fold clips the wing stays open on the hover (v003 behaviour)
	bFoldable = HoverTable.IsValid() && FoldTable.IsValid() && UnfoldTable.IsValid();
	if (!bFoldable)
	{
		UE_LOG(LogTerWingMuriel, Warning, TEXT("%s: fold/unfold clips missing (%s, %s): staying on the hover"), *GetNameSafe(GetClass()),
			*Data.FoldLoop.Anim.ToString(), *Data.UnfoldAnim.ToString());
	}
	HoverTime = FoldTime = SprintTime = 0.f;
	Openness = bFoldable ? 0.f : 1.f;
	BaseState = bFoldable ? ETerWingBaseState::Folded : ETerWingBaseState::Hover;
	HoldTimeRemaining = 0.f;
	SprintWeight = 0.f;
	VfxState = ETerWingBodyState::Idle;
	ChargePhase = ETerWingChargePhase::None;
	bTrailsActive = false;
	if (CanSpawnVfx())
	{
		LoadedChargeUp = TerWingMuriel::Load(Data.ChargeUpFx);
		LoadedCharging = TerWingMuriel::Load(Data.ChargingFx);
		LoadedCharged = TerWingMuriel::Load(Data.ChargedFx);
		LoadedChargedSmall = TerWingMuriel::Load(Data.ChargedSmallFx);
		LoadedFire = TerWingMuriel::Load(Data.FireFx);
		LoadedFireSmall = TerWingMuriel::Load(Data.FireSmallFx);
		LoadedTravel = TerWingMuriel::Load(Data.TravelFx);
		LoadedTravelSmall = TerWingMuriel::Load(Data.TravelSmallFx);
		LoadedTrail = TerWingMuriel::Load(Data.TrailFx);
	}
	FxPoints.Reset();  // gathered on the first blade effect: the points are built after this instance
	bWarnedNoFxPoints = false;
	ComposeMuriel();
	const UObject* Fxs[] = {LoadedChargeUp, LoadedCharging, LoadedCharged, LoadedChargedSmall, LoadedFire, LoadedFireSmall,
		LoadedTravel, LoadedTravelSmall, LoadedTrail};
	int32 FxCount = 0;
	for (const UObject* F : Fxs)
	{
		FxCount += F ? 1 : 0;
	}
	UE_LOG(LogTerWingMuriel, Log, TEXT("%s (%s): hover %.3fs/%d, fold %.3fs/%d, unfold %.3fs/%d, sprint %.3fs/%d bones, foldable %d, fx loaded %d/9"),
		*GetNameSafe(GetClass()), *GetNameSafe(&Data), HoverTable.Length, HoverAffectedBones, FoldTable.Length, TerWingMuriel::CountAffected(FoldTable),
		UnfoldTable.Length, TerWingMuriel::CountAffected(UnfoldTable), SprintTable.Length, TerWingMuriel::CountAffected(SprintTable),
		bFoldable ? 1 : 0, FxCount);
}

void UTerWingMurielAnimInstance::ReadControlState()
{
	const ATerWingActor* Wing = GetWingActor();
	bCharging = Wing ? Wing->BodyState == ETerWingBodyState::Transform : bDebugCharge;
	bDashing = Wing ? Wing->BodyState == ETerWingBodyState::Dash : bDebugDash;
}

float UTerWingMurielAnimInstance::UnfoldEndTime() const
{
	// t_u: the last LifeLock_Start frame of the Unfold clip (the rest of it blends to the hover)
	return UnfoldTable.IsValid() ? FMath::Max(0.f, UnfoldTable.Length - GetMotionData().UnfoldBlendTime) : 0.f;
}

float UTerWingMurielAnimInstance::GetTransformStartTime() const
{
	// the Unfold clip's first part is the Transform clip frame for frame: start where the base pose is now
	// without the Unfold clip the base stays on the hover: start at the charge clip's point closest to the hover
	const float OpenPoint = UnfoldTable.IsValid() ? UnfoldEndTime() : GetMotionData().TransformOpenFallback;
	return bFoldable ? FMath::Min(Openness * UnfoldTable.Length, OpenPoint) : OpenPoint;
}

void UTerWingMurielAnimInstance::OnBodyClipFinished(const ETerWingBodyState State)
{
	if (State == ETerWingBodyState::Return && bFoldable)
	{
		// the release clip ends on the hover: the base takes over open and holds for CloseDelay before folding
		Openness = 1.f;
		BaseState = ETerWingBaseState::HoldOpen;
		HoldTimeRemaining = GetMotionData().CloseDelay;
	}
	if (ATerWingActor* Wing = GetWingActor())
	{
		Wing->NotifyBodyClipFinished(State);
	}
}

void UTerWingMurielAnimInstance::ReadFireRule()
{
	// a bFireOnOpen rule (strong attack) starting: one burst once open, unless it is the charged swing whose release clip
	// (Return) has its own Fire
	const ATerWingActor* Wing = GetWingActor();
	const bool bFireRule = Wing && Wing->bFireOnOpen;
	if (bFireRule && !bWasFireRule && BodyState != ETerWingBodyState::Return)
	{
		bFirePending = true;
	}
	if (!bFireRule)
	{
		bFirePending = false;
	}
	bWasFireRule = bFireRule;
}

void UTerWingMurielAnimInstance::UpdateBaseState(const float DeltaSeconds, const ETerWingPoseTarget Target,
	const bool bCloseImmediately, const bool bFastOpen)
{
	const UTerWingMotionData& Data = GetMotionData();
	const bool bTargetOpen = Target != ETerWingPoseTarget::Folded;
	const ETerWingBaseState OpenState = Target == ETerWingPoseTarget::Sprint ? ETerWingBaseState::Sprint : ETerWingBaseState::Hover;
	if (!bFoldable)
	{
		// no fold clips: always open on the hover (v003)
		Openness = 1.f;
		BaseState = bTargetOpen ? OpenState : ETerWingBaseState::Hover;
	}
	else
	{
		switch (BaseState)
		{
		case ETerWingBaseState::Folded:
			if (bTargetOpen)
			{
				BaseState = ETerWingBaseState::Opening;
			}
			break;
		case ETerWingBaseState::Opening:
		case ETerWingBaseState::Hover:
		case ETerWingBaseState::Sprint:
			if (!bTargetOpen)
			{
				BaseState = bCloseImmediately ? ETerWingBaseState::Closing : ETerWingBaseState::HoldOpen;
				HoldTimeRemaining = Data.CloseDelay;
			}
			else if (BaseState != ETerWingBaseState::Opening || Openness >= 1.f)
			{
				BaseState = OpenState;
			}
			break;
		case ETerWingBaseState::HoldOpen:
			HoldTimeRemaining = FMath::Max(0.f, HoldTimeRemaining - DeltaSeconds);
			if (bTargetOpen)
			{
				BaseState = Openness >= 1.f ? OpenState : ETerWingBaseState::Opening;
			}
			else if (bCloseImmediately || HoldTimeRemaining <= 0.f)
			{
				BaseState = ETerWingBaseState::Closing;
			}
			break;
		case ETerWingBaseState::Closing:
			if (bTargetOpen)
			{
				BaseState = ETerWingBaseState::Opening;
			}
			else if (Openness <= 0.f)
			{
				BaseState = ETerWingBaseState::Folded;
			}
			break;
		}
		// HoldOpen keeps opening (an interrupted Opening finishes before folding)
		const bool bOpenward = BaseState != ETerWingBaseState::Folded && BaseState != ETerWingBaseState::Closing;
		const float OpenT = Data.OpenTime > 0.f ? Data.OpenTime : UnfoldTable.Length;
		const float Time = bOpenward ? (bFastOpen ? Data.FastOpenTime : OpenT) : Data.CloseTime;
		Openness = FMath::FInterpConstantTo(Openness, bOpenward ? 1.f : 0.f, DeltaSeconds, 1.f / FMath::Max(Time, KINDA_SMALL_NUMBER));
		if (bDebugFreezeOpenness)
		{
			Openness = FMath::Clamp(DebugOpenness, 0.f, 1.f);
		}
	}
	bWantOpen = BaseState != ETerWingBaseState::Folded && BaseState != ETerWingBaseState::Closing;
	if (bTargetOpen)
	{
		const float SprintTarget = Target == ETerWingPoseTarget::Sprint ? 1.f : 0.f;
		// before the wing is open at all, jump to the target pose (nothing visible to blend from)
		SprintWeight = Openness <= 0.f ? SprintTarget
			: FMath::FInterpConstantTo(SprintWeight, SprintTarget, DeltaSeconds, 1.f / FMath::Max(Data.StateBlendTime, KINDA_SMALL_NUMBER));
	}
	MurielOpenness = Openness;
}

void UTerWingMurielAnimInstance::UpdateWingPose(const float DeltaSeconds)
{
	const ATerWingActor* Wing = GetWingActor();
	ReadFireRule();
	PoseTarget = Wing ? Wing->PoseState : (bDebugForceState ? DebugState : ETerWingPoseTarget::Folded);
	UpdateBaseState(DeltaSeconds, PoseTarget, Wing && Wing->bCloseImmediately, Wing && Wing->bFastOpen);

	UpdateControlledBody(DeltaSeconds);
	auto Loop = [DeltaSeconds](const FTerWingClipTable& T, float& Time, const float Rate)
	{
		if (T.IsValid() && T.Length > KINDA_SMALL_NUMBER)
		{
			Time = FMath::Fmod(Time + DeltaSeconds * Rate, T.Length);
		}
	};
	const UTerWingMotionData& Data = GetMotionData();
	Loop(HoverTable, HoverTime, Data.HoverLoop.PlayRate);
	Loop(FoldTable, FoldTime, Data.FoldLoop.PlayRate);
	Loop(SprintTable, SprintTime, Data.SprintLoop.PlayRate);
	ComposeMuriel();
}

void UTerWingMurielAnimInstance::UpdateControlledBody(const float DeltaSeconds)
{
	ATerWingActor* Wing = GetWingActor();
	if (!Wing)
	{
		UpdateBody(DeltaSeconds, bCharging, bDashing);
		return;
	}
	const ETerWingBodyState State = Wing->BodyState;
	if (State != BodyState)
	{
		if (State == ETerWingBodyState::Idle)
		{
			BodyState = State;
		}
		else if (const FTerWingClipTable* T = Table(ClipFor(State)))
		{
			const float Start = State == ETerWingBodyState::Transform ? FMath::Clamp(GetTransformStartTime(), 0.f, T->Length) : 0.f;
			EnterBody(State, Start, true);
		}
		else
		{
			Wing->NotifyBodyClipFinished(State);
			BodyState = ETerWingBodyState::Idle;
		}
	}
	AdvanceBody(DeltaSeconds);
	const FTerWingClipTable* T = Table(ETerWingClip::Transform);
	if (BodyState == ETerWingBodyState::Transform && T && Current.Time >= T->Length - KINDA_SMALL_NUMBER)
	{
		Wing->NotifyChargeAnimationComplete();
	}
}

void UTerWingMurielAnimInstance::ComposeMuriel()
{
	if (ComposedLocals.Num() != BoneCount)
	{
		ComposedLocals = RefLocals;
	}
	const FTerWingClipTable* CurT = Table(Current.Clip);
	const FTerWingClipTable* PrevT = Table(Previous.Clip);
	const bool bHover = HoverTable.IsValid();
	const bool bSprint = SprintTable.IsValid() && SprintWeight > 0.f;
	const float EdgeBlend = GetMotionData().EdgeBlend;
	const float ToFold = TerWingMuriel::Smooth(1.f - Openness / EdgeBlend);
	const float ToOpen = TerWingMuriel::Smooth((Openness - (1.f - EdgeBlend)) / EdgeBlend);
	// a dash (now or fading out) only takes over once the wing is mostly open: from folded it unfolds first
	const bool bDashInvolved = Current.Clip == ETerWingClip::Dash || Previous.Clip == ETerWingClip::Dash;
	const float BodyW = BodyWeight * (bDashInvolved && bFoldable ? TerWingMuriel::Smooth((Openness - 0.5f) / 0.5f) : 1.f);
	for (int32 B = 0; B < BoneCount; ++B)
	{
		// layer 1a: open pose = hover loop, toward the sprint loop
		FTransform Open = RefLocals[B];
		if (bHover)
		{
			SampleLocal(HoverTable, HoverTime, B, Open);
		}
		if (bSprint)
		{
			FTransform S;
			SampleLocal(SprintTable, SprintTime, B, S);
			Open = TerWingMuriel::Blend(Open, S, SprintWeight);
		}
		// layer 1b: fold <-> unfold <-> open by openness
		FTransform L1 = Open;
		if (bFoldable && ToOpen < 1.f)
		{
			FTransform U, F;
			SampleLocal(UnfoldTable, Openness * UnfoldTable.Length, B, U);
			SampleLocal(FoldTable, FoldTime, B, F);
			L1 = TerWingMuriel::Blend(TerWingMuriel::Blend(U, F, ToFold), Open, ToOpen);
		}
		// layer 2: the body clip overrides the bones it moves (as UTerWingAnimInstance::ComposeLocals)
		FTransform Final = L1;
		if (BodyW > 0.f && (CurT || PrevT))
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
				Body = TerWingMuriel::Blend(Prev, Cur, BodyFade);
			}
			Final = TerWingMuriel::Blend(L1, Body, BodyW);
		}
		ComposedLocals[B] = Final;
	}
}

void UTerWingMurielAnimInstance::NativeUpdateAnimation(const float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (bSetup)
	{
		UpdateVfx();
		UpdateWeaponFade(DeltaSeconds);
	}
}

void UTerWingMurielAnimInstance::SetWeaponVisibility(const float Visibility)
{
	const AActor* Owner = GetWingCharacter();
	if (UTerWeaponPresentationComponent* Weapons = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		// the weapons seated on the wing mount anchors use the sheath dissolve (same path as the tail sheath)
		Weapons->SetSheathVisibility(Visibility);
	}
}

void UTerWingMurielAnimInstance::UpdateWeaponFade(const float DeltaSeconds)
{
	// hidden while the wing is open at all (from the start of the opening until fully folded) or a body clip plays
	const bool bHide = GetMotionData().bFadeWeapons && ((bFoldable ? (bWantOpen || Openness > 0.01f) : PoseTarget != ETerWingPoseTarget::Folded)
		|| BodyState != ETerWingBodyState::Idle || BodyWeight > 0.f);
	WeaponVisibility = FMath::FInterpConstantTo(WeaponVisibility, bHide ? 0.f : 1.f, DeltaSeconds, 1.f / FMath::Max(GetMotionData().WeaponFadeTime, KINDA_SMALL_NUMBER));
	if (WeaponVisibility < 1.f || bWeaponFadeApplied)
	{
		SetWeaponVisibility(WeaponVisibility);  // safe every tick; at 1 once more to hand the weapons back
		bWeaponFadeApplied = WeaponVisibility < 1.f;
	}
}

void UTerWingMurielAnimInstance::NativeUninitializeAnimation()
{
	DestroyAllVfx();
	if (bWeaponFadeApplied)
	{
		SetWeaponVisibility(1.f);
		bWeaponFadeApplied = false;
	}
	WeaponVisibility = 1.f;
	Super::NativeUninitializeAnimation();
}

bool UTerWingMurielAnimInstance::CanSpawnVfx() const
{
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const UWorld* World = Comp ? Comp->GetWorld() : nullptr;
	return GetMotionData().bEnableVfx && World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
}

UParticleSystemComponent* UTerWingMurielAnimInstance::SpawnAt(UParticleSystem* Template, const FName Socket)
{
	USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	if (!Template || !Comp)
	{
		return nullptr;
	}
	if (!Socket.IsNone() && !Comp->DoesSocketExist(Socket))
	{
		UE_LOG(LogTerWingMuriel, Warning, TEXT("%s: socket %s missing on %s"), *GetNameSafe(GetClass()), *Socket.ToString(),
			*GetNameSafe(Comp->GetSkeletalMeshAsset()));
		return nullptr;
	}
	// the socket carries the wing scale (Ellie 0.789 x Muriel), so the mesh particles of the blade glow match the blades
	UParticleSystemComponent* P = UGameplayStatics::SpawnEmitterAttached(Template, Comp, Socket, FVector::ZeroVector,
		FRotator::ZeroRotator, FVector(1.f), Socket.IsNone() ? EAttachLocation::KeepRelativeOffset : EAttachLocation::SnapToTargetIncludingScale,
		/*bAutoDestroy*/ true);
	if (P)
	{
		AllComps.Add(P);
		++SpawnedFxTotal;
	}
	return P;
}

void UTerWingMurielAnimInstance::GatherFxPoints()
{
	// the points are construction-script components of the wing actor: they may not exist yet when this instance initializes
	FxPoints.Reset();
	if (const AActor* Wing = GetOwningActor())
	{
		TArray<UTerWingFxPointComponent*> Points;
		Wing->GetComponents(Points);
		for (UTerWingFxPointComponent* Point : Points)
		{
			FxPoints.Add(Point);
		}
	}
	if (FxPoints.IsEmpty() && !bWarnedNoFxPoints && CanSpawnVfx())
	{
		UE_LOG(LogTerWingMuriel, Warning, TEXT("%s: no UTerWingFxPointComponent on %s: blade VFX have nowhere to play"),
			*GetNameSafe(GetClass()), *GetNameSafe(GetOwningActor()));
		bWarnedNoFxPoints = true;
	}
}

UParticleSystemComponent* UTerWingMurielAnimInstance::SpawnAtPoint(UParticleSystem* Template, UTerWingFxPointComponent* Point)
{
	if (!Template || !Point)
	{
		return nullptr;
	}
	// the point carries the blade's place, direction and size (the mesh particles of the blade glow match the blades)
	UParticleSystemComponent* P = UGameplayStatics::SpawnEmitterAttached(Template, Point, NAME_None, FVector::ZeroVector,
		FRotator::ZeroRotator, FVector(1.f), EAttachLocation::SnapToTargetIncludingScale, /*bAutoDestroy*/ true);
	if (P)
	{
		AllComps.Add(P);
		++SpawnedFxTotal;
	}
	return P;
}

void UTerWingMurielAnimInstance::SpawnOnBlades(UParticleSystem* Large, UParticleSystem* Small, TArray<TObjectPtr<UParticleSystemComponent>>* Keep)
{
	if (FxPoints.IsEmpty() || !FxPoints[0].IsValid())
	{
		GatherFxPoints();
	}
	for (const TWeakObjectPtr<UTerWingFxPointComponent>& Weak : FxPoints)
	{
		UTerWingFxPointComponent* Point = Weak.Get();
		if (UParticleSystemComponent* P = Point ? SpawnAtPoint(Point->bLargeBlade ? Large : Small, Point) : nullptr)
		{
			if (Keep)
			{
				Keep->Add(P);
			}
		}
	}
}

void UTerWingMurielAnimInstance::SpawnTrails()
{
	for (const TArray<FName>* Set : {&GetMotionData().LargeBlades, &GetMotionData().SmallBlades})
	{
		for (const FName Blade : *Set)
		{
			const FName Start(*(Blade.ToString() + GetMotionData().TrailStartSuffix));
			const FName Tip(*(Blade.ToString() + GetMotionData().TrailTipSuffix));
			const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
			if (!Comp || !Comp->DoesSocketExist(Start) || !Comp->DoesSocketExist(Tip))
			{
				continue;
			}
			// an AnimTrail reads its attach parent's sockets: attach to the wing itself, no socket
			if (UParticleSystemComponent* P = SpawnAt(LoadedTrail, NAME_None))
			{
				P->BeginTrails(Start, Tip, ETrailWidthMode_FromCentre, GetMotionData().TrailWidth);
				TrailComps.Add(P);
			}
		}
	}
}

void UTerWingMurielAnimInstance::StopGroup(TArray<TObjectPtr<UParticleSystemComponent>>& Group, const bool bTrails)
{
	for (UParticleSystemComponent* P : Group)
	{
		if (IsValid(P))
		{
			if (bTrails)
			{
				P->EndTrails();
			}
			P->Deactivate();  // bAutoDestroy: the component goes once its particles are gone
		}
	}
	Group.Reset();
}

void UTerWingMurielAnimInstance::DestroyAllVfx()
{
	// NativeUninitializeAnimation (component unregistered: part swap / clear): a looping system would otherwise be handed
	// up the attach chain to the body and keep playing there
	for (const TWeakObjectPtr<UParticleSystemComponent>& Weak : AllComps)
	{
		if (UParticleSystemComponent* P = Weak.Get(); IsValid(P))
		{
			P->DestroyComponent();
		}
	}
	AllComps.Reset();
	ChargingComps.Reset();
	ChargedComps.Reset();
	TravelComps.Reset();
	TrailComps.Reset();
	ActiveFxCount = 0;
	VfxState = ETerWingBodyState::Idle;
	ChargePhase = ETerWingChargePhase::None;
	bTrailsActive = false;
	bTravelActive = false;
}

bool UTerWingMurielAnimInstance::IsChargeCompleteNow()
{
	if (const ATerWingActor* Wing = GetWingActor())
	{
		return Wing->ChargePhase == ETerWingChargePhase::Charged;
	}
	if (bDebugChargeComplete)
	{
		return true;
	}
	// no wing actor (editor preview): the charge clip reaching its held end
	const FTerWingClipTable* TransformT = Table(ETerWingClip::Transform);
	return TransformT && Current.Clip == ETerWingClip::Transform && Current.Time >= TransformT->Length - KINDA_SMALL_NUMBER;
}

void UTerWingMurielAnimInstance::UpdateVfx()
{
	const ETerWingBodyState Now = BodyState;
	const bool bSpawn = CanSpawnVfx();
	// user 2026-11-30 "날개가 접힐 때는 VFX 재생이 안되야 함": once the base starts folding (no body clip over it), every wing
	// effect goes at once, one-shots included
	const bool bFolding = bFoldable && !bWantOpen && Now == ETerWingBodyState::Idle && BodyWeight <= 0.f && Openness < 1.f;
	if (bFolding && AllComps.Num() > 0)
	{
		DestroyAllVfx();
		bFirePending = false;
	}
	// open enough for wing VFX: the base is (almost) open, or a body clip covers it with at least half weight; a dash clip
	// counts with its openness gate (as ComposeMuriel), so a dash from rest waits until the wing has mostly unfolded
	const float ClipWeight = BodyWeight * (Now == ETerWingBodyState::Dash && bFoldable ? TerWingMuriel::Smooth((Openness - 0.5f) / 0.5f) : 1.f);
	const bool bOpenEnough = !bFolding && (!bFoldable || Openness >= GetMotionData().VfxMinOpenness || (Now != ETerWingBodyState::Idle && ClipWeight >= 0.5f));
	if (Now != VfxState)
	{
		if (bSpawn && Now == ETerWingBodyState::Return)
		{
			SpawnOnBlades(LoadedFire, LoadedFireSmall, nullptr);  // one-shot
			bFirePending = false;  // the charged swing's strong attack already has its burst
		}
		VfxState = Now;
	}
	// dash aura: while the dash clip plays and the wing is open
	const bool bWantTravel = Now == ETerWingBodyState::Dash && bOpenEnough;
	if (bWantTravel != bTravelActive)
	{
		if (bWantTravel)
		{
			if (bSpawn)
			{
				SpawnOnBlades(LoadedTravel, LoadedTravelSmall, &TravelComps);
			}
		}
		else
		{
			StopGroup(TravelComps, false);
		}
		bTravelActive = bWantTravel;
	}
	// strong attack: one blade burst once the wing is open
	if (bFirePending && bOpenEnough && Now == ETerWingBodyState::Idle)
	{
		if (bSpawn)
		{
			SpawnOnBlades(LoadedFire, LoadedFireSmall, nullptr);
		}
		bFirePending = false;
	}

	// charge phases: charging (absorb) -> charged; any exit from Transform stops both groups
	const ETerWingChargePhase Phase = Now != ETerWingBodyState::Transform ? ETerWingChargePhase::None
		: (IsChargeCompleteNow() ? ETerWingChargePhase::Charged : ETerWingChargePhase::Charging);
	if (Phase != ChargePhase)
	{
		if (Phase != ETerWingChargePhase::Charging)
		{
			StopGroup(ChargingComps, false);
		}
		if (Phase != ETerWingChargePhase::Charged)
		{
			StopGroup(ChargedComps, false);
		}
		if (bSpawn)
		{
			if (Phase == ETerWingChargePhase::Charging)
			{
				SpawnOnBlades(LoadedChargeUp, LoadedChargeUp, &ChargingComps);
				SpawnOnBlades(LoadedCharging, LoadedCharging, &ChargingComps);
			}
			else if (Phase == ETerWingChargePhase::Charged)
			{
				SpawnOnBlades(LoadedCharged, LoadedChargedSmall, &ChargedComps);
			}
		}
		ChargePhase = Phase;
	}

	// trails: dash or sprint (one set across both)
	const bool bWantTrails = (Now == ETerWingBodyState::Dash || PoseTarget == ETerWingPoseTarget::Sprint) && bOpenEnough;
	if (bWantTrails != bTrailsActive)
	{
		if (bWantTrails)
		{
			if (bSpawn)
			{
				SpawnTrails();
			}
		}
		else
		{
			StopGroup(TrailComps, true);
		}
		bTrailsActive = bWantTrails;
	}

	int32 Alive = 0;
	AllComps.RemoveAll([&Alive](const TWeakObjectPtr<UParticleSystemComponent>& Weak)
	{
		const bool bAlive = Weak.IsValid() && IsValid(Weak.Get());
		Alive += bAlive ? 1 : 0;
		return !bAlive;
	});
	ActiveFxCount = Alive;
}
