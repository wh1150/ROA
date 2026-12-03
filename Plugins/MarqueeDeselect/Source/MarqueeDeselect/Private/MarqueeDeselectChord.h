#pragma once

#include "GenericPlatform/GenericApplication.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace MarqueeDeselect
{
	inline bool IsDeselectChord(const FModifierKeysState& Mods)
	{
		if (!Mods.IsControlDown() || Mods.IsAltDown() || Mods.IsShiftDown())
		{
			return false;
		}

		if (Mods.IsCommandDown())
		{
			return true;
		}

#if PLATFORM_WINDOWS
		// FWindowsApplication leaves the Windows keys out of Slate's modifier state.
		return (::GetAsyncKeyState(VK_LWIN) & 0x8000) != 0 || (::GetAsyncKeyState(VK_RWIN) & 0x8000) != 0;
#else
		return false;
#endif
	}
}
