#include "Character/BodyPart/TerTailSheathComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/BodyPart/TerBodyPartComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerTags.h"
#include "TransformMotion/Effect/TerPresentationTransitionEffect_Dissolve.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerTailSheath, Log, All);

namespace TerTailSheathPrivate
{
	const TCHAR* DefaultCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	// 칼 디졸브와 같은 DigitalDissolve 계열(DissolveAmount, DigitalDirection).
	const TCHAR* DefaultDissolveMaterialPath = TEXT("/Game/Ter/Material/MI_DigitalDissolve_Glitch.MI_DigitalDissolve_Glitch");

	// 트리거·센서는 질의에만 응답한다. 벽·바닥처럼 물리 충돌하는 것만 막힘으로 본다(TerTransformFollowComponent와 같은 규칙).
	bool IsSolidObstacle(const FHitResult& Hit)
	{
		const UPrimitiveComponent* Component = Hit.GetComponent();
		return Component && CollisionEnabledHasPhysics(Component->GetCollisionEnabled()) && !Cast<APawn>(Hit.GetActor());
	}

	float Alpha(const float DeltaTime, const float Time)
	{
		return Time > 0.0f ? 1.0f - FMath::Exp(-DeltaTime / Time) : 1.0f;
	}

	constexpr int32 UprightSteps = 3;  // 0, 1/3, 2/3, 1 = 0/30/60/90도
}

UTerTailSheathComponent::UTerTailSheathComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// 꼬리 애니메이션(병렬 평가 포함)과 무기 표현(디졸브 효과)이 끝난 뒤에: 칼집 디졸브가 그 프레임의 마지막 값이 된다.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SheathMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TerTailSheathPrivate::DefaultCubePath));
	SheathDissolveMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TerTailSheathPrivate::DefaultDissolveMaterialPath));
	// Ellie 기본 칼(2026-11-12 측정): Weapon1 카타나 날 95 / 손잡이 17, Weapon2 대검 날 175 / 손잡이 39.
	// GuardOffset = (날 - 손잡이) / 2: 칼 전체 길이의 가운데가 꼬리 끝 중심에 온다.
	FTerTailSheathSeat Katana;
	Katana.AnchorName = TEXT("Stowed_Weapon1");
	Katana.GuardOffset = 39.0f;
	Katana.BladeLength = 95.0f;
	Katana.HiltLength = 17.0f;
	Katana.LoadWeight = 0.4f;
	FTerTailSheathSeat GreatSword;
	GreatSword.AnchorName = TEXT("Stowed_Weapon2");
	GreatSword.GuardOffset = 68.0f;
	GreatSword.BladeLength = 175.0f;
	GreatSword.HiltLength = 39.0f;
	GreatSword.LoadWeight = 0.6f;
	Seats = {Katana, GreatSword};
}

float UTerTailSheathComponent::SeatScale(const int32 Index) const
{
	return Seats.IsValidIndex(Index) ? FMath::Max(Seats[Index].StowedScale, 0.01f) : 1.0f;
}

float UTerTailSheathComponent::UprightRollDeg(const int32 Index) const
{
	// 피벗 프레임: X = 초록 축. 칼 축(Z)을 X 중심으로 돌려 월드 위(축에 수직인 성분)에 맞추는 각도. 칼 축은 선이라 ±180은 같다.
	FVector Up = FrameQuat.UnrotateVector(FVector::UpVector);
	Up.X = 0.0;
	if (Up.Size() < 0.2 || !Seats.IsValidIndex(Index))
	{
		return 0.0f;  // 초록 축이 거의 수직: 세울 방향이 없다
	}
	Up.Normalize();
	const FVector Axis = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Seats[Index].RollDeg)).RotateVector(FVector::ZAxisVector);
	float Angle = FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(Axis, Up).X, FVector::DotProduct(Axis, Up)));
	if (Angle > 90.0f)
	{
		Angle -= 180.0f;
	}
	else if (Angle < -90.0f)
	{
		Angle += 180.0f;
	}
	return Angle;
}

FTransform UTerTailSheathComponent::SheathLocal(const int32 Index, const float Upright) const
{
	// 칼집들은 초록 축(X) 위에 나란히, 축이 각 칼집 가운데를 지난다. RollDeg(+벽 세우기)로 축을 중심으로 돈다.
	const float Sign = Seats.Num() == 1 ? 0.0f : (Index % 2 == 0 ? -1.0f : 1.0f);
	const FQuat Flip = (bAlternateHilts && Index % 2 == 1) ? FQuat(FVector::XAxisVector, PI) : FQuat::Identity;
	const float Roll = (Seats.IsValidIndex(Index) ? Seats[Index].RollDeg : 0.0f) + Upright * UprightRollDeg(Index);
	return FTransform(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Roll)) * Flip, FVector(Sign * SheathSideOffset, 0.0, 0.0));
}

