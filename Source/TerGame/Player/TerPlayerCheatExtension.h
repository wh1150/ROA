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
	/** Test multiplier used only inside Ter Attack Speed notify windows. 1 restores normal speed. */
	UFUNCTION(Exec)
	void AttackSpeed(float Multiplier = 1.0f);

	float GetAttackSpeedMultiplier() const { return AttackSpeedMultiplier; }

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
	float AttackSpeedMultiplier = 1.0f;

	UTerPlayerCombatComponent* GetPlayerCombat() const;
	void RequestReaction(const FTerCombatReactionResult& Result, float DirectionDegrees);
};
