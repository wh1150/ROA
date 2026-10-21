#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "TerSugetPaintProfileSubsystem.generated.h"

class USaveGame;
class UTerSugetPaintSaveGame;

DECLARE_MULTICAST_DELEGATE_OneParam(FTerSugetPaintProfileReady, const UTerSugetPaintSaveGame*);

/** Reads the local cosmetic slot once per GameInstance, independently of gameplay save slots. */
UCLASS()
class TERGAME_API UTerSugetPaintProfileSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	bool IsReady() const { return bReady; }
	const UTerSugetPaintSaveGame* GetProfile() const { return CachedProfile; }
	void CacheSavedProfile(UTerSugetPaintSaveGame* Saved);
	static const TCHAR* GetSlotName() { return TEXT("SugetBodyPaint"); }
	FTerSugetPaintProfileReady OnReady;

private:
	friend struct FTerSugetPaintProfileTestAccess;
	void HandleLoadCompleted(const FString& SlotName, const int32 UserIndex, USaveGame* Loaded);
	void SetCachedProfile(UTerSugetPaintSaveGame* Saved);
	UPROPERTY(Transient)
	TObjectPtr<UTerSugetPaintSaveGame> CachedProfile;
	bool bReady = false;
	bool bShuttingDown = false;
};
