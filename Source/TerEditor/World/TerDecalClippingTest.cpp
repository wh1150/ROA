// Copyright Epic Games, Inc. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS

#include "Map/TerDecalComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "SceneProxies/DeferredDecalProxy.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDecalClippingTest, "Ter.Map.TerDecal.ClippingSurvivesSetDecalMaterial",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDecalClippingTest::RunTest(const FString& Parameters)
{
	// The two decal family parents; both carry the Clip parameters.
	UMaterialInterface* First = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/MapAssets/Decal/Graffiti/Materials/M_grafiti.M_grafiti"));
	UMaterialInterface* Second = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/MapAssets/Favelas/Materials/MM/MM_Decal.MM_Decal"));
	if (!TestNotNull(TEXT("graffiti parent"), First) || !TestNotNull(TEXT("decal parent"), Second))
	{
		return false;
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Actor = World->SpawnActor<AActor>();
	UTerDecalComponent* Decal = NewObject<UTerDecalComponent>(Actor, TEXT("Decal"));
	Actor->SetRootComponent(Decal);
	Decal->SetDecalMaterial(First);
	Decal->RegisterComponentWithWorld(World);

	auto ClipLeftOf = [](UMaterialInterface* Material)
	{
		float Value = -1.0f;
		Material->GetScalarParameterValue(FHashedMaterialParameterInfo(UTerDecalComponent::ClipLeftName), Value);
		return Value;
	};

	FTerDecalClipping Clip;
	Clip.Left = 0.5f;
	Decal->SetClippingOffset(Clip);
	World->SendAllEndOfFrameUpdates();
	UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Decal->GetRenderMaterial());
	TestTrue(TEXT("clipping builds an instance of the source"), MID && MID->Parent == First);
	TestEqual(TEXT("instance carries Clip Left"), MID ? ClipLeftOf(MID) : -1.0f, 0.5f);
	TestTrue(TEXT("proxy draws the instance"), Decal->SceneProxy && Decal->SceneProxy->DecalMaterial == MID);

	// The engine SetDecalMaterial is not virtual and does not refresh the instance itself.
	Decal->SetDecalMaterial(Second);
	World->SendAllEndOfFrameUpdates();
	MID = Cast<UMaterialInstanceDynamic>(Decal->GetRenderMaterial());
	TestTrue(TEXT("after SetDecalMaterial the instance follows the new material"), MID && MID->Parent == Second);
	TestEqual(TEXT("clipping kept after SetDecalMaterial"), MID ? ClipLeftOf(MID) : -1.0f, 0.5f);
	TestTrue(TEXT("proxy draws the new instance"), Decal->SceneProxy && Decal->SceneProxy->DecalMaterial == MID);
	TestTrue(TEXT("the user's material is untouched"), Decal->GetSourceMaterial() == Second);

	// Clearing the clipping drops the instance again.
	Decal->SetClippingOffset(FTerDecalClipping());
	World->SendAllEndOfFrameUpdates();
	TestTrue(TEXT("no clipping draws the source material"), Decal->GetRenderMaterial() == Second);
	return true;
}

#endif