FTransform UTerTailSheathComponent::AnchorLocal(const int32 Index, const float Upright) const
{
	// 수납 크기: 앵커를 줄이면 거기 붙은 무기도 줄어든다. 칼 가운데는 꼬리 끝에 그대로.
	const FTerTailSheathSeat& Seat = Seats[Index];
	const float Scale = SeatScale(Index);
	return FTransform(WeaponRotation.Quaternion(), FVector(0.0, 0.0, Seat.GuardOffset * Scale), FVector(Scale)) * SheathLocal(Index, Upright);
}

USceneComponent* UTerTailSheathComponent::FindAnchor(const AActor* Owner, const FName AnchorName)
{
	if (!Owner || AnchorName.IsNone())
	{
		return nullptr;
	}
	const UTerTailSheathComponent* Sheath = Owner->FindComponentByClass<UTerTailSheathComponent>();
	return Sheath ? Sheath->GetAnchor(AnchorName) : nullptr;
}

USceneComponent* UTerTailSheathComponent::GetAnchor(const FName AnchorName) const
{
	const int32 Index = Seats.IndexOfByPredicate([AnchorName](const FTerTailSheathSeat& Seat) { return Seat.AnchorName == AnchorName; });
	return Anchors.IsValidIndex(Index) ? Anchors[Index].Get() : nullptr;
}

USkeletalMeshComponent* UTerTailSheathComponent::FindTail() const
{
	const AActor* Owner = GetOwner();
	const UTerBodyPartComponent* Parts = Owner ? Owner->FindComponentByClass<UTerBodyPartComponent>() : nullptr;
	USkeletalMeshComponent* Tail = Parts ? Parts->GetPartComponent(PartSlot) : nullptr;
	if (!Tail || TipBone.IsNone() || Tail->GetBoneIndex(TipBone) == INDEX_NONE)
	{
		return nullptr;
	}
	return Tail;
}

UTerWeaponPresentationComponent* UTerTailSheathComponent::Presentation() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
}

void UTerTailSheathComponent::NotifyPresentation() const
{
	if (UTerWeaponPresentationComponent* Weapons = Presentation())
	{
		Weapons->RefreshStowedTargets();
	}
}

void UTerTailSheathComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}

	// 꼬리는 비동기로 붙고, 교체·해제되면 컴포넌트가 파괴된다(이벤트가 없어 매 틱 확인).
	USkeletalMeshComponent* Tail = FindTail();
	if (Pivot && (!Tail || TailMesh.Get() != Tail))
	{
		DestroySheaths();
	}
	if (!Pivot && Tail && !BuildSheaths(Tail))
	{
		return;
	}
	if (!Pivot)
	{
		return;
	}
	FVector Tip, Tangent;
	if (!ComputeTip(Tip, Tangent))
	{
		LoadAlpha = 0.0f;  // 끝 뼈를 못 찾으면 무게도 뺀다(지난 값에 묶이지 않게)
		PushLoad(TailMesh.Get(), 0.0f);
		return;
	}
	using namespace TerTailSheathPrivate;

	// 위치 스테빌라이저(몸 루트 뼈 좌표계): 몸의 이동·회전은 그대로, 꼬리 자체의 흔들림만 줄인다.
	const FTransform BodyFrame = BodyRootTransform();
	const FVector TipLocal = BodyFrame.InverseTransformPositionNoScale(Tip);
	FVector PivotLocation = Tip;
	if (PositionSmoothTime > 0.0f)
	{
		if (!bHasSmoothedTip)
		{
			SmoothedTipLocal = TipLocal;
			bHasSmoothedTip = true;
		}
		SmoothedTipLocal += (TipLocal - SmoothedTipLocal) * Alpha(DeltaTime, PositionSmoothTime);
		const FVector Lag = SmoothedTipLocal - TipLocal;
		if (Lag.SizeSquared() > FMath::Square(MaxPositionLag))
		{
			SmoothedTipLocal = TipLocal + Lag.GetSafeNormal() * MaxPositionLag;
		}
		PivotLocation = BodyFrame.TransformPositionNoScale(SmoothedTipLocal);
	}

	// 초록 축 = 꼬리 끝 방향(걸러서).
	SmoothedAxis = bHasAxis ? (SmoothedAxis + (Tangent - SmoothedAxis) * Alpha(DeltaTime, AxisSmoothTime)).GetSafeNormal() : Tangent;
	if (SmoothedAxis.IsNearlyZero())
	{
		SmoothedAxis = Tangent;
	}
	bHasAxis = true;
	FrameQuat = MakeFrame(SmoothedAxis);

	if (DeltaTime > 0.0f)
	{
		const FVector Velocity = bHasPrevPivot ? (PivotLocation - PrevPivot) / DeltaTime : FVector::ZeroVector;
		PivotVelocity += (Velocity - PivotVelocity) * Alpha(DeltaTime, 0.1f);
		PrevPivot = PivotLocation;
		bHasPrevPivot = true;
	}

	if (WallFlip.bEnabled)
	{
		UpdateWallFlip(DeltaTime, PivotLocation, FrameQuat);
	}
	else
	{
		WallUprightTarget = 0.0f;
		WallUpright = FMath::Max(0.0f, WallUpright - DeltaTime * WallFlip.RollRateDeg / 90.0f);
	}

	// 칼집·앵커 배치(RollDeg, 벽 세우기, 수납 크기). 프레임이 바뀌면 세우는 각도도 바뀌므로 매 틱.
	for (int32 Index = 0; Index < Seats.Num(); ++Index)
	{
		const FTransform Local = SheathLocal(Index, WallUpright);
		if (Sheaths.IsValidIndex(Index) && Sheaths[Index])
		{
			Sheaths[Index]->SetRelativeTransform(FTransform(Local.GetRotation(), Local.GetLocation(),
				FVector(SheathSize.X, SheathSize.Y, SheathSize.Z * SeatScale(Index)) / 100.0));
		}
		if (Anchors.IsValidIndex(Index) && Anchors[Index])
		{
			Anchors[Index]->SetRelativeTransform(AnchorLocal(Index, WallUpright));
		}
	}
	Pivot->SetWorldLocationAndRotation(PivotLocation, FrameQuat);

	UpdateAvailability(DeltaTime, TipLocal);
	UpdateDissolve(DeltaTime);
	UpdateLoad(DeltaTime);

	if (bDrawDebug)
	{
		const UWorld* World = GetWorld();
		DrawDebugLine(World, PivotLocation, PivotLocation + SmoothedAxis * 40.0, FColor::Green, false, -1.0f, 0, 0.8f);
		for (int32 Index = 0; Index < Anchors.Num() && Index < Seats.Num(); ++Index)
		{
			if (const USceneComponent* Anchor = Anchors[Index])
			{
				const FVector A = Anchor->GetComponentLocation();
				const FVector Blade = Anchor->GetComponentQuat().GetAxisY();
				const float Scale = SeatScale(Index);
				DrawDebugLine(World, A - Blade * (Seats[Index].HiltLength * Scale), A + Blade * (Seats[Index].BladeLength * Scale),
					bWallClear ? FColor::Cyan : FColor::Red, false, -1.0f, 0, 0.6f);
			}
		}
	}
}

FQuat UTerTailSheathComponent::MakeFrame(const FVector& Axis)
{
	// X = 초록 축, Z = 축에 수직인 수평(칼이 눕는 방향). 축이 수직에 가까우면 이전 Z를 축에 수직으로 맞춰 쓴다.
	FVector Side = FVector::CrossProduct(Axis, FVector::UpVector);
	if (Side.Size() < 0.15)
	{
		Side = PrevFrameZ - Axis * (PrevFrameZ | Axis);
	}
	Side = Side.GetSafeNormal();
	if (Side.IsNearlyZero())
	{
		return FrameQuat;
	}
	if (!PrevFrameZ.IsNearlyZero() && (Side | PrevFrameZ) < 0.0)
	{
		Side = -Side;  // 프레임마다 뒤집히지 않게
	}
	PrevFrameZ = Side;
	return FRotationMatrix::MakeFromXZ(Axis, Side).ToQuat();
}

