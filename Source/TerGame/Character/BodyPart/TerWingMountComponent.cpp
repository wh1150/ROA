#include "Character/BodyPart/TerWingMountComponent.h"

#include "AnimationRuntime.h"
#include "Character/BodyPart/TerBodyPartComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerWeaponPresentationComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerWingMount, Log, All);

UTerWingMountComponent::UTerWingMountComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// 사용자 2026-11-13: 카타나 왼쪽, 대검 오른쪽, 날개 바깥 세로 막대(wing_lower)의 안쪽 면을 따라 손잡이가 위(이미지 초록선).
	// 막대 메시(측정): 본 머리 위 21 cm ~ 본 끝 아래 10 cm, 본 둘레로 안쪽 6 cm / 바깥 8.5 cm, 몸 쪽 7 / 뒤 11 cm.
	// 칼 전체(카타나 날 95 / 손잡이 17, 대검 날 175 / 손잡이 39 cm)가 막대 길이(약 98 cm) 안에 들어오는 크기, 막대 안쪽 면 밖에 둔다.
	// 크기는 꼬리 칼집 때 BP 값과 같다(사용자 2026-11-13: 카타나 0.8, 대검 0.7). 손잡이 끝이 막대 위끝(본 머리 위 21 cm) 근처에
	// 오도록 가드를 둔다: Along = 21 - 손잡이 길이 * 크기 - 2. 대검은 이 크기면 막대보다 약 50 cm 아래로 내려온다.
	FTerWingSeat Katana;
	Katana.AnchorName = TEXT("Stowed_Weapon1");
	Katana.BoneName = TEXT("wing_lower_l");
	Katana.StowedScale = 0.8f;
	Katana.AlongOffset = 5.0f;
	Katana.OutOffset = -8.0f;
	Katana.BackOffset = 2.0f;
	Katana.bLeft = true;
	FTerWingSeat GreatSword;
	GreatSword.AnchorName = TEXT("Stowed_Weapon2");
	GreatSword.BoneName = TEXT("wing_lower_r");
	GreatSword.StowedScale = 0.7f;
	GreatSword.AlongOffset = -8.0f;
	GreatSword.OutOffset = -8.0f;
	GreatSword.BackOffset = 2.0f;
	GreatSword.bLeft = false;
	Seats = {Katana, GreatSword};
}

USceneComponent* UTerWingMountComponent::FindAnchor(const AActor* Owner, const FName AnchorName)
{
	const UTerWingMountComponent* Mount = Owner ? Owner->FindComponentByClass<UTerWingMountComponent>() : nullptr;
	return Mount ? Mount->GetAnchor(AnchorName) : nullptr;
}

USceneComponent* UTerWingMountComponent::GetAnchor(const FName AnchorName) const
{
	const int32 Index = Seats.IndexOfByPredicate([AnchorName](const FTerWingSeat& Seat) { return Seat.AnchorName == AnchorName; });
	return Anchors.IsValidIndex(Index) ? Anchors[Index].Get() : nullptr;
}

USkeletalMeshComponent* UTerWingMountComponent::FindWing() const
{
	const AActor* Owner = GetOwner();
	const UTerBodyPartComponent* Parts = Owner ? Owner->FindComponentByClass<UTerBodyPartComponent>() : nullptr;
	USkeletalMeshComponent* Wing = Parts ? Parts->GetPartComponent(PartSlot) : nullptr;
	return Wing && Wing->GetSkeletalMeshAsset() ? Wing : nullptr;
}

FName UTerWingMountComponent::ResolveSeatBone(const USkeletalMeshComponent* Wing, const FTerWingSeat& Seat)
{
	const USkeletalMesh* Mesh = Wing ? Wing->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh)
	{
		return NAME_None;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	const FName Default = Seat.bLeft ? FName(TEXT("wing_seat_l")) : FName(TEXT("wing_seat_r"));
	for (const FName Name : {Seat.BoneName, Seat.FallbackBoneName, Default})
	{
		if (!Name.IsNone() && Ref.FindBoneIndex(Name) != INDEX_NONE)
		{
			return Name;
		}
	}
	return NAME_None;
}

