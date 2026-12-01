#include "Character/BodyPart/TerWingMurielAnimInstance.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerTags.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerWingMuriel, Log, All);

namespace TerWingMuriel
{
	constexpr TCHAR FxRoot[] = TEXT("/Game/ParagonMuriel/FX/Particles");

	TSoftObjectPtr<UParticleSystem> Fx(const TCHAR* Path)
	{
		return TSoftObjectPtr<UParticleSystem>(FSoftObjectPath(FString::Printf(TEXT("%s/%s"), FxRoot, Path)));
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
	// no weapon hinge layer: the base layer is fold/unfold/hover/sprint
	OpenAnim.Reset();
	CloseAnim.Reset();
	TransformAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMuriel_Transform.A_Ellie_WingMuriel_Transform")));
	ReturnAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMuriel_ReturnTransform.A_Ellie_WingMuriel_ReturnTransform")));
	DashAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMuriel_Dash.A_Ellie_WingMuriel_Dash")));
	// the charge end and the fire start are ~32 deg apart (Blender report): a slower fade than the block wing
	BodyFadeTime = 0.25f;
	DashFadeTime = 0.12f;
	bEnableSway = false;  // no FABRIK chain on these bones (the parent skips it anyway)
	bBodyClipsFromStart = true;

	ChargeUpFx = TerWingMuriel::Fx(TEXT("Abilities/LifeLock/FX/P_Muriel_WingBlade_ChargeUp.P_Muriel_WingBlade_ChargeUp"));
	// the looping inward-spark blade glow the user calls the energy absorb (2026-11-30): now from the charge start
	ChargingFx = TerWingMuriel::Fx(TEXT("Abilities/LifeLock/FX/P_Muriel_WingBlade_Charged.P_Muriel_WingBlade_Charged"));
	// Muriel's ultimate "charged wing": an aura burst then a looping aura (large / small blades)
	ChargedFx = TerWingMuriel::Fx(TEXT("Abilities/Ultimate/FX/P_FortuneReverse_Charged_Wing.P_FortuneReverse_Charged_Wing"));
	ChargedSmallFx = TerWingMuriel::Fx(TEXT("Abilities/Ultimate/FX/P_FortuneReverse_Charged_WingSmall.P_FortuneReverse_Charged_WingSmall"));
	FireFx = TerWingMuriel::Fx(TEXT("Abilities/LifeLock/FX/P_Muriel_WingBlade_Fire.P_Muriel_WingBlade_Fire"));
	FireSmallFx = TerWingMuriel::Fx(TEXT("Abilities/LifeLock/FX/P_Muriel_WingBlade_Fire_Small.P_Muriel_WingBlade_Fire_Small"));
	TravelFx = TerWingMuriel::Fx(TEXT("P_Muriel_TravelMode_Wing.P_Muriel_TravelMode_Wing"));
	TravelSmallFx = TerWingMuriel::Fx(TEXT("P_Muriel_TravelMode_Wing_Small.P_Muriel_TravelMode_Wing_Small"));
	TrailFx = TerWingMuriel::Fx(TEXT("Abilities/Ultimate/FX/P_Muriel_Ultimate_WingTrails.P_Muriel_Ultimate_WingTrails"));
	for (const TCHAR* SideName : {TEXT("l"), TEXT("r")})
	{
		LargeBlades.Add(FName(*FString::Printf(TEXT("wing_blade_A_%s"), SideName)));
		LargeBlades.Add(FName(*FString::Printf(TEXT("wing_blade_D_%s"), SideName)));
		SmallBlades.Add(FName(*FString::Printf(TEXT("wing_blade_B_%s"), SideName)));
		SmallBlades.Add(FName(*FString::Printf(TEXT("wing_blade_C_%s"), SideName)));
	}
}

void UTerWingMurielAnimInstance::OnSetupExtra()
{
	BuildTable(HoverAnim.LoadSynchronous(), HoverTable);
	BuildTable(FoldAnim.LoadSynchronous(), FoldTable);
	BuildTable(UnfoldAnim.LoadSynchronous(), UnfoldTable);
	BuildTable(SprintAnim.LoadSynchronous(), SprintTable);
	HoverAffectedBones = TerWingMuriel::CountAffected(HoverTable);
	if (!HoverTable.IsValid())
	{
		UE_LOG(LogTerWingMuriel, Warning, TEXT("%s: hover clip missing (%s)"), *GetNameSafe(GetClass()), *HoverAnim.ToString());
	}
	// without the fold clips the wing stays open on the hover (v003 behaviour)
	bFoldable = HoverTable.IsValid() && FoldTable.IsValid() && UnfoldTable.IsValid();
	if (!bFoldable)
	{
		UE_LOG(LogTerWingMuriel, Warning, TEXT("%s: fold/unfold clips missing (%s, %s): staying on the hover"), *GetNameSafe(GetClass()),
			*FoldAnim.ToString(), *UnfoldAnim.ToString());
	}
	HoverTime = FoldTime = SprintTime = 0.f;
	Openness = bFoldable ? 0.f : 1.f;
	CloseTimer = 0.f;
	SprintWeight = 0.f;
	VfxState = ETerWingBodyState::Idle;
	ChargePhase = ETerWingChargePhase::None;
	bTrailsActive = false;
	bSawChargeIncomplete = false;
	if (CanSpawnVfx())
	{
		LoadedChargeUp = TerWingMuriel::Load(ChargeUpFx);
		LoadedCharging = TerWingMuriel::Load(ChargingFx);
		LoadedCharged = TerWingMuriel::Load(ChargedFx);
		LoadedChargedSmall = TerWingMuriel::Load(ChargedSmallFx);
		LoadedFire = TerWingMuriel::Load(FireFx);
		LoadedFireSmall = TerWingMuriel::Load(FireSmallFx);
		LoadedTravel = TerWingMuriel::Load(TravelFx);
		LoadedTravelSmall = TerWingMuriel::Load(TravelSmallFx);
		LoadedTrail = TerWingMuriel::Load(TrailFx);
	}
	BuildBladeFx();
	ComposeMuriel();
	const UObject* Fxs[] = {LoadedChargeUp, LoadedCharging, LoadedCharged, LoadedChargedSmall, LoadedFire, LoadedFireSmall,
		LoadedTravel, LoadedTravelSmall, LoadedTrail};
	int32 FxCount = 0;
	for (const UObject* F : Fxs)
	{
		FxCount += F ? 1 : 0;
	}
	UE_LOG(LogTerWingMuriel, Log, TEXT("%s: hover %.3fs/%d, fold %.3fs/%d, unfold %.3fs/%d, sprint %.3fs/%d bones, foldable %d, fx loaded %d/9"),
		*GetNameSafe(GetClass()), HoverTable.Length, HoverAffectedBones, FoldTable.Length, TerWingMuriel::CountAffected(FoldTable),
		UnfoldTable.Length, TerWingMuriel::CountAffected(UnfoldTable), SprintTable.Length, TerWingMuriel::CountAffected(SprintTable),
		bFoldable ? 1 : 0, FxCount);
}

ETerWingMechState UTerWingMurielAnimInstance::ReadState() const
{
	// UTerWingMechAnimInstance::ReadState (Wing2) except the ground Run branch: folded unless bOpenOnRun (default false,
	// user 2026-11-30: open only when sprinting, not on normal movement)
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const AActor* Owner = Comp ? Comp->GetOwner() : nullptr;
	const UCharacterMovementComponent* Move = Owner ? Owner->FindComponentByClass<UCharacterMovementComponent>() : nullptr;
	const UTerCharacterMovementComponent* TerMove = Cast<UTerCharacterMovementComponent>(Move);
	if (bDashing || (TerMove && TerMove->IsDashing()))
	{
		return ETerWingMechState::Dash;
	}
	// attacks (user 2026-11-30 "약공에는 날개가 안펴지고, 강공 시에는 날개랑 VFX 켜줘도됨"): light = folded, strong = open
	if (bAttacking)
	{
		return bStrongAttack ? ETerWingMechState::Run : ETerWingMechState::Folded;
	}
	if (Move && Move->IsFalling())
	{
		return ETerWingMechState::Air;
	}
	const ETerLocomotionGait Gait = TerMove ? TerMove->GetLocomotionGait() : ETerLocomotionGait::Run;
	if (Move && Move->IsMovingOnGround() && Gait != ETerLocomotionGait::Walk && Move->Velocity.Size2D() > MinRunSpeed)
	{
		const bool bSprint = Gait == ETerLocomotionGait::Sprint || (TerMove && TerMove->IsSprintStateActive());
		return bSprint ? ETerWingMechState::Sprint : (bOpenOnRun ? ETerWingMechState::Run : ETerWingMechState::Folded);
	}
	return ETerWingMechState::Folded;
}

float UTerWingMurielAnimInstance::UnfoldEndTime() const
{
	// t_u: the last LifeLock_Start frame of the Unfold clip (the rest of it blends to the hover)
	return UnfoldTable.IsValid() ? FMath::Max(0.f, UnfoldTable.Length - UnfoldBlendTime) : 0.f;
}

float UTerWingMurielAnimInstance::GetTransformStartTime() const
{
	// the Unfold clip's first part is the Transform clip frame for frame: start where the base pose is now
	// without the Unfold clip the base stays on the hover: start at the charge clip's point closest to the hover
	const float OpenPoint = UnfoldTable.IsValid() ? UnfoldEndTime() : TransformOpenFallback;
	return bFoldable ? FMath::Min(Openness * UnfoldTable.Length, OpenPoint) : OpenPoint;
}

void UTerWingMurielAnimInstance::OnBodyClipFinished(const ETerWingBodyState State)
{
	if (State == ETerWingBodyState::Return && bFoldable)
	{
		// the release clip ends on the hover: the base takes over open and folds (Unfold backwards) after CloseDelay
		Openness = 1.f;
		CloseTimer = CloseDelay;
	}
}

void UTerWingMurielAnimInstance::ReadAttack()
{
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const AActor* Owner = Comp ? Comp->GetOwner() : nullptr;
	const UAbilitySystemComponent* ASC = Owner ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Owner) : nullptr;
	const UTerComboComponent* Combo = Owner ? Owner->FindComponentByClass<UTerComboComponent>() : nullptr;
	// Ter.Player.State.Action.Attack: light and strong attacks (also a charged swing after its release), not the charge itself
	bAttacking = bDebugAttack || (ASC && ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Attack));
	bStrongAttack = bAttacking && (bDebugAttack ? bDebugStrongAttack : (Combo && Combo->GetCurrentAttackInput() == ETerAttackInput::Strong));
	// a strong attack starting (also right after a light one): one burst, unless it is the charged swing whose release
	// clip (Return) has its own Fire
	if (bStrongAttack && !bWasStrong && BodyState != ETerWingBodyState::Return)
	{
		bStrongFxPending = true;
	}
	if (!bStrongAttack)
	{
		bStrongFxPending = false;
	}
	bWasAttacking = bAttacking;
	bWasStrong = bStrongAttack;
}

