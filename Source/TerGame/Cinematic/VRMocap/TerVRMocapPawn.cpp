#include "Cinematic/VRMocap/TerVRMocapPawn.h"

#include "Algo/Find.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRig.h"
#include "ControlRigComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "IXRTrackingSystem.h"
#include "MotionControllerComponent.h"
#include "Rigs/RigHierarchy.h"
#include "TerLogChannels.h"
#include "TimerManager.h"
#if WITH_EDITOR
#include "LevelSequence.h"
#include "Recorder/TakeRecorder.h"
#include "Recorder/TakeRecorderBlueprintLibrary.h"
#include "Recorder/TakeRecorderSubsystem.h"
#include "TakeRecorderSources.h"
#endif

namespace TerVRMocap
{
	/** HMD pose for this frame from the XR system; the lock-to-HMD camera only catches up when the view is built. */
	static FTransform HMDWorld(const USceneComponent* TrackingOrigin, const UCameraComponent* Fallback)
	{
		FQuat Orientation;
		FVector Position;
		if (GEngine && GEngine->XRSystem.IsValid()
			&& GEngine->XRSystem->GetCurrentPose(IXRTrackingSystem::HMDDeviceId, Orientation, Position))
		{
			return FTransform(Orientation, Position) * TrackingOrigin->GetComponentTransform();
		}
		// The camera's relative transform is the HMD pose; its parent may be moved for third person views.
		return Fallback->GetRelativeTransform() * TrackingOrigin->GetComponentTransform();
	}

	static bool RefBoneComponentSpace(const USkeletalMeshComponent* Mesh, FName Bone, FTransform& Out)
	{
		const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
		const int32 Index = Asset ? Asset->GetRefSkeleton().FindBoneIndex(Bone) : INDEX_NONE;
		if (Index == INDEX_NONE)
		{
			return false;
		}
		Out = FAnimationRuntime::GetComponentSpaceTransformRefPose(Asset->GetRefSkeleton(), Index);
		return true;
	}

	/** Skeleton of the mesh for mesh -> skeleton bone index lookups (the lookup is non-const but only reads). */
	static USkeleton* MeshSkeleton(const USkeletalMesh* Mesh)
	{
		return Mesh ? const_cast<USkeleton*>(Mesh->GetSkeleton()) : nullptr;
	}
}

ATerVRMocapPawn::ATerVRMocapPawn()
{
	PrimaryActorTick.bCanEverTick = false;

	VROrigin = CreateDefaultSubobject<USceneComponent>(TEXT("VROrigin"));
	SetRootComponent(VROrigin);

	ViewRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ViewRoot"));
	ViewRoot->SetupAttachment(VROrigin);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(ViewRoot);
	Camera->bLockToHmd = true;

	LeftController = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("LeftController"));
	LeftController->SetupAttachment(VROrigin);
	LeftController->SetTrackingMotionSource(TEXT("Left"));

	RightController = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("RightController"));
	RightController->SetupAttachment(VROrigin);
	RightController->SetTrackingMotionSource(TEXT("Right"));

	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(VROrigin);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Attached to Body so rig space == Body component space.
	Rig = CreateDefaultSubobject<UControlRigComponent>(TEXT("Rig"));
	Rig->SetupAttachment(Body);
}

void ATerVRMocapPawn::BeginPlay()
{
	Super::BeginPlay();

	Rig->AddMappedCompleteSkeletalMesh(Body);
	Rig->OnPreForwardsSolveDelegate.AddDynamic(this, &ATerVRMocapPawn::HandlePreForwardsSolve);
	Rig->OnPostForwardsSolveDelegate.AddDynamic(this, &ATerVRMocapPawn::HandlePostForwardsSolve);
	// Controllers update their pose in their own tick; solve after that.
	Rig->AddTickPrerequisiteComponent(LeftController);
	Rig->AddTickPrerequisiteComponent(RightController);

	// Scale the animations' hip movement to this mesh: reference pelvis offset / StandAnim's pelvis offset.
	HipScale = 1.f;
	const USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset();
	if (USkeleton* Skeleton = StandAnim ? TerVRMocap::MeshSkeleton(Mesh) : nullptr)
	{
		const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
		int32 Pelvis = INDEX_NONE;
		for (int32 Index = 1; Index < RefSkeleton.GetNum(); ++Index)
		{
			if (RefSkeleton.GetParentIndex(Index) == 0 && (Pelvis == INDEX_NONE
				|| RefSkeleton.GetRefBonePose()[Index].GetTranslation().Size() > RefSkeleton.GetRefBonePose()[Pelvis].GetTranslation().Size()))
			{
				Pelvis = Index;
			}
		}
		const int32 SkeletonIndex = Pelvis != INDEX_NONE ? Skeleton->GetSkeletonBoneIndexFromMeshBoneIndex(Mesh, Pelvis) : INDEX_NONE;
		if (SkeletonIndex != INDEX_NONE)
		{
			FTransform Sampled;
			StandAnim->GetBoneTransform(Sampled, FSkeletonPoseBoneIndex(SkeletonIndex), FAnimExtractContext(0.0), false);
			const double AnimOffset = Sampled.GetTranslation().Size();
			HipScale = AnimOffset > 1.0 ? RefSkeleton.GetRefBonePose()[Pelvis].GetTranslation().Size() / AnimOffset : 1.f;
		}
	}

	// Head heights (component space) that mean "standing" and "sitting" for the base pose blend.
	StandHeadHeight = AnimBoneComponentSpace(StandAnim, HeadBone).GetLocation().Z;
	SitHeadHeight = SitAnim ? AnimBoneComponentSpace(SitAnim, HeadBone).GetLocation().Z : StandHeadHeight;

	UE_LOG(LogTer, Log, TEXT("TerVRMocapPawn: root %s at %s, head height stand %.1f sit %.1f, hip scale %.2f"), *GetNameSafe(GetRootComponent()),
		*GetActorTransform().ToString(), StandHeadHeight, SitHeadHeight, HipScale);
}

