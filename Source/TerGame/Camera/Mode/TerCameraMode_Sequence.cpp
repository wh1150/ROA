#include "Camera/Mode/TerCameraMode_Sequence.h"

#include "Camera/Sequence/TerSequenceCameraData.h"
#include "Camera/TerCameraComponent.h"
#include "Character/TerCharacter.h"
#include "CineCameraActor.h"
#include "CineCameraComponent.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "MovieSceneSequencePlaybackSettings.h"

namespace TerCameraModeSequencePrivate
{
	const FName CameraBindingTag(TEXT("TerSequenceCamera"));
	const FName CharacterBindingTag(TEXT("TerSequenceCharacter"));
}

bool UTerCameraMode_Sequence::HasProfile(FGameplayTag ProfileTag) const
{
	return SequenceData && SequenceData->Profiles.Contains(ProfileTag);
}

void UTerCameraMode_Sequence::OnActivation()
{
	Super::OnActivation();
	bClosing = false;
}

void UTerCameraMode_Sequence::OnDeactivation()
{
	DestroyPlaybackObjects();

	RequestContext = FRequestContext();
	bRequestContextInitialized = false;
	bSessionActive = false;
	bClosing = false;
	ActiveProfileTag = FGameplayTag();
	TargetLocationOffset = FVector::ZeroVector;
	PlaybackPhase = EPlaybackPhase::None;
	bUseSequenceCameraView = false;
	bInternalBlendActive = false;
}

void UTerCameraMode_Sequence::ResetAfterTeleport()
{
	Super::ResetAfterTeleport();
	CapturedControlRotation = GetPivotRotation();
	bInternalBlendActive = false;
}

void UTerCameraMode_Sequence::UpdateView(float DeltaTime)
{
	const FTerCameraRequest* WinningRequest = GetTerCameraComponent()->GetWinningRequestForMode(GetClass());
	if (!WinningRequest)
	{
		if (bSessionActive && !bClosing)
		{
			BeginClose();
		}

		AdvanceFinishedSequence();
		ReadSequenceCameraView(DeltaTime);
		return;
	}

	const bool bRequestChanged = !bRequestContextInitialized || WinningRequest->Id != RequestContext.Id;
	const bool bTargetChanged = bRequestContextInitialized && WinningRequest->TargetActor != RequestContext.TargetActor;
	const FGameplayTag SelectedProfileTag = GetTerCameraComponent()->GetProfileTagForMode(GetClass());
	const bool bProfileChanged = bRequestContextInitialized && SelectedProfileTag != RequestContext.ProfileTag;
	const FGameplayTag PreviousProfileTag = RequestContext.ProfileTag;

	bRequestContextInitialized = true;
	RequestContext.Id = WinningRequest->Id;
	RequestContext.ProfileTag = SelectedProfileTag;
	RequestContext.TargetActor = WinningRequest->TargetActor;
	RequestContext.bTargetWasProvided = !WinningRequest->TargetActor.IsExplicitlyNull();

	if (!bSessionActive || bClosing || bRequestChanged || bTargetChanged)
	{
		StartSession();
	}
	else if (bProfileChanged)
	{
		ChangeProfile(PreviousProfileTag);
	}

	AdvanceFinishedSequence();
	ReadSequenceCameraView(DeltaTime);
}

void UTerCameraMode_Sequence::StartSession()
{
	StopPlayback();
	bUseSequenceCameraView = false;
	CaptureInitialViewAndControlRotation();
	CaptureTransformOrigin();

	bSessionActive = true;
	bClosing = false;
	bInternalBlendActive = false;
	ActiveProfileTag = RequestContext.ProfileTag;
	PlaybackPhase = EPlaybackPhase::None;

	const FTerSequenceCameraProfile* Profile = SequenceData ? SequenceData->FindProfile(ActiveProfileTag) : nullptr;
	if (!Profile)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s has no Sequence camera profile for [%s]."), *GetName(), *ActiveProfileTag.ToString());
		return;
	}

	if (Profile->EntrySequence)
	{
		PlaySequence(Profile->EntrySequence, EPlaybackPhase::Entry, false, true);
	}
	else
	{
		StartIdle();
	}
}