float UTerTailSheathComponent::ProbeUpright(const FVector& PivotLocation, const FQuat& Frame, const float Upright) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 1.0f;
	}
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerTailSheathProbe), false, GetOwner());
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(WallFlip.ProbeRadius);
	const FTransform PivotWorld(Frame, PivotLocation);
	float MinTime = 1.0f;
	for (int32 Index = 0; Index < Seats.Num(); ++Index)
	{
		// 칼 선(손잡이 끝 → 칼날 끝)을 구로 쓸어 보는 캡슐 검사 한 번.
		const FTransform AnchorWorld = AnchorLocal(Index, Upright) * PivotWorld;
		const FVector Blade = AnchorWorld.GetRotation().GetAxisY();
		const float Scale = SeatScale(Index);
		const FVector Start = AnchorWorld.GetLocation() - Blade * (Seats[Index].HiltLength * Scale);
		const FVector End = AnchorWorld.GetLocation() + Blade * (Seats[Index].BladeLength * Scale);
		TArray<FHitResult> Hits;
		World->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, Objects, Sphere, Params);
		for (const FHitResult& Hit : Hits)
		{
			if (TerTailSheathPrivate::IsSolidObstacle(Hit))
			{
				MinTime = FMath::Min(MinTime, Hit.bStartPenetrating ? 0.0f : Hit.Time);
				break;
			}
		}
	}
	return MinTime;
}

void UTerTailSheathComponent::UpdateWallFlip(const float DeltaTime, const FVector& PivotLocation, const FQuat& Frame)
{
	using namespace TerTailSheathPrivate;
	EvalTimer += DeltaTime;
	if (EvalTimer >= WallFlip.EvalInterval)
	{
		EvalTimer = 0.0f;
		// 움직이는 쪽 벽: 조금 뒤에 있을 자리에서 본다.
		const FVector Predicted = PivotLocation + PivotVelocity * WallFlip.Lookahead;
		float Times[UprightSteps + 1];
		bool bProbed[UprightSteps + 1] = {};
		auto Probe = [&](const int32 Step)
		{
			if (!bProbed[Step])
			{
				Times[Step] = ProbeUpright(Predicted, Frame, static_cast<float>(Step) / UprightSteps);
				bProbed[Step] = true;
			}
			return Times[Step];
		};
		const int32 Current = FMath::Clamp(FMath::RoundToInt(WallUprightTarget * UprightSteps), 0, UprightSteps);
		if (Probe(Current) >= 1.0f)
		{
			// 지금 목표가 비어 있다: 기본 자세(0)가 ClearEvalsToReturn번 연속 비면 기본으로 돌아간다. 중간 단계로 내려가지 않는다
			// (리뷰 2026-11-13: 중간 단계로 내려갔다 막혀 다시 올라가며 60↔90도로 오갔다).
			const bool bDefaultClear = Current > 0 && Probe(0) >= 1.0f;
			ClearEvals = bDefaultClear ? ClearEvals + 1 : 0;
			if (bDefaultClear && ClearEvals >= WallFlip.ClearEvalsToReturn)
			{
				WallUprightTarget = 0.0f;
				ClearEvals = 0;
			}
			bWallClear = true;
		}
		else
		{
			// 막혔다: 기본 자세부터 30/60/90도 세운 자세 중 처음 비는 것. 다 막히면 가장 늦게 부딪히는 것(지금보다 나빠지지 않게).
			ClearEvals = 0;
			int32 Best = Current;
			float BestTime = Probe(Current);
			bool bFound = false;
			for (int32 Step = 0; Step <= UprightSteps; ++Step)
			{
				const float Time = Probe(Step);
				if (Time >= 1.0f)
				{
					Best = Step;
					bFound = true;
					break;
				}
				// 다 막혔을 때는 지금 목표를 지키고, 확실히 나은(10% 이상 늦게 부딪히는) 자세로만 바꾼다(PIE 2026-11-12: 벽 끝에서 90→0→90도로 펄럭였다).
				if (Time > BestTime + 0.1f)
				{
					Best = Step;
					BestTime = Time;
				}
			}
			WallUprightTarget = static_cast<float>(Best) / UprightSteps;
			bWallClear = bFound;
		}
	}
	const float Rate = WallFlip.RollRateDeg / 90.0f * DeltaTime;  // 정도 1 = 최대 90도
	WallUpright = FMath::Clamp(WallUpright + FMath::Clamp(WallUprightTarget - WallUpright, -Rate, Rate), 0.0f, 1.0f);
}

void UTerTailSheathComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 컴포넌트만 런타임에 파괴될 때(액터는 살아 있음)는 칼을 다시 띄운다. 액터가 끝나면 무기 표현도 함께 정리된다.
	const AActor* Owner = GetOwner();
	DestroySheaths(/*bNotify=*/ Owner && !Owner->IsActorBeingDestroyed() && EndPlayReason == EEndPlayReason::Destroyed);
	Super::EndPlay(EndPlayReason);
}