void ATerVRMocapPawn::PawnClientRestart()
{
	Super::PawnClientRestart();

	// OpenXR only syncs the action sets of contexts that a local player actually has.
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (UEnhancedInputLocalPlayerSubsystem* Input = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr)
	{
		if (InputContext)
		{
			Input->AddMappingContext(InputContext, 100);
		}
	}
}

void ATerVRMocapPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(PlayerInputComponent); Enhanced && CalibrateAction)
	{
		Enhanced->BindAction(CalibrateAction, ETriggerEvent::Started, this, &ATerVRMocapPawn::Calibrate);
		if (HeadDragAction)
		{
			Enhanced->BindAction(HeadDragAction, ETriggerEvent::Started, this, &ATerVRMocapPawn::StartHeadDrag);
			Enhanced->BindAction(HeadDragAction, ETriggerEvent::Completed, this, &ATerVRMocapPawn::EndHeadDrag);
		}
		if (LeftArmAction)
		{
			Enhanced->BindAction(LeftArmAction, ETriggerEvent::Started, this, &ATerVRMocapPawn::StartLeftArm);
			Enhanced->BindAction(LeftArmAction, ETriggerEvent::Completed, this, &ATerVRMocapPawn::EndLeftArm);
		}
		if (RightArmAction)
		{
			Enhanced->BindAction(RightArmAction, ETriggerEvent::Started, this, &ATerVRMocapPawn::StartRightArm);
			Enhanced->BindAction(RightArmAction, ETriggerEvent::Completed, this, &ATerVRMocapPawn::EndRightArm);
		}
		if (RecordAction)
		{
			Enhanced->BindAction(RecordAction, ETriggerEvent::Started, this, &ATerVRMocapPawn::ToggleRecording);
		}
		if (CameraAction)
		{
			Enhanced->BindAction(CameraAction, ETriggerEvent::Started, this, &ATerVRMocapPawn::CycleView);
		}
		if (MoveAction)
		{
			Enhanced->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ATerVRMocapPawn::Move);
		}
		if (TurnAction)
		{
			Enhanced->BindAction(TurnAction, ETriggerEvent::Triggered, this, &ATerVRMocapPawn::Turn);
			Enhanced->BindAction(TurnAction, ETriggerEvent::Completed, this, &ATerVRMocapPawn::ArmTurn);
		}
	}
	else
	{
		PlayerInputComponent->BindKey(EKeys::C, IE_Pressed, this, &ATerVRMocapPawn::Calibrate);
	}
}

bool ATerVRMocapPawn::CalibrateBody()
{
	FTransform HeadRef;
	if (!TerVRMocap::RefBoneComponentSpace(Body, HeadBone, HeadRef))
	{
		UE_LOG(LogTer, Warning, TEXT("TerVRMocapPawn: Body mesh is missing %s"), *HeadBone.ToString());
		return false;
	}
	HeadRef = AnimBoneComponentSpace(StandAnim, HeadBone); // standing base pose (reference pose without StandAnim)

	// Body faces the HMD's yaw and its standing head joint lands on the user's head joint (plus the dragged offset).
	const FTransform HMD = TerVRMocap::HMDWorld(VROrigin, Camera);
	const FQuat BodyRotation = FRotator(0.f, HMD.Rotator().Yaw + MeshYawOffset, 0.f).Quaternion();
	const FVector HeadWorld = HMD.TransformPosition(HeadFromHMD);
	const FVector BodyLocation = HeadWorld - BodyRotation.RotateVector(HeadRef.GetLocation() * Body->GetComponentScale());
	Body->SetWorldLocationAndRotation(BodyLocation + VROrigin->GetComponentTransform().TransformVector(AvatarOffset), BodyRotation);

	// The user looks straight ahead, so HMD rotation -> head bone rotation is a fixed offset from here on.
	HeadOffset = FTransform(HMD.GetRotation().Inverse() * (HeadRef * Body->GetComponentTransform()).GetRotation(), HeadFromHMD);
	bCalibrated = true;
	return true;
}

void ATerVRMocapPawn::Calibrate()
{
	FTransform LeftRef, RightRef;
	if (!TerVRMocap::RefBoneComponentSpace(Body, LeftHandBone, LeftRef)
		|| !TerVRMocap::RefBoneComponentSpace(Body, RightHandBone, RightRef))
	{
		UE_LOG(LogTer, Warning, TEXT("TerVRMocapPawn: Body mesh is missing %s / %s"),
			*LeftHandBone.ToString(), *RightHandBone.ToString());
		return;
	}
	if (!CalibrateBody())
	{
		return;
	}

	// The user holds the reference pose, so device rotation -> hand bone rotation is a fixed offset from here on.
	const FTransform BodyWorld = Body->GetComponentTransform();
	LeftHandOffset = FTransform(LeftController->GetComponentQuat().Inverse() * (LeftRef * BodyWorld).GetRotation(), LeftWristFromGrip);
	RightHandOffset = FTransform(RightController->GetComponentQuat().Inverse() * (RightRef * BodyWorld).GetRotation(), RightWristFromGrip);
	LeftHandPin.Reset();
	RightHandPin.Reset();
	MeasureUser();
	Pulse(EControllerHand::Left, 0.1f);
	Pulse(EControllerHand::Right, 0.1f);
}

