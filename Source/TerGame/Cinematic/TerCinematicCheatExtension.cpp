#include "Cinematic/TerCinematicCheatExtension.h"

#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "Sections/MovieSceneSubSection.h"
#include "TerLogChannels.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UObject/UObjectIterator.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCinematicCheatExtension)

namespace TerCinematicCheatPrivate
{
	void Print(const FString& Line, const FColor& Color = FColor::Cyan)
	{
		UE_LOG(LogTer, Display, TEXT("SEQ CHEAT: %s"), *Line);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(INDEX_NONE, 8.f, Color, Line);
		}
	}

	FString SequenceName(const ULevelSequencePlayer* Player)
	{
		const UMovieSceneSequence* Sequence = Player ? Player->GetSequence() : nullptr;
		return Sequence ? Sequence->GetName() : TEXT("(none)");
	}
}

void UTerCinematicCheatExtension::TerSeqStatus()
{
#if !UE_BUILD_SHIPPING
	using namespace TerCinematicCheatPrivate;
	int32 Count = 0;
	for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
	{
		ULevelSequencePlayer* Player = It->GetSequencePlayer();
		ULevelSequence* Sequence = It->GetSequence();
		if (!Player || !Sequence)
		{
			continue;
		}
		++Count;
		const FQualifiedFrameTime Now = Player->GetCurrentTime();
		const FString State = Player->IsPlaying() ? TEXT("Playing") : Player->IsPaused() ? TEXT("Paused") : TEXT("Stopped");
		Print(FString::Printf(TEXT("%s  frame=%d  range=%d-%d  rate=%.2f  %s  (%s)"),
			*Sequence->GetName(), Now.Time.FrameNumber.Value,
			Player->GetStartTime().Time.FrameNumber.Value, Player->GetEndTime().Time.FrameNumber.Value,
			Player->GetPlayRate(), *State, *It->GetName()));

		// Shots/sub-sequences under the playhead (section ranges are in tick resolution).
		const UMovieScene* MovieScene = Sequence->GetMovieScene();
		if (!MovieScene)
		{
			continue;
		}
		const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
		const FFrameRate TickRate = MovieScene->GetTickResolution();
		const FFrameNumber NowTick = FFrameRate::TransformTime(Now.Time, Now.Rate, TickRate).FloorToFrame();
		for (const UMovieSceneTrack* Track : MovieScene->GetTracks())
		{
			for (const UMovieSceneSection* Section : Track ? Track->GetAllSections() : TArray<UMovieSceneSection*>())
			{
				const UMovieSceneSubSection* Sub = Cast<UMovieSceneSubSection>(Section);
				if (!Sub || !Sub->IsActive() || !Sub->GetRange().Contains(NowTick))
				{
					continue;
				}
				const TRange<FFrameNumber> Range = Sub->GetRange();
				const int32 Start = Range.HasLowerBound() ? FFrameRate::TransformTime(FFrameTime(Range.GetLowerBoundValue()), TickRate, DisplayRate).FloorToFrame().Value : 0;
				const int32 End = Range.HasUpperBound() ? FFrameRate::TransformTime(FFrameTime(Range.GetUpperBoundValue()), TickRate, DisplayRate).FloorToFrame().Value : 0;
				Print(FString::Printf(TEXT("    shot %s  %d-%d  (+%d)"),
					Sub->GetSequence() ? *Sub->GetSequence()->GetName() : TEXT("(none)"), Start, End, Now.Time.FrameNumber.Value - Start));
			}
		}
	}
	if (Count == 0)
	{
		Print(TEXT("no level sequence actors in this world."), FColor::Yellow);
	}
	const APlayerController* PC = GetPlayerController();
	const AActor* ViewTarget = PC ? PC->GetViewTarget() : nullptr;
	Print(FString::Printf(TEXT("view target: %s"), *GetNameSafe(ViewTarget)));
#endif
}

