#pragma once

#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "TerVRMocapPawn.generated.h"

struct FAnimExtractContext;
struct FInputActionValue;
class UAnimSequence;
class UCameraComponent;
class UControlRigComponent;
class URigHierarchy;
class UInputAction;
class UInputMappingContext;
class UMotionControllerComponent;
class USkeletalMeshComponent;

/**
 * Editor-side VR mocap rig for cinematics. Run it with VR Preview and record the Body component with Take Recorder.
 * Before each forwards solve of the Control Rig on Body, the HMD and motion controllers turn the head / hand bone chains
 * (rotation only, bone lengths fixed); the rig writes the result to Body.
 * Calibrate (keyboard C, or tap B) while holding the mesh's reference pose to bind the devices to the bones.
 * Touch controls: B tap = recalibrate body/head, B hold + move right controller = drag Ellie as if pinned to the controller,
 * grip hold = pin that hand of Ellie in place; release to keep the new controller-to-hand offset. Y (or X) = Take Recorder start/stop.
 * A = first person -> front third person -> back third person. Left stick = move, right stick = snap turn.
 */
UCLASS(Blueprintable)
class TERGAME_API ATerVRMocapPawn : public APawn
{
	GENERATED_BODY()

public:
	ATerVRMocapPawn();

	/** Places Body so its head bone sits at the HMD, then stores device-to-bone rotation offsets. */
	UFUNCTION(BlueprintCallable, Category="VR Mocap")
	void Calibrate();

	/** First person -> front third person -> back third person (whole body in view). */
	UFUNCTION(BlueprintCallable, Category="VR Mocap")
	void CycleView();

protected:
	virtual void BeginPlay() override;
	virtual void PawnClientRestart() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UFUNCTION()
	void HandlePreForwardsSolve(UControlRigComponent* Component);

	/** Spreads wrist / upper arm roll over the twist bones and limits the wrist after the IK. */
	UFUNCTION()
	void HandlePostForwardsSolve(UControlRigComponent* Component);

	UPROPERTY(VisibleAnywhere, Category="VR Mocap")
	TObjectPtr<USceneComponent> VROrigin;

	/** Camera parent: identity in first person, moved so the camera looks at Ellie in third person. Tracking stays on VROrigin. */
	UPROPERTY(VisibleAnywhere, Category="VR Mocap")
	TObjectPtr<USceneComponent> ViewRoot;

