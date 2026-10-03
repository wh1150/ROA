#include "UI/TerUILazyImage.h"

void UTerUILazyImage::SetLazyTexture(TSoftObjectPtr<UTexture2D> Texture)
{
	SetBrushFromLazyTexture(Texture, bMatchTextureSize);
}

void UTerUILazyImage::SetLazyDisplayAsset(TSoftObjectPtr<UObject> Asset)
{
	SetBrushFromLazyDisplayAsset(Asset, bMatchTextureSize);
}

void UTerUILazyImage::ClearLazyImage()
{
	SetBrushFromLazyDisplayAsset(TSoftObjectPtr<UObject>(), bMatchTextureSize);
}