void ATerVRMocapPawn::MeasureUser()
{
	UserArmScale = UserTorsoScale = 1.f;
	FTransform HeadRef, ShoulderRef[2], WristRef[2];
	const URigHierarchy* Hierarchy = CachedHierarchy.Get();
	if (!Hierarchy || LeftArm.Hand == INDEX_NONE || RightArm.Hand == INDEX_NONE
		|| !TerVRMocap::RefBoneComponentSpace(Body, HeadBone, HeadRef)
		|| !TerVRMocap::RefBoneComponentSpace(Body, Hierarchy->GetKey(LeftArm.UpperArm).Name, ShoulderRef[0])
		|| !TerVRMocap::RefBoneComponentSpace(Body, Hierarchy->GetKey(RightArm.UpperArm).Name, ShoulderRef[1])
		|| !TerVRMocap::RefBoneComponentSpace(Body, LeftHandBone, WristRef[0])
		|| !TerVRMocap::RefBoneComponentSpace(Body, RightHandBone, WristRef[1]))
	{
		return;
	}

	// In the reference pose: user head->wrist = Torso * (Ellie head->shoulder) + Arm * (Ellie shoulder->wrist).
	// Least squares over both arms (Body space) gives the two scales.
	const FTransform& BodyWorld = Body->GetComponentTransform();
	const FVector Shift = VROrigin->GetComponentTransform().TransformVector(AvatarOffset);
	const FVector UserHead = BodyWorld.InverseTransformPosition((HeadOffset * TerVRMocap::HMDWorld(VROrigin, Camera)).GetLocation() + Shift);
	const FVector UserWrist[2] = {
		BodyWorld.InverseTransformPosition((LeftHandOffset * LeftController->GetComponentTransform()).GetLocation() + Shift),
		BodyWorld.InverseTransformPosition((RightHandOffset * RightController->GetComponentTransform()).GetLocation() + Shift) };
	double UU = 0, UV = 0, VV = 0, UD = 0, VD = 0;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector U = ShoulderRef[Side].GetLocation() - HeadRef.GetLocation();
		const FVector V = WristRef[Side].GetLocation() - ShoulderRef[Side].GetLocation();
		const FVector D = UserWrist[Side] - UserHead;
		UU += U | U; UV += U | V; VV += V | V; UD += U | D; VD += V | D;
	}
	const double Det = UU * VV - UV * UV;
	if (FMath::Abs(Det) > UE_KINDA_SMALL_NUMBER)
	{
		const double Torso = (UD * VV - VD * UV) / Det;
		const double Arm = (VD * UU - UD * UV) / Det;
		if (Torso > 0.25 && Torso < 4.0 && Arm > 0.25 && Arm < 6.0) // otherwise the pose wasn't held: keep 1:1
		{
			UserTorsoScale = Torso;
			UserArmScale = Arm;
		}
	}
	UE_LOG(LogTer, Log, TEXT("TerVRMocapPawn: user arm scale %.2f, torso scale %.2f"), UserArmScale, UserTorsoScale);
}

void ATerVRMocapPawn::SetAvatarOffset(const FVector& NewOffset)
{
	// Body is attached to VROrigin, so its relative location is in the same space as the offset.
	Body->SetRelativeLocation(Body->GetRelativeLocation() + NewOffset - AvatarOffset);
	AvatarOffset = NewOffset;
}

void ATerVRMocapPawn::StartHeadDrag()
{
	DragStartController = RightController->GetRelativeLocation();
	DragStartAvatarOffset = AvatarOffset;
	bDragging = bCalibrated;
}

void ATerVRMocapPawn::EndHeadDrag()
{
	const bool bTap = FVector::Dist(RightController->GetRelativeLocation(), DragStartController) < DragTapDistance;
	bDragging = false;
	if (!bTap)
	{
		Pulse(EControllerHand::Right, 0.05f);
		return;
	}
	if (bCalibrated)
	{
		SetAvatarOffset(DragStartAvatarOffset);
		CalibrateBody();
		Pulse(EControllerHand::Right, 0.1f);
	}
	else
	{
		Calibrate();
	}
}

void ATerVRMocapPawn::StartLeftArm() { PinHand(LeftController, LeftHandOffset, LeftHandPin); }
void ATerVRMocapPawn::EndLeftArm() { ReleaseHand(LeftController, LeftHandOffset, LeftHandPin, EControllerHand::Left); }
void ATerVRMocapPawn::StartRightArm() { PinHand(RightController, RightHandOffset, RightHandPin); }
void ATerVRMocapPawn::EndRightArm() { ReleaseHand(RightController, RightHandOffset, RightHandPin, EControllerHand::Right); }

void ATerVRMocapPawn::PinHand(const USceneComponent* Device, const FTransform& Offset, TOptional<FTransform>& Pin) const
{
	if (bCalibrated)
	{
		Pin = Offset * Device->GetComponentTransform();
	}
}

void ATerVRMocapPawn::ReleaseHand(const USceneComponent* Device, FTransform& Offset, TOptional<FTransform>& Pin, EControllerHand Hand)
{
	if (Pin.IsSet())
	{
		// Keep the pinned target where it is relative to wherever the controller was moved.
		Offset = Pin.GetValue().GetRelativeTransform(Device->GetComponentTransform());
		Pin.Reset();
		Pulse(Hand, 0.1f);
	}
}