void UTerWingMurielAnimInstance::UpdateWingPose(const float DeltaSeconds)
{
	bCharging = bCharging || bDebugCharge;
	bDashing = bDashing || bDebugDash;
	ReadAttack();
	MurielState = bDebugForceState ? DebugState : ReadState();
	if (bAttacking && !bStrongAttack && MurielState == ETerWingMechState::Folded)
	{
		CloseTimer = 0.f;  // a light attack folds right away (no close delay)
	}

	if (MurielState != ETerWingMechState::Folded)
	{
		const float Target = MurielState == ETerWingMechState::Sprint ? 1.f : 0.f;
		// before the wing is open at all, jump to the state pose (nothing visible to blend from)
		SprintWeight = Openness <= 0.f ? Target
			: FMath::FInterpConstantTo(SprintWeight, Target, DeltaSeconds, 1.f / FMath::Max(StateBlendTime, KINDA_SMALL_NUMBER));
		CloseTimer = CloseDelay;
	}
	else
	{
		CloseTimer = FMath::Max(0.f, CloseTimer - DeltaSeconds);
	}
	if (bFoldable)
	{
		const bool bOpen = MurielState != ETerWingMechState::Folded || CloseTimer > 0.f;
		bWantOpen = bOpen;
		const float OpenT = OpenTime > 0.f ? OpenTime : UnfoldTable.Length;
		const float Time = bOpen ? (MurielState == ETerWingMechState::Dash ? DashOpenTime : OpenT) : CloseTime;
		Openness = FMath::FInterpConstantTo(Openness, bOpen ? 1.f : 0.f, DeltaSeconds, 1.f / FMath::Max(Time, KINDA_SMALL_NUMBER));
		if (bDebugFreezeOpenness)
		{
			Openness = FMath::Clamp(DebugOpenness, 0.f, 1.f);
		}
	}
	else
	{
		Openness = 1.f;
		bWantOpen = true;
	}
	MurielOpenness = Openness;

	UpdateBody(DeltaSeconds, bCharging, bDashing);
	auto Loop = [DeltaSeconds](const FTerWingClipTable& T, float& Time, const float Rate)
	{
		if (T.IsValid() && T.Length > KINDA_SMALL_NUMBER)
		{
			Time = FMath::Fmod(Time + DeltaSeconds * Rate, T.Length);
		}
	};
	Loop(HoverTable, HoverTime, HoverPlayRate);
	Loop(FoldTable, FoldTime, 1.f);
	Loop(SprintTable, SprintTime, 1.f);
	ComposeMuriel();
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
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const AActor* Owner = Comp ? Comp->GetOwner() : nullptr;
	if (UTerWeaponPresentationComponent* Weapons = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		// the weapons seated on the wing mount anchors use the sheath dissolve (same path as the tail sheath)
		Weapons->SetSheathVisibility(Visibility);
	}
}

