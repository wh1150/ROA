#include "Boss/Crunch/TerCrunchTitleActor.h"

#include "Components/TextRenderComponent.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

void ATerCrunchTitleActor::SetDecodeProgress(float InProgress)
{
	DecodeProgress = FMath::Clamp(InProgress, 0.0f, 1.0f);
	const FString& Source = Title.ToString();
	if (CachedTitle != Source || CachedCharacters != ShuffleCharacters)
	{
		CachedTitle = Source;
		CachedCharacters = ShuffleCharacters;
		DecodeCache = UTerUIEffectLibrary::PrepareTextDecode(CachedTitle, CachedCharacters);
		LastAppliedProgress = -1.0f;
	}
	if (DecodeProgress == LastAppliedProgress)
	{
		return;
	}
	LastAppliedProgress = DecodeProgress;

	// Evaluate the same frame the same way in the editor and during playback.
	UTextRenderComponent* Renderer = GetTextRender();
	const FText Display = DecodeProgress >= 1.0f ? Title : FText::FromString(
		UTerUIEffectLibrary::EvaluateTextDecode(DecodeCache, DecodeProgress));
	if (!Renderer->Text.EqualTo(Display))
	{
		Renderer->SetText(Display);
	}
}