	UPROPERTY(VisibleAnywhere, Category="VR Mocap")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, Category="VR Mocap")
	TObjectPtr<UMotionControllerComponent> LeftController;

	UPROPERTY(VisibleAnywhere, Category="VR Mocap")
	TObjectPtr<UMotionControllerComponent> RightController;

	UPROPERTY(VisibleAnywhere, Category="VR Mocap")
	TObjectPtr<USkeletalMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category="VR Mocap")
	TObjectPtr<UControlRigComponent> Rig;

	/** Must also be listed in Enhanced Input's Default Mapping Contexts, or OpenXR never binds the Touch controllers. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Input")
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(EditAnywhere, Category="VR Mocap|Input")
	TObjectPtr<UInputAction> CalibrateAction;

	/** Right B: tap to recalibrate body/head, hold and move the right controller to drag Ellie. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Input")
	TObjectPtr<UInputAction> HeadDragAction;

	/** Left grip: hold to pin Ellie's left hand, release to keep the new offset. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Input")
	TObjectPtr<UInputAction> LeftArmAction;

	/** Right grip: same for the right hand. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Input")
	TObjectPtr<UInputAction> RightArmAction;

	/** Left Y / X: start / stop Take Recorder with the panel's current sources (editor only). */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Input")
	TObjectPtr<UInputAction> RecordAction;

	/** Right A: cycle the camera view. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Input")
	TObjectPtr<UInputAction> CameraAction;

	/** Left stick (Axis2D): move along the view direction. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Input")
	TObjectPtr<UInputAction> MoveAction;

	/** Right stick X (Axis1D): snap turn around the head. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Input")
	TObjectPtr<UInputAction> TurnAction;

	/** Take Recorder root folder used for takes started from this pawn (the project setting is restored afterwards). */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Record")
	FString TakeSaveRoot = TEXT("/Game/Ter/Cinematic/VRMocap/Takes");

	/** Distance (cm) of the third person camera from Ellie. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|View")
	float ThirdPersonDistance = 220.f;

	UPROPERTY(EditAnywhere, Category="VR Mocap|View")
	float MoveSpeed = 150.f;

	UPROPERTY(EditAnywhere, Category="VR Mocap|View")
	float SnapTurnAngle = 30.f;

	/** Stick deflection below this is ignored. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|View")
	float StickDeadZone = 0.2f;

	/** 0 = first person, 1 = front third person, 2 = back third person. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category="VR Mocap|View")
	int32 ViewMode = 0;

	/** Bones above the head that turn so the head reaches the HMD (neck first, then spine). They only rotate; bone lengths never change. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Rig", meta=(ClampMin="1", ClampMax="10"))
	int32 HeadChainLength = 4;

	/** Bones above each hand that turn so the hand reaches its controller: 2 = forearm + upper arm, 3 = also the clavicle. Rotation only. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Rig", meta=(ClampMin="2", ClampMax="10"))
	int32 HandChainLength = 2;

	UPROPERTY(EditAnywhere, Category="VR Mocap|Rig")
	FName HeadBone = TEXT("head");

	UPROPERTY(EditAnywhere, Category="VR Mocap|Rig")
	FName LeftHandBone = TEXT("hand_l");

	UPROPERTY(EditAnywhere, Category="VR Mocap|Rig")
	FName RightHandBone = TEXT("hand_r");

	/** Head bone position relative to the HMD (camera space, cm). The eyes sit in front of and above the head joint. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Calibration")
	FVector HeadFromHMD = FVector(-8.0, 0.0, -10.0);

	/** Wrist position relative to each controller's grip pose (controller space, cm). */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Calibration")
	FVector LeftWristFromGrip = FVector(-7.0, 0.0, 0.0);

	UPROPERTY(EditAnywhere, Category="VR Mocap|Calibration")
	FVector RightWristFromGrip = FVector(-7.0, 0.0, 0.0);

	/** Skeletal meshes face +Y; this yaw turns Body so it faces the HMD's forward (+X). */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Calibration")
	float MeshYawOffset = -90.f;

	/** B releases that moved the right controller less than this (cm) count as a tap (recalibrate) instead of a drag. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Calibration")
	float DragTapDistance = 3.f;

	UPROPERTY(VisibleInstanceOnly, Transient, Category="VR Mocap|Calibration")
	bool bCalibrated = false;

	/** Offset of Ellie (body and all targets) from the calibrated placement in VROrigin space, set by B-dragging. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category="VR Mocap|Calibration")
	FVector AvatarOffset = FVector::ZeroVector;

	/** Base pose under the IK while the head is at standing height (looped). */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Pose")
	TObjectPtr<UAnimSequence> StandAnim;

	/** Base pose once the head is down at this animation's head height (looped); heights in between blend the two. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Pose")
	TObjectPtr<UAnimSequence> SitAnim;

	/** How quickly (1/s) the stand/sit blend follows the head height. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Pose")
	float SitBlendSpeed = 6.f;

	UPROPERTY(VisibleInstanceOnly, Transient, Category="VR Mocap|Pose")
	float SitAlpha = 0.f;

	/** Hand targets are kept within this fraction of the arm chain's length (from the chain's root), however they were mapped. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Arms", meta=(ClampMin="0.5", ClampMax="1"))
	float MaxReach = 0.98f;

	/** ...and at least this fraction away, so the arm never folds into itself. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Arms", meta=(ClampMin="0", ClampMax="0.9"))
	float MinReach = 0.25f;

	/** How much the clavicle turns toward the hand target before the IK (0 = never, 1 = strongly). Only when the chain stops below it. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Arms", meta=(ClampMin="0", ClampMax="1"))
	float ClavicleFollow = 0.3f;

	/** Map each hand relative to the user's shoulder, scaled to Ellie's arm (measured at Calibrate), instead of 1:1 world positions. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Arms")
	bool bProportionalArms = true;

	/** User / Ellie arm length and head-to-shoulder size, fitted from the reference pose at Calibrate. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category="VR Mocap|Arms")
	float UserArmScale = 1.f;

	UPROPERTY(VisibleInstanceOnly, Transient, Category="VR Mocap|Arms")
	float UserTorsoScale = 1.f;

	/** Wrist limits relative to the base pose (degrees): bend and roll beyond these would tear the wrist skin. */
	UPROPERTY(EditAnywhere, Category="VR Mocap|Arms")
	float MaxWristSwing = 80.f;

	UPROPERTY(EditAnywhere, Category="VR Mocap|Arms")
	float MaxWristTwist = 120.f;

