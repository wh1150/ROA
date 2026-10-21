// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/CheatManager.h"
#include "TerPlayerCheatExtension.generated.h"

class UTerPlayerCombatComponent;
struct FTerCombatReactionResult;

/** Development-only commands for the owning controller's current player pawn. */
UCLASS()
class TERGAME_API UTerPlayerCheatExtension : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** 0: normal, 1: protect Health, 2: ignore incoming combat hits. */
	UFUNCTION(Exec)
	void TerPlayerCheatMode(int32 Mode);

	UFUNCTION(Exec)
	void TerPlayerHeal();

	/** 1: refill and preserve shield while retaining hit reactions, 0: normal shield consumption. */
	UFUNCTION(Exec)
	void TerPlayerInfiniteShield(int32 Enabled = 1);

	/** Direction in degrees relative to the player: 0 front, 90 right, 180 back. */
	UFUNCTION(Exec)
	void TerPlayerHitSmall(float DirectionDegrees = 0.0f);

	UFUNCTION(Exec)
	void TerPlayerHitMiddle(float DirectionDegrees = 0.0f);

	UFUNCTION(Exec)
	void TerPlayerHitLarge(float DirectionDegrees = 0.0f);

	UFUNCTION(Exec)
	void TerPlayerGuardBreak(float DirectionDegrees = 0.0f);

private:
	UTerPlayerCombatComponent* GetPlayerCombat() const;
	void RequestReaction(const FTerCombatReactionResult& Result, float DirectionDegrees);
};
