#include "Companion/Customization/TerSugetPaintComponent.h"

#include "Companion/TerSuget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TextureResource.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* PaintSlot = TEXT("SugetBodyPaint");
}

UTerSugetPaintComponent::UTerSugetPaintComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Game/Ter/Character/Suget/Customization/MI_SugetPaint.MI_SugetPaint"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Mesh(
		TEXT("/Game/Ter/Character/Suget/Customization/SKM_SugetBodyPaintPreview.SKM_SugetBodyPaintPreview"));
	PaintMaterial = Material.Object;
	PreviewMesh = Mesh.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> VisorMesh(TEXT("/Game/Ter/Character/Suget/Customization/SM_SugetVisorPaintPreview.SM_SugetVisorPaintPreview"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Visor(TEXT("/Game/Ter/Character/Suget/Customization/M_SugetVisorPaint.M_SugetVisorPaint"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Original(TEXT("/Game/Ter/Character/Suget/Face/Scan/M_SugetScanFace.M_SugetScanFace"));
	PreviewVisorMesh = VisorMesh.Object;
	VisorMaterial = Visor.Object;
	OriginalVisorMaterial = Original.Object;
}

void UTerSugetPaintComponent::BeginPlay()
{
	Super::BeginPlay();
	// A cosmetic belongs to the local profile, independently of gameplay save slots.
	if (GetNetMode() == NM_DedicatedServer) return;
	if (UGameplayStatics::DoesSaveGameExist(PaintSlot, 0))
	{
		const UTerSugetPaintSaveGame* Saved = Cast<UTerSugetPaintSaveGame>(UGameplayStatics::LoadGameFromSlot(PaintSlot, 0));
		if (Saved && (Saved->Version == 1 || Saved->Version == 2) && Saved->PositivePixels.Num() == TextureSize * TextureSize &&
			Saved->NegativePixels.Num() == TextureSize * TextureSize)
		{
			PositivePixels = Saved->PositivePixels;
			NegativePixels = Saved->NegativePixels;
			if (Saved->Version == 2) VisorPixels = Saved->VisorPixels;
		}
	}
	EnsureTextures();
	if (ATerSuget* Suget = Cast<ATerSuget>(GetOwner())) ApplyToMesh(Suget->GetSugetMesh());
}

void UTerSugetPaintComponent::EnsureTextures()
{
	if (PositiveTexture) return;
	if (PositivePixels.Num() != TextureSize * TextureSize) PositivePixels.Init(FColor(0, 0, 0, 0), TextureSize * TextureSize);
	if (NegativePixels.Num() != TextureSize * TextureSize) NegativePixels.Init(FColor(0, 0, 0, 0), TextureSize * TextureSize);
	if (VisorPixels.Num() != TextureSize * TextureSize) VisorPixels.Init(FColor(0, 0, 0, 0), TextureSize * TextureSize);
	VisorTexture = UTexture2D::CreateTransient(TextureSize, TextureSize, PF_B8G8R8A8);
	PositiveTexture = UTexture2D::CreateTransient(TextureSize, TextureSize, PF_B8G8R8A8);
	NegativeTexture = UTexture2D::CreateTransient(TextureSize, TextureSize, PF_B8G8R8A8);
	for (UTexture2D* Texture : {PositiveTexture.Get(), NegativeTexture.Get(), VisorTexture.Get()})
	{
		Texture->SRGB = true;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->Filter = TF_Bilinear;
	}
	UploadPaint();
}

void UTerSugetPaintComponent::UploadPaint()
{
	if (!PositiveTexture) { EnsureTextures(); return; }
	// One upload per input event, rather than one render-resource update per brush sample.
	auto Upload = [](UTexture2D* Texture, const TArray<FColor>& Pixels)
	{
		const int32 Bytes = Pixels.Num() * sizeof(FColor);
		if (!Texture->GetResource())
		{
			FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
			void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
			FMemory::Memcpy(Data, Pixels.GetData(), Bytes);
			Mip.BulkData.Unlock();
			Texture->UpdateResource();
			return;
		}
		uint8* Data = new uint8[Bytes];
		FMemory::Memcpy(Data, Pixels.GetData(), Bytes);
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, TextureSize, TextureSize);
		Texture->UpdateTextureRegions(0, 1, Region, TextureSize * sizeof(FColor), sizeof(FColor), Data,
			[](uint8* UploadedData, const FUpdateTextureRegion2D* UploadedRegion)
			{
				delete[] UploadedData;
				delete UploadedRegion;
			});
	};
	Upload(PositiveTexture, PositivePixels);
	Upload(NegativeTexture, NegativePixels);
	Upload(VisorTexture, VisorPixels);
	SetVisorTexture(VisorTexture);
	SetPaintTextures(PositiveTexture, NegativeTexture);
}

UTexture* UTerSugetPaintComponent::GetPaintTexture(bool bPositive) const
{
	return bPositive ? ActivePositiveTexture.Get() : ActiveNegativeTexture.Get();
}

void UTerSugetPaintComponent::SetPaintTextures(UTexture* Positive, UTexture* Negative)
{
	ActivePositiveTexture = Positive;
	ActiveNegativeTexture = Negative;
	PaintInstances.RemoveAll([](const auto& Instance) { return !Instance.IsValid(); });
	for (const auto& Instance : PaintInstances)
	{
		Instance->SetTextureParameterValue(TEXT("PaintPositive"), Positive);
		Instance->SetTextureParameterValue(TEXT("PaintNegative"), Negative);
	}
}

void UTerSugetPaintComponent::ApplyToMesh(USkeletalMeshComponent* Mesh)
{
	if (!Mesh || !PaintMaterial || GetNetMode() == NM_DedicatedServer) return;
	EnsureTextures();
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(PaintMaterial, this);
	// Keep the instance's body colour, decals, glow, metallic and roughness settings.
	if (UMaterialInterface* Existing = Mesh->GetMaterial(0)) Material->CopyMaterialUniformParameters(Existing);
	Material->SetTextureParameterValue(TEXT("PaintPositive"), ActivePositiveTexture);
	Material->SetTextureParameterValue(TEXT("PaintNegative"), ActiveNegativeTexture);
	Mesh->SetMaterial(0, Material);
	PaintInstances.Add(Material);
}

UMaterialInterface* UTerSugetPaintComponent::GetVisorMaterial(UMaterialInterface* Source) const
{
	return Source == OriginalVisorMaterial && VisorMaterial ? VisorMaterial.Get() : Source;
}

void UTerSugetPaintComponent::BindVisorMaterial(UMaterialInstanceDynamic* Material)
{
	if (!Material) return;
	EnsureTextures();
	Material->SetTextureParameterValue(TEXT("PaintVisor"), ActiveVisorTexture);
	VisorInstances.AddUnique(Material);
}

void UTerSugetPaintComponent::SetVisorTexture(UTexture* Texture)
{
	ActiveVisorTexture = Texture;
	VisorInstances.RemoveAll([](const auto& Instance) { return !Instance.IsValid(); });
	for (const auto& Instance : VisorInstances) Instance->SetTextureParameterValue(TEXT("PaintVisor"), Texture);
}

void UTerSugetPaintComponent::ClearPaint()
{
	EnsureTextures();
	PositivePixels.Init(FColor(0, 0, 0, 0), TextureSize * TextureSize);
	NegativePixels.Init(FColor(0, 0, 0, 0), TextureSize * TextureSize);
	VisorPixels.Init(FColor(0, 0, 0, 0), TextureSize * TextureSize);
	UploadPaint();
}

bool UTerSugetPaintComponent::SavePaint()
{
	EnsureTextures();
	// GPU readback happens only on save, never while dragging the brush.
	auto ReadPaint = [](UTexture* Texture, TArray<FColor>& Pixels)
	{
		if (UTextureRenderTarget2D* Target = Cast<UTextureRenderTarget2D>(Texture))
		{
			FReadSurfaceDataFlags Flags(RCM_UNorm);
			Flags.SetLinearToGamma(true);
			return Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels, Flags);
		}
		return true;
	};
	if (!ReadPaint(ActivePositiveTexture, PositivePixels) || !ReadPaint(ActiveNegativeTexture, NegativePixels) || !ReadPaint(ActiveVisorTexture, VisorPixels)) return false;
	UTerSugetPaintSaveGame* Saved = Cast<UTerSugetPaintSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UTerSugetPaintSaveGame::StaticClass()));
	Saved->PositivePixels = PositivePixels;
	Saved->NegativePixels = NegativePixels;
	Saved->VisorPixels = VisorPixels;
	return UGameplayStatics::SaveGameToSlot(Saved, PaintSlot, 0);
}
