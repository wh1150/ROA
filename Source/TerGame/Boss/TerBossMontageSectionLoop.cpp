#include "Boss/TerBossMontageSectionLoop.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"

bool FBossMontageSectionLoop::Begin(UAnimInstance* AnimInstance, const UAnimMontage* InMontage, const FName LoopSection,
	const int32 Count)
{
	Reset();
	const int32 LoopIndex = InMontage ? InMontage->GetSectionIndex(LoopSection) : INDEX_NONE;
	if (!AnimInstance || LoopIndex == INDEX_NONE) { return false; }
	// 섹션 연결은 에셋에 의존하지 않고 시간 순으로 직접 잇는다: 앞 섹션 → Loop → (반복) → 뒤 섹션.
	const float LoopStart = InMontage->CompositeSections[LoopIndex].GetTime();
	FName Before;
	float BeforeTime = -1.0f;
	float ExitTime = TNumericLimits<float>::Max();
	for (const FCompositeSection& Section : InMontage->CompositeSections)
	{
		const float Time = Section.GetTime();
		if (Time < LoopStart && Time > BeforeTime) { Before = Section.SectionName; BeforeTime = Time; }
		if (Time > LoopStart && Time < ExitTime) { Exit = Section.SectionName; ExitTime = Time; }
	}
	UAnimMontage* Mutable = const_cast<UAnimMontage*>(InMontage);
	if (!Before.IsNone()) { AnimInstance->Montage_SetNextSection(Before, LoopSection, Mutable); }
	Anim = AnimInstance;
	Montage = InMontage;
	Loop = LoopSection;
	PassesLeft = FMath::Max(1, Count) - 1;
	AnimInstance->Montage_SetNextSection(Loop, PassesLeft > 0 ? Loop : Exit, Mutable);
	bLooping = PassesLeft > 0;
	return true;
}

void FBossMontageSectionLoop::Update()
{
	UAnimInstance* AnimInstance = Anim.Get();
	const UAnimMontage* Played = Montage.Get();
	if (!bLooping || !AnimInstance || !Played || !AnimInstance->Montage_IsPlaying(Played))
	{
		bLooping = false;
		return;
	}
	if (AnimInstance->Montage_GetCurrentSection(Played) != Loop)
	{
		LastPosition = -1.0f;
		return;
	}
	const float Position = AnimInstance->Montage_GetPosition(Played);
	if (LastPosition >= 0.0f && Position < LastPosition)
	{
		// 되감김 = 한 번 더 돌기 시작했다. 마지막 회차가 시작되면 다음 섹션으로 연결한다.
		if (--PassesLeft <= 0)
		{
			AnimInstance->Montage_SetNextSection(Loop, Exit, const_cast<UAnimMontage*>(Played));
			bLooping = false;
		}
	}
	LastPosition = Position;
}

void FBossMontageSectionLoop::Reset()
{
	Anim.Reset();
	Montage.Reset();
	Loop = NAME_None;
	Exit = NAME_None;
	PassesLeft = 0;
	LastPosition = -1.0f;
	bLooping = false;
}
