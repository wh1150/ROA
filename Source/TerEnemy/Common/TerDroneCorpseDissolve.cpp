#include "Common/TerDroneCorpseDissolve.h"

#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

void FTerDroneCorpseDissolve::InitializeMaterials()
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Originals[] = {
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/MI_Drone02_A")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/MI_Drone02_B")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/MI_Drone02_C")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/MI_Drone02_D")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/DroneCarrier/Material/M_DC_Hull")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/DroneCarrier/Material/M_DC_Interior")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/DroneCarrier/Material/M_DC_CutFace"))
	};
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Variants[] = {
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/Corpse/MI_Drone02_A_CorpseGlitch")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/Corpse/MI_Drone02_B_CorpseGlitch")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/Corpse/MI_Drone02_C_CorpseGlitch")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/Corpse/MI_Drone02_D_CorpseGlitch")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/Corpse/M_DC_Hull_CorpseGlitch")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/Corpse/M_DC_Interior_CorpseGlitch")),
		ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/Ter/Enemy/Drone/Material/Corpse/M_DC_CutFace_CorpseGlitch"))
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Originals); ++Index)
	{
		if (Originals[Index].Object && Variants[Index].Object) Replacements.Add(Originals[Index].Object, Variants[Index].Object);
	}
}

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
		Mesh->SetCustomPrimitiveDataFloat(StartOffsetDataIndex, FMath::FRandRange(-StartTimeJitter, StartTimeJitter) / FMath::Max(Duration, UE_SMALL_NUMBER));
		Mesh->SetCustomPrimitiveDataFloat(DurationRateDataIndex, 1.0f / FMath::FRandRange(MinDurationScale, MaxDurationScale));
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
	Update(0.0f);
}

void FTerDroneCorpseDissolve::Update(const float Progress)
{
	static const FName AmountName(TEXT("DissolveAmount"));
	for (const auto& Entry : Materials)
	{
		// The shader clamps after subtracting the mesh offset, so early/late pieces keep a full duration.
		Entry.Dissolving->SetScalarParameterValue(AmountName, Progress);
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
		}
	}
	Targets.Reset();
	Update(0.0f);
}