void ATerVRMocapPawn::CycleView()
{
	ViewMode = (ViewMode + 1) % 3;
	if (ViewMode == 0)
	{
		ViewRoot->SetRelativeTransform(FTransform::Identity);
	}
	else
	{
		// Everything in VROrigin space. Ellie stands under the head, shifted by the drag offset, facing her calibrated yaw.
		const FTransform HMD = TerVRMocap::HMDWorld(VROrigin, Camera).GetRelativeTransform(VROrigin->GetComponentTransform());
		const FVector Head(HMD.GetLocation().X, HMD.GetLocation().Y, 0.0);
		const FVector Ellie = Head + FVector(AvatarOffset.X, AvatarOffset.Y, 0.0);
		const float Yaw = bCalibrated ? Body->GetRelativeRotation().Yaw - MeshYawOffset : HMD.Rotator().Yaw;
		const FVector Facing = FRotator(0.f, Yaw, 0.f).Vector();
		if (ViewMode == 1)
		{
			// In front of her, looking back: the user's current head position maps to that spot, turned around.
			ViewRoot->SetRelativeTransform(FTransform(-Head) * FTransform(FQuat(FVector::UpVector, UE_PI)) * FTransform(Ellie + Facing * ThirdPersonDistance));
		}
		else
		{
			ViewRoot->SetRelativeTransform(FTransform(Ellie - Facing * ThirdPersonDistance - Head));
		}
	}
	UE_LOG(LogTer, Log, TEXT("TerVRMocapPawn: view %d"), ViewMode);
	Pulse(EControllerHand::Right, 0.05f);
}

void ATerVRMocapPawn::Move(const FInputActionValue& Value)
{
	FVector2D Stick = Value.Get<FVector2D>();
	if (Stick.Size() < StickDeadZone)
	{
		return;
	}
	Stick = Stick.GetClampedToMaxSize(1.0);
	// Along where the user looks (the camera, so it also matches the third person views), kept level.
	const FRotator ViewYaw(0.f, Camera->GetComponentRotation().Yaw, 0.f);
	AddActorWorldOffset(ViewYaw.RotateVector(FVector(Stick.Y, Stick.X, 0.0)) * MoveSpeed * GetWorld()->GetDeltaSeconds());
}

void ATerVRMocapPawn::Turn(const FInputActionValue& Value)
{
	const float Axis = Value.Get<float>();
	if (FMath::Abs(Axis) < 0.3f)
	{
		bTurnArmed = true;
	}
	else if (bTurnArmed && FMath::Abs(Axis) > 0.7f)
	{
		bTurnArmed = false;
		// Turn around the user's head so it stays in place.
		const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(FMath::Sign(Axis) * SnapTurnAngle));
		const FVector Pivot = TerVRMocap::HMDWorld(VROrigin, Camera).GetLocation();
		SetActorLocationAndRotation(Pivot + Rotation.RotateVector(GetActorLocation() - Pivot), Rotation * GetActorQuat());
	}
}

void ATerVRMocapPawn::ToggleRecording()
{
#if WITH_EDITOR
	// Go through the subsystem, not the panel widget: the panel's record checks only refresh while it is drawn,
	// which is not the case while the user is in the headset.
	UTakeRecorderSubsystem* Recorder = GEngine ? GEngine->GetEngineSubsystem<UTakeRecorderSubsystem>() : nullptr;
	if (!Recorder)
	{
		UE_LOG(LogTer, Warning, TEXT("TerVRMocapPawn: Take Recorder subsystem unavailable"));
		return;
	}
	if (Recorder->IsRecording())
	{
		Recorder->StopRecording();
		UE_LOG(LogTer, Log, TEXT("TerVRMocapPawn: recording stopped"));
		Pulse(EControllerHand::Left, 0.1f);
		return;
	}
	if (Recorder->IsReviewing())
	{
		Recorder->ResetToPendingTake(); // the panel still shows the last take; StartRecording refuses while reviewing
	}
	if (!Recorder->GetLevelSequence())
	{
		UTakeRecorderBlueprintLibrary::OpenTakeRecorderPanel(); // sets up the pending take
	}

	// Record this pawn even if the panel has no sources yet (they reset with the editor).
	const UTakeRecorderSources* Sources = Recorder->GetSources();
	bool bHasSource = false;
	for (UTakeRecorderSource* Source : Sources ? Sources->GetSources() : TArrayView<UTakeRecorderSource* const>())
	{
		const AActor* SourceActor = Recorder->GetSourceActor(Source);
		bHasSource |= SourceActor && SourceActor->GetFName() == GetFName(); // editor or PIE instance of this pawn
	}
	if (!bHasSource)
	{
		Recorder->AddSourceForActor(this, true, false);
	}

	// The take asset path is resolved inside StartRecording from the (per-user) project settings, so point it at the
	// mocap folder only for this take and put the user's setting back afterwards.
	const FTakeRecorderParameters Saved = UTakeRecorderBlueprintLibrary::GetDefaultParameters();
	FTakeRecorderParameters MocapParams = Saved;
	MocapParams.Project.RootTakeSaveDir.Path = TakeSaveRoot;
	UTakeRecorderBlueprintLibrary::SetDefaultParameters(MocapParams);
	// Error toast on: StartRecording does not log why it failed.
	const bool bStarted = Recorder->StartRecording(false, true);
	UTakeRecorderBlueprintLibrary::SetDefaultParameters(Saved);
	UE_LOG(LogTer, Log, TEXT("TerVRMocapPawn: start recording %s (source %s; sequence %s, reviewing %d, other recorder active %d)"),
		bStarted ? TEXT("ok") : TEXT("failed"), bHasSource ? TEXT("existing") : TEXT("added"), *GetNameSafe(Recorder->GetLevelSequence()),
		Recorder->IsReviewing(), !bStarted && UTakeRecorder::GetActiveRecorder() != nullptr);
	Pulse(EControllerHand::Left, bStarted ? 0.4f : 0.05f);
#endif
}

