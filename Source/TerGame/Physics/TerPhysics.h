#pragma once

#include "Engine/EngineTypes.h"

namespace TerTraceChannel
{
	inline constexpr ECollisionChannel Traversable = ECC_GameTraceChannel1;
	inline constexpr ECollisionChannel Mouse = ECC_GameTraceChannel2;
	inline constexpr ECollisionChannel Combat = ECC_GameTraceChannel4;
}

namespace TerObjectType
{
	inline constexpr ECollisionChannel Obstacle = ECC_GameTraceChannel3;
	inline constexpr ECollisionChannel Player = ECC_GameTraceChannel5;
	inline constexpr ECollisionChannel Enemy = ECC_GameTraceChannel6;
	inline constexpr ECollisionChannel Attack = ECC_GameTraceChannel7;
	inline constexpr ECollisionChannel Interactable = ECC_GameTraceChannel8;
	inline constexpr ECollisionChannel ArenaBarrier = ECC_GameTraceChannel9;
	inline constexpr ECollisionChannel Breakable = ECC_GameTraceChannel10;
}

namespace TerCollisionProfile
{
	/** Pawn responses with Camera ignored, so companions never pull the player camera. */
	inline const FName Companion(TEXT("Companion"));
	inline const FName ArenaBarrier(TEXT("ArenaBarrier"));
	inline const FName Breakable(TEXT("Breakable"));
}
