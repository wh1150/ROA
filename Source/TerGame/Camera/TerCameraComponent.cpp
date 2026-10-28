#include "Camera/TerCameraComponent.h"

#include "Camera/TerCameraMessages.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Camera/Mode/TerCameraMode_Shoulder.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerCharacter.h"
#include "Curves/CurveFloat.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Interaction/TerRestTypes.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerActionStateMessage.h"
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
	ZoomArmLengthMultipliers = { 0.6f, 1.0f, 1.4f };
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

	ZoomStep = ZoomArmLengthMultipliers.IsEmpty()
		? INDEX_NONE
		: FMath::Clamp(DefaultZoomStep, 0, ZoomArmLengthMultipliers.Num() - 1);
	ZoomArmLengthMultiplier = GetTargetZoomArmLengthMultiplier();

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& MessageSubsystem = UGameplayMessageSubsystem::Get(this);
		CombatStateListener = MessageSubsystem.RegisterListener(TerPlayerTags::Message_CombatState, this, &ThisClass::OnCombatStateMessage);
		ActionStateListener = MessageSubsystem.RegisterListener(TerPlayerTags::Message_Player_ActionStateChanged, this, &ThisClass::OnActionStateMessage);
		RestPresentationListener = MessageSubsystem.RegisterListener(TerPlayerTags::Message_Rest_Presentation, this, &ThisClass::OnRestPresentationMessage);

		FGameplayMessageListenerParams<FTerCameraPushRequestMessage> PushParams;
		PushParams.MatchType = EGameplayMessageMatch::ExactMatch;
		PushParams.SetMessageReceivedCallback(this, &ThisClass::OnPushRequestMessage);
		PushRequestListener = MessageSubsystem.RegisterListener(TerCameraTags::Message_Request_Push, PushParams);

		FGameplayMessageListenerParams<FTerCameraRemoveRequestMessage> RemoveParams;
		RemoveParams.MatchType = EGameplayMessageMatch::ExactMatch;
		RemoveParams.SetMessageReceivedCallback(this, &ThisClass::OnRemoveRequestMessage);
		RemoveRequestListener = MessageSubsystem.RegisterListener(TerCameraTags::Message_Request_Remove, RemoveParams);

		FGameplayMessageListenerParams<FTerCameraSetRequestProfileMessage> SetProfileParams;
		SetProfileParams.MatchType = EGameplayMessageMatch::ExactMatch;
		SetProfileParams.SetMessageReceivedCallback(this, &ThisClass::OnSetRequestProfileMessage);
		SetRequestProfileListener = MessageSubsystem.RegisterListener(TerCameraTags::Message_Request_SetProfile, SetProfileParams);
	}
}

void UTerCameraComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ATerCharacter* Character = Cast<ATerCharacter>(GetTargetActor()))
	{
		if (UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement())
		{
			Movement->SetFixedCameraMovementFacing(false);
		}
	}

	if (CameraModeStack)
	{
		CameraModeStack->DeactivateAll();
	}

	CombatStateListener.Unregister();
	ActionStateListener.Unregister();
	RestPresentationListener.Unregister();
	RemoveCameraRequest(RestProfileRequest);
	RestCameraSession.Reset();
	PushRequestListener.Unregister();
	RemoveRequestListener.Unregister();
	SetRequestProfileListener.Unregister();

	Super::EndPlay(EndPlayReason);
}

TSubclassOf<UTerCameraMode> UTerCameraComponent::NormalizeModeClass(TSubclassOf<UTerCameraMode> ModeClass) const
{
	return ModeClass ? ModeClass : DefaultCameraModeClass;
}

FTerCameraRequestHandle UTerCameraComponent::AddCameraRequest(
	TSubclassOf<UTerCameraMode> ModeClass,
	FGameplayTag ProfileTag,
	ETerCameraRequestPriority Priority,
	UObject* Requester,
	AActor* TargetActor,
	AActor* AnchorActor)
{
	FTerCameraRequest& Request = CameraRequests.AddDefaulted_GetRef();
	Request.ModeClass = NormalizeModeClass(ModeClass);
	Request.ProfileTag = ProfileTag;
	Request.Priority = static_cast<int32>(Priority);
	Request.Id = NextRequestId++;
	Request.Requester = Requester;
	Request.TargetActor = TargetActor;
	Request.AnchorActor = AnchorActor;
	Request.bRequesterBound = Requester != nullptr;

	FTerCameraRequestHandle Handle;
	Handle.Id = Request.Id;
	return Handle;
}