void ATerVRMocapPawn::Pulse(EControllerHand Hand, float Duration)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}
	PC->SetHapticsByValue(1.f, 1.f, Hand);
	TWeakObjectPtr<APlayerController> WeakPC(PC);
	GetWorldTimerManager().SetTimer(Hand == EControllerHand::Left ? LeftHapticTimer : RightHapticTimer,
		[WeakPC, Hand]
		{
			if (APlayerController* Owner = WeakPC.Get())
			{
				Owner->SetHapticsByValue(0.f, 0.f, Hand);
			}
		}, Duration, false);
}

FTransform ATerVRMocapPawn::AnimBoneComponentSpace(const UAnimSequence* Anim, FName Bone) const
{
	const USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset();
	USkeleton* Skeleton = TerVRMocap::MeshSkeleton(Mesh);
	if (!Skeleton)
	{
		return FTransform::Identity;
	}
	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	FTransform Result = FTransform::Identity;
	for (int32 Index = RefSkeleton.FindBoneIndex(Bone); Index != INDEX_NONE; Index = RefSkeleton.GetParentIndex(Index))
	{
		Result = Result * SampleBaseBone(Anim, Index, Skeleton->GetSkeletonBoneIndexFromMeshBoneIndex(Mesh, Index), FAnimExtractContext(0.0));
	}
	return Result;
}

FTransform ATerVRMocapPawn::SampleBaseBone(const UAnimSequence* Anim, int32 MeshIndex, int32 SkeletonIndex, const FAnimExtractContext& Context) const
{
	const FReferenceSkeleton& RefSkeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	FTransform Local = RefSkeleton.GetRefBonePose()[MeshIndex];
	if (!Anim || SkeletonIndex == INDEX_NONE)
	{
		return Local;
	}
	FTransform Sampled;
	Anim->GetBoneTransform(Sampled, FSkeletonPoseBoneIndex(SkeletonIndex), Context, false);
	// The animations carry another body's proportions: take rotations only and keep this mesh's bone lengths,
	// except the root and the bones right under it (pelvis), whose movement is scaled to this mesh.
	Local.SetRotation(Sampled.GetRotation());
	if (RefSkeleton.GetParentIndex(MeshIndex) <= 0)
	{
		Local.SetTranslation(Sampled.GetTranslation() * HipScale);
	}
	return Local;
}

void ATerVRMocapPawn::CacheRig(URigHierarchy* Hierarchy)
{
	CachedHierarchy = Hierarchy;
	HeadIndex = Hierarchy->GetIndex(FRigElementKey(HeadBone, ERigElementType::Bone));
	HeadChain = HeadIndex != INDEX_NONE ? BuildChain(Hierarchy, HeadIndex, HeadChainLength) : TArray<int32>();
	RigBoneIndices.Reset();
	SkeletonBoneIndices.Reset();
	const USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset();
	USkeleton* Skeleton = TerVRMocap::MeshSkeleton(Mesh);
	if (!Skeleton)
	{
		return;
	}
	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	for (int32 Index = 0; Index < RefSkeleton.GetNum(); ++Index)
	{
		RigBoneIndices.Add(Hierarchy->GetIndex(FRigElementKey(RefSkeleton.GetBoneName(Index), ERigElementType::Bone)));
		SkeletonBoneIndices.Add(Skeleton->GetSkeletonBoneIndexFromMeshBoneIndex(Mesh, Index));
	}

	// hand <- lower arm <- upper arm <- clavicle, plus the twist bones hanging off each arm segment.
	auto BuildArm = [this, Hierarchy](FName HandName, FArm& Arm)
	{
		Arm = FArm();
		const FRigElementKey HandKey(HandName, ERigElementType::Bone);
		const FRigElementKey LowerKey = Hierarchy->GetFirstParent(HandKey);
		const FRigElementKey UpperKey = Hierarchy->GetFirstParent(LowerKey);
		const FRigElementKey ClavicleKey = Hierarchy->GetFirstParent(UpperKey);
		const int32 Indices[] = { Hierarchy->GetIndex(ClavicleKey), Hierarchy->GetIndex(UpperKey), Hierarchy->GetIndex(LowerKey), Hierarchy->GetIndex(HandKey) };
		if (Algo::Find(Indices, INDEX_NONE))
		{
			return;
		}
		Arm.Clavicle = Indices[0];
		Arm.UpperArm = Indices[1];
		Arm.LowerArm = Indices[2];
		Arm.Hand = Indices[3];

		const FVector Shoulder = Hierarchy->GetGlobalTransform(UpperKey, true).GetLocation();
		const FVector Elbow = Hierarchy->GetGlobalTransform(LowerKey, true).GetLocation();
		const FVector Wrist = Hierarchy->GetGlobalTransform(HandKey, true).GetLocation();
		Arm.Chain = BuildChain(Hierarchy, Arm.Hand, HandChainLength);

		auto CollectTwist = [Hierarchy](const FRigElementKey& Parent, const FVector& From, const FVector& To, TArray<FTwistBone>& Out)
		{
			const FVector Segment = To - From;
			for (const FRigElementKey& Child : Hierarchy->GetChildren(Parent))
			{
				if (Child.Type == ERigElementType::Bone && Child.Name.ToString().Contains(TEXT("twist")))
				{
					FTwistBone& Twist = Out.AddDefaulted_GetRef();
					Twist.Index = Hierarchy->GetIndex(Child);
					const FVector Position = Hierarchy->GetGlobalTransform(Child, true).GetLocation();
					Twist.Fraction = FMath::Clamp(FVector::DotProduct(Position - From, Segment) / FMath::Max(Segment.SizeSquared(), UE_KINDA_SMALL_NUMBER), 0.f, 1.f);
				}
			}
		};
		CollectTwist(UpperKey, Shoulder, Elbow, Arm.UpperTwist);
		CollectTwist(LowerKey, Elbow, Wrist, Arm.LowerTwist);
	};
	BuildArm(LeftHandBone, LeftArm);
	BuildArm(RightHandBone, RightArm);
}