private:
	struct FTwistBone
	{
		int32 Index = INDEX_NONE;
		float Fraction = 0.f; // position along the parent bone: 0 = its joint, 1 = the next joint
		FTransform Base;      // local transform in the base pose (this frame)
	};

	struct FArm
	{
		int32 Clavicle = INDEX_NONE;
		int32 UpperArm = INDEX_NONE;
		int32 LowerArm = INDEX_NONE;
		int32 Hand = INDEX_NONE;
		TArray<int32> Chain; // HandChainLength parents + the hand, root first
		float Reach = 0.f;   // summed bone lengths of Chain
		FTransform UpperArmBase;
		FTransform HandBase;
		TArray<FTwistBone> UpperTwist;
		TArray<FTwistBone> LowerTwist;
	};

	/** Rig bone index per mesh bone, the matching skeleton bone index, and the arm chains. Built on the first solve. */
	void CacheRig(URigHierarchy* Hierarchy);
	void ApplyBasePose(URigHierarchy* Hierarchy, float DeltaTime, float HeadHeight);
	/** Rig-space hand target: proportional mapping, clavicle lead, then clamped between MinReach and MaxReach of the chain. */
	FTransform FitHandTarget(URigHierarchy* Hierarchy, FArm& Arm, const FTransform& WorldTarget, const FVector& HeadTarget) const;
	/** Turns the bones of Chain (root first) so its last bone lands on Target, which then takes Target's rotation. Lengths are kept. */
	static void SolveChain(URigHierarchy* Hierarchy, const TArray<int32>& Chain, const FTransform& Target, const FVector& PoleHint);
	/** Bone index plus Length parents above it, root first (stops at the top of the hierarchy). */
	static TArray<int32> BuildChain(const URigHierarchy* Hierarchy, int32 End, int32 Length);
	/** Fits UserArmScale / UserTorsoScale from the devices while the user holds the reference pose. */
	void MeasureUser();
	void RelaxArm(URigHierarchy* Hierarchy, const FArm& Arm) const;
	/** Component-space transform of a bone at time 0 of an animation (falls back to the reference pose). */
	FTransform AnimBoneComponentSpace(const UAnimSequence* Anim, FName Bone) const;
	/** Local base-pose transform of a mesh bone from an animation: its rotation, this mesh's bone length. */
	FTransform SampleBaseBone(const UAnimSequence* Anim, int32 MeshIndex, int32 SkeletonIndex, const FAnimExtractContext& Context) const;

	/** Places Body under the HMD facing its yaw and rebinds the head; keeps hand offsets. */
	bool CalibrateBody();
	void SetAvatarOffset(const FVector& NewOffset);

	void StartHeadDrag();
	void EndHeadDrag();
	void StartLeftArm();
	void EndLeftArm();
	void StartRightArm();
	void EndRightArm();
	void PinHand(const USceneComponent* Device, const FTransform& Offset, TOptional<FTransform>& Pin) const;
	void ReleaseHand(const USceneComponent* Device, FTransform& Offset, TOptional<FTransform>& Pin, EControllerHand Hand);
	void ToggleRecording();
	void Pulse(EControllerHand Hand, float Duration);
	void Move(const FInputActionValue& Value);
	void Turn(const FInputActionValue& Value);
	void ArmTurn() { bTurnArmed = true; }

	/** Rig the caches below were built for (rebuilt when the Control Rig recreates its hierarchy). */
	TWeakObjectPtr<URigHierarchy> CachedHierarchy;
	int32 HeadIndex = INDEX_NONE;
	TArray<int32> HeadChain;
	TArray<int32> RigBoneIndices;
	TArray<int32> SkeletonBoneIndices;
	FArm LeftArm;
	FArm RightArm;
	double StandTime = 0.0;
	double SitTime = 0.0;
	float HipScale = 1.f;
	float StandHeadHeight = 0.f;
	float SitHeadHeight = 0.f;

	bool bTurnArmed = true;

	/** Device-local offsets: bone target = Offset * device world transform (+ AvatarOffset). */
	FTransform HeadOffset;
	FTransform LeftHandOffset;
	FTransform RightHandOffset;

	/** Hand targets (without AvatarOffset) frozen while the grip is held. */
	TOptional<FTransform> LeftHandPin;
	TOptional<FTransform> RightHandPin;

	bool bDragging = false;
	FVector DragStartController = FVector::ZeroVector;
	FVector DragStartAvatarOffset = FVector::ZeroVector;

	FTimerHandle LeftHapticTimer;
	FTimerHandle RightHapticTimer;
};
