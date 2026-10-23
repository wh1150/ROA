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

	/** Direction in degrees relative to the player: 0 front, 90 right, 180 back. */
	UFUNCTION(Exec)
	void TerPlayerHitSmall(float DirectionDegrees = 0.0f);

	UFUNCTION(Exec)
	void TerPlayerHitMiddle(float DirectionDegrees = 0.0f);

	UFUNCTION(Exec)
	void TerPlayerHitLarge(float DirectionDegrees = 0.0f);

	UFUNCTION(Exec)
	void TerPlayerGuardBreak(float DirectionDegrees = 0.0f);

	/** Equips a Burst Slot Upgrade Module (asset name such as DA_CoopModule_PinRainDense, or a full object path) on one Burst slot tag (Ter.Item.Equipment.GreatSword.Burst2). */
	UFUNCTION(Exec)
	void TerBurstModuleEquip(const FString& BurstAttackTag, const FString& Module);

	UFUNCTION(Exec)
	void TerBurstModuleClear(const FString& BurstAttackTag);

	/** Logs every Burst slot of the current attack preset and its equipped module. */
	UFUNCTION(Exec)
	void TerBurstModuleDump();

private:
	UTerPlayerCombatComponent* GetPlayerCombat() const;
	class ATerPlayerState* GetAuthorityPlayerState() const;
	void RequestReaction(const FTerCombatReactionResult& Result, float DirectionDegrees);
};
