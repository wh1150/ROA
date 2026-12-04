// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/TerSugetExcitedNotesComponent.h"

#include "Components/MaterialBillboardComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

void UTerSugetExcitedNotesComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyExcitedNotes();
	Super::EndPlay(EndPlayReason);
}

void UTerSugetExcitedNotesComponent::UpdateExcitedNotes(float DeltaSeconds, const FVector& Center, float Scale, UMaterialInterface* NoteMaterial)
{
	if (!NoteMaterial || GetOwner()->GetNetMode() == NM_DedicatedServer)
	{
		ClearExcitedNotes();
		return;
	}
	static const FName NoteVariantName(TEXT("NoteVariant"));
	static const FName NoteOpacityName(TEXT("NoteOpacity"));
	static const FName NoteTiltName(TEXT("NoteTilt"));
	// A later activation must honor a replacement presentation material.
	if (!bExcitedNotesActive && PooledExcitedNoteMaterial.Get() != NoteMaterial) DestroyExcitedNotes();
	if (ExcitedNotes.IsEmpty())
	{
		for (int32 Index = 0; Index < 5; ++Index)
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(NoteMaterial, GetOwner());
			Material->SetScalarParameterValue(NoteVariantName, Index % 2);
			Material->SetScalarParameterValue(NoteOpacityName, 0.0f);
			UMaterialBillboardComponent* Note = NewObject<UMaterialBillboardComponent>(GetOwner());
			Note->SetHiddenInGame(true);
			Note->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Note->SetGenerateOverlapEvents(false);
			Note->SetCastShadow(false);
			// The material-sprite proxy uses BaseSizeX vertically and BaseSizeY horizontally.
			Note->AddElement(Material, nullptr, false, 7.0f, 5.0f, nullptr);
			Note->RegisterComponent();
			ExcitedNotes.Add(Note);
			ExcitedNoteMaterials.Add(Material);
			ExcitedNoteOrigins.Add(Center);
			ExcitedNoteCycles.Add(INDEX_NONE);
			ExcitedNoteOpacities.Add(0.0f);
		}
	}
	if (!bExcitedNotesActive)
	{
		ExcitedNoteElapsed = 0.0f;
		ExcitedNoteOrigins.Init(Center, ExcitedNotes.Num());
		ExcitedNoteCycles.Init(INDEX_NONE, ExcitedNotes.Num());
		PooledExcitedNoteMaterial = NoteMaterial;
		for (UMaterialBillboardComponent* Note : ExcitedNotes) Note->SetHiddenInGame(false);
		bExcitedNotesActive = true;
	}
	ExcitedNoteElapsed += DeltaSeconds;
	const float NoteInterval = 0.5f;
	const float NoteLifetime = 2.0f;
	const float CycleDuration = ExcitedNotes.Num() * NoteInterval;
	for (int32 Index = 0; Index < ExcitedNotes.Num(); ++Index)
	{
		const float Age = ExcitedNoteElapsed - Index * NoteInterval;
		const int32 Cycle = Age >= 0.0f ? FMath::FloorToInt(Age / CycleDuration) : INDEX_NONE;
		if (Cycle != INDEX_NONE && Cycle != ExcitedNoteCycles[Index])
		{
			// Capture the emission position once; existing notes do not follow the bot.
			ExcitedNoteOrigins[Index] = Center;
			ExcitedNoteCycles[Index] = Cycle;
		}
		const float Phase = Age >= 0.0f ? FMath::Clamp(FMath::Fmod(Age, CycleDuration) / NoteLifetime, 0.0f, 1.0f) : 0.0f;
		const float Angle = Index * 2.399963f + FMath::Sin(Age * 2.0f) * 0.12f;
		// A short outward pop settles into the existing slow upward drift.
		const float Burst = 1.0f - FMath::Exp(-Phase * 12.0f);
		const float Radius = (46.0f + 38.0f * Burst + 8.0f * Phase) * Scale;
		const float BurstHeight = (Index % 3 - 1) * 12.0f * Burst;
		ExcitedNotes[Index]->SetWorldLocation(ExcitedNoteOrigins[Index] + FVector(
			FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, (8.0f + BurstHeight + 48.0f * Phase) * Scale));
		const float Opacity = Age >= 0.0f ?
			FMath::Clamp(Phase / 0.03f, 0.0f, 1.0f) * FMath::Clamp((1.0f - Phase) / 0.25f, 0.0f, 1.0f) : 0.0f;
		if (ExcitedNoteOpacities[Index] != Opacity)
		{
			ExcitedNoteMaterials[Index]->SetScalarParameterValue(NoteOpacityName, Opacity);
			ExcitedNoteOpacities[Index] = Opacity;
		}
		ExcitedNoteMaterials[Index]->SetScalarParameterValue(NoteTiltName, FMath::Sin(Age * 3.0f + Index) * 0.15f);
	}
}

// 상태가 바뀌면 음표를 숨긴다. 다음 진입에서 같은 빌보드와 머티리얼을 재사용한다.
void UTerSugetExcitedNotesComponent::ClearExcitedNotes()
{
	if (!bExcitedNotesActive) return;
	for (UMaterialBillboardComponent* Note : ExcitedNotes)
	{
		if (IsValid(Note)) Note->SetHiddenInGame(true);
	}
	bExcitedNotesActive = false;
	ExcitedNoteElapsed = 0.0f;
}

void UTerSugetExcitedNotesComponent::DestroyExcitedNotes()
{
	ClearExcitedNotes();
	for (UMaterialBillboardComponent* Note : ExcitedNotes)
	{
		if (IsValid(Note)) Note->DestroyComponent();
	}
	ExcitedNotes.Empty();
	ExcitedNoteMaterials.Empty();
	ExcitedNoteOrigins.Empty();
	ExcitedNoteCycles.Empty();
	ExcitedNoteOpacities.Empty();
	PooledExcitedNoteMaterial.Reset();
}
