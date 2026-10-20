#pragma once

#include "Components/ActorComponent.h"
#include "GameFramework/SaveGame.h"
#include "TerSugetPaintComponent.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;
class UTexture;
class USkeletalMeshComponent;

UCLASS()
class UTerSugetPaintSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY(SaveGame) int32 Version = 2;
	UPROPERTY(SaveGame) TArray<FColor> PositivePixels;
	UPROPERTY(SaveGame) TArray<FColor> NegativePixels;
	UPROPERTY(SaveGame) TArray<FColor> VisorPixels;
};

/** Local cosmetic profile. Separate X halves prevent the body's mirrored UVs sharing paint. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerSugetPaintComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTerSugetPaintComponent();
	static constexpr int32 TextureSize = 1024;
	void ApplyToMesh(USkeletalMeshComponent* Mesh);
	UMaterialInterface* GetVisorMaterial(UMaterialInterface* Source) const;
	void BindVisorMaterial(UMaterialInstanceDynamic* Material);
	TArray<FColor>& GetVisorPixels() { return VisorPixels; }
	UTexture* GetVisorTexture() const { return ActiveVisorTexture; }
	void SetVisorTexture(UTexture* Texture);
	void UploadPaint();
	void ClearPaint();
	bool SavePaint();
	TArray<FColor>& GetPixels(bool bPositive) { return bPositive ? PositivePixels : NegativePixels; }
	UTexture* GetPaintTexture(bool bPositive) const;
	void SetPaintTextures(UTexture* Positive, UTexture* Negative);

protected:
	virtual void BeginPlay() override;

private:
	void EnsureTextures();
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Suget|Paint", meta=(AllowPrivateAccess="true")) TObjectPtr<UMaterialInterface> PaintMaterial;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Suget|Paint", meta=(AllowPrivateAccess="true")) TObjectPtr<UMaterialInterface> VisorMaterial;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Suget|Paint", meta=(AllowPrivateAccess="true")) TObjectPtr<UMaterialInterface> OriginalVisorMaterial;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> VisorTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture> ActiveVisorTexture;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> VisorInstances;
	TArray<FColor> VisorPixels;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> PositiveTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> NegativeTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture> ActivePositiveTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture> ActiveNegativeTexture;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> PaintInstances;
	TArray<FColor> PositivePixels;
	TArray<FColor> NegativePixels;
};
