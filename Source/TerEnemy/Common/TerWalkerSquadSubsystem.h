#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerWalkerSquadSubsystem.generated.h"

class ATerCharacter;
class ATerWalkerCharacter;
class UTerWalkerSquadConfig;

USTRUCT()
struct FSqaud {
	GENERATED_BODY()
	
	bool bHasAttackPermission = false;
	
	UPROPERTY()
	TObjectPtr<ATerWalkerCharacter> Walker;
};

UCLASS()
class TERENEMY_API UTerWalkerSquadSubsystem : public UWorldSubsystem {
	GENERATED_BODY()
	
public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	
	void JoinSquad(ATerWalkerCharacter* Walker, ATerCharacter* Player);
	void LeaveSquad(ATerWalkerCharacter* Walker);
	void GrantAvailableAttackPermissions();
	void ReleaseAttackPermission(ATerWalkerCharacter* Walker);
	bool HasAttackPermission(ATerWalkerCharacter* Walker);
	
private:
	UPROPERTY()
	TArray<FSqaud> Squad;
	
	UPROPERTY(Transient)
	TObjectPtr<UTerWalkerSquadConfig> SquadConfig;

	void UpdateMaxAttackPermissionCount();
	bool IsWalkerOnPlayerScreen(const ATerWalkerCharacter* Walker) const;
	void QueueAttackPermissionGrant();
	void FlushAttackPermissionGrant();
	
	bool bAttackPermissionGrantQueued = false;
	int32 ActiveAttackPermissionCount = 0;
	int32 MaxAttackPermissionCount = 2;
};
