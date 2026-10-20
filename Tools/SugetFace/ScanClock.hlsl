// R: world game-time anchor, G: scan elapsed at anchor, B: owner clock rate, A: enabled.
// Disabled by default to preserve fixed-time material preview instances.
return Clock.a > 0.5 ? (GameTime - Clock.r) * Clock.b + Clock.g - Arrival : LegacyElapsed;
