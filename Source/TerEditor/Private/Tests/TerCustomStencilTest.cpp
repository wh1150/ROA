// Copyright Epic Games, Inc. All Rights Reserved.

#include "Rendering/TerCustomStencil.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerCustomStencilTest,
	"Ter.Rendering.CustomStencil",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCustomStencilTest::RunTest(const FString& Parameters)
{
	// 1. All valid SizeIndex [0..3] x MeshId [1..31] encode into [1..127] and round-trip cleanly.
	for (int32 SizeIndex = 0; SizeIndex < TerCustomStencil::MeshBlendSizeCount; ++SizeIndex)
	{
		for (int32 MeshId = TerCustomStencil::MeshBlendIdMin; MeshId <= TerCustomStencil::MeshBlendIdMax; ++MeshId)
		{
			const int32 Encoded = TerCustomStencil::EncodeMeshBlendStencil(SizeIndex, MeshId);
			TestTrue(TEXT("Encoded stencil is within MeshBlend range"),
				Encoded >= TerCustomStencil::MeshBlendMin && Encoded <= TerCustomStencil::MeshBlendMax);
			TestTrue(TEXT("Encoded stencil passes IsMeshBlendStencil"),
				TerCustomStencil::IsMeshBlendStencil(Encoded));
			TestEqual(TEXT("Decoded size matches"),
				TerCustomStencil::DecodeMeshBlendSize(Encoded), SizeIndex);
			TestEqual(TEXT("Decoded mesh ID matches"),
				TerCustomStencil::DecodeMeshBlendId(Encoded), MeshId);
		}
	}

	// 2. Invalid encode inputs return None (0), and invalid/reserved boundary values fail IsMeshBlendStencil.
	TestEqual(TEXT("Negative SizeIndex fails"), TerCustomStencil::EncodeMeshBlendStencil(-1, 1), TerCustomStencil::None);
	TestEqual(TEXT("Overflow SizeIndex fails"), TerCustomStencil::EncodeMeshBlendStencil(4, 1), TerCustomStencil::None);
	TestEqual(TEXT("Zero MeshId fails"), TerCustomStencil::EncodeMeshBlendStencil(0, 0), TerCustomStencil::None);
	TestEqual(TEXT("Overflow MeshId fails"), TerCustomStencil::EncodeMeshBlendStencil(0, 32), TerCustomStencil::None);

	const int32 InvalidBlendValues[] = { 0, 32, 64, 96, 128, 192, 245, 246, 247, 255 };
	for (int32 Value : InvalidBlendValues)
	{
		TestFalse(FString::Printf(TEXT("Value %d must not be treated as MeshBlend"), Value),
			TerCustomStencil::IsMeshBlendStencil(Value));
	}

	// 3. Band separation invariants.
	TestTrue(TEXT("MeshBlend band stays below DynamicPool"),
		TerCustomStencil::MeshBlendMax < TerCustomStencil::DynamicPoolMin);
	TestTrue(TEXT("DynamicPool stays below fixed reservations"),
		TerCustomStencil::DynamicPoolMax < TerCustomStencil::CinematicMask
		&& TerCustomStencil::CinematicMask < TerCustomStencil::AreaTransitionExclude
		&& TerCustomStencil::AreaTransitionExclude < TerCustomStencil::ScanOrbit);

	// 4. AcquireDynamicStencil respects pool bounds, preference order, ExtraUsed, and exhaustion.
	TestEqual(TEXT("PreferHigh starts at DynamicPoolMax"),
		TerCustomStencil::AcquireDynamicStencil(nullptr, true, nullptr), TerCustomStencil::DynamicPoolMax);
	TestEqual(TEXT("PreferLow starts at DynamicPoolMin"),
		TerCustomStencil::AcquireDynamicStencil(nullptr, false, nullptr), TerCustomStencil::DynamicPoolMin);

	TSet<int32> ExtraUsed;
	ExtraUsed.Add(TerCustomStencil::DynamicPoolMax);
	ExtraUsed.Add(TerCustomStencil::DynamicPoolMin);
	TestEqual(TEXT("PreferHigh skips occupied max"),
		TerCustomStencil::AcquireDynamicStencil(nullptr, true, &ExtraUsed), TerCustomStencil::DynamicPoolMax - 1);
	TestEqual(TEXT("PreferLow skips occupied min"),
		TerCustomStencil::AcquireDynamicStencil(nullptr, false, &ExtraUsed), TerCustomStencil::DynamicPoolMin + 1);

	for (int32 Stencil = TerCustomStencil::DynamicPoolMin; Stencil <= TerCustomStencil::DynamicPoolMax; ++Stencil)
	{
		ExtraUsed.Add(Stencil);
	}
	TestEqual(TEXT("Exhausted dynamic pool returns None (0)"),
		TerCustomStencil::AcquireDynamicStencil(nullptr, true, &ExtraUsed), TerCustomStencil::None);

	return true;
}

#endif
