#include "Camera/TerCameraComponent.h"

#include "Camera/TerCameraMessages.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Camera/Effect/TerCameraEffect.h"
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
	PushRequestListener.Unregister();
	RemoveRequestListener.Unregister();
	SetRequestProfileListener.Unregister();
	StateSources.Reset();
	ActiveStates.Reset();
	CameraRequests.Reset();
	CombatProfileRequest.Reset();

	Super::EndPlay(EndPlayReason);
}

TSubclassOf<UTerCameraMode> UTerCameraComponent::NormalizeModeClass(TSubclassOf<UTerCameraMode> ModeClass) const
{
	return ModeClass ? ModeClass : DefaultCameraModeClass;
}

FTerCameraRequestHandle UTerCameraComponent::AddCameraRequest(
	TSubclassOf<UTerCameraMode> ModeClass,
	FGameplayTag ProfileTag,
	FGameplayTag RequestKind,
	UObject* Requester,
	AActor* TargetActor,
	AActor* AnchorActor)
{
	if (!ValidateRequestKind(RequestKind))
	{
		return FTerCameraRequestHandle();
	}

	FTerCameraRequest& Request = CameraRequests.AddDefaulted_GetRef();
	Request.ModeClass = NormalizeModeClass(ModeClass);
	Request.ProfileTag = ProfileTag;
	Request.RequestKind = RequestKind;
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
	FGameplayTag RequestKind,
	FGameplayTag ProfileTag,
	AActor* TargetActor,
	AActor* AnchorActor)
{
	return AddCameraRequest(ModeClass, ProfileTag, RequestKind, nullptr, TargetActor, AnchorActor);
}

