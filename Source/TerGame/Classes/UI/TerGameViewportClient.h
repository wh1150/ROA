// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CommonGameViewportClient.h"
#include "TerGameViewportClient.generated.h"

/**
 * Ter's CommonUI-aware game viewport client.
 *
 * CommonUI routes input through this viewport client before it reaches the
 * gameplay layer. The implementation also preserves Lyra's platform-aware
 * software cursor behavior without depending on the LyraGame module.
 */
UCLASS(BlueprintType)
class TERGAME_API UTerGameViewportClient : public UCommonGameViewportClient
{
	GENERATED_BODY()

public:
	UTerGameViewportClient();

	virtual void Init(FWorldContext& WorldContext, UGameInstance* OwningGameInstance, bool bCreateNewAudioDevice) override;
};