void UTerCameraMode_Sequence::ChangeProfile(const FGameplayTag& PreviousProfileTag)
{
	ReadSequenceCameraView(0.0f);

	const FGameplayTag NewProfileTag = RequestContext.ProfileTag;
	const FTerSequenceCameraProfile* NewProfile = SequenceData ? SequenceData->FindProfile(NewProfileTag) : nullptr;
	ActiveProfileTag = NewProfileTag;

	if (!NewProfile)
	{
		StopPlayback();
		PlaybackPhase = EPlaybackPhase::None;
		bUseSequenceCameraView = false;
		bInternalBlendActive = false;
		UE_LOG(LogTemp, Warning, TEXT("%s has no Sequence camera profile for [%s]."), *GetName(), *NewProfileTag.ToString());
		return;
	}

	if (const FTerSequenceCameraTransition* Transition = SequenceData->FindTransition(PreviousProfileTag, NewProfileTag))
	{
		BeginInternalBlend(Transition->BlendInTime);
		PlaySequence(Transition->Sequence, EPlaybackPhase::Transition, false, true, Transition->bPlayReverse);
		return;
	}

	BeginInternalBlend(NewProfile->FallbackBlendTime);
	if (NewProfile->EntrySequence)
	{
		PlaySequence(NewProfile->EntrySequence, EPlaybackPhase::Entry, false, true);
	}
	else
	{
		StartIdle();
	}
}

void UTerCameraMode_Sequence::BeginClose()
{
	ReadSequenceCameraView(0.0f);

	bClosing = true;
	bInternalBlendActive = false;

	const FTerSequenceCameraProfile* Profile = SequenceData ? SequenceData->FindProfile(ActiveProfileTag) : nullptr;
	if (Profile && Profile->ExitSequence)
	{
		BeginInternalBlend(Profile->FallbackBlendTime);
		PlaySequence(Profile->ExitSequence, EPlaybackPhase::Exit, false, false);
	}
	else
	{
		StopPlayback();
		PlaybackPhase = EPlaybackPhase::None;
		bUseSequenceCameraView = false;
	}
}

void UTerCameraMode_Sequence::StartIdle()
{
	const FTerSequenceCameraProfile* Profile = SequenceData ? SequenceData->FindProfile(ActiveProfileTag) : nullptr;
	if (Profile && Profile->IdleSequence)
	{
		PlaySequence(Profile->IdleSequence, EPlaybackPhase::Idle, true, true);
	}
	else
	{
		ReadSequenceCameraView(0.0f);
		StopPlayback();
		PlaybackPhase = EPlaybackPhase::None;
		bUseSequenceCameraView = false;
	}
}

void UTerCameraMode_Sequence::AdvanceFinishedSequence()
{
	if (!SequencePlayer || SequencePlayer->IsPlaying())
	{
		return;
	}

	if (PlaybackPhase == EPlaybackPhase::Entry || PlaybackPhase == EPlaybackPhase::Transition)
	{
		ReadSequenceCameraView(0.0f);
		StartIdle();
	}
	else if (PlaybackPhase == EPlaybackPhase::Exit)
	{
		// bPauseAtEnd preserves the exit camera's last value until stack deactivation.
		PlaybackPhase = EPlaybackPhase::None;
	}
}

