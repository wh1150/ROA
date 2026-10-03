#include "Camera/TerCameraComponent.h"

#include "Camera/TerCameraMode.h"
#include "Camera/TerCameraMode_Shoulder.h"
#include "Camera/TerCameraTags.h"
#include "Curves/CurveFloat.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/TerPlayerTags.h"

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs CCmdTerSetCombatState(
	TEXT("Ter.Debug.SetCombatState"),
	TEXT("Broadcasts a combat state message for the first local player's pawn until a combat component sends it. Usage: Ter.Debug.SetCombatState 0|1"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
		if (!Pawn || !UGameplayMessageSubsystem::HasInstance(World))
		{
			return;
		}

		FTerCombatStateMessage Message;
		Message.Instigator = Pawn;
		Message.bInCombat = Args.IsEmpty() || Args[0].ToBool();

		UGameplayMessageSubsystem::Get(World).BroadcastMessage(TerPlayerTags::Message_CombatState, Message);
	}));
#endif

UTerCameraComponent::UTerCameraComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultCameraModeClass = UTerCameraMode_Shoulder::StaticClass();
	DefaultProfileTag = TerCameraTags::Profile_NonCombat;
	CombatProfileTag = TerCameraTags::Profile_Combat;
}

void UTerCameraComponent::OnRegister()
{
	Super::OnRegister();

	if (!CameraModeStack)
	{
		CameraModeStack = NewObject<UTerCameraModeStack>(this);
	}
}

void UTerCameraComponent::BeginPlay()
{
	Super::BeginPlay();

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		CombatStateListener = UGameplayMessageSubsystem::Get(this).RegisterListener(TerPlayerTags::Message_CombatState, this, &ThisClass::OnCombatStateMessage);
	}
}

void UTerCameraComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CombatStateListener.Unregister();

	Super::EndPlay(EndPlayReason);
}

FTerCameraRequestHandle UTerCameraComponent::PushCameraRequest(TSubclassOf<UTerCameraMode> ModeClass, FGameplayTag ProfileTag, int32 Priority)
{
	FTerCameraRequest& Request = CameraRequests.AddDefaulted_GetRef();
	Request.ModeClass = ModeClass ? ModeClass : DefaultCameraModeClass;
	Request.ProfileTag = ProfileTag;
	Request.Priority = Priority;
	Request.Id = NextRequestId++;

	FTerCameraRequestHandle Handle;
	Handle.Id = Request.Id;
	return Handle;
}

void UTerCameraComponent::RemoveCameraRequest(FTerCameraRequestHandle& Handle)
{
	if (Handle.IsValid())
	{
		CameraRequests.RemoveAll([Id = Handle.Id](const FTerCameraRequest& Request) { return Request.Id == Id; });
	}

	Handle.Reset();
}

const FTerCameraRequest* UTerCameraComponent::FindTopRequest() const
{
	const FTerCameraRequest* TopRequest = nullptr;

	for (const FTerCameraRequest& Request : CameraRequests)
	{
		// Ids increase with each push, so a higher id breaks priority ties in favor of the newest request.
		if (!TopRequest || Request.Priority > TopRequest->Priority || (Request.Priority == TopRequest->Priority && Request.Id > TopRequest->Id))
		{
			TopRequest = &Request;
		}
	}

	return TopRequest;
}

FGameplayTag UTerCameraComponent::GetProfileTagForMode(TSubclassOf<UTerCameraMode> ModeClass) const
{
	const FTerCameraRequest* BestRequest = nullptr;

	for (const FTerCameraRequest& Request : CameraRequests)
	{
		if (Request.ModeClass == ModeClass
			&& (!BestRequest || Request.Priority > BestRequest->Priority || (Request.Priority == BestRequest->Priority && Request.Id > BestRequest->Id)))
		{
			BestRequest = &Request;
		}
	}

	if (BestRequest)
	{
		return BestRequest->ProfileTag;
	}

	return (ModeClass == DefaultCameraModeClass) ? DefaultProfileTag : FGameplayTag();
}

void UTerCameraComponent::UpdateCameraModes()
{
	const FTerCameraRequest* TopRequest = FindTopRequest();
	CameraModeStack->PushCameraMode(TopRequest ? TopRequest->ModeClass : DefaultCameraModeClass);
}

void UTerCameraComponent::UpdateLookInputDelta(const APlayerController* PlayerController)
{
	// The camera writes the control rotation every evaluated frame, so anything that changed it
	// since then (the look bindings) is this frame's look input. Skipped frames (for example while
	// a cinematic owns the view target) reset the baseline instead of producing a large jump.
	const bool bContinuous = PlayerController && (GFrameCounter - LastViewFrame) <= 1;
	LookInputDelta = bContinuous ? (PlayerController->GetControlRotation() - LastControlRotation).GetNormalized() : FRotator::ZeroRotator;
	LastViewFrame = GFrameCounter;
}

