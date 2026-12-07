#include "Common/TerSilkTrapAttackGroup.h"

#include "Character/SilkTrap/TerSilkTrapSpider.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

UWorld* UTerSilkTrapAttackGroup::GetWorld() const
{
	return !IsTemplate() && GetOuter() ? GetOuter()->GetWorld() : nullptr;
}

APawn* UTerSilkTrapAttackGroup::GetTarget() const { return Target.Get(); }
void UTerSilkTrapAttackGroup::SetTarget(APawn* InTarget) { Target = InTarget; }

float UTerSilkTrapAttackGroup::GetSurroundAngle(const ATerSilkTrapSpider* Spider)
{
	const APawn* AttackTarget = Target.Get();
	const UWorld* World = GetWorld();
	if (!Spider || !AttackTarget || !World) return 0.0f;
	const FVector Center = AttackTarget->GetActorLocation();
	auto Bearing = [&Center](const AActor* Actor)
	{
		const FVector Offset = Actor->GetActorLocation() - Center;
		return static_cast<float>(FMath::Atan2(Offset.Y, Offset.X));
	};
	const double Now = World->GetTimeSeconds();
	if (Now >= NextSurroundTime || !SurroundAngles.Contains(Spider))
	{
		// 지금 둘러선 순서를 지킨 채, 첫 거미의 방위를 기준으로 둘레를 고르게 나눈다.
		NextSurroundTime = Now + 0.5;
		SurroundAngles.Reset();
		TArray<TPair<float, const ATerSilkTrapSpider*>, TInlineAllocator<16>> Bearings;
		for (const TWeakObjectPtr<ATerSilkTrapSpider>& Member : Members)
		{
			const ATerSilkTrapSpider* Candidate = Member.Get();
			if (Candidate && Candidate->GetTrapState() != ETerSilkTrapState::Dead && !Candidate->IsCrawlingDownCarrier())
				Bearings.Emplace(Bearing(Candidate), Candidate);
		}
		Bearings.Sort([](const TPair<float, const ATerSilkTrapSpider*>& A, const TPair<float, const ATerSilkTrapSpider*>& B) { return A.Key < B.Key; });
		for (int32 Index = 0; Index < Bearings.Num(); ++Index)
			SurroundAngles.Add(Bearings[Index].Value, FMath::UnwindRadians(Bearings[0].Key + Index * 2.0f * UE_PI / Bearings.Num()));
	}
	const float* Angle = SurroundAngles.Find(Spider);
	return Angle ? *Angle : Bearing(Spider);
}

void UTerSilkTrapAttackGroup::AddMember(ATerSilkTrapSpider* Spider)
{
	if (!IsValid(Spider)) return;
	Members.RemoveAllSwap([](const TWeakObjectPtr<ATerSilkTrapSpider>& Member) { return !Member.IsValid(); });
	Members.AddUnique(Spider);
}

bool UTerSilkTrapAttackGroup::TryBeginAttack(ATerSilkTrapSpider* Spider)
{
	UWorld* World = GetWorld();
	if (!IsValid(Spider) || !World) return false;
	const double Now = World->GetTimeSeconds();
	auto NextGap = [this]() { return FMath::FRandRange(FMath::Max(JoinDelayMin, 0.0f), FMath::Max(JoinDelayMin, JoinDelayMax)); };
	if (Now >= NextVolleyTime)
	{
		// 새 연격을 연다. 앞 연격의 거미가 아직 공격 중이어도 시작 간격만 지킨다.
		VolleyMembers.Reset();
		VolleyMembers.Add(Spider);
		NextVolleyTime = Now + FMath::Max(VolleyInterval, 0.05f);
		NextJoinTime = Now + NextGap();
		return true;
	}
	if (VolleyMembers.Num() >= FMath::Max(MaxAttackers, 1) || Now < NextJoinTime || VolleyMembers.Contains(Spider)) return false;
	// 이어 공격할 거미는 이번 연격의 거미들에게서 가장 멀리 떨어져(최소 거리가 가장 큰) 대상을 사거리에 둔 거미다.
	const APawn* AttackTarget = Target.Get();
	const ATerSilkTrapSpider* Best = nullptr;
	double BestDistance = -1.0;
	for (const TWeakObjectPtr<ATerSilkTrapSpider>& Member : Members)
	{
		const ATerSilkTrapSpider* Candidate = Member.Get();
		if (!Candidate || VolleyMembers.Contains(Member) || !Candidate->CanJoinGroupAttack(AttackTarget)) continue;
		double Nearest = UE_BIG_NUMBER;
		for (const TWeakObjectPtr<ATerSilkTrapSpider>& Joined : VolleyMembers)
			if (const ATerSilkTrapSpider* Other = Joined.Get())
				Nearest = FMath::Min(Nearest, FVector::DistSquared2D(Candidate->GetActorLocation(), Other->GetActorLocation()));
		if (Nearest > BestDistance)
		{
			Best = Candidate;
			BestDistance = Nearest;
		}
	}
	if (Best != Spider) return false;
	VolleyMembers.Add(Spider);
	NextJoinTime = Now + NextGap();
	return true;
}

void UTerSilkTrapAttackGroup::FinishAttack(ATerSilkTrapSpider* Spider)
{
	// 공격 순서는 시간으로 정하므로 공격을 끝내도 반납할 것이 없다(연격 자리는 그대로 센다).
}
