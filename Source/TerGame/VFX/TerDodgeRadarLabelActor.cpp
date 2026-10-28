#include "VFX/TerDodgeRadarLabelActor.h"

#include "Components/TextRenderComponent.h"

ATerDodgeRadarLabelActor::ATerDodgeRadarLabelActor()
{
    PrimaryActorTick.bCanEverTick = false;
    SetActorEnableCollision(false);
    SetActorHiddenInGame(true);
}

void ATerDodgeRadarLabelActor::SetDistanceText(const FText& InText)
{
    if (!DistanceText.IsValid())
    {
        DistanceText = FindComponentByClass<UTextRenderComponent>();
    }
    if (DistanceText.IsValid() && !DistanceText->Text.EqualTo(InText))
    {
        DistanceText->SetText(InText);
    }
}
