#include "UI/Foundation/TerWidgetOpacityTrack.h"

#include "Animation/WidgetAnimation.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "MovieScene.h"
#include "MovieSceneSection.h"
#include "MovieSceneTrack.h"

void FTerWidgetOpacityTrack::Bind(const UWidgetAnimation* Animation, FName WidgetName)
{
    Reset();
    const UMovieScene* Scene = Animation ? Animation->GetMovieScene() : nullptr;
    if (!Scene)
    {
        return;
    }

    static const FName OpacityTrack(TEXT("RenderOpacity"));
    TickResolution = Scene->GetTickResolution();
    StartTime = Animation->GetStartTime();
    for (const FWidgetAnimationBinding& Binding : Animation->GetBindings())
    {
        const FMovieSceneBinding* SceneBinding = Binding.WidgetName == WidgetName
            ? Scene->FindBinding(Binding.AnimationGuid) : nullptr;
        if (!SceneBinding)
        {
            continue;
        }
        for (const UMovieSceneTrack* Track : SceneBinding->GetTracks())
        {
            if (Track && Track->GetTrackName() == OpacityTrack)
            {
                for (UMovieSceneSection* Section : Track->GetAllSections())
                {
                    if (Section && Section->GetChannelProxy().GetChannel<FMovieSceneFloatChannel>(0))
                    {
                        Sections.Add(Section);
                    }
                }
            }
        }
    }
}

float FTerWidgetOpacityTrack::Evaluate(float Elapsed) const
{
    if (Sections.IsEmpty())
    {
        return 1.0f;
    }
    const FFrameTime Time = TickResolution.AsFrameTime(StartTime + Elapsed);
    for (const TWeakObjectPtr<UMovieSceneSection>& Entry : Sections)
    {
        const UMovieSceneSection* Section = Entry.Get();
        const FMovieSceneFloatChannel* Channel = Section
            ? Section->GetChannelProxy().GetChannel<FMovieSceneFloatChannel>(0) : nullptr;
        float Opacity = 1.0f;
        if (Channel && Channel->Evaluate(Time, Opacity))
        {
            return FMath::Clamp(Opacity, 0.0f, 1.0f);
        }
    }
    return 1.0f;
}

void FTerWidgetOpacityTrack::Reset()
{
    Sections.Reset();
}