void ATerVRMocapPawn::ApplyBasePose(URigHierarchy* Hierarchy, float DeltaTime, float HeadHeight)
{
	const USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset();
	if (!StandAnim || !Mesh || RigBoneIndices.Num() != Mesh->GetRefSkeleton().GetNum())
	{
		return;
	}

	// Head at standing height -> StandAnim, down at the sitting head height -> SitAnim, in between -> blend.
	const float Range = StandHeadHeight - SitHeadHeight;
	const float TargetAlpha = SitAnim && Range > 1.f ? FMath::Clamp((StandHeadHeight - HeadHeight) / Range, 0.f, 1.f) : 0.f;
	SitAlpha = FMath::FInterpTo(SitAlpha, TargetAlpha, DeltaTime, SitBlendSpeed);
	StandTime = FMath::Fmod(StandTime + DeltaTime, FMath::Max(StandAnim->GetPlayLength(), UE_KINDA_SMALL_NUMBER));
	SitTime = SitAnim ? FMath::Fmod(SitTime + DeltaTime, FMath::Max(SitAnim->GetPlayLength(), UE_KINDA_SMALL_NUMBER)) : 0.0;
	const bool bBlendSit = SitAnim && SitAlpha > UE_KINDA_SMALL_NUMBER;

	const FAnimExtractContext StandContext(StandTime, false, {}, true);
	const FAnimExtractContext SitContext(SitTime, false, {}, true);
	for (int32 Index = 0; Index < RigBoneIndices.Num(); ++Index)
	{
		if (RigBoneIndices[Index] == INDEX_NONE)
		{
			continue;
		}
		FTransform Pose = SampleBaseBone(StandAnim, Index, SkeletonBoneIndices[Index], StandContext);
		if (bBlendSit)
		{
			Pose.BlendWith(SampleBaseBone(SitAnim, Index, SkeletonBoneIndices[Index], SitContext), SitAlpha);
		}
		Hierarchy->SetLocalTransform(RigBoneIndices[Index], Pose);
	}

	// Remember the base pose of the arm bones; the post-solve pass measures the IK's change against it.
	for (FArm* Arm : { &LeftArm, &RightArm })
	{
		if (Arm->Hand == INDEX_NONE)
		{
			continue;
		}
		Arm->UpperArmBase = Hierarchy->GetLocalTransform(Arm->UpperArm);
		Arm->HandBase = Hierarchy->GetLocalTransform(Arm->Hand);
		for (FTwistBone& Twist : Arm->UpperTwist)
		{
			Twist.Base = Hierarchy->GetLocalTransform(Twist.Index);
		}
		for (FTwistBone& Twist : Arm->LowerTwist)
		{
			Twist.Base = Hierarchy->GetLocalTransform(Twist.Index);
		}
	}
}

