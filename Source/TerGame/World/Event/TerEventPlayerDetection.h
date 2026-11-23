#pragma once

#include "UObject/Interface.h"
#include "TerEventPlayerDetection.generated.h"

class ATerCharacter;

UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class UTerEventPlayerDetection : public UInterface
{
    GENERATED_BODY()
};

class TERGAME_API ITerEventPlayerDetection
{
    GENERATED_BODY()

public:
    virtual bool ForceDetectPlayer(ATerCharacter* Player) = 0;
};
