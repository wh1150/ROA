#include "TerMontageEditorLibrary.h"

#include "Animation/AnimMontage.h"
#include "Boss/TerBossAnimNotify.h"
#include "Boss/TerBossGameplayTags.h"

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

bool UTerMontageEditorLibrary::SetPrepareNotifies(UAnimMontage* Montage, float LiftOffTime, float LandTime)
{
	if (!Montage || LiftOffTime < 0.0f || LandTime <= LiftOffTime || LandTime > Montage->GetPlayLength()
		|| Montage->SlotAnimTracks.IsEmpty() || Montage->HasRootMotion()) { return false; }
	const int32 Default = Montage->GetSectionIndex(TEXT("Default"));
	const int32 Air = Montage->GetSectionIndex(TEXT("Air"));
	const int32 Land = Montage->GetSectionIndex(TEXT("Land"));
	if (Default == INDEX_NONE || Air == INDEX_NONE || Land == INDEX_NONE) { return false; }
	Montage->Modify();
	Montage->CompositeSections[Default].NextSectionName = TEXT("Air");
	Montage->CompositeSections[Air].NextSectionName = TEXT("Land");
	Montage->CompositeSections[Land].NextSectionName = NAME_None;
	const auto SetEvent = [Montage](FGameplayTag Tag, float Time)
	{
		FAnimNotifyEvent* Event = Montage->Notifies.FindByPredicate([Tag](const FAnimNotifyEvent& Entry)
		{
			const UBossAnimNotify* Notify = Cast<UBossAnimNotify>(Entry.Notify);
			return Notify && Notify->EventTag == Tag;
		});
		if (!Event)
		{
			Event = &Montage->Notifies.AddDefaulted_GetRef();
			UBossAnimNotify* Notify = NewObject<UBossAnimNotify>(Montage);
			Notify->EventTag = Tag;
			Event->Notify = Notify;
			Event->NotifyName = Notify->GetFName();
		}
		Event->Link(Montage, Time);
		Event->TriggerTimeOffset = 0.0f;
		Event->MontageTickType = EMontageNotifyTickType::BranchingPoint;
	};
	SetEvent(BossGameplayTags::Event_Prepare_LiftOff, LiftOffTime);
	SetEvent(BossGameplayTags::Event_Prepare_Land, LandTime);
	Montage->RefreshCacheData();
	Montage->MarkPackageDirty();
	return true;
}
