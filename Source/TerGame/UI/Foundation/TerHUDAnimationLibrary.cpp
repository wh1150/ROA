#include "UI/Foundation/TerHUDAnimationLibrary.h"

#include "Engine/Engine.h"
#include "Engine/World.h"

float UTerHUDAnimationLibrary::GetHUDDeltaSeconds(const UObject* WorldContextObject)
{
    const UWorld* World = GEngine && IsValid(WorldContextObject)
        ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
    return World && !World->IsPaused() ? FMath::Max(0.0f, World->GetDeltaSeconds()) : 0.0f;
}