FTerCameraRequestHandle UTerCameraComponent::PushCameraRequest(
	TSubclassOf<UTerCameraMode> ModeClass,
	FGameplayTag ProfileTag,
	ETerCameraRequestPriority Priority,
	AActor* TargetActor,
	AActor* AnchorActor)
{
	return AddCameraRequest(ModeClass, ProfileTag, Priority, nullptr, TargetActor, AnchorActor);
}

void UTerCameraComponent::RemoveCameraRequest(FTerCameraRequestHandle& Handle)
{
	if (Handle.IsValid())
	{
		CameraRequests.RemoveAll([Id = Handle.Id](const FTerCameraRequest& Request) { return Request.Id == Id; });
	}

	Handle.Reset();
}

bool UTerCameraComponent::SetCameraRequestProfile(FTerCameraRequestHandle Handle, FGameplayTag ProfileTag)
{
	if (!Handle.IsValid())
	{
		return false;
	}

	FTerCameraRequest* Request = CameraRequests.FindByPredicate(
		[Id = Handle.Id](const FTerCameraRequest& Candidate) { return Candidate.Id == Id; });
	if (!Request)
	{
		return false;
	}

	Request->ProfileTag = ProfileTag;
	return true;
}

bool UTerCameraComponent::IsExternalRequestKey(
	const FTerCameraRequest& Request,
	UObject* Requester,
	TSubclassOf<UTerCameraMode> NormalizedModeClass) const
{
	return Request.bRequesterBound && Request.Requester == Requester && Request.ModeClass == NormalizedModeClass;
}

FTerCameraRequest* UTerCameraComponent::FindExternalRequest(UObject* Requester, TSubclassOf<UTerCameraMode> ModeClass)
{
	const TSubclassOf<UTerCameraMode> NormalizedModeClass = NormalizeModeClass(ModeClass);
	return CameraRequests.FindByPredicate([this, Requester, NormalizedModeClass](const FTerCameraRequest& Request)
	{
		return IsExternalRequestKey(Request, Requester, NormalizedModeClass);
	});
}

void UTerCameraComponent::PruneInvalidRequesterRequests()
{
	CameraRequests.RemoveAll([](const FTerCameraRequest& Request)
	{
		return Request.bRequesterBound && !Request.Requester.IsValid();
	});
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
	const FTerCameraRequest* BestRequest = GetWinningRequestForMode(ModeClass);

	if (BestRequest)
	{
		return BestRequest->ProfileTag;
	}

	return FGameplayTag();
}

const FTerCameraRequest* UTerCameraComponent::GetWinningRequestForMode(TSubclassOf<UTerCameraMode> ModeClass) const
{
	const TSubclassOf<UTerCameraMode> NormalizedModeClass = NormalizeModeClass(ModeClass);
	const FTerCameraRequest* BestRequest = nullptr;

	for (const FTerCameraRequest& Request : CameraRequests)
	{
		if (Request.ModeClass == NormalizedModeClass
			&& (!BestRequest || Request.Priority > BestRequest->Priority || (Request.Priority == BestRequest->Priority && Request.Id > BestRequest->Id)))
		{
			BestRequest = &Request;
		}
	}

	return BestRequest;
}

