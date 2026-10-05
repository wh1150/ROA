#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerSugetFaceComponent.generated.h"

// 신규 SDF 얼굴 전용 컴포넌트. 기존 아틀라스 구현은 백업 클래스에 보존한다.
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent, DisplayName="Suget Face (SDF)"))
class TERGAME_API UTerSugetFaceComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTerSugetFaceComponent();
};
