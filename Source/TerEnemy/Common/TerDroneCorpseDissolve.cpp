#include "Common/TerDroneCorpseDissolve.h"

#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

void FTerDroneCorpseDissolve::Begin(UObject* Owner, UMaterialInterface* Parent, TConstArrayView<UMeshComponent*> Meshes, const float Duration)
{
	if (IsActive() || !Parent) return;
	TArray<UMaterialInstanceDynamic*, TInlineAllocator<8>> Prepared;
	TArray<FMaterialParameterInfo> Scalars, Vectors, Textures;
	TArray<FGuid> Ids;
	Parent->GetAllScalarParameterInfo(Scalars, Ids);
	Parent->GetAllVectorParameterInfo(Vectors, Ids);
	Parent->GetAllTextureParameterInfo(Textures, Ids);
	for (UMeshComponent* Mesh : Meshes)
	{
		if (!Mesh || !Mesh->IsVisible() || Mesh->GetNumMaterials() == 0) continue;
		FTerDroneCorpseDissolveMesh& Target = Targets.AddDefaulted_GetRef();
		Target.Mesh = Mesh;
		const float StartOffset = FMath::FRandRange(-StartTimeJitter, StartTimeJitter) / FMath::Max(Duration, UE_SMALL_NUMBER);
		const float DurationScale = FMath::FRandRange(MinDurationScale, MaxDurationScale);
		Mesh->SetCustomPrimitiveDataFloat(StartOffsetDataIndex, StartOffset);
		Mesh->SetCustomPrimitiveDataFloat(DurationRateDataIndex, 1.0f / DurationScale);
		// The shader evaluates saturate((Progress - Offset) * Rate), so this piece is gone at Offset + Scale.
		Target.EndProgress = StartOffset + DurationScale;
		// Resting pieces stop invalidating cached (virtual) shadow pages, so the mask change would never reach the shadow.
		Target.ShadowBehavior = Mesh->ShadowCacheInvalidationBehavior;
		Mesh->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Always;
		Mesh->MarkRenderStateDirty();
		for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
		{
			UMaterialInterface* Original = Mesh->GetMaterial(Index);
			Target.Materials.Add(Original);
			FTerDroneCorpseDissolveMaterial* Cached = Materials.FindByPredicate([Original](const auto& Entry) { return Entry.Original == Original; });
			if (!Cached)
			{
				UMaterialInterface* Source = Original;
				const TObjectPtr<UMaterialInterface>* Variant = nullptr;
				while (Source && !(Variant = Replacements.Find(Source)))
				{
					const UMaterialInstance* Instance = Cast<UMaterialInstance>(Source);
					Source = Instance ? Instance->Parent.Get() : nullptr;
				}
				if (!Variant) continue;
				UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(*Variant, Owner);
				if (!MID) continue;
				Cached = &Materials.AddDefaulted_GetRef();
				Cached->Original = Original;
				Cached->Dissolving = MID;
			}
			// Preserve textures, normals, surface parameters and the current hull/cut-face state.
			if (!Prepared.Contains(Cached->Dissolving))
			{
				UMaterialInstanceDynamic* MID = Cached->Dissolving;
				MID->CopyMaterialUniformParameters(Original);
				for (const FMaterialParameterInfo& Info : Scalars)
				{
					float Value;
					if (Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(Info), Value)) MID->SetScalarParameterValue(Info.Name, Value);
				}
				for (const FMaterialParameterInfo& Info : Vectors)
				{
					FLinearColor Value;
					if (Parent->GetVectorParameterValue(FHashedMaterialParameterInfo(Info), Value)) MID->SetVectorParameterValue(Info.Name, Value);
				}
				for (const FMaterialParameterInfo& Info : Textures)
				{
					UTexture* Value;
					if (Parent->GetTextureParameterValue(FHashedMaterialParameterInfo(Info), Value)) MID->SetTextureParameterValue(Info.Name, Value);
				}
				Prepared.Add(MID);
			}
			Mesh->SetMaterial(Index, Cached->Dissolving);
		}
	}
	// Only reset the shader here; the caller's first Update decides which pieces are already finished.
	for (const auto& Entry : Materials) Entry.Dissolving->SetScalarParameterValue(TEXT("DissolveAmount"), 0.0f);
}

void FTerDroneCorpseDissolve::Update(const float Progress)
{
	static const FName AmountName(TEXT("DissolveAmount"));
	for (const auto& Entry : Materials)
	{
		// The shader clamps after subtracting the mesh offset, so early/late pieces keep a full duration.
		Entry.Dissolving->SetScalarParameterValue(AmountName, Progress);
	}
	// Remove each piece, and with it its shadow, as soon as its own dissolve completes.
	for (FTerDroneCorpseDissolveMesh& Target : Targets)
	{
		if (Target.bHidden || Progress < Target.EndProgress) continue;
		Target.bHidden = true;
		if (UMeshComponent* Mesh = Target.Mesh.Get()) Mesh->SetVisibility(false);
	}
}

void FTerDroneCorpseDissolve::Reset()
{
	for (const FTerDroneCorpseDissolveMesh& Target : Targets)
	{
		if (UMeshComponent* Mesh = Target.Mesh.Get())
		{
			Mesh->SetCustomPrimitiveDataFloat(StartOffsetDataIndex, 0.0f);
			Mesh->SetCustomPrimitiveDataFloat(DurationRateDataIndex, 1.0f);
			for (int32 Index = 0; Index < Target.Materials.Num(); ++Index) Mesh->SetMaterial(Index, Target.Materials[Index]);
			Mesh->ShadowCacheInvalidationBehavior = Target.ShadowBehavior;
			Mesh->MarkRenderStateDirty();
			if (Target.bHidden) Mesh->SetVisibility(true);
		}
	}
	Targets.Reset();
	Update(0.0f);
}
