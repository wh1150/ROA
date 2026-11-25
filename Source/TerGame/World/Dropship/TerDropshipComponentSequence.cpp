#include "World/Dropship/TerDropshipComponent.h"

#include "Camera/CameraShakeSourceComponent.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Evaluation/MovieSceneEvaluationTemplateInstance.h"
#include "Evaluation/MovieSceneSequenceHierarchy.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "TerLogChannels.h"

bool UTerDropshipComponent::PlayDeliverySequence(ULevelSequence* Sequence)
{
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	if (!MovieScene || !MovieScene->GetPlaybackRange().HasLowerBound() || !MovieScene->GetPlaybackRange().HasUpperBound())
	{
		return false;
	}

	const FMovieSceneMarkedFrame* Flight = nullptr;
	const FMovieSceneMarkedFrame* Arrival = nullptr;
	const FMovieSceneMarkedFrame* Drop = nullptr;
	const FMovieSceneMarkedFrame* Depart = nullptr;
	for (const FMovieSceneMarkedFrame& Mark : MovieScene->GetMarkedFrames())
	{
		const FName Label(*Mark.Label);
		if (Label == FlightMarker && !Flight)
		{
			Flight = &Mark;
		}
		else if (Label == ArrivalMarker && !Arrival)
		{
			Arrival = &Mark;
		}
		else if (Label == DropMarker && !Drop)
		{
			Drop = &Mark;
		}
		else if (Label == DepartMarker && !Depart)
		{
			Depart = &Mark;
		}
	}
	const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
	if (!Arrival || !Drop || !Depart || !Range.Contains(Arrival->FrameNumber) || !Range.Contains(Depart->FrameNumber)
		|| Arrival->FrameNumber >= Drop->FrameNumber || Drop->FrameNumber >= Depart->FrameNumber
		|| (Flight && (!Range.Contains(Flight->FrameNumber) || Flight->FrameNumber >= Arrival->FrameNumber)))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: expected ordered Flight, Arrival, Drop and Depart markers within the playback range."), *GetPathName());
		return false;
	}

	const FFrameRate TickRate = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	DropFrame = FFrameRate::TransformTime(Drop->FrameNumber, TickRate, DisplayRate);
	DepartFrame = FFrameRate::TransformTime(Depart->FrameNumber, TickRate, DisplayRate);
	ArrivalFrame = Flight ? FFrameRate::TransformTime(Arrival->FrameNumber, TickRate, DisplayRate) : DropFrame;
	const FFrameTime StartFrame = FFrameRate::TransformTime(Flight ? Flight->FrameNumber : Arrival->FrameNumber, TickRate, DisplayRate);

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bPauseAtEnd = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceRestoreState;
	ALevelSequenceActor* OutActor = nullptr;
	ULevelSequencePlayer* Player = ULevelSequencePlayer::CreateLevelSequencePlayer(this, Sequence, Settings, OutActor);
	if (!IsValid(Player) || !IsValid(OutActor))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: could not create the delivery sequence player."), *GetPathName());
		if (IsValid(OutActor))
		{
			OutActor->Destroy();
		}
		return false;
	}
	if (bOffsetSequenceFromPlacement)
	{
		if (UDefaultLevelSequenceInstanceData* InstanceData = Cast<UDefaultLevelSequenceInstanceData>(OutActor->DefaultInstanceData))
		{
			FTransform Origin = InitialPlacementTransform;
			Origin.SetRotation((InitialPlacementTransform.GetRotation() * SequenceRotationOffset.Quaternion()).GetNormalized());
			Origin.SetTranslation(Origin.TransformPositionNoScale(-SequenceAuthoredLocation));
			InstanceData->TransformOrigin = Origin;
			OutActor->bOverrideInstanceData = true;
		}
	}
	if (!SequenceBindingTag.IsNone())
	{
		for (const FMovieSceneObjectBindingID& Binding : Sequence->FindBindingsByTag(SequenceBindingTag))
		{
			OutActor->SetBinding(Binding, {GetOwner()}, false);
		}
		if (const FMovieSceneSequenceHierarchy* Hierarchy = Player->GetEvaluationTemplate().GetHierarchy())
		{
			for (const auto& [SequenceID, Data] : Hierarchy->AllSubSequenceData())
			{
				if (const UMovieSceneSequence* SubSequence = Data.GetSequence())
				{
					for (const FMovieSceneObjectBindingID& Binding : SubSequence->FindBindingsByTag(SequenceBindingTag))
					{
						const FMovieSceneObjectBindingID RootBinding(UE::MovieScene::FFixedObjectBindingID(Binding.GetGuid(), SequenceID));
						OutActor->SetBinding(RootBinding, {GetOwner()}, false);
					}
				}
			}
		}
	}
	SequenceActor = OutActor;
	bSequenceFinished = false;
	bCargoStaged = false;
	Player->OnFinished.AddDynamic(this, &ThisClass::HandleSequenceFinished);
	// --- 재생 전 상태를 잡은 뒤 진입 시작 프레임으로 이동한다.
	Player->Play();
	if (SequenceActor != OutActor || !IsValid(OutActor))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: delivery player was released during startup."), *GetPathName());
		return false;
	}
	Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(StartFrame, EUpdatePositionMethod::Jump));
	if (SequenceActor != OutActor || !IsValid(OutActor))
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: delivery player was released at the Arrival marker."), *GetPathName());
		return false;
	}
	Player->PlayTo(FMovieSceneSequencePlaybackParams(ArrivalFrame, EUpdatePositionMethod::Play), {});
	return true;
}

void UTerDropshipComponent::HandleSequenceFinished()
{
	bSequenceFinished = true;
}

void UTerDropshipComponent::ClearSequence()
{
	if (UCameraShakeSourceComponent* ShakeSource = DeliveryShakeSource.Get())
	{
		ShakeSource->StopAllCameraShakes();
	}
	ALevelSequenceActor* Actor = SequenceActor;
	SequenceActor = nullptr;
	if (!IsValid(Actor))
	{
		return;
	}
	if (ULevelSequencePlayer* Player = Actor->GetSequencePlayer())
	{
		Player->OnFinished.RemoveDynamic(this, &ThisClass::HandleSequenceFinished);
		if (State == ETerDropshipState::Finished)
		{
			if (AActor* Owner = GetOwner())
			{
				Player->PreAnimatedState.DiscardAndRemoveEntityTokensForObject(*Owner);
				if (USceneComponent* Root = Owner->GetRootComponent())
				{
					Player->PreAnimatedState.DiscardAndRemoveEntityTokensForObject(*Root);
				}
			}
			Player->StopAtCurrentTime();
		}
		else
		{
			Player->Stop();
		}
	}
	Actor->Destroy();
}

void UTerDropshipComponent::FinishDelivery()
{
	SetState(ETerDropshipState::Finished);
	AActor* Owner = GetOwner();
	const FTransform FinalTransform = Owner->GetActorTransform();
	const bool bWasHidden = Owner->IsHidden();
	if (bHideAfterDeparture)
	{
		SetDropshipHidden(true);
	}
	ClearSequence();
	Owner->SetActorTransform(FinalTransform);
	if (bHideAfterDeparture)
	{
		SetDropshipHidden(true);
	}
	else
	{
		Owner->SetActorHiddenInGame(bWasHidden);
	}
	SetComponentTickEnabled(!WalkingCargo.IsEmpty());
	OnDeliveryFinished.Broadcast();
	OnDeliveryEndedNative.Broadcast(this);
}