void UTerCameraComponent::RemoveCameraRequest(FTerCameraRequestHandle& Handle)
{
	if (Handle.IsValid())
	{
		CameraRequests.RemoveAll([Id = Handle.Id](const FTerCameraRequest& Request)
		{
			return Request.Id == Id;
		});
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
		[Id = Handle.Id](const FTerCameraRequest& Candidate)
		{
			return Candidate.Id == Id;
		});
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

bool UTerCameraComponent::ValidateRequestKind(FGameplayTag RequestKind) const
{
	return ensureMsgf(
		RequestKind.IsValid() && GetDefault<UTerCameraSettings>()->RequestKindOrder.Contains(RequestKind),
		TEXT("Camera request kind [%s] is missing from Ter Camera RequestKindOrder."),
		*RequestKind.ToString());
}

const FTerCameraRequest* UTerCameraComponent::SelectWinningRequest(
	TConstArrayView<FTerCameraRequest> Requests,
	TConstArrayView<FGameplayTag> RequestOrder,
	TSubclassOf<UTerCameraMode> ModeClass)
{
	const FTerCameraRequest* Winner = nullptr;
	int32 WinningRank = INDEX_NONE;
	for (const FTerCameraRequest& Request : Requests)
	{
		if ((ModeClass && Request.ModeClass != ModeClass)
			|| !Request.RequestKind.IsValid()
			|| (Request.bRequesterBound && !Request.Requester.IsValid()))
		{
			continue;
		}

		const int32 Rank = RequestOrder.IndexOfByKey(Request.RequestKind);
		if (Rank == INDEX_NONE)
		{
			continue;
		}

		if (!Winner || Rank < WinningRank || (Rank == WinningRank && Request.Id > Winner->Id))
		{
			Winner = &Request;
			WinningRank = Rank;
		}
	}
	return Winner;
}

FGameplayTag UTerCameraComponent::SelectHighestPriorityState(
	const FGameplayTagContainer& States,
	TConstArrayView<FGameplayTag> StateOrder)
{
	for (const FGameplayTag StateTag : StateOrder)
	{
		if (States.HasTagExact(StateTag))
		{
			return StateTag;
		}
	}
	return FGameplayTag();
}

bool UTerCameraComponent::SetCameraStateActive(UObject* Source, FGameplayTag StateTag, bool bActive)
{
	ensure(IsInGameThread());
	if (!IsValid(Source) || !StateTag.IsValid())
	{
		return false;
	}

	const int32 Index = StateSources.IndexOfByPredicate([Source, StateTag](const FCameraStateSource& State)
	{
		return State.Source == Source && State.StateTag == StateTag;
	});
	if (bActive && Index == INDEX_NONE)
	{
		FCameraStateSource& State = StateSources.AddDefaulted_GetRef();
		State.Source = Source;
		State.StateTag = StateTag;
		ActiveStates.AddTag(StateTag);
	}
	else if (!bActive && Index != INDEX_NONE)
	{
		StateSources.RemoveAt(Index);
		RebuildActiveStates();
	}
	return true;
}

void UTerCameraComponent::RebuildActiveStates()
{
	ActiveStates.Reset();
	for (const FCameraStateSource& State : StateSources)
	{
		if (State.Source.IsValid())
		{
			ActiveStates.AddTag(State.StateTag);
		}
	}
}

void UTerCameraComponent::PruneInvalidStateSources()
{
	const int32 Removed = StateSources.RemoveAll([](const FCameraStateSource& State)
	{
		return !State.Source.IsValid();
	});
	if (Removed > 0)
	{
		RebuildActiveStates();
	}
}

const FTerCameraRequest* UTerCameraComponent::FindTopRequest() const
{
	return SelectWinningRequest(CameraRequests, GetDefault<UTerCameraSettings>()->RequestKindOrder);
}

bool UTerCameraComponent::IsCameraRequestWinning(FTerCameraRequestHandle Handle) const
{
	const FTerCameraRequest* Request = FindTopRequest();
	return Handle.IsValid() && Request && Request->Id == Handle.Id;
}

FGameplayTag UTerCameraComponent::GetAppliedCameraRequestProfile(FTerCameraRequestHandle Handle) const
{
	const FTerCameraRequest* Request = FindTopRequest();
	if (!Handle.IsValid() || !Request || Request->Id != Handle.Id)
	{
		return FGameplayTag();
	}

	return GetSelectedProfileTag(Request->ModeClass);
}

const UTerCameraMode* UTerCameraComponent::FindModeForProfileQuery(TSubclassOf<UTerCameraMode> ModeClass) const
{
	const TSubclassOf<UTerCameraMode> NormalizedMode = NormalizeModeClass(ModeClass);
	const UTerCameraMode* Mode = CameraModeStack ? CameraModeStack->FindCameraModeInstance(NormalizedMode) : nullptr;
	if (!Mode && NormalizedMode)
	{
		Mode = NormalizedMode->GetDefaultObject<UTerCameraMode>();
	}
	return Mode;
}

FGameplayTag UTerCameraComponent::GetSelectedProfileTag(TSubclassOf<UTerCameraMode> ModeClass) const
{
	const UTerCameraMode* Mode = FindModeForProfileQuery(ModeClass);
	const FGameplayTag ProfileTag = GetProfileTagForMode(ModeClass);
	if (ProfileTag.IsValid() && Mode && Mode->HasProfile(ProfileTag))
	{
		return ProfileTag;
	}
	return FGameplayTag();
}

FGameplayTag UTerCameraComponent::GetProfileTagForMode(TSubclassOf<UTerCameraMode> ModeClass) const
{
	const TSubclassOf<UTerCameraMode> NormalizedMode = NormalizeModeClass(ModeClass);
	const UTerCameraMode* Mode = FindModeForProfileQuery(NormalizedMode);

	const FGameplayTag StateTag = SelectHighestPriorityState(ActiveStates, GetDefault<UTerCameraSettings>()->StateOrder);
	// D1/D3 supersede D-R14-3: a state never changes the mode, and missing states do not fall through.
	if (StateTag.IsValid() && Mode && Mode->HasProfile(StateTag))
	{
		return StateTag;
	}

	const FTerCameraRequest* Request = GetWinningRequestForMode(NormalizedMode);
	return Request ? Request->ProfileTag : FGameplayTag();
}

bool UTerCameraComponent::AcceptsCameraEffect(FGameplayTag EffectType) const
{
	const FTerCameraRequest* Request = FindTopRequest();
	const TSubclassOf<UTerCameraMode> ModeClass = Request ? Request->ModeClass : DefaultCameraModeClass;
	const UTerCameraMode* Mode = CameraModeStack ? CameraModeStack->FindCameraModeInstance(ModeClass) : nullptr;
	if (!Mode && ModeClass)
	{
		Mode = ModeClass->GetDefaultObject<UTerCameraMode>();
	}
	return Mode && Mode->AcceptsEffectType(EffectType);
}

const FTerCameraRequest* UTerCameraComponent::GetWinningRequestForMode(TSubclassOf<UTerCameraMode> ModeClass) const
{
	const TSubclassOf<UTerCameraMode> NormalizedMode = NormalizeModeClass(ModeClass);
	if (!NormalizedMode)
	{
		return nullptr;
	}
	return SelectWinningRequest(CameraRequests, GetDefault<UTerCameraSettings>()->RequestKindOrder, NormalizedMode);
}

void UTerCameraComponent::UpdateCameraModes()
{
	const AActor* TargetActor = GetTargetActor();
	const UTerCharacterMovementComponent* Movement = TargetActor
		? TargetActor->FindComponentByClass<UTerCharacterMovementComponent>() : nullptr;
	const bool bSprinting = Movement && (Movement->GetLocomotionGait() == ETerLocomotionGait::Sprint
		|| (Movement->IsDashing() && Movement->IsSprintInputHeld()));
	SetCameraStateActive(this, TerCameraTags::Profile_NonCombat_Player_Sprint, bSprinting);

	PruneInvalidStateSources();
	PruneInvalidRequesterRequests();
	const FTerCameraRequest* TopRequest = FindTopRequest();

#if !UE_BUILD_SHIPPING
	if (TopRequest && TopRequest->ProfileTag.IsValid() && !TopRequest->bMissingProfileWarned)
	{
		const UTerCameraMode* Mode = FindModeForProfileQuery(TopRequest->ModeClass);
		if (Mode && !Mode->HasProfile(TopRequest->ProfileTag))
		{
			TopRequest->bMissingProfileWarned = true;
			UE_LOG(LogTemp, Warning, TEXT("Camera request %d (%s) on %s: profile %s is missing from mode %s; using state/default fallback."),
				TopRequest->Id, *TopRequest->RequestKind.ToString(), *GetNameSafe(GetOwner()),
				*TopRequest->ProfileTag.ToString(), *GetNameSafe(TopRequest->ModeClass.Get()));
		}
	}
#endif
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
		CombatProfileRequest = PushCameraRequest(CombatCameraModeClass, TerCameraTags::Request_Combat);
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

	SetCameraStateActive(this, TerCameraTags::Profile_Combat_Player_Charge,
		Message.State == TerPlayerTags::State_Action_Charge);
}

void UTerCameraComponent::OnPushRequestMessage(FGameplayTag Channel, const FTerCameraPushRequestMessage& Message)
{
	ensure(IsInGameThread());
	if (Message.CameraOwner != GetOwner() || !IsValid(Message.Requester))
	{
		return;
	}

	if (!ValidateRequestKind(Message.RequestKind))
	{
		return;
	}

	if (FTerCameraRequest* Request = FindExternalRequest(Message.Requester, Message.ModeClass))
	{
		Request->ProfileTag = Message.ProfileTag;
		Request->RequestKind = Message.RequestKind;
		Request->TargetActor = Message.TargetActor;
		Request->AnchorActor = Message.AnchorActor;
		return;
	}

	AddCameraRequest(
		Message.ModeClass,
		Message.ProfileTag,
		Message.RequestKind,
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

	const FTerCameraRequest* Winner = FindTopRequest();
	const TSubclassOf<UTerCameraMode> SelectedMode = Winner ? Winner->ModeClass : DefaultCameraModeClass;
	const FGameplayTag SelectedProfile = GetSelectedProfileTag(SelectedMode);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   Winner: %d mode=%s selected profile=%s (blend destination)"),
		Winner ? Winner->Id : INDEX_NONE, *GetNameSafe(SelectedMode.Get()),
		SelectedProfile.IsValid() ? *SelectedProfile.ToString() : TEXT("DefaultProfile")));
	DisplayDebugManager.DrawString(TEXT("   Requests:"));
	for (const FTerCameraRequest& Request : CameraRequests)
	{
		DisplayDebugManager.SetDrawColor(&Request == Winner ? FColor::Green : FColor::White);
		DisplayDebugManager.DrawString(FString::Printf(TEXT("   Request %d: %s [%s] kind %s requester=%s target=%s"),
			Request.Id, *GetNameSafe(Request.ModeClass.Get()), *Request.ProfileTag.ToString(), *Request.RequestKind.ToString(),
			Request.bRequesterBound ? *GetNameSafe(Request.Requester.Get()) : TEXT("Unbound (direct API)"),
			*GetNameSafe(Request.TargetActor.Get())));
	}

	DisplayDebugManager.SetDrawColor(FColor::White);
	const FGameplayTag HighestState = SelectHighestPriorityState(ActiveStates, GetDefault<UTerCameraSettings>()->StateOrder);
	DisplayDebugManager.DrawString(TEXT("   Active profile states:"));
	for (const FGameplayTag State : ActiveStates)
	{
		DisplayDebugManager.DrawString(FString::Printf(TEXT("      %s%s"), *State.ToString(),
			State == HighestState ? TEXT(" [highest; applied only when mode supports it]") : TEXT("")));
	}

	if (CameraModeStack)
	{
		CameraModeStack->DrawDebug(Canvas);
	}
	DisplayDebugManager.SetDrawColor(FColor::White);
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	const ATerPlayerCameraManager* Manager = Controller ? Cast<ATerPlayerCameraManager>(Controller->PlayerCameraManager) : nullptr;
	if (Manager)
	{
		Manager->DrawScreenEffectDebug(Canvas);
	}
}
