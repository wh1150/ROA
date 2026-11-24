#pragma once

class ATerShantyHouse;

namespace TerSlumUtilities
{
	/**
	 * Rebuild the static service cable from the house marker to the nearest power-line socket.
	 * Existing cable pieces that already match are kept, so a no-op refresh leaves the house untouched.
	 * bMarkDirty marks the house package dirty only when the cable actually changed (editor worlds).
	 */
	void RefreshHousePowerDrop(ATerShantyHouse* House, bool bMarkDirty = false);
}