bool UTerCameraMode_Sequence::PlaySequence(
	ULevelSequence* Sequence,
	EPlaybackPhase NewPhase,
	bool bLoop,
	bool bBindCharacter,
	bool bReverse)
{
	if (!Sequence || !EnsurePlaybackObjects(Sequence))
	{
		return false;
	}

	StopPlayback();
	SequenceActor->ResetBindings();
	SequenceActor->SetSequence(Sequence);

	SequenceInstanceData->TransformOriginActor = nullptr;
	SequenceInstanceData->TransformOrigin = TransformOrigin;
	SequenceActor->bOverrideInstanceData = true;
	SequenceActor->DefaultInstanceData = SequenceInstanceData;

	// 촬영 결과에 반영한 이동량을 제외한 원래 시퀀스 공간에서 재생을 시작한다.
	SequenceCameraActor->SetActorLocationAndRotation(View.Location - TargetLocationOffset, View.Rotation);
	SequenceCameraActor->GetCineCameraComponent()->SetFieldOfView(View.FieldOfView);

	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	if (MovieScene && MovieScene->AllTaggedBindings().Contains(TerCameraModeSequencePrivate::CameraBindingTag))
	{
		TArray<AActor*> CameraBinding;
		CameraBinding.Add(SequenceCameraActor);
		SequenceActor->SetBindingByTag(TerCameraModeSequencePrivate::CameraBindingTag, CameraBinding, false);
	}

	if (MovieScene && MovieScene->AllTaggedBindings().Contains(TerCameraModeSequencePrivate::CharacterBindingTag))
	{
		TArray<AActor*> CharacterBinding;
		if (bBindCharacter)
		{
			if (ACharacter* Character = ResolveSequenceCharacter())
			{
				CharacterBinding.Add(Character);
			}
		}
		SequenceActor->SetBindingByTag(TerCameraModeSequencePrivate::CharacterBindingTag, CharacterBinding, false);
	}

	PlaybackPhase = NewPhase;
	bUseSequenceCameraView = true;
	// 재생 범위의 끝은 배타적이므로 역재생은 마지막 유효 프레임에서 시작한다.
	const FFrameTime StartTime = SequencePlayer->GetStartTime().Time;
	const FFrameTime LastTime = FMath::Max(StartTime, SequencePlayer->GetEndTime().Time - FFrameTime(1));
	SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(
		bReverse ? LastTime : StartTime,
		EUpdatePositionMethod::Jump));

	if (bLoop)
	{
		SequencePlayer->PlayLooping(-1);
	}
	else if (bReverse)
	{
		SequencePlayer->PlayReverse();
	}
	else
	{
		SequencePlayer->Play();
	}

	return true;
}

bool UTerCameraMode_Sequence::EnsurePlaybackObjects(ULevelSequence* InitialSequence)
{
	if (IsValid(SequenceActor) && IsValid(SequencePlayer) && IsValid(SequenceCameraActor) && IsValid(SequenceInstanceData))
	{
		return true;
	}

	DestroyPlaybackObjects();

	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableCameraCuts = true;
	Settings.bPauseAtEnd = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceRestoreState;
	ALevelSequenceActor* NewSequenceActor = nullptr;
	SequencePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(this, InitialSequence, Settings, NewSequenceActor);
	SequenceActor = NewSequenceActor;
	if (!SequencePlayer || !SequenceActor)
	{
		DestroyPlaybackObjects();
		return false;
	}

	SequenceActor->SetReplicatePlayback(false);
	SequenceInstanceData = NewObject<UDefaultLevelSequenceInstanceData>(SequenceActor);

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags |= RF_Transient;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SequenceCameraActor = World->SpawnActor<ACineCameraActor>(View.Location, View.Rotation, SpawnParameters);
	if (!SequenceCameraActor)
	{
		DestroyPlaybackObjects();
		return false;
	}

	SequenceCameraActor->SetReplicates(false);
	return true;
}

void UTerCameraMode_Sequence::StopPlayback()
{
	if (SequencePlayer)
	{
		SequencePlayer->Stop();
	}
}

void UTerCameraMode_Sequence::DestroyPlaybackObjects()
{
	StopPlayback();

	if (IsValid(SequenceActor))
	{
		SequenceActor->Destroy();
	}
	if (IsValid(SequenceCameraActor))
	{
		SequenceCameraActor->Destroy();
	}

	SequenceActor = nullptr;
	SequencePlayer = nullptr;
	SequenceCameraActor = nullptr;
	SequenceInstanceData = nullptr;
	bUseSequenceCameraView = false;
}

void UTerCameraMode_Sequence::CaptureInitialViewAndControlRotation()
{
	const UTerCameraComponent* CameraComponent = GetTerCameraComponent();
	View.Location = CameraComponent->GetComponentLocation();
	View.Rotation = CameraComponent->GetComponentRotation();
	View.FieldOfView = CameraComponent->GetFieldOfViewWithoutSpeedOffset();

	const APawn* CameraOwnerPawn = Cast<APawn>(GetTargetActor());
	const APlayerController* PlayerController = CameraOwnerPawn ? CameraOwnerPawn->GetController<APlayerController>() : nullptr;
	CapturedControlRotation = PlayerController ? PlayerController->GetControlRotation() : View.Rotation;
	View.ControlRotation = CapturedControlRotation;
}

