#pragma once

#include "CoreMinimal.h"
#include "Misc/FrameRate.h"

class UMovieSceneSection;
class UWidgetAnimation;

// --- 배치와 불투명도를 서로 다른 호출부에서 갱신할 때 WBP 트랙을 재사용한다.
struct FTerWidgetOpacityTrack
{
    void Bind(const UWidgetAnimation* Animation, FName WidgetName);
    float Evaluate(float Elapsed) const;
    void Reset();

private:
    TArray<TWeakObjectPtr<UMovieSceneSection>, TInlineAllocator<1>> Sections;
    FFrameRate TickResolution;
    float StartTime = 0.0f;
};
