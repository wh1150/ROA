// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerSugetChestDiscoveryComponent.generated.h"

UCLASS()
class TERGAME_API UTerSugetChestDiscoveryComponent : public UActorComponent
{
	GENERATED_BODY()

private:
	friend class ATerSuget;

	// --- 상자 발견 및 시야 확인 -----------------------------
	void NoticeInteractable(AActor* Interactable, FVector InterestLocation, FName RequestId);
	void UpdateInterestSight(float DeltaSeconds, FName RequestId);

	float InterestVisibilityElapsed = 0.0f;
};
