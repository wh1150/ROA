#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerWalkerSquadSubsystem.generated.h"

class ATerCharacter;
class ATerWalkerCharacter;
class UTerWalkerSquadConfig;

/**
 * 적 종류별 스쿼드 서브시스템의 공통 템플릿.
 * 하위 클래스는 CanAccept로 받을 walker 종류를 정하고, 필요한 훅만 구현한다.
 * JoinSquad/LeaveSquad가 월드의 모든 하위 스쿼드 서브시스템에 walker를 분배한다.
 */
UCLASS(Abstract)
class TERENEMY_API UTerWalkerSquadSubsystem : public UWorldSubsystem {
	GENERATED_BODY()

public:
	// 스쿼드 입구. walker를 받아들이는 모든 스쿼드 서브시스템에 가입/탈퇴시킨다.
	static void JoinSquad(ATerWalkerCharacter* Walker, ATerCharacter* Player);
	static void LeaveSquad(ATerWalkerCharacter* Walker);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	bool IsMember(const ATerWalkerCharacter* Walker) const;
	const TArray<TObjectPtr<ATerWalkerCharacter>>& GetMembers() const { return Members; }
	const UTerWalkerSquadConfig* GetSquadConfig() const { return SquadConfig; }
	void QueueReevaluate();
	
protected:
	// 이 스쿼드가 받을 walker 종류인지 판단
	virtual bool CanAccept(const ATerWalkerCharacter* Walker) const PURE_VIRTUAL(UTerWalkerSquadSubsystem::CanAccept, return false;);

	// 첫 멤버가 들어와 스쿼드가 형성될 때 / 마지막 멤버가 나가 스쿼드가 해체될 때
	virtual void OnSquadBegin(ATerWalkerCharacter* FirstMember) {}
	virtual void OnSquadEnd() {}

	// 멤버 추가 직후 / 멤버 제거 직후 (무효 멤버 정리 포함)
	virtual void OnMemberAdded(ATerWalkerCharacter* Walker) {}
	virtual void OnMemberRemoved(ATerWalkerCharacter* Walker) {}

	// QueueReevaluate 로 예약되어 다음 틱에 한 번 호출
	virtual void Reevaluate() {}

	void RemoveInvalidMembers();
	bool IsWalkerOnPlayerScreen(const ATerWalkerCharacter* Walker) const;
	
private:
	void AddMember(ATerWalkerCharacter* Walker);
	void RemoveMember(ATerWalkerCharacter* Walker);
	void RemoveMemberAt(int32 Index);
	void FlushReevaluate();

	UPROPERTY()
	TArray<TObjectPtr<ATerWalkerCharacter>> Members;

	UPROPERTY(Transient)
	TObjectPtr<UTerWalkerSquadConfig> SquadConfig;

	bool bReevaluateQueued = false;
};