void UTerWingMurielAnimInstance::UpdateWeaponFade(const float DeltaSeconds)
{
	// hidden while the wing is open at all (from the start of the opening until fully folded) or a body clip plays
	const bool bHide = bFadeWeapons && ((bFoldable ? (bWantOpen || Openness > 0.01f) : MurielState != ETerWingMechState::Folded)
		|| BodyState != ETerWingBodyState::Idle || BodyWeight > 0.f);
	WeaponVisibility = FMath::FInterpConstantTo(WeaponVisibility, bHide ? 0.f : 1.f, DeltaSeconds, 1.f / FMath::Max(WeaponFadeTime, KINDA_SMALL_NUMBER));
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
	return bEnableVfx && World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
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

void UTerWingMurielAnimInstance::BuildBladeFx()
{
	BladeFxRelative.Reset();
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const USkeletalMesh* Mesh = Comp ? Comp->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh || !bFxOnBladeLine)
	{
		return;
	}
	for (const TArray<FName>* Set : {&LargeBlades, &SmallBlades})
	{
		for (const FName Blade : *Set)
		{
			const USkeletalMeshSocket* Start = Mesh->FindSocket(FName(*(Blade.ToString() + TrailStartSuffix)));
			const USkeletalMeshSocket* Tip = Mesh->FindSocket(FName(*(Blade.ToString() + TrailTipSuffix)));
			const USkeletalMeshSocket* Orig = Mesh->FindSocket(FName(*(Blade.ToString() + FxSocketSuffix)));
			if (!Start || !Tip || Start->BoneName != Blade || Tip->BoneName != Blade)
			{
				continue;  // falls back to the original socket
			}
			const FVector Line = Tip->RelativeLocation - Start->RelativeLocation;
			if (Line.IsNearlyZero())
			{
				continue;
			}
			// like the B/C/D sockets: on the blade, +Z along the blade, X kept from the bone; the original socket scale
			const FVector Z = Line.GetSafeNormal();
			const FQuat Rot = FRotationMatrix::MakeFromZX(Z, FVector::XAxisVector).ToQuat();
			BladeFxRelative.Add(Blade, FTransform(Rot, Start->RelativeLocation + Line * BladeFxAlong, Orig ? Orig->RelativeScale : FVector(1.f)));
		}
	}
}