void UTerCinematicCheatExtension::TerSeqJump(const int32 Frame, const FString& NameFilter)
{
#if !UE_BUILD_SHIPPING
	using namespace TerCinematicCheatPrivate;
	ULevelSequencePlayer* Player = FindPlayer(NameFilter);
	if (!Player)
	{
		Print(TEXT("TerSeqJump: no matching sequence."), FColor::Yellow);
		return;
	}
	// Jump skips events in the skipped range; playback then continues, so events after Frame fire normally.
	FMovieSceneSequencePlaybackParams Params(FFrameTime(Frame), EUpdatePositionMethod::Jump);
	Player->SetPlaybackPosition(Params);
	if (!Player->IsPlaying())
	{
		Player->Play();
	}
	Print(FString::Printf(TEXT("TerSeqJump: %s -> frame %d"), *SequenceName(Player), Frame));
#endif
}

void UTerCinematicCheatExtension::TerSeqRate(const float Rate, const FString& NameFilter)
{
#if !UE_BUILD_SHIPPING
	using namespace TerCinematicCheatPrivate;
	ULevelSequencePlayer* Player = FindPlayer(NameFilter);
	if (!Player || Rate <= 0.f)
	{
		Print(TEXT("TerSeqRate: no matching sequence, or rate <= 0."), FColor::Yellow);
		return;
	}
	Player->SetPlayRate(Rate);
	Print(FString::Printf(TEXT("TerSeqRate: %s x%.2f"), *SequenceName(Player), Rate));
#endif
}

void UTerCinematicCheatExtension::TerSeqPause(const FString& NameFilter)
{
#if !UE_BUILD_SHIPPING
	using namespace TerCinematicCheatPrivate;
	ULevelSequencePlayer* Player = FindPlayer(NameFilter);
	if (!Player)
	{
		Print(TEXT("TerSeqPause: no matching sequence."), FColor::Yellow);
		return;
	}
	if (Player->IsPlaying())
	{
		Player->Pause();
	}
	else
	{
		Player->Play();
	}
	Print(FString::Printf(TEXT("TerSeqPause: %s %s at frame %d"), *SequenceName(Player),
		Player->IsPlaying() ? TEXT("resumed") : TEXT("paused"), Player->GetCurrentTime().Time.FrameNumber.Value));
#endif
}

void UTerCinematicCheatExtension::TerTitleSkip()
{
#if !UE_BUILD_SHIPPING
	using namespace TerCinematicCheatPrivate;
	for (TObjectIterator<UTerMainMenuWidget> It; It; ++It)
	{
		UTerMainMenuWidget* Menu = *It;
		if (!IsValid(Menu) || Menu->GetWorld() != GetWorld() || !Menu->IsActivated())
		{
			continue;
		}
		// StartGame is private; call it through reflection so the cheat runs exactly the button's path.
		if (UFunction* StartGame = Menu->FindFunction(TEXT("StartGame")))
		{
			Menu->ProcessEvent(StartGame, nullptr);
			Print(FString::Printf(TEXT("TerTitleSkip: pressed Start on %s"), *Menu->GetName()));
			return;
		}
	}
	Print(TEXT("TerTitleSkip: no active main menu in this world."), FColor::Yellow);
#endif
}

ULevelSequencePlayer* UTerCinematicCheatExtension::FindPlayer(const FString& NameFilter) const
{
	ULevelSequencePlayer* Paused = nullptr;
	ULevelSequencePlayer* Any = nullptr;
	for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
	{
		ULevelSequencePlayer* Player = It->GetSequencePlayer();
		const ULevelSequence* Sequence = It->GetSequence();
		if (!Player || !Sequence || (!NameFilter.IsEmpty() && !Sequence->GetName().Contains(NameFilter)))
		{
			continue;
		}
		if (Player->IsPlaying())
		{
			return Player;
		}
		if (!Paused && Player->IsPaused())
		{
			Paused = Player;
		}
		if (!Any)
		{
			Any = Player;
		}
	}
	return Paused ? Paused : Any;
}