void UTerCameraMode_Sequence::CaptureTransformOrigin()
{
	const AActor* TargetActor = RequestContext.bTargetWasProvided ? RequestContext.TargetActor.Get() : GetTargetActor();
	if (!TargetActor)
	{
		TargetActor = GetTargetActor();
	}

	const ACharacter* TargetCharacter = Cast<ACharacter>(TargetActor);
	const float OriginYaw = TargetCharacter
		? TerCharacterFacing::GetVisibleFacingYaw(TargetCharacter)
		: (TargetActor ? TargetActor->GetActorRotation().Yaw : 0.0f);
	const FVector OriginLocation = TargetActor ? TargetActor->GetActorLocation() : FVector::ZeroVector;
	TransformOrigin = FTransform(FRotator(0.0f, OriginYaw, 0.0f), OriginLocation);
	TargetLocationOffset = FVector::ZeroVector;
}

ACharacter* UTerCameraMode_Sequence::ResolveSequenceCharacter() const
{
	AActor* TargetActor = RequestContext.bTargetWasProvided ? RequestContext.TargetActor.Get() : GetTargetActor();
	if (!TargetActor)
	{
		TargetActor = GetTargetActor();
	}
	return Cast<ACharacter>(TargetActor);
}

// --- 시퀀스 중심 위치 추적 -----------------------------
void UTerCameraMode_Sequence::UpdateTargetLocationOffset()
{
	if (!bFollowTargetLocation || !bSessionActive)
	{
		return;
	}

	const AActor* TargetActor = RequestContext.bTargetWasProvided
		? RequestContext.TargetActor.Get()
		: GetTargetActor();
	if (!IsValid(TargetActor))
	{
		return;
	}

	const FVector NewOffset = TargetActor->GetActorLocation() - TransformOrigin.GetLocation();
	if (NewOffset == TargetLocationOffset)
	{
		return;
	}

	const FVector OffsetDelta = NewOffset - TargetLocationOffset;
	TargetLocationOffset = NewOffset;

	// 보간의 출발점과 마지막 화면도 함께 이동시켜 전환·재생 종료 때 중심이 밀리지 않게 한다.
	View.Location += OffsetDelta;
	if (bInternalBlendActive)
	{
		InternalBlendFromView.Location += OffsetDelta;
	}
}

void UTerCameraMode_Sequence::ReadSequenceCameraView(float DeltaTime)
{
	UpdateTargetLocationOffset();

	if (!bUseSequenceCameraView || !SequenceCameraActor)
	{
		View.ControlRotation = CapturedControlRotation;
		return;
	}

	const UCineCameraComponent* CineCamera = SequenceCameraActor->GetCineCameraComponent();
	FTerCameraModeView SequenceView;
	SequenceView.Location = CineCamera->GetComponentLocation() + TargetLocationOffset;
	SequenceView.Rotation = CineCamera->GetComponentRotation();
	SequenceView.ControlRotation = CapturedControlRotation;
	SequenceView.FieldOfView = CineCamera->FieldOfView;

	if (bResetInterpolation)
	{
		bInternalBlendActive = false;
	}
	if (bInternalBlendActive)
	{
		InternalBlendElapsed += DeltaTime;
		const float Alpha = InternalBlendDuration > 0.0f
			? FMath::Clamp(InternalBlendElapsed / InternalBlendDuration, 0.0f, 1.0f)
			: 1.0f;
		View = InternalBlendFromView;
		View.Blend(SequenceView, Alpha);
		bInternalBlendActive = Alpha < 1.0f;
	}
	else
	{
		View = SequenceView;
	}

	View.ControlRotation = CapturedControlRotation;
}

void UTerCameraMode_Sequence::BeginInternalBlend(float Duration)
{
	InternalBlendFromView = View;
	InternalBlendElapsed = 0.0f;
	InternalBlendDuration = FMath::Max(Duration, 0.0f);
	bInternalBlendActive = InternalBlendDuration > 0.0f;
}

void UTerCameraMode_Sequence::ApplySpatialTransition(const FTransform& Transform)
{
	Super::ApplySpatialTransition(Transform);
	CapturedControlRotation.Yaw = FRotator::NormalizeAxis(
		CapturedControlRotation.Yaw + Transform.Rotator().Yaw);
	InternalBlendFromView.ApplySpatialTransition(Transform);
	TransformOrigin = TransformOrigin * Transform;
	if (SequenceInstanceData)
	{
		SequenceInstanceData->TransformOrigin = TransformOrigin;
	}
	if (SequenceCameraActor)
	{
		SequenceCameraActor->SetActorTransform(
			SequenceCameraActor->GetActorTransform() * Transform, false, nullptr, ETeleportType::TeleportPhysics);
	}
}