UParticleSystemComponent* UTerWingMurielAnimInstance::SpawnOnBone(UParticleSystem* Template, const FName Bone, const FTransform& Relative)
{
	USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	if (!Template || !Comp || Comp->GetBoneIndex(Bone) == INDEX_NONE)
	{
		return nullptr;
	}
	UParticleSystemComponent* P = UGameplayStatics::SpawnEmitterAttached(Template, Comp, Bone, Relative.GetLocation(),
		Relative.Rotator(), Relative.GetScale3D(), EAttachLocation::KeepRelativeOffset, /*bAutoDestroy*/ true);
	if (P)
	{
		AllComps.Add(P);
		++SpawnedFxTotal;
	}
	return P;
}

void UTerWingMurielAnimInstance::SpawnOnBlades(UParticleSystem* Large, UParticleSystem* Small, TArray<TObjectPtr<UParticleSystemComponent>>* Keep)
{
	for (const TPair<const TArray<FName>*, UParticleSystem*>& Set : {TPair<const TArray<FName>*, UParticleSystem*>(&LargeBlades, Large),
		TPair<const TArray<FName>*, UParticleSystem*>(&SmallBlades, Small)})
	{
		for (const FName Blade : *Set.Key)
		{
			const FTransform* OnLine = BladeFxRelative.Find(Blade);
			if (UParticleSystemComponent* P = OnLine ? SpawnOnBone(Set.Value, Blade, *OnLine)
				: SpawnAt(Set.Value, FName(*(Blade.ToString() + FxSocketSuffix))))
			{
				if (Keep)
				{
					Keep->Add(P);
				}
			}
		}
	}
}

