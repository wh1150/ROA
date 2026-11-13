#include "Camera/Mode/TerCameraMode_Sequence.h"

#include "Camera/Sequence/TerSequenceCameraData.h"
#include "LevelSequence.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"

// --- 마커 사이 순환 구간과 역방향 재생 -----------------------------

void UTerCameraMode_Sequence::PlayPathTo(FFrameTime Frame)
{
	ProfilePathSegmentEnd = Frame;
	bProfilePathSegmentPending = !FMath::IsNearlyEqual(SequencePlayer->GetCurrentTime().Time.AsDecimal(), Frame.AsDecimal());
	SequencePlayer->Pause();
	if (!bProfilePathSegmentPending)
	{
		SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Frame, EUpdatePositionMethod::Jump));
		return;
	}
	FMovieSceneSequencePlayToParams Settings;
	Settings.bExclusive = false;
	SequencePlayer->PlayTo(FMovieSceneSequencePlaybackParams(Frame, EUpdatePositionMethod::Play), Settings);
}

bool UTerCameraMode_Sequence::PlayProfilePath(const FTerSequenceCameraPath& Path, int32 EntryStopIndex)
{
	if (ProfilePathSequence.Get() != Path.Sequence)
	{
		if (!PlaySequence(Path.Sequence, EPlaybackPhase::ProfilePath, false, false))
		{
			return false;
		}
		SequencePlayer->Pause();
		SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Path.Stops[EntryStopIndex], EUpdatePositionMethod::Jump));
	}
	ProfilePathSequence = Path.Sequence;
	ProfilePathAnchor = Path.AnchorProfile;
	ProfilePathStart = Path.Stops[0];
	ProfilePathEnd = Path.Stops.Last();
	ProfilePathTarget = Path.Stops[Path.TargetIndex];
	PlaybackPhase = EPlaybackPhase::ProfilePath;
	bUseSequenceCameraView = true;
	bProfileChangeAfterPath = false;

	FFrameTime Current = SequencePlayer->GetCurrentTime().Time;
	const double TickTolerance = FFrameRate::TransformTime(FFrameTime(1), Path.Sequence->GetMovieScene()->GetTickResolution(),
		SequencePlayer->GetFrameRate()).AsDecimal() + UE_DOUBLE_SMALL_NUMBER;
	for (FFrameTime Stop : Path.Stops)
	{
		if (FMath::IsNearlyEqual(Current.AsDecimal(), Stop.AsDecimal(), TickTolerance))
		{
			Current = Stop;
			SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Current, EUpdatePositionMethod::Jump));
			break;
		}
	}
	// 끝과 시작은 같은 구도다. Head의 반 바퀴 동률도 항상 Torso 쪽을 기준으로 판단한다.
	if (Current >= ProfilePathEnd)
	{
		Current = ProfilePathStart;
		SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Current, EUpdatePositionMethod::Jump));
	}
	const int32 StopCount = Path.Stops.Num() - 1;
	double Position = StopCount;
	for (int32 Index = 0; Index < StopCount; ++Index)
	{
		if (Current < Path.Stops[Index + 1])
		{
			Position = Index + (Current - Path.Stops[Index]).AsDecimal()
				/ (Path.Stops[Index + 1] - Path.Stops[Index]).AsDecimal();
			break;
		}
	}
	// 구간 길이 대신 부위 순서로 방향을 고른다. 반 바퀴 동률은 원래 인덱스 방향을 유지한다.
	double Distance = Path.TargetIndex - Position;
	if (Distance > StopCount / 2.0)
	{
		Distance -= StopCount;
	}
	else if (Distance < -StopCount / 2.0)
	{
		Distance += StopCount;
	}
	bProfilePathReverse = Distance < 0.0;
	if (bProfilePathReverse && Current <= ProfilePathStart)
	{
		Current = ProfilePathEnd;
		SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Current, EUpdatePositionMethod::Jump));
	}
	bProfilePathWrapPending = bProfilePathReverse ? ProfilePathTarget > Current : ProfilePathTarget < Current;
	PlayPathTo(bProfilePathWrapPending
		? (bProfilePathReverse ? ProfilePathStart : ProfilePathEnd)
		: ProfilePathTarget);
	return true;
}

bool UTerCameraMode_Sequence::ReturnToPathAnchor()
{
	if (PlaybackPhase != EPlaybackPhase::ProfilePath || !ProfilePathSequence.IsValid() || !SequencePlayer)
	{
		return false;
	}
	const double Current = SequencePlayer->GetCurrentTime().Time.AsDecimal();
	if (FMath::IsNearlyEqual(Current, ProfilePathStart.AsDecimal())
		|| FMath::IsNearlyEqual(Current, ProfilePathEnd.AsDecimal()))
	{
		return false;
	}
	FTerSequenceCameraPath Path;
	return SequenceData && SequenceData->ResolveProfilePath(ProfilePathAnchor, Path) && PlayProfilePath(Path);
}

void UTerCameraMode_Sequence::AdvanceProfilePath()
{
	const FFrameTime Current = SequencePlayer->GetCurrentTime().Time;
	if (SequencePlayer->IsPlaying())
	{
		const bool bReached = bProfilePathReverse ? Current <= ProfilePathSegmentEnd : Current >= ProfilePathSegmentEnd;
		if (bProfilePathSegmentPending && !bReached)
		{
			return;
		}
		// 비동기 평가가 재생을 재개해도 유지 상태에서는 목표 구도를 벗어나지 않는다.
		SequencePlayer->Pause();
		SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(ProfilePathSegmentEnd, EUpdatePositionMethod::Jump));
		bProfilePathSegmentPending = false;
	}
	else if (bProfilePathSegmentPending)
	{
		// PlayTo의 포함 끝점은 한 tick 뒤에서 일시정지할 수 있으므로 정확한 도착 키에 고정한다.
		SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(ProfilePathSegmentEnd, EUpdatePositionMethod::Jump));
		bProfilePathSegmentPending = false;
	}
	if (bProfilePathWrapPending)
	{
		bProfilePathWrapPending = false;
		SequencePlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(
			bProfilePathReverse ? ProfilePathEnd : ProfilePathStart, EUpdatePositionMethod::Jump));
		PlayPathTo(ProfilePathTarget);
	}
	else if (bProfileChangeAfterPath)
	{
		bProfileChangeAfterPath = false;
		ChangeProfile(ProfilePathAnchor);
	}
}