bool UTerTailSheathComponent::BuildSheaths(USkeletalMeshComponent* Tail)
{
	AActor* Owner = GetOwner();
	USceneComponent* Root = Owner ? Owner->GetRootComponent() : nullptr;
	PrevBone = Tail->GetParentBone(TipBone);
	if (!Root || PrevBone.IsNone())
	{
		// 다음 틱에 다시 본다(꼬리가 바뀌면 회복). 경고는 한 번만.
		if (!bWarnedNoParent)
		{
			UE_LOG(LogTerTailSheath, Warning, TEXT("%s: tail tip '%s' has no parent bone; no sheaths."), *GetNameSafe(Owner), *TipBone.ToString());
			bWarnedNoParent = true;
		}
		return false;
	}
	UStaticMesh* Mesh = SheathMesh.LoadSynchronous();
	if (!Mesh)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TerTailSheathPrivate::DefaultCubePath);
	}
	UMaterialInterface* Material = SheathMaterial ? SheathMaterial.Get() : SheathDissolveMaterial.LoadSynchronous();

	TailMesh = Tail;
	ResetState();
	// 감춰야 할 때 다시 만들어지면(공격 중 꼬리 교체, SetLandingBlocked) 처음부터 숨은 채로 시작한다(한 번 보였다 사라지지 않게).
	if (bLandingBlocked || (Release.bEnabled && (Release.bDebugForceRelease || IsOwnerAttacking())))
	{
		bSheathAvailable = false;
		SheathVisibility = 0.0f;
	}

	// 파괴된 이전 컴포넌트가 GC 전까지 같은 Outer에 남아 있으므로 이름은 매번 새로 만든다.
	Pivot = NewObject<USceneComponent>(Owner, MakeUniqueObjectName(Owner, USceneComponent::StaticClass(), TEXT("TailSheathPivot")));
	Owner->AddInstanceComponent(Pivot);
	Pivot->SetMobility(EComponentMobility::Movable);
	Pivot->SetupAttachment(Root);
	Pivot->RegisterComponent();
	Pivot->SetUsingAbsoluteLocation(true);
	Pivot->SetUsingAbsoluteRotation(true);
	Pivot->SetUsingAbsoluteScale(true);

	FVector Tip, Tangent;
	if (ComputeTip(Tip, Tangent))
	{
		PrevFrameZ = Owner->GetActorRightVector();
		SmoothedAxis = Tangent;
		bHasAxis = true;
		FrameQuat = MakeFrame(Tangent);
		Pivot->SetWorldLocationAndRotation(Tip, FrameQuat);
	}

	for (int32 Index = 0; Index < Seats.Num(); ++Index)
	{
		const FTransform Local = SheathLocal(Index, 0.0f);
		UStaticMeshComponent* Sheath = NewObject<UStaticMeshComponent>(Owner, MakeUniqueObjectName(Owner,
			UStaticMeshComponent::StaticClass(), *FString::Printf(TEXT("TailSheath_%d"), Index)));
		Owner->AddInstanceComponent(Sheath);
		Sheath->SetMobility(EComponentMobility::Movable);
		Sheath->SetupAttachment(Pivot);
		Sheath->SetStaticMesh(Mesh);
		Sheath->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Sheath->SetGenerateOverlapEvents(false);
		if (Material)
		{
			Sheath->SetMaterial(0, Material);
		}
		Sheath->SetRelativeTransform(FTransform(Local.GetRotation(), Local.GetLocation(),
			FVector(SheathSize.X, SheathSize.Y, SheathSize.Z * SeatScale(Index)) / 100.0));
		Sheath->RegisterComponent();
		Sheaths.Add(Sheath);

		// 앵커는 칼집 프레임에 붙인다(Pivot의 자식). 앵커 크기 = 그 무기의 수납 크기.
		USceneComponent* Anchor = NewObject<USceneComponent>(Owner, MakeUniqueObjectName(Owner,
			USceneComponent::StaticClass(), *FString::Printf(TEXT("TailSheathAnchor_%s"), *Seats[Index].AnchorName.ToString())));
		Owner->AddInstanceComponent(Anchor);
		Anchor->SetMobility(EComponentMobility::Movable);
		Anchor->SetupAttachment(Pivot);
		Anchor->SetRelativeTransform(AnchorLocal(Index, 0.0f));
		Anchor->RegisterComponent();
		Anchors.Add(Anchor);
	}

	AddTickPrerequisiteComponent(Tail);
	if (UTerWeaponPresentationComponent* Weapons = Presentation())
	{
		AddTickPrerequisiteComponent(Weapons);  // 칼집 디졸브가 무기 디졸브 효과보다 늦게 쓴다
	}
	UE_LOG(LogTerTailSheath, Log, TEXT("%s: %d sheaths on %s (%s), material %s; release %d (attack %d, speed %.0f x%d), show at speed < %.0f / owner < %.0f cm/s, wall flip %d (%.2f s, lookahead %.2f s, %.0f deg/s)."),
		*GetNameSafe(Owner), Sheaths.Num(), *GetNameSafe(Tail), *TipBone.ToString(), *GetNameSafe(Material), Release.bEnabled ? 1 : 0,
		Release.bWhileAttacking ? 1 : 0, Release.ReleaseTipSpeed, Release.ReleaseFrames, Release.CombineTipSpeed, Release.DockMaxOwnerSpeed,
		WallFlip.bEnabled ? 1 : 0, WallFlip.EvalInterval, WallFlip.Lookahead, WallFlip.RollRateDeg);
	NotifyPresentation();
	return true;
}