FTransform ATerVRMocapPawn::FitHandTarget(URigHierarchy* Hierarchy, FArm& Arm, const FTransform& WorldTarget, const FVector& HeadTarget) const
{
	if (Arm.Hand == INDEX_NONE)
	{
		return WorldTarget;
	}
	// Rig space == Body component space.
	const FTransform& BodyWorld = Body->GetComponentTransform();
	FTransform Target = WorldTarget.GetRelativeTransform(BodyWorld);
	FVector Shoulder = Hierarchy->GetGlobalTransform(Arm.UpperArm).GetLocation();

	// Chain length of this mesh in the current pose (the rig's initial pose may come from a mesh with other proportions).
	Arm.Reach = 0.f;
	for (int32 Link = 1; Link < Arm.Chain.Num(); ++Link)
	{
		Arm.Reach += FVector::Dist(Hierarchy->GetGlobalTransform(Arm.Chain[Link - 1]).GetLocation(), Hierarchy->GetGlobalTransform(Arm.Chain[Link]).GetLocation());
	}

	// Both shoulders hang off the head target with their own body size; the user's shoulder->hand becomes Ellie's, scaled.
	if (bProportionalArms && HeadIndex != INDEX_NONE)
	{
		const FVector HeadToShoulder = Shoulder - Hierarchy->GetGlobalTransform(HeadIndex).GetLocation();
		const FVector UserShoulder = HeadTarget + HeadToShoulder * UserTorsoScale;
		Target.SetLocation(HeadTarget + HeadToShoulder + (Target.GetLocation() - UserShoulder) / UserArmScale);
	}

	// Let the shoulder lead a little toward where the hand is going, more the further it reaches (unless the chain turns it anyway).
	if (ClavicleFollow > 0.f && !Arm.Chain.Contains(Arm.Clavicle))
	{
		FTransform Clavicle = Hierarchy->GetGlobalTransform(Arm.Clavicle);
		const FVector Out = Shoulder - Clavicle.GetLocation();
		const FVector ToTarget = Target.GetLocation() - Shoulder;
		const float Pull = ClavicleFollow * FMath::Clamp(ToTarget.Size() / FMath::Max(Arm.Reach, 1.f), 0.f, 1.f);
		const FVector Desired = Out + ToTarget.GetSafeNormal() * Out.Size() * Pull;
		Clavicle.SetRotation(FQuat::FindBetweenVectors(Out, Desired) * Clavicle.GetRotation());
		Hierarchy->SetGlobalTransform(Arm.Clavicle, Clavicle);
		Shoulder = Hierarchy->GetGlobalTransform(Arm.UpperArm).GetLocation();
	}

	// Keep the target between the folded and the stretched limit of the chain, measured from its (fixed) root.
	const FVector Root = Hierarchy->GetGlobalTransform(Arm.Chain[0]).GetLocation();
	const FVector ToTarget = Target.GetLocation() - Root;
	const double Distance = ToTarget.Size();
	const double Clamped = FMath::Clamp(Distance, Arm.Reach * MinReach, Arm.Reach * MaxReach);
	if (Clamped != Distance)
	{
		// A target right on the root has no direction: push it out along the hand's current direction.
		const FVector Direction = Distance > UE_KINDA_SMALL_NUMBER ? ToTarget / Distance
			: (Hierarchy->GetGlobalTransform(Arm.Hand).GetLocation() - Root).GetSafeNormal();
		Target.SetLocation(Root + Direction * Clamped);
	}
	return Target;
}

TArray<int32> ATerVRMocapPawn::BuildChain(const URigHierarchy* Hierarchy, int32 End, int32 Length)
{
	TArray<int32> Chain = { End };
	for (int32 Parent = Hierarchy->GetFirstParent(End); Parent != INDEX_NONE && Chain.Num() <= Length; Parent = Hierarchy->GetFirstParent(Parent))
	{
		Chain.Insert(Parent, 0);
	}
	return Chain;
}

void ATerVRMocapPawn::SolveChain(URigHierarchy* Hierarchy, const TArray<int32>& Chain, const FTransform& Target, const FVector& PoleHint)
{
	const int32 Num = Chain.Num();
	if (Num < 2)
	{
		return;
	}

	// FABRIK on the joint positions with the root fixed: every step keeps each bone's length exactly.
	TArray<FVector, TInlineAllocator<12>> Points;
	TArray<double, TInlineAllocator<12>> Lengths;
	for (int32 Index = 0; Index < Num; ++Index)
	{
		Points.Add(Hierarchy->GetGlobalTransform(Chain[Index]).GetLocation());
		if (Index > 0)
		{
			Lengths.Add(FVector::Dist(Points[Index - 1], Points[Index]));
		}
	}
	const FVector Root = Points[0];
	const FVector Goal = Target.GetLocation();

	// A (nearly) straight chain has no bend direction; give the middle joints one so a closer target bends it the natural way.
	const FVector Line = (Points.Last() - Root).GetSafeNormal();
	for (int32 Index = 1; Index < Num - 1; ++Index)
	{
		const FVector Offset = Points[Index] - Root;
		if ((Offset - Line * (Offset | Line)).Size() < Lengths[Index - 1] * 0.05)
		{
			Points[Index] += PoleHint * Lengths[Index - 1] * 0.1;
		}
	}

	double Total = 0.0;
	for (const double Length : Lengths)
	{
		Total += Length;
	}
	if (FVector::Dist(Root, Goal) >= Total)
	{
		const FVector Direction = (Goal - Root).GetSafeNormal();
		for (int32 Index = 1; Index < Num; ++Index)
		{
			Points[Index] = Points[Index - 1] + Direction * Lengths[Index - 1];
		}
	}
	else
	{
		for (int32 Iteration = 0; Iteration < 16 && FVector::DistSquared(Points.Last(), Goal) > 0.01; ++Iteration)
		{
			Points.Last() = Goal;
			for (int32 Index = Num - 2; Index >= 0; --Index)
			{
				Points[Index] = Points[Index + 1] + (Points[Index] - Points[Index + 1]).GetSafeNormal() * Lengths[Index];
			}
			Points[0] = Root;
			for (int32 Index = 1; Index < Num; ++Index)
			{
				Points[Index] = Points[Index - 1] + (Points[Index] - Points[Index - 1]).GetSafeNormal() * Lengths[Index - 1];
			}
		}
	}

	// Turn each bone (children follow) so its child joint lands on the solved point: rotation only, local offsets untouched.
	for (int32 Index = 0; Index < Num - 1; ++Index)
	{
		FTransform Bone = Hierarchy->GetGlobalTransform(Chain[Index]);
		const FVector From = Hierarchy->GetGlobalTransform(Chain[Index + 1]).GetLocation() - Bone.GetLocation();
		const FVector To = Points[Index + 1] - Bone.GetLocation();
		Bone.SetRotation((FQuat::FindBetweenVectors(From, To) * Bone.GetRotation()).GetNormalized());
		Hierarchy->SetGlobalTransform(Chain[Index], Bone);
	}
	FTransform End = Hierarchy->GetGlobalTransform(Chain.Last());
	End.SetRotation(Target.GetRotation());
	Hierarchy->SetGlobalTransform(Chain.Last(), End);
}