bool UTerWingMountComponent::SeatTransform(const USkeletalMeshComponent* Wing, const FTerWingSeat& Seat, FTransform& OutCS,
	FTransform& OutBoneCS) const
{
	const FReferenceSkeleton& Ref = Wing->GetSkeletalMeshAsset()->GetRefSkeleton();
	const FName BoneName = ResolveSeatBone(Wing, Seat);
	if (BoneName.IsNone())
	{
		return false;
	}
	const int32 Bone = Ref.FindBoneIndex(BoneName);
	if (Bone == INDEX_NONE)
	{
		return false;
	}
	int32 Child = INDEX_NONE;
	for (int32 Index = Bone + 1; Index < Ref.GetNum(); ++Index)
	{
		if (Ref.GetParentIndex(Index) == Bone)
		{
			Child = Index;
			break;
		}
	}
	if (Child == INDEX_NONE)
	{
		return false;
	}
	OutBoneCS = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone);
	const FVector Head = OutBoneCS.GetLocation();
	const FVector Tail = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Child).GetLocation();
	const FVector Along = (Tail - Head).GetSafeNormal();
	// hilt at the bone's upper end, weapon +Y (blade) toward its lower end
	const bool bDown = Along.Z < 0.0;
	const FVector Top = bDown ? Head : Tail;
	const FVector Blade = bDown ? Along : -Along;
	const FVector Side(Seat.bLeft ? 1.0 : -1.0, 0.0, 0.0);
	FVector Out = (Side - Blade * (Blade | Side)).GetSafeNormal();
	if (Out.IsNearlyZero())
	{
		Out = FVector::ForwardVector;
	}
	// the body faces +Y in the wing (= body) component space: behind = -Y
	const FVector Behind(0.0, -1.0, 0.0);
	FVector Back = (Behind - Blade * (Blade | Behind) - Out * (Out | Behind)).GetSafeNormal();
	FQuat Rotation = FRotationMatrix::MakeFromXY(Out, Blade).ToQuat();
	Rotation = FQuat(Blade, FMath::DegreesToRadians(Seat.RollDeg)) * Rotation;
	FVector Guard = Top - Blade * Seat.AlongOffset + Out * Seat.OutOffset + Back * Seat.BackOffset;
	Guard += Rotation.RotateVector(Seat.LocationOffset);
	Rotation = Rotation * Seat.RotationOffset.Quaternion();  // about the seat's own axes
	OutCS = FTransform(Rotation, Guard, FVector(FMath::Max(Seat.StowedScale, 0.01f)));
	return true;
}

bool UTerWingMountComponent::BuildAnchors(USkeletalMeshComponent* Wing)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Wing)
	{
		return false;
	}
	for (const FTerWingSeat& Seat : Seats)
	{
		FTransform SeatCS, BoneCS;
		USceneComponent* Anchor = NewObject<USceneComponent>(Owner,
			MakeUniqueObjectName(Owner, USceneComponent::StaticClass(), *FString::Printf(TEXT("WingSeat_%s"), *Seat.AnchorName.ToString())),
			RF_Transient);
		if (SeatTransform(Wing, Seat, SeatCS, BoneCS))
		{
			Anchor->SetupAttachment(Wing, ResolveSeatBone(Wing, Seat));  // relative transform: ApplySeatTransforms below and every tick
		}
		else
		{
			UE_LOG(LogTerWingMount, Warning, TEXT("%s: wing bone %s (or its child) missing on %s; %s sits at the wing origin"),
				*GetNameSafe(Owner), *Seat.BoneName.ToString(), *GetNameSafe(Wing->GetSkeletalMeshAsset()), *Seat.AnchorName.ToString());
			Anchor->SetupAttachment(Wing);
		}
		Anchor->RegisterComponent();
		Anchors.Add(Anchor);
	}
	WingMesh = Wing;
	ApplySeatTransforms();
	AddTickPrerequisiteComponent(Wing);
	UE_LOG(LogTerWingMount, Log, TEXT("%s: %d wing seats on %s"), *GetNameSafe(Owner), Anchors.Num(), *GetNameSafe(Wing->GetSkeletalMeshAsset()));
	NotifyPresentation();
	return true;
}

