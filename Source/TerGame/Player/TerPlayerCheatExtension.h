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
	/** Sets the attack speed attribute's base multiplier; applies on the next Ter Attack Speed notify. */
	UFUNCTION(Exec)
	void AttackSpeed(float Multiplier = 1.0f);

	/** 0: normal, 1: protect Health, 2: ignore incoming combat hits. */
	UFUNCTION(Exec)
	void TerPlayerCheatMode(int32 Mode);

	UFUNCTION(Exec)
	void TerPlayerHeal();
	
	UFUNCTION(Exec)
	void TerPlayerDie();
	
	UFUNCTION(Exec)
	void TerRespawn();
	
	UFUNCTION(Exec)
	void TerRespawnStatus();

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
	void TerPlayerHitFalldown(float DirectionDegrees = 0.0f);

	UFUNCTION(Exec)
	void TerPlayerGuardBreak(float DirectionDegrees = 0.0f);

private:
	UTerPlayerCombatComponent* GetPlayerCombat() const;
	void RequestReaction(const FTerCombatReactionResult& Result, float DirectionDegrees);
};