void UTerWingMurielAnimInstance::SpawnTrails()
{
	for (const TArray<FName>* Set : {&LargeBlades, &SmallBlades})
	{
		for (const FName Blade : *Set)
		{
			const FName Start(*(Blade.ToString() + TrailStartSuffix));
			const FName Tip(*(Blade.ToString() + TrailTipSuffix));
			const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
			if (!Comp || !Comp->DoesSocketExist(Start) || !Comp->DoesSocketExist(Tip))
			{
				continue;
			}
			// an AnimTrail reads its attach parent's sockets: attach to the wing itself, no socket
			if (UParticleSystemComponent* P = SpawnAt(LoadedTrail, NAME_None))
			{
				P->BeginTrails(Start, Tip, ETrailWidthMode_FromCentre, TrailWidth);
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
	bSawChargeIncomplete = false;
}

bool UTerWingMurielAnimInstance::IsChargeCompleteNow()
{
	if (bDebugChargeComplete)
	{
		return true;
	}
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const AActor* Owner = Comp ? Comp->GetOwner() : nullptr;
	if (const UTerChargeComboComponent* Combo = Owner ? Owner->FindComponentByClass<UTerChargeComboComponent>() : nullptr)
	{
		// only this charge's completion: the flag must have been false since this Transform began
		const bool bComplete = Combo->IsChargeComplete();
		bSawChargeIncomplete = bSawChargeIncomplete || !bComplete;
		return bSawChargeIncomplete && bComplete;
	}
	// no charge combo (other owners): the charge clip reaching its held end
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
		bStrongFxPending = false;
	}
	// open enough for wing VFX: the base is (almost) open, or a body clip covers it with at least half weight; a dash clip
	// counts with its openness gate (as ComposeMuriel), so a dash from rest waits until the wing has mostly unfolded
	const float ClipWeight = BodyWeight * (Now == ETerWingBodyState::Dash && bFoldable ? TerWingMuriel::Smooth((Openness - 0.5f) / 0.5f) : 1.f);
	const bool bOpenEnough = !bFolding && (!bFoldable || Openness >= VfxMinOpenness || (Now != ETerWingBodyState::Idle && ClipWeight >= 0.5f));
	if (Now != VfxState)
	{
		if (Now == ETerWingBodyState::Transform)
		{
			bSawChargeIncomplete = false;  // a new charge (also when re-entered from Return)
		}
		if (bSpawn && Now == ETerWingBodyState::Return)
		{
			SpawnOnBlades(LoadedFire, LoadedFireSmall, nullptr);  // one-shot
			bStrongFxPending = false;  // the charged swing's strong attack already has its burst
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
	if (bStrongFxPending && bOpenEnough && Now == ETerWingBodyState::Idle)
	{
		if (bSpawn)
		{
			SpawnOnBlades(LoadedFire, LoadedFireSmall, nullptr);
		}
		bStrongFxPending = false;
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
	const bool bWantTrails = (Now == ETerWingBodyState::Dash || MurielState == ETerWingMechState::Sprint) && bOpenEnough;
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
