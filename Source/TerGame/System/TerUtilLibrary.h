#pragma once

#include "Engine/World.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerUtilLibrary.generated.h"

UCLASS()
class TERGAME_API UTerUtilLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 컨텍스트의 월드 서브시스템 조회. 없으면 nullptr 반환. */
	template <typename TSubsystemClass>
	static TSubsystemClass* GetWorldSubsystem(const UObject* WorldContextObject)
	{
		const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
		return UWorld::GetSubsystem<TSubsystemClass>(World);
	}

	/** 직전 결과를 제외한 랜덤 선택. */
	UFUNCTION(BlueprintCallable, Category="Ter|Util|Random", meta=(DisplayName="Random Index Excluding Previous"))
	static int32 RandomIndexExcluding(int32 Count, int32 PreviousIndex = -1);
};