float UTerCameraComponent::UpdateSpeedFieldOfViewOffset(float DeltaTime)
{
	const AActor* TargetActor = GetTargetActor();
	const float TargetOffset = (SpeedFieldOfViewCurve && TargetActor)
		? SpeedFieldOfViewCurve->GetFloatValue(static_cast<float>(TargetActor->GetVelocity().Size2D()))
		: 0.0f;

	SpeedFieldOfViewOffset = (SpeedFieldOfViewInterpSpeed > 0.0f)
		? FMath::FInterpTo(SpeedFieldOfViewOffset, TargetOffset, DeltaTime, SpeedFieldOfViewInterpSpeed)
		: TargetOffset;

	return SpeedFieldOfViewOffset;
}

void UTerCameraComponent::GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	check(CameraModeStack);

	const APawn* TargetPawn = Cast<APawn>(GetTargetActor());
	APlayerController* PlayerController = TargetPawn ? TargetPawn->GetController<APlayerController>() : nullptr;

	UpdateLookInputDelta(PlayerController);
	UpdateCameraModes();

	FTerCameraModeView CameraModeView;
	if (!CameraModeStack->EvaluateStack(DeltaTime, CameraModeView))
	{
		Super::GetCameraView(DeltaTime, DesiredView);
		return;
	}

	// Keep the controller in sync with the view so movement input stays camera relative.
	if (PlayerController)
	{
		PlayerController->SetControlRotation(CameraModeView.ControlRotation);
		LastControlRotation = PlayerController->GetControlRotation();
	}

	CameraModeView.FieldOfView += UpdateSpeedFieldOfViewOffset(DeltaTime);

	SetWorldLocationAndRotation(CameraModeView.Location, CameraModeView.Rotation);
	FieldOfView = CameraModeView.FieldOfView;

	DesiredView.Location = CameraModeView.Location;
	DesiredView.Rotation = CameraModeView.Rotation;
	DesiredView.FOV = CameraModeView.FieldOfView;
	DesiredView.OrthoWidth = OrthoWidth;
	DesiredView.OrthoNearClipPlane = OrthoNearClipPlane;
	DesiredView.OrthoFarClipPlane = OrthoFarClipPlane;
	DesiredView.AspectRatio = AspectRatio;
	DesiredView.bConstrainAspectRatio = bConstrainAspectRatio;
	DesiredView.bUseFieldOfViewForLOD = bUseFieldOfViewForLOD;
	DesiredView.ProjectionMode = ProjectionMode;

	DesiredView.PostProcessBlendWeight = PostProcessBlendWeight;
	if (PostProcessBlendWeight > 0.0f)
	{
		DesiredView.PostProcessSettings = PostProcessSettings;
	}
}

void UTerCameraComponent::OnCombatStateMessage(FGameplayTag Channel, const FTerCombatStateMessage& Message)
{
	if (Message.Instigator != GetOwner())
	{
		return;
	}

	if (Message.bInCombat && !CombatProfileRequest.IsValid())
	{
		CombatProfileRequest = PushCameraRequest(DefaultCameraModeClass, CombatProfileTag, CombatProfilePriority);
	}
	else if (!Message.bInCombat)
	{
		RemoveCameraRequest(CombatProfileRequest);
	}
}

void UTerCameraComponent::DrawDebug(UCanvas* Canvas) const
{
	check(Canvas);

	FDisplayDebugManager& DisplayDebugManager = Canvas->DisplayDebugManager;
	DisplayDebugManager.SetFont(GEngine->GetSmallFont());
	DisplayDebugManager.SetDrawColor(FColor::Yellow);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("TerCameraComponent: %s"), *GetNameSafe(GetTargetActor())));

	DisplayDebugManager.SetDrawColor(FColor::White);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   Location: %s"), *GetComponentLocation().ToCompactString()));
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   Rotation: %s"), *GetComponentRotation().ToCompactString()));
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   FOV: %f (speed offset %f)"), FieldOfView, SpeedFieldOfViewOffset));

	for (const FTerCameraRequest& Request : CameraRequests)
	{
		DisplayDebugManager.DrawString(FString::Printf(TEXT("   Request %d: %s [%s] priority %d"),
			Request.Id, *GetNameSafe(Request.ModeClass.Get()), *Request.ProfileTag.ToString(), Request.Priority));
	}

	CameraModeStack->DrawDebug(Canvas);
}