void UTerCameraComponent::UpdateCameraModes()
{
	const AActor* TargetActor = GetTargetActor();
	const UTerCharacterMovementComponent* Movement = TargetActor
		? TargetActor->FindComponentByClass<UTerCharacterMovementComponent>() : nullptr;
	if (Movement && (Movement->GetLocomotionGait() == ETerLocomotionGait::Sprint ||
		(Movement->IsDashing() && Movement->IsSprintInputHeld())))
	{
		if (!SprintProfileRequest.IsValid())
		{
			SprintProfileRequest = PushCameraRequest(DefaultCameraModeClass,
				TerCameraTags::Profile_NonCombat_Player_Sprint, ETerCameraRequestPriority::Sprint);
		}
	}
	else
	{
		RemoveCameraRequest(SprintProfileRequest);
	}

	PruneInvalidRequesterRequests();
	const FTerCameraRequest* TopRequest = FindTopRequest();
	CameraModeStack->PushCameraMode(TopRequest ? TopRequest->ModeClass : DefaultCameraModeClass);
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

float UTerCameraComponent::GetFieldOfViewWithoutSpeedOffset() const
{
	return FieldOfView - SpeedFieldOfViewOffset;
}

bool UTerCameraComponent::StepZoom(const int32 Direction)
{
	if (Direction == 0 || !ZoomArmLengthMultipliers.IsValidIndex(ZoomStep))
	{
		return false;
	}

	// A step changed while hidden would jump the framing when the zoomed mode returns.
	// Cinematic camera cuts replace the view target outside the mode stack, so check it first.
	const APawn* TargetPawn = Cast<APawn>(GetTargetActor());
	const APlayerController* PlayerController = TargetPawn ? TargetPawn->GetController<APlayerController>() : nullptr;
	if (PlayerController && PlayerController->PlayerCameraManager
		&& PlayerController->PlayerCameraManager->GetViewTarget() != GetTargetActor())
	{
		return false;
	}

	// Judge the same request set the next camera update will use.
	PruneInvalidRequesterRequests();
	const FTerCameraRequest* TopRequest = FindTopRequest();
	const TSubclassOf<UTerCameraMode> TopModeClass = TopRequest ? TopRequest->ModeClass : DefaultCameraModeClass;
	const UTerCameraMode* TopMode = TopModeClass ? TopModeClass->GetDefaultObject<UTerCameraMode>() : nullptr;
	if (!TopMode || !TopMode->UsesUserZoom())
	{
		return false;
	}

	const int32 NewStep = FMath::Clamp(ZoomStep + FMath::Sign(Direction), 0, ZoomArmLengthMultipliers.Num() - 1);
	if (NewStep == ZoomStep)
	{
		return false;
	}

	ZoomStep = NewStep;
	return true;
}

float UTerCameraComponent::GetTargetZoomArmLengthMultiplier() const
{
	return ZoomArmLengthMultipliers.IsValidIndex(ZoomStep) ? FMath::Max(0.1f, ZoomArmLengthMultipliers[ZoomStep]) : 1.0f;
}

void UTerCameraComponent::UpdateZoom(float DeltaTime)
{
	const float TargetMultiplier = GetTargetZoomArmLengthMultiplier();
	ZoomArmLengthMultiplier = (ZoomInterpSpeed > 0.0f)
		? FMath::FInterpTo(ZoomArmLengthMultiplier, TargetMultiplier, DeltaTime, ZoomInterpSpeed)
		: TargetMultiplier;
}

void UTerCameraComponent::GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	check(CameraModeStack);

	const APawn* TargetPawn = Cast<APawn>(GetTargetActor());
	APlayerController* PlayerController = TargetPawn ? TargetPawn->GetController<APlayerController>() : nullptr;

	ExternalControlRotationDelta = PlayerController && LastRotationController.Get() == PlayerController
		? (PlayerController->GetControlRotation() - LastWrittenControlRotation).GetNormalized()
		: FRotator::ZeroRotator;

	UpdateCameraModes();
	UpdateZoom(DeltaTime);

	FTerCameraModeView CameraModeView;
	if (!CameraModeStack->EvaluateStack(DeltaTime, CameraModeView))
	{
		Super::GetCameraView(DeltaTime, DesiredView);
		return;
	}

	// Keep the controller in sync with the view so movement input stays camera relative.
	if (PlayerController)
	{
		if (ATerCharacter* Character = Cast<ATerCharacter>(GetTargetActor()))
		{
			if (UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement())
			{
				Movement->UpdateMovementReferenceYaw(
					CameraModeView.ControlRotation.Yaw,
					CameraModeView.bPreserveMovementReferenceYaw);
				Movement->SetFixedCameraMovementFacing(CameraModeView.bPreserveMovementReferenceYaw);
			}
		}
		PlayerController->SetControlRotation(CameraModeView.ControlRotation);
		LastWrittenControlRotation = PlayerController->GetControlRotation();
		LastRotationController = PlayerController;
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
		CombatProfileRequest = PushCameraRequest(CombatCameraModeClass, FGameplayTag(), ETerCameraRequestPriority::Combat);
	}
	else if (!Message.bInCombat)
	{
		RemoveCameraRequest(CombatProfileRequest);
	}
}