void UTerWingMountComponent::ApplySeatTransforms()
{
	const USkeletalMeshComponent* Wing = WingMesh.Get();
	if (!Wing)
	{
		return;
	}
	for (int32 Index = 0; Index < Anchors.Num() && Index < Seats.Num(); ++Index)
	{
		FTransform SeatCS, BoneCS;
		if (Anchors[Index] && SeatTransform(Wing, Seats[Index], SeatCS, BoneCS))
		{
			const FTransform Relative = SeatCS * BoneCS.Inverse();
			if (!Anchors[Index]->GetRelativeTransform().Equals(Relative, 1e-3))
			{
				Anchors[Index]->SetRelativeTransform(Relative);
			}
		}
	}
}

bool UTerWingMountComponent::SetSeat(const FTerWingSeat& Seat)
{
	const int32 Index = Seats.IndexOfByPredicate([&Seat](const FTerWingSeat& S) { return S.AnchorName == Seat.AnchorName; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Seats[Index] = Seat;
	ApplySeatTransforms();
	return true;
}

void UTerWingMountComponent::DestroyAnchors(const bool bNotify)
{
	if (Anchors.IsEmpty())
	{
		WingMesh.Reset();
		return;
	}
	// empty the anchors first and tell the presentation: the weapons move back to floating before the anchors die
	TArray<TObjectPtr<USceneComponent>> Old = MoveTemp(Anchors);
	Anchors.Reset();
	if (bNotify)
	{
		NotifyPresentation();
	}
	if (USkeletalMeshComponent* Wing = WingMesh.Get())
	{
		RemoveTickPrerequisiteComponent(Wing);
	}
	WingMesh.Reset();
	for (USceneComponent* Anchor : Old)
	{
		if (Anchor)
		{
			Anchor->DestroyComponent();
		}
	}
}

void UTerWingMountComponent::NotifyPresentation() const
{
	if (const AActor* Owner = GetOwner())
	{
		if (UTerWeaponPresentationComponent* Weapons = Owner->FindComponentByClass<UTerWeaponPresentationComponent>())
		{
			Weapons->RefreshStowedTargets();
		}
	}
}

void UTerWingMountComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	// the wing part loads async and is destroyed on swap (no event): check every tick
	USkeletalMeshComponent* Wing = FindWing();
	if (!Anchors.IsEmpty() && (!Wing || WingMesh.Get() != Wing))
	{
		DestroyAnchors();
	}
	if (Anchors.IsEmpty() && Wing)
	{
		BuildAnchors(Wing);
	}
	// Seats can change in the Details panel during PIE or from Blueprint: keep the anchors in step (cheap when unchanged)
	ApplySeatTransforms();
	if (bDrawDebug)
	{
		for (int32 Index = 0; Index < Anchors.Num() && Index < Seats.Num(); ++Index)
		{
			if (const USceneComponent* Anchor = Anchors[Index])
			{
				const FVector A = Anchor->GetComponentLocation();
				DrawDebugLine(GetWorld(), A, A + Anchor->GetComponentQuat().GetAxisY() * 60.0 * Seats[Index].StowedScale, FColor::Cyan, false, -1.f, 0, 0.6f);
				DrawDebugLine(GetWorld(), A, A + Anchor->GetComponentQuat().GetAxisX() * 10.0, FColor::Red, false, -1.f, 0, 0.6f);
			}
		}
	}
}

void UTerWingMountComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyAnchors(false);
	Super::EndPlay(EndPlayReason);
}
