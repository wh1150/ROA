// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/CheatManager.h"
#include "TerBodyPartCheatExtension.generated.h"

class UTerBodyPartComponent;
class UTerBodyPartDefinition;

/** 외장 프레임 하나: 어느 바디 파츠 슬롯에 어떤 정의를 끼우는가. */
USTRUCT()
struct FTerFrameCheatEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Frame")
	FName Slot;

	UPROPERTY(EditAnywhere, Category="Frame")
	TSoftObjectPtr<UTerBodyPartDefinition> Definition;
};

/**
 * 외장 프레임 교체 치트(사용자 2026-11-21 "치트매니저를 추가해서 외장프레임(날개1, 날개2, 꼬리)을 갈아끼울 수 있도록").
 * 프레임은 한 번에 하나: TerFrame <이름>은 표의 다른 프레임 슬롯을 비우고 그 프레임을 끼운다(서버 권한 필요).
 * 기본 표: Wing1 = 경첩 날개(DA_Ellie_Wing), Wing2 = 메카닉 날개(DA_Ellie_WingMech), Wing3 = 뮤리엘 날개(DA_Ellie_WingMuriel), Tail = 꼬리(DA_Ellie_TailD).
 */
UCLASS()
class TERGAME_API UTerBodyPartCheatExtension : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	UTerBodyPartCheatExtension();

	/** Swaps the external frame: Wing1 (hinge wing), Wing2 (mech wing), Wing3 (Muriel wing), Tail, or None (remove all frames). */
	UFUNCTION(Exec)
	void TerFrame(const FString& Name);

	/** Lists the frames and what each frame slot holds now. */
	UFUNCTION(Exec)
	void TerFrameList();

	UPROPERTY(EditAnywhere, Category="Frame")
	TMap<FName, FTerFrameCheatEntry> Frames;

private:
	UTerBodyPartComponent* FindParts(FString& OutError) const;
	TArray<FName> FrameSlots() const;
	void Report(const FString& Message) const;
};
