// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/BodyPart/TerBodyPartCheatExtension.h"

#include "Character/BodyPart/TerBodyPartComponent.h"
#include "Character/BodyPart/TerBodyPartDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerBodyPartCheatExtension)

DEFINE_LOG_CATEGORY_STATIC(LogTerFrameCheat, Log, All);

namespace TerFrameCheat
{
	FTerFrameCheatEntry Entry(const TCHAR* Slot, const TCHAR* Path)
	{
		FTerFrameCheatEntry E;
		E.Slot = FName(Slot);
		E.Definition = TSoftObjectPtr<UTerBodyPartDefinition>(FSoftObjectPath(Path));
		return E;
	}
}

UTerBodyPartCheatExtension::UTerBodyPartCheatExtension()
{
	// 슬롯 = 외형 스태틱 포인트(날개 Back, 꼬리 Tailbone, 2026-11-25). 둘은 함께 달 수 있다.
	Frames.Add(TEXT("Wing1"), TerFrameCheat::Entry(TEXT("Back"), TEXT("/Game/Ter/Ellie/Wing/Blueprint/DA_Ellie_Wing.DA_Ellie_Wing")));
	Frames.Add(TEXT("Wing2"), TerFrameCheat::Entry(TEXT("Back"), TEXT("/Game/Ter/Ellie/Wing/Blueprint/DA_Ellie_WingMech.DA_Ellie_WingMech")));
	Frames.Add(TEXT("Wing3"), TerFrameCheat::Entry(TEXT("Back"), TEXT("/Game/Ter/Ellie/Wing/Blueprint/DA_Ellie_WingMuriel.DA_Ellie_WingMuriel")));
	Frames.Add(TEXT("Tail"), TerFrameCheat::Entry(TEXT("Tailbone"), TEXT("/Game/Ter/Ellie/Tail/DA_Ellie_TailD.DA_Ellie_TailD")));
}

void UTerBodyPartCheatExtension::Report(const FString& Message) const
{
	UE_LOG(LogTerFrameCheat, Log, TEXT("%s"), *Message);
	if (APlayerController* Controller = GetPlayerController())
	{
		Controller->ClientMessage(Message);
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Cyan, Message);
	}
}

UTerBodyPartComponent* UTerBodyPartCheatExtension::FindParts(FString& OutError) const
{
	const APlayerController* Controller = GetPlayerController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn)
	{
		OutError = TEXT("no player pawn");
		return nullptr;
	}
	UTerBodyPartComponent* Parts = Pawn->FindComponentByClass<UTerBodyPartComponent>();
	if (!Parts)
	{
		OutError = FString::Printf(TEXT("%s has no TerBodyPartComponent"), *Pawn->GetName());
	}
	return Parts;
}

TArray<FName> UTerBodyPartCheatExtension::FrameSlots() const
{
	TArray<FName> Slots;
	for (const TPair<FName, FTerFrameCheatEntry>& Pair : Frames)
	{
		Slots.AddUnique(Pair.Value.Slot);
	}
	return Slots;
}

void UTerBodyPartCheatExtension::TerFrame(const FString& Name)
{
#if !UE_BUILD_SHIPPING
	FString Choices = TEXT("None");
	for (const TPair<FName, FTerFrameCheatEntry>& Pair : Frames)
	{
		Choices += TEXT("|") + Pair.Key.ToString();
	}
	const bool bNone = Name.Equals(TEXT("None"), ESearchCase::IgnoreCase);
	const FTerFrameCheatEntry* Found = nullptr;
	FName FoundName;
	for (const TPair<FName, FTerFrameCheatEntry>& Pair : Frames)
	{
		if (Pair.Key.ToString().Equals(Name, ESearchCase::IgnoreCase))
		{
			Found = &Pair.Value;
			FoundName = Pair.Key;
		}
	}
	if (!bNone && !Found)
	{
		Report(FString::Printf(TEXT("TerFrame <%s>: unknown frame '%s'."), *Choices, *Name));
		return;
	}
	FString Error;
	UTerBodyPartComponent* Parts = FindParts(Error);
	if (!Parts)
	{
		Report(FString::Printf(TEXT("TerFrame: %s."), *Error));
		return;
	}
	if (!Parts->GetOwner() || !Parts->GetOwner()->HasAuthority())
	{
		Report(TEXT("TerFrame: needs authority (run it on the server / standalone)."));
		return;
	}
	// wing (Back) and tail (Tailbone) are separate points now: None empties both, a frame only fills its own point
	if (bNone)
	{
		for (const FName Slot : FrameSlots())
		{
			Parts->ClearPart(Slot);
		}
		Report(TEXT("TerFrame: all frames removed."));
		return;
	}
	Parts->SetPart(Found->Slot, Found->Definition);
	Report(FString::Printf(TEXT("TerFrame: %s -> slot %s (%s)."), *FoundName.ToString(), *Found->Slot.ToString(),
		*Found->Definition.ToSoftObjectPath().GetAssetName()));
#endif
}

void UTerBodyPartCheatExtension::TerFrameList()
{
#if !UE_BUILD_SHIPPING
	FString Lines = TEXT("TerFrame choices: None");
	for (const TPair<FName, FTerFrameCheatEntry>& Pair : Frames)
	{
		Lines += FString::Printf(TEXT(", %s (%s: %s)"), *Pair.Key.ToString(), *Pair.Value.Slot.ToString(),
			*Pair.Value.Definition.ToSoftObjectPath().GetAssetName());
	}
	FString Error;
	if (const UTerBodyPartComponent* Parts = FindParts(Error))
	{
		for (const FName Slot : FrameSlots())
		{
			const USkeletalMeshComponent* Comp = Parts->GetPartComponent(Slot);
			const USkeletalMesh* Mesh = Comp ? Comp->GetSkeletalMeshAsset() : nullptr;
			Lines += FString::Printf(TEXT(" | %s now: %s"), *Slot.ToString(), Mesh ? *Mesh->GetName() : TEXT("empty or loading"));
		}
	}
	else
	{
		Lines += FString::Printf(TEXT(" | %s"), *Error);
	}
	Report(Lines);
#endif
}