void ATerVRMocapPawn::RelaxArm(URigHierarchy* Hierarchy, const FArm& Arm) const
{
	if (Arm.Hand == INDEX_NONE)
	{
		return;
	}
	const FVector Axis = FVector::XAxisVector; // mannequin arm bones point down X

	// Wrist: clamp bend and roll against the base pose, then carry the roll along the forearm twist bones.
	FTransform Hand = Hierarchy->GetLocalTransform(Arm.Hand);
	FQuat Swing, Twist;
	(Arm.HandBase.GetRotation().Inverse() * Hand.GetRotation()).ToSwingTwist(Axis, Swing, Twist);
	const float MaxSwing = FMath::DegreesToRadians(MaxWristSwing);
	const float SwingAngle = Swing.GetAngle();
	if (SwingAngle > MaxSwing)
	{
		Swing = FQuat::Slerp(FQuat::Identity, Swing, MaxSwing / SwingAngle);
	}
	const float TwistLimit = FMath::DegreesToRadians(MaxWristTwist);
	const float TwistAngle = FMath::Clamp(FMath::UnwindRadians(Twist.GetTwistAngle(Axis)), -TwistLimit, TwistLimit);
	Hand.SetRotation(Arm.HandBase.GetRotation() * Swing * FQuat(Axis, TwistAngle));
	Hierarchy->SetLocalTransform(Arm.Hand, Hand);
	for (const FTwistBone& Bone : Arm.LowerTwist)
	{
		FTransform Local = Bone.Base;
		Local.SetRotation(FQuat(Axis, TwistAngle * Bone.Fraction) * Bone.Base.GetRotation());
		Hierarchy->SetLocalTransform(Bone.Index, Local);
	}

	// Upper arm: the shoulder end shouldn't roll with the arm, so counter-roll the twist bones near it.
	FQuat UpperSwing, UpperTwist;
	(Arm.UpperArmBase.GetRotation().Inverse() * Hierarchy->GetLocalTransform(Arm.UpperArm).GetRotation()).ToSwingTwist(Axis, UpperSwing, UpperTwist);
	const float UpperAngle = FMath::UnwindRadians(UpperTwist.GetTwistAngle(Axis));
	for (const FTwistBone& Bone : Arm.UpperTwist)
	{
		FTransform Local = Bone.Base;
		Local.SetRotation(FQuat(Axis, -UpperAngle * (1.f - Bone.Fraction)) * Bone.Base.GetRotation());
		Hierarchy->SetLocalTransform(Bone.Index, Local);
	}
}

void ATerVRMocapPawn::HandlePreForwardsSolve(UControlRigComponent* Component)
{
	URigHierarchy* Hierarchy = Component->GetControlRig() ? Component->GetControlRig()->GetHierarchy() : nullptr;
	if (!Hierarchy)
	{
		return;
	}
	if (Hierarchy != CachedHierarchy)
	{
		CacheRig(Hierarchy);
	}
	const float DeltaTime = GetWorld()->GetDeltaSeconds();
	if (!bCalibrated)
	{
		ApplyBasePose(Hierarchy, DeltaTime, StandHeadHeight);
		return;
	}

	// B held: Ellie moves with the right controller as if pinned to it.
	if (bDragging)
	{
		SetAvatarOffset(DragStartAvatarOffset + RightController->GetRelativeLocation() - DragStartController);
	}

	const FTransform Shift(VROrigin->GetComponentTransform().TransformVector(AvatarOffset));
	const FTransform Head = HeadOffset * TerVRMocap::HMDWorld(VROrigin, Camera) * Shift;
	const FTransform Left = (LeftHandPin.IsSet() ? LeftHandPin.GetValue() : LeftHandOffset * LeftController->GetComponentTransform()) * Shift;
	const FTransform Right = (RightHandPin.IsSet() ? RightHandPin.GetValue() : RightHandOffset * RightController->GetComponentTransform()) * Shift;

	// Rig space == Body component space. Head chain first: it moves the shoulders the arm chains hang from.
	const FTransform HeadLocal = Head.GetRelativeTransform(Body->GetComponentTransform());
	ApplyBasePose(Hierarchy, DeltaTime, HeadLocal.GetLocation().Z);
	SolveChain(Hierarchy, HeadChain, HeadLocal, FVector::YAxisVector);
	// Meshes face +Y: elbows bend backward and down.
	const FVector ElbowPole = FVector(0.0, -1.0, -0.5).GetSafeNormal();
	if (LeftArm.Hand != INDEX_NONE)
	{
		SolveChain(Hierarchy, LeftArm.Chain, FitHandTarget(Hierarchy, LeftArm, Left, HeadLocal.GetLocation()), ElbowPole);
	}
	if (RightArm.Hand != INDEX_NONE)
	{
		SolveChain(Hierarchy, RightArm.Chain, FitHandTarget(Hierarchy, RightArm, Right, HeadLocal.GetLocation()), ElbowPole);
	}
}

void ATerVRMocapPawn::HandlePostForwardsSolve(UControlRigComponent* Component)
{
	URigHierarchy* Hierarchy = Component->GetControlRig() ? Component->GetControlRig()->GetHierarchy() : nullptr;
	// The arm bases are only valid when this frame's base pose was applied.
	if (!Hierarchy || Hierarchy != CachedHierarchy || !StandAnim || !bCalibrated)
	{
		return;
	}
	RelaxArm(Hierarchy, LeftArm);
	RelaxArm(Hierarchy, RightArm);
}
