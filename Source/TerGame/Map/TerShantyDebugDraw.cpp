// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerShantyDebugDraw.h"

#include "DebugRenderSceneProxy.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UTerShantyDebugDrawComponent::UTerShantyDebugDrawComponent()
{
	bIsEditorOnly = true;
	SetCastShadow(false);
	SetGenerateOverlapEvents(false);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bSelectable = false;
	bHiddenInGame = true;
}

void UTerShantyDebugDrawComponent::SetOverlay(TArray<FLine>&& InLines, TArray<FText>&& InTexts)
{
	Lines = MoveTemp(InLines);
	Texts = MoveTemp(InTexts);
	OverlayBounds = FBox(ForceInit);
	for (const FLine& L : Lines) { OverlayBounds += L.A; OverlayBounds += L.B; }
	for (const FText& T : Texts) { OverlayBounds += T.Location; }
	UpdateBounds();
	MarkRenderStateDirty();
}

void UTerShantyDebugDrawComponent::ClearOverlay()
{
	SetOverlay({}, {});
}

UTerShantyDebugDrawComponent* UTerShantyDebugDrawComponent::FindOrCreate(AActor* Owner)
{
	if (!Owner || !Owner->GetWorld() || Owner->GetWorld()->IsGameWorld())
	{
		return nullptr;
	}
	if (UTerShantyDebugDrawComponent* Existing = Owner->FindComponentByClass<UTerShantyDebugDrawComponent>())
	{
		return Existing;
	}
	UTerShantyDebugDrawComponent* C = NewObject<UTerShantyDebugDrawComponent>(Owner, TEXT("ShantyDebugDraw"), RF_Transient);
	if (USceneComponent* Root = Owner->GetRootComponent())
	{
		C->SetupAttachment(Root);
	}
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->SetWorldTransform(FTransform::Identity);
	C->RegisterComponent();
	return C;
}

FDebugRenderSceneProxy* UTerShantyDebugDrawComponent::CreateDebugSceneProxy()
{
	FDebugRenderSceneProxy* Proxy = new FDebugRenderSceneProxy(this);
	// "Editor" is on in every editor viewport ("Game" would hide it unless G is pressed).
	Proxy->ViewFlagName = TEXT("Editor");
	Proxy->ViewFlagIndex = uint32(FEngineShowFlags::FindIndexByName(*Proxy->ViewFlagName));
	Proxy->Lines.Reserve(Lines.Num());
	for (const FLine& L : Lines)
	{
		Proxy->Lines.Emplace(L.A, L.B, L.Color, L.Thickness, SDPG_Foreground);
	}
	Proxy->Texts.Reserve(Texts.Num());
	for (const FText& T : Texts)
	{
		Proxy->Texts.Emplace(T.Text, T.Location, FLinearColor(T.Color));
	}
	return Proxy;
}

FBoxSphereBounds UTerShantyDebugDrawComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	return OverlayBounds.IsValid ? FBoxSphereBounds(OverlayBounds.ExpandBy(100.0)) : FBoxSphereBounds(FVector::ZeroVector, FVector(100.0), 100.0);
}