void UTerTailSheathComponent::DestroySheaths(const bool bNotify)
{
	if (!Pivot && Anchors.IsEmpty())
	{
		return;
	}
	// 디졸브로 감춘 무기를 먼저 되돌린다(칼집을 떠나는 무기가 안 보인 채 남지 않게).
	UTerWeaponPresentationComponent* Weapons = Presentation();
	if (IsValid(Weapons))
	{
		Weapons->SetSheathVisibility(1.0f);
		RemoveTickPrerequisiteComponent(Weapons);
	}
	// 앵커를 먼저 비우고 알린다: 무기 표현은 칼을 다시 떠 있는 자리로 옮긴 뒤에 앵커가 파괴된다.
	TArray<TObjectPtr<USceneComponent>> OldAnchors = MoveTemp(Anchors);
	TArray<TObjectPtr<UStaticMeshComponent>> OldSheaths = MoveTemp(Sheaths);
	USceneComponent* OldPivot = Pivot;
	Anchors.Reset();
	Sheaths.Reset();
	Pivot = nullptr;
	if (bNotify)
	{
		NotifyPresentation();
	}
	if (USkeletalMeshComponent* Tail = TailMesh.Get())
	{
		PushLoad(Tail, 0.0f);
		RemoveTickPrerequisiteComponent(Tail);
	}
	TailMesh.Reset();
	ResetState();
	for (USceneComponent* Anchor : OldAnchors)
	{
		if (Anchor)
		{
			Anchor->DestroyComponent();
		}
	}
	for (UStaticMeshComponent* Sheath : OldSheaths)
	{
		if (Sheath)
		{
			Sheath->DestroyComponent();
		}
	}
	if (OldPivot)
	{
		OldPivot->DestroyComponent();
	}
}

void UTerTailSheathComponent::PushLoad(USkeletalMeshComponent* Tail, const float Alpha) const
{
	if (UTerTailAnimInstance* TailAnim = Tail ? Cast<UTerTailAnimInstance>(Tail->GetAnimInstance()) : nullptr)
	{
		TailAnim->SetSheathLoad(Alpha, Load.Response);
	}
}

void UTerTailSheathComponent::UpdateLoad(const float DeltaTime)
{
	// 칼이 실제로 꽂혀 있는 칼집만 센다: SeatOnSheath가 칼을 앵커에 붙이고, 뽑으면 떼어 간다.
	SeatedLoadWeight = 0.0f;
	for (int32 Index = 0; Index < Seats.Num() && Index < Anchors.Num(); ++Index)
	{
		if (Anchors[Index] && Anchors[Index]->GetNumChildrenComponents() > 0)
		{
			SeatedLoadWeight += FMath::Max(Seats[Index].LoadWeight, 0.0f);
		}
	}
	if (!Load.bEnabled)
	{
		LoadAlpha = 0.0f;
	}
	else
	{
		const float Raw = FMath::Clamp(SeatedLoadWeight * SheathVisibility / FMath::Max(Load.FullLoadWeight, 0.01f), 0.0f, 1.0f);
		LoadAlpha += (Raw - LoadAlpha) * TerTailSheathPrivate::Alpha(DeltaTime, Load.FilterTime);
	}
	PushLoad(TailMesh.Get(), LoadAlpha);
}

void UTerTailSheathComponent::ResetState()
{
	LoadAlpha = 0.0f;
	SeatedLoadWeight = 0.0f;
	bSheathAvailable = true;
	SheathVisibility = 1.0f;
	AppliedSheathVisibility = -1.0f;
	bSheathDirectionSet = false;
	TipSpeedLocal = 0.0f;
	TipHomeDistance = 0.0f;
	MaxTipSpeedSeen = 0.0f;
	UnavailableCount = 0;
	FallbackAvailableCount = 0;
	bHasPrevTip = false;
	bHasTipHome = false;
	FastFrames = 0;
	SettleTimer = 0.0f;
	FreeTimer = 0.0f;
	bHasAxis = false;
	bHasSmoothedTip = false;
	bHasPrevPivot = false;
	PivotVelocity = FVector::ZeroVector;
	WallUpright = 0.0f;
	WallUprightTarget = 0.0f;
	bWallClear = true;
	EvalTimer = WallFlip.EvalInterval;  // 첫 틱에 바로 검사
	ClearEvals = 0;
}

