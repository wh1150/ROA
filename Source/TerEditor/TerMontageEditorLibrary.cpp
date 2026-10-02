#include "TerMontageEditorLibrary.h"

#include "Animation/AnimMontage.h"

bool UTerMontageEditorLibrary::SetNotifyLinkMethod(UAnimMontage* Montage, int32 NotifyIndex, TEnumAsByte<EAnimLinkMethod::Type> LinkMethod)
{
	if (!Montage || !Montage->Notifies.IsValidIndex(NotifyIndex) || Montage->SlotAnimTracks.Num() == 0)
	{
		return false;
	}
	Montage->Modify();
	FAnimNotifyEvent& Notify = Montage->Notifies[NotifyIndex];
	const float StartTime = Notify.GetTime();
	const float EndTime = StartTime + Notify.GetDuration();
	const int32 SlotIndex = Notify.GetSlotIndex();

	Notify.Link(Montage, StartTime, SlotIndex);
	Notify.ChangeLinkMethod(LinkMethod);
	if (Notify.NotifyStateClass)
	{
		Notify.EndLink.Link(Montage, EndTime, SlotIndex);
		Notify.EndLink.ChangeLinkMethod(LinkMethod);
	}
	Montage->RefreshCacheData();
	Montage->MarkPackageDirty();
	return true;
}

int32 UTerMontageEditorLibrary::GetNotifyCount(UAnimMontage* Montage)
{
	return Montage ? Montage->Notifies.Num() : 0;
}