void UTerCameraComponent::OnActionStateMessage(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message)
{
	if (Message.Character != GetOwner())
	{
		return;
	}

	if (Message.State == TerPlayerTags::State_Action_Charge)
	{
		if (!ChargeProfileRequest.IsValid())
		{
			ChargeProfileRequest = PushCameraRequest(DefaultCameraModeClass,
				TerCameraTags::Profile_Combat_Player_Charge, ETerCameraRequestPriority::Charge);
		}
	}
	else
	{
		RemoveCameraRequest(ChargeProfileRequest);
	}
}

void UTerCameraComponent::OnRestPresentationMessage(FGameplayTag Channel, const FTerRestPresentationMessage& Message)
{
	if (Message.Character != GetOwner())
	{
		return;
	}

	if (Message.Event == ETerRestPresentationEvent::RestStarted)
	{
		if (!IsValid(Message.Session.Get()) || (RestCameraSession.Get() == Message.Session.Get() && RestProfileRequest.IsValid()))
		{
			return;
		}

		RemoveCameraRequest(RestProfileRequest);
		RestCameraSession = Message.Session.Get();
		RestProfileRequest = AddCameraRequest(DefaultCameraModeClass,
			TerCameraTags::Profile_NonCombat_Player_Rest, ETerCameraRequestPriority::Rest,
			Message.Session.Get(), nullptr, nullptr);
	}
	else if (Message.Event == ETerRestPresentationEvent::RestEnded && RestCameraSession.Get() == Message.Session.Get())
	{
		RemoveCameraRequest(RestProfileRequest);
		RestCameraSession.Reset();
	}
}

void UTerCameraComponent::OnPushRequestMessage(FGameplayTag Channel, const FTerCameraPushRequestMessage& Message)
{
	ensure(IsInGameThread());
	if (Message.CameraOwner != GetOwner() || !IsValid(Message.Requester))
	{
		return;
	}

	if (FTerCameraRequest* Request = FindExternalRequest(Message.Requester, Message.ModeClass))
	{
		Request->ProfileTag = Message.ProfileTag;
		Request->Priority = static_cast<int32>(Message.Priority);
		Request->TargetActor = Message.TargetActor;
		Request->AnchorActor = Message.AnchorActor;
		return;
	}

	AddCameraRequest(
		Message.ModeClass,
		Message.ProfileTag,
		Message.Priority,
		Message.Requester,
		Message.TargetActor,
		Message.AnchorActor);
}

void UTerCameraComponent::OnRemoveRequestMessage(FGameplayTag Channel, const FTerCameraRemoveRequestMessage& Message)
{
	ensure(IsInGameThread());
	if (Message.CameraOwner != GetOwner() || !IsValid(Message.Requester))
	{
		return;
	}

	const TSubclassOf<UTerCameraMode> NormalizedModeClass = NormalizeModeClass(Message.ModeClass);
	CameraRequests.RemoveAll([this, &Message, NormalizedModeClass](const FTerCameraRequest& Request)
	{
		return IsExternalRequestKey(Request, Message.Requester, NormalizedModeClass);
	});
}

void UTerCameraComponent::OnSetRequestProfileMessage(FGameplayTag Channel, const FTerCameraSetRequestProfileMessage& Message)
{
	ensure(IsInGameThread());
	if (Message.CameraOwner != GetOwner() || !IsValid(Message.Requester))
	{
		return;
	}

	if (FTerCameraRequest* Request = FindExternalRequest(Message.Requester, Message.ModeClass))
	{
		Request->ProfileTag = Message.ProfileTag;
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
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   Zoom: step %d/%d arm x%.2f (target x%.2f)"),
		ZoomStep, ZoomArmLengthMultipliers.Num(), ZoomArmLengthMultiplier, GetTargetZoomArmLengthMultiplier()));

	for (const FTerCameraRequest& Request : CameraRequests)
	{
		DisplayDebugManager.DrawString(FString::Printf(TEXT("   Request %d: %s [%s] priority %d requester=%s target=%s"),
			Request.Id, *GetNameSafe(Request.ModeClass.Get()), *Request.ProfileTag.ToString(), Request.Priority,
			*GetNameSafe(Request.Requester.Get()), *GetNameSafe(Request.TargetActor.Get())));
	}

	CameraModeStack->DrawDebug(Canvas);
}