bool UTerTailSheathComponent::ComputeTip(FVector& OutTip, FVector& OutTangent) const
{
	const USkeletalMeshComponent* Tail = TailMesh.Get();
	if (!Tail)
	{
		return false;
	}
	const FVector Tip = Tail->GetBoneLocation(TipBone);
	const FVector Prev = Tail->GetBoneLocation(PrevBone);
	OutTangent = (Tip - Prev).GetSafeNormal();
	if (OutTangent.IsNearlyZero())
	{
		return false;
	}
	OutTip = Tip + OutTangent * TipOffset;
	return true;
}

FTransform UTerTailSheathComponent::BodyRootTransform() const
{
	const USkeletalMeshComponent* Tail = TailMesh.Get();
	const USkeletalMeshComponent* BodyMesh = Tail ? Cast<USkeletalMeshComponent>(Tail->GetAttachParent()) : nullptr;
	if (BodyMesh)
	{
		const int32 RootIndex = BodyMesh->GetBoneIndex(BodyRootBone);
		if (RootIndex != INDEX_NONE)
		{
			return BodyMesh->GetBoneTransform(RootIndex);
		}
	}
	const AActor* Owner = GetOwner();
	return Owner ? Owner->GetActorTransform() : FTransform::Identity;
}

bool UTerTailSheathComponent::IsOwnerAttacking() const
{
	if (!Release.bWhileAttacking && Release.ExtraTags.IsEmpty())
	{
		return false;
	}
	// ASC는 PlayerState에 있다(아직 준비 안 됐으면 공격 아님).
	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	if (!ASC)
	{
		return false;
	}
	if (Release.bWhileAttacking && ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Attack))
	{
		return true;
	}
	return !Release.ExtraTags.IsEmpty() && ASC->HasAnyMatchingGameplayTags(Release.ExtraTags);
}

void UTerTailSheathComponent::UpdateAvailability(const float DeltaTime, const FVector& TipLocal)
{
	if (DeltaTime <= 0.0f)
	{
		return;
	}
	using namespace TerTailSheathPrivate;

	// 꼬리 끝 속도(몸 루트 기준, 저역 통과)와 원 위치.
	if (bHasPrevTip)
	{
		const float Raw = FVector::Dist(TipLocal, PrevTipLocal) / DeltaTime;
		TipSpeedLocal += (Raw - TipSpeedLocal) * Alpha(DeltaTime, Release.SpeedFilterTime);
	}
	else
	{
		TipSpeedLocal = 0.0f;
	}
	PrevTipLocal = TipLocal;
	bHasPrevTip = true;
	if (!bHasTipHome)
	{
		TipHome = TipLocal;
		bHasTipHome = true;
	}
	MaxTipSpeedSeen = FMath::Max(MaxTipSpeedSeen, TipSpeedLocal);

	const bool bEnabled = Release.bEnabled;
	const bool bHold = bLandingBlocked || (bEnabled && (Release.bDebugForceRelease || IsOwnerAttacking()));
	const bool bFast = bEnabled && Release.ReleaseTipSpeed > 0.0f && TipSpeedLocal > Release.ReleaseTipSpeed;
	FastFrames = bFast ? FastFrames + 1 : 0;
	const bool bWantHidden = bHold || (bFast && FastFrames >= Release.ReleaseFrames);
	const AActor* Owner = GetOwner();
	const float OwnerSpeed = Owner ? Owner->GetVelocity().Size2D() : 0.0f;
	const bool bOwnerSlow = Release.DockMaxOwnerSpeed <= 0.0f || OwnerSpeed < Release.DockMaxOwnerSpeed;
	if (bSheathAvailable)
	{
		if (bWantHidden)
		{
			// 꼬리가 가동 범위를 넘었다(급격한 움직임·공격): 검집이 무기째로 디졸브로 사라진다.
			bSheathAvailable = false;
			++UnavailableCount;
			FreeTimer = 0.0f;
			SettleTimer = 0.0f;
		}
		else if (SheathVisibility >= 1.0f)
		{
			TipHome += (TipLocal - TipHome) * Alpha(DeltaTime, Release.HomeTime);  // 원 위치는 평소 보일 때만 갱신
		}
	}
	else if (!bEnabled && !bHold)
	{
		bSheathAvailable = true;
	}
	else
	{
		// 꼬리가 안정됐을 때만 다시 나타난다: 플레이어가 멈추거나 천천히 걷고 꼬리 끝이 잠잠할 때.
		const bool bCalm = !bHold && bOwnerSlow && TipSpeedLocal < Release.CombineTipSpeed;
		FreeTimer = bCalm ? FreeTimer + DeltaTime : 0.0f;
		const bool bHome = bCalm && FVector::Dist(TipLocal, TipHome) < Release.CombineDistance;
		SettleTimer = bHome ? SettleTimer + DeltaTime : 0.0f;
		if (bHome && SettleTimer >= Release.SettleTime)
		{
			bSheathAvailable = true;
		}
		else if (bCalm && FreeTimer >= Release.MaxReleaseTime)
		{
			TipHome = TipLocal;  // 꼬리의 평소 자리가 바뀌었다(공격 뒤 등): 지금 자리를 원 위치로
			++FallbackAvailableCount;
			bSheathAvailable = true;
		}
	}
	TipHomeDistance = FVector::Dist(TipLocal, TipHome);
}

