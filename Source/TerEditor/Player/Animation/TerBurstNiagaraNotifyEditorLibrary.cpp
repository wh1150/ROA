#include "TerBurstNiagaraNotifyEditorLibrary.h"

#include "Animation/AnimSequenceBase.h"
#include "AnimNotify_PlayNiagaraEffect.h"
#include "Player/Combat/Notify/TerAnimNotify_BurstNiagara.h"
#include "ScopedTransaction.h"
#include "UObject/UnrealType.h"

bool UTerBurstNiagaraNotifyEditorLibrary::ReplaceWithBurstNiagaraNotify(
	UAnimSequenceBase* Animation, int32 NotifyIndex, FString& OutError)
{
	OutError.Reset();
	if (!Animation || !Animation->Notifies.IsValidIndex(NotifyIndex))
	{
		OutError = TEXT("Select an animation and a valid notify index.");
		return false;
	}
	FAnimNotifyEvent& Event = Animation->Notifies[NotifyIndex];
	UAnimNotify_PlayNiagaraEffect* Source = Cast<UAnimNotify_PlayNiagaraEffect>(Event.Notify);
	if (!Source || Source->GetClass() != UAnimNotify_PlayNiagaraEffect::StaticClass())
	{
		OutError = TEXT("Only the built-in Play Niagara Particle Effect notify can be replaced.");
		return false;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("Ter", "ReplaceBurstNiagaraNotify", "Replace Burst Niagara Notify"));
	Animation->Modify();
	UTerAnimNotify_BurstNiagara* Replacement = NewObject<UTerAnimNotify_BurstNiagara>(
		Animation, NAME_None, RF_Transactional);
	for (TFieldIterator<FProperty> Property(UAnimNotify_PlayNiagaraEffect::StaticClass()); Property; ++Property)
	{
		Property->CopyCompleteValue_InContainer(Replacement, Source);
	}
	Event.Notify = Replacement;
	Animation->RefreshCacheData();
	Animation->MarkPackageDirty();
	return true;
}