void UTerTailSheathComponent::UpdateDissolve(const float DeltaTime)
{
	// 칼의 뽑기·넣기 디졸브(무기 데이터의 Dissolve 효과)를 그대로 쓴다: 파라미터 이름·값·방향, 시간(나갈 때 가장 짧은 것, 들어올 때 가장 긴 것).
	UTerWeaponPresentationComponent* Weapons = Presentation();
	const UTerPresentationTransitionEffect_Dissolve* Template = Weapons ? Weapons->FindSheathDissolveTemplate() : nullptr;
	float OutTime = Template ? Template->Duration : 0.25f;
	float InTime = OutTime;
	float Shortest = 0.0f, Longest = 0.0f;
	if (Weapons && Weapons->GetSheathDissolveTimes(Shortest, Longest))
	{
		OutTime = Shortest;
		InTime = Longest;
	}
	const float Target = bSheathAvailable ? 1.0f : 0.0f;
	if (DeltaTime > 0.0f)
	{
		const float Rate = DeltaTime / FMath::Max(Target < SheathVisibility ? OutTime : InTime, 0.01f);
		SheathVisibility = FMath::Clamp(SheathVisibility + FMath::Clamp(Target - SheathVisibility, -Rate, Rate), 0.0f, 1.0f);
	}
	if (Weapons)
	{
		Weapons->SetSheathVisibility(SheathVisibility);  // 꽂힌 무기: 무기 자체 디졸브와 min으로 합쳐 쓴다
	}
	// 무기 데이터(디졸브 설정)는 칼집보다 늦게 붙을 수 있다: 설정이 생기면 그때 한 번 더 쓴다(머티리얼 기본값으로 반쯤 녹은 채 남지 않게).
	if (FMath::IsNearlyEqual(SheathVisibility, AppliedSheathVisibility) && (bSheathDirectionSet || !Template))
	{
		return;
	}
	AppliedSheathVisibility = SheathVisibility;
	for (UStaticMeshComponent* Sheath : Sheaths)
	{
		if (!Sheath)
		{
			continue;
		}
		Sheath->SetVisibility(SheathVisibility > 0.0f);
		if (!Template)
		{
			continue;
		}
		if (!bSheathDirectionSet && !Template->DirectionParameterName.IsNone())
		{
			if (Template->DirectionParameterType == ETerDissolveDirectionParameterType::Scalar)
			{
				Sheath->SetScalarParameterValueOnMaterials(Template->DirectionParameterName, Template->DirectionScalarValue);
			}
			else
			{
				const FLinearColor& Direction = Template->DirectionVectorValue;
				Sheath->SetVectorParameterValueOnMaterials(Template->DirectionParameterName, FVector(Direction.R, Direction.G, Direction.B));
			}
		}
		Sheath->SetScalarParameterValueOnMaterials(Template->ParameterName, FMath::Lerp(Template->HiddenValue, Template->VisibleValue, SheathVisibility));
	}
	bSheathDirectionSet = bSheathDirectionSet || Template != nullptr;
	if (!Template && !bWarnedNoDissolve && SheathVisibility < 1.0f)
	{
		UE_LOG(LogTerTailSheath, Warning, TEXT("%s: no weapon Dissolve effect to reuse; the sheath cubes only hide/show."), *GetNameSafe(GetOwner()));
		bWarnedNoDissolve = true;
	}
}
