#include "Camera/Mode/TerCameraMode_RideShot.h"

#include "Camera/TerCameraComponent.h"
#include "Camera/TerCameraTags.h"
#include "Combat/Ride/TerRideable.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCameraMode_RideShot)

namespace TerRideShotPrivate
{
	FTerRideShotKey Key(const float Time, const float Yaw, const float Pitch, const float Distance,
		const float TargetWeight = 0.0f, const float TrackWeight = 0.0f, const float Fov = TER_CAMERA_DEFAULT_FOV)
	{
		FTerRideShotKey Out;
		Out.Time = Time;
		Out.OrbitYaw = Yaw;
		Out.OrbitPitch = Pitch;
		Out.Distance = Distance;
		Out.TargetFocusWeight = TargetWeight;
		Out.TrackTargetWeight = TrackWeight;
		Out.FieldOfView = Fov;
		return Out;
	}

	/** 비균일 Catmull-Rom(키 간격이 달라도 속도가 이어진다). */
	float Spline(const TArray<FTerRideShotKey>& Keys, const int32 Index, const float Alpha, float FTerRideShotKey::* Member)
	{
		const int32 Last = Keys.Num() - 1;
		const FTerRideShotKey& K1 = Keys[Index];
		const FTerRideShotKey& K2 = Keys[FMath::Min(Index + 1, Last)];
		const FTerRideShotKey& K0 = Keys[FMath::Max(Index - 1, 0)];
		const FTerRideShotKey& K3 = Keys[FMath::Min(Index + 2, Last)];
		const float T1 = K1.Time;
		const float T2 = FMath::Max(K2.Time, T1 + KINDA_SMALL_NUMBER);
		// 양 끝에서는 같은 키를 복제하는 대신 바깥으로 연장해 기울기가 0이 되게 한다.
		const float T0 = Index > 0 ? K0.Time : T1 - (T2 - T1);
		const float T3 = Index + 2 <= Last ? K3.Time : T2 + (T2 - T1);
		const float P0 = Index > 0 ? K0.*Member : K1.*Member;
		const float P3 = Index + 2 <= Last ? K3.*Member : K2.*Member;
		const float DT = T2 - T1;
		const float M1 = (K2.*Member - P0) / FMath::Max(T2 - T0, KINDA_SMALL_NUMBER) * DT;
		const float M2 = (P3 - K1.*Member) / FMath::Max(T3 - T1, KINDA_SMALL_NUMBER) * DT;
		return FMath::CubicInterp(K1.*Member, M1, K2.*Member, M2, Alpha);
	}
}

UTerCameraMode_RideShot::UTerCameraMode_RideShot()
{
	// 첫 키가 지금 카메라 위치이므로 스택 블렌드는 짧게 둔다.
	BlendTime = 0.15f;
	BlendFunction = ETerCameraModeBlendFunction::EaseInOut;
	BlendExponent = 2.0f;
}

FTerRideShot UTerCameraMode_RideShot::MakeDefaultShot(const FGameplayTag ProfileTag)
{
	using TerRideShotPrivate::Key;
	FTerRideShot Shot;
	if (ProfileTag == TerCameraTags::Profile_Ride_Mount)
	{
		// 기준 = 드론 진행 방향. 다가오는 드론을 보는 캐릭터의 뒤(0)에서 시작해 반시계로 돌며 줌인,
		// 손을 뻗는 모습을 비스듬히 아래에서(1번) → 옆 위에서(2번) → 캐릭터 뒤에서 드론 진행 방향(3번, -180)으로.
		// 점프하는 동안은 아래에서 올려다보며 캐릭터와 드론 사이를 본다(둘 다 화면에).
		Shot.Reference = ETerRideShotReference::TargetYaw;
		Shot.FocusLagSpeed = 8.0f;
		Shot.FocusHeightOffset = -30.0f;
		Shot.Keys = {
			Key(0.00f, 0.0f, 12.0f, 380.0f),
			Key(0.30f, -55.0f, -5.0f, 320.0f, 0.35f, 0.0f, 75.0f),
			Key(0.50f, -95.0f, -15.0f, 300.0f, 0.4f, 0.0f, 75.0f),
			Key(0.75f, -130.0f, 5.0f, 300.0f, 0.3f),
			Key(1.05f, -165.0f, 15.0f, 330.0f, 0.1f),
			Key(1.35f, -180.0f, 15.0f, 350.0f),
		};
	}
	else if (ProfileTag == TerCameraTags::Profile_Ride_Kick)
	{
		// 기준 = 찰 방향(캐릭터 정면). 캐릭터 뒤(180)에서 캐릭터 회전과 반대(시계)로 돌며 뒤늦게 올라가
		// 아래에서 올려다보다가, 차는 순간 정면(400 = 40)에서 찍고, 드론과 함께 담으며 다시 뒤(540 = 180)로 돌아온다.
		// 차고 난 직후(0.17초 안에) 초점을 드론 쪽으로 옮기고 거리를 넓혀 날아가는 드론을 함께 담는다.
		Shot.Reference = ETerRideShotReference::CharacterYaw;
		Shot.FocusLagSpeed = 8.0f;
		Shot.FocusHeightOffset = -25.0f;
		// 차고 나면 궤도 기준을 "캐릭터→드론" 방향으로 옮겨(TrackTargetWeight) 캐릭터 뒤 비스듬한 자리(160)에서
		// 날아가는 드론을 계속 본다. 드론이 움직이는 대로 각도·위치가 따라간다.
		Shot.Keys = {
			Key(0.00f, 180.0f, 5.0f, 330.0f),
			Key(0.25f, 250.0f, -12.0f, 290.0f),
			Key(0.45f, 320.0f, -18.0f, 270.0f),
			Key(0.68f, 400.0f, -5.0f, 300.0f, 0.25f),
			Key(0.80f, 470.0f, 0.0f, 330.0f, 0.4f, 0.6f),
			Key(0.95f, 520.0f, 3.0f, 330.0f, 0.4f, 1.0f),
			Key(1.60f, 525.0f, 4.0f, 340.0f, 0.4f, 1.0f),
			Key(2.30f, 540.0f, 5.0f, 350.0f, 0.0f, 0.0f),
		};
	}
	else if (ProfileTag == TerCameraTags::Profile_Ride_Steer)
	{
		// 조종: 드론이 바라보는 방향을 따라가는 어깨 너머 시점. 올라타기 샷에서 부드럽게 넘어온다.
		Shot.bFollowTargetLook = true;
		Shot.BlendInTime = 0.5f;
	}
	return Shot;
}

bool UTerCameraMode_RideShot::ResolveShot(const FGameplayTag ProfileTag, FTerRideShot& OutShot) const
{
	if (const FTerRideShot* Found = Shots.Find(ProfileTag))
	{
		OutShot = *Found;
	}
	else
	{
		OutShot = MakeDefaultShot(ProfileTag);
	}
	return OutShot.IsValidShot();
}

bool UTerCameraMode_RideShot::GetBlendOutCurveOverride(ETerCameraModeBlendFunction& OutFunction, float& OutExponent) const
{
	// 복귀 시간을 직접 정한 샷만 곡선도 정한다(드론 샷은 돌아가는 모드의 기본 블렌드 그대로).
	if (BlendOutTime < 0.0f)
	{
		return false;
	}
	OutFunction = BlendOutFunction;
	OutExponent = BlendOutExponent;
	return true;
}

bool UTerCameraMode_RideShot::HasProfile(const FGameplayTag ProfileTag) const
{
	FTerRideShot Shot;
	return ResolveShot(ProfileTag, Shot);
}

float UTerCameraMode_RideShot::GetShotDuration(const FGameplayTag ProfileTag) const
{
	FTerRideShot Shot;
	return ResolveShot(ProfileTag, Shot) ? Shot.GetDuration() : 0.0f;
}

void UTerCameraMode_RideShot::PrepareKickReturn()
{
	const APawn* Pawn = Cast<APawn>(GetTargetActor());
	AController* Controller = Pawn ? Pawn->GetController() : nullptr;
	if (!Controller || ActiveRequestId == INDEX_NONE || ActiveShot.Keys.IsEmpty()) return;

	// 클릭 당시의 월드 지점이나 현재 재생 중인 중간 키를 복귀 기준으로 고정하지 않는다.
	const FTerRideShotKey& Key = ActiveShot.Keys.Last();
	const FVector Pivot = ResolvePivot(ActiveShot);
	const AActor* Target = ShotTarget.Get();
	const FVector TargetLocation = Target ? Target->GetActorLocation() : (bHasLastTargetLocation ? LastTargetLocation : Pivot);
	const FVector ToTarget = TargetLocation - Pivot;
	float OrbitReferenceYaw = ReferenceYaw;
	if (Key.TrackTargetWeight > 0.0f && ToTarget.SizeSquared2D() > 1.0)
	{
		OrbitReferenceYaw += FMath::FindDeltaAngleDegrees(ReferenceYaw, static_cast<float>(ToTarget.Rotation().Yaw)) * Key.TrackTargetWeight;
	}
	const FVector EndLocation = Pivot + FRotator(Key.OrbitPitch, OrbitReferenceYaw + Key.OrbitYaw, 0.0f).Vector() * Key.Distance;
	const FVector LookTarget = FMath::Lerp(Pivot, TargetLocation, Key.TargetFocusWeight);
	FRotator EndRotation = (LookTarget - EndLocation).Rotation();
	EndRotation.Pitch = FMath::ClampAngle(EndRotation.Pitch, ViewPitchMin, ViewPitchMax);
	EndRotation.Roll = 0.0;
	// 위치는 기존 스택 블렌드로 따라가고, 해제 후에는 이 방향에서 플레이어 입력을 이어받는다.
	Controller->SetControlRotation(EndRotation);
}

void UTerCameraMode_RideShot::OnActivation()
{
	Super::OnActivation();
	// 다음 갱신에서 요청을 읽어 새로 시작한다.
	ActiveRequestId = INDEX_NONE;
	LastRealTimeSeconds = -1.0;
}

void UTerCameraMode_RideShot::StartShot(const FTerRideShot& Shot, const int32 RequestId, AActor* Target)
{
	// 이 모드가 이미 다른 샷을 보여 주던 중이면 그 뷰에서 섞는다(스택 블렌드는 모드가 바뀔 때만 일어난다).
	const AActor* Owner = GetTargetActor();
	bShotBlending = ActiveRequestId != INDEX_NONE && Shot.BlendInTime > 0.0f && Owner;
	if (bShotBlending)
	{
		ShotBlendElapsed = 0.0f;
		ShotBlendDuration = Shot.BlendInTime;
		ShotBlendFromOffset = View.Location - Owner->GetActorLocation();
		ShotBlendFromRotation = View.Rotation;
		ShotBlendFromFov = View.FieldOfView;
	}
	ActiveRequestId = RequestId;
	ShotTarget = Target;
	bHasLastTargetLocation = false;
	Elapsed = 0.0f;
	const AActor* Character = GetTargetActor();
	ReferenceYaw = Shot.Reference == ETerRideShotReference::TargetYaw && Target
		? Target->GetActorRotation().Yaw
		: (Character ? Character->GetActorRotation().Yaw : 0.0f);

	bHasStartKey = false;
	bLookInitialized = false;
	LookVelocity = FVector::ZeroVector;
	// 컷마다 다른 방향으로 어긋났다가 잡지만, 같은 요청이면 항상 같은 움직임이 되게 요청 번호로 고정한다.
	ReframeAngle = FRandomStream(RequestId).FRandRange(0.0f, UE_TWO_PI);
	if (Shot.Keys.Num() == 0)
	{
		return;
	}
	Focus = ResolvePivot(Shot);
	if (Shot.bFixedWorldCamera)
	{
		// 시작 순간 캐릭터 자리에서 기준 방향으로 옮긴 지점의 바닥 위에 카메라를 세워 둔다.
		const FVector Base = GetPivotLocation();
		FVector Location = Base + FRotator(0.0, ReferenceYaw, 0.0).RotateVector(FVector(Shot.FixedCameraOffset.X, Shot.FixedCameraOffset.Y, 0.0));
		Location.Z = Base.Z + Shot.FixedCameraOffset.Z;
		if (UWorld* World = GetWorld())
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(TerRideShotFixedCamera), false, Character);
			Params.AddIgnoredActor(Target);
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, Location + FVector(0.0, 0.0, 200.0), Location - FVector(0.0, 0.0, 3000.0), ECC_Visibility, Params))
			{
				Location.Z = Hit.ImpactPoint.Z + Shot.FixedCameraOffset.Z;
			}
		}
		FixedCameraLocation = Location;
	}
	if (Shot.bStartFromCurrentView)
	{
		// 지금 카메라가 있는 자리를 첫 키로 삼는다. 각도는 첫 키 쪽으로 감아 회전 방향을 유지한다.
		const UTerCameraComponent* Camera = GetTerCameraComponent();
		const FVector ToCamera = Camera->GetComponentLocation() - Focus;
		if (!ToCamera.IsNearlyZero())
		{
			const FRotator Direction = ToCamera.Rotation();
			StartKey = Shot.Keys[0];
			StartKey.OrbitYaw = Shot.Keys[0].OrbitYaw + FMath::FindDeltaAngleDegrees(Shot.Keys[0].OrbitYaw, static_cast<float>(Direction.Yaw - ReferenceYaw));
			StartKey.OrbitPitch = FMath::Clamp(static_cast<float>(Direction.Pitch), -89.0f, 89.0f);
			StartKey.Distance = ToCamera.Size();
			StartKey.FieldOfView = Camera->FieldOfView;
			bHasStartKey = true;
		}
	}
}

FTerRideShotKey UTerCameraMode_RideShot::Evaluate(const FTerRideShot& Shot, const float Time) const
{
	TArray<FTerRideShotKey> Keys = Shot.Keys;
	if (bHasStartKey)
	{
		Keys[0] = StartKey;
	}
	if (Keys.Num() == 1 || Time <= Keys[0].Time)
	{
		return Keys[0];
	}
	if (Time >= Keys.Last().Time)
	{
		return Keys.Last();
	}
	int32 Index = 0;
	while (Index + 1 < Keys.Num() && Keys[Index + 1].Time <= Time)
	{
		++Index;
	}
	const float Span = FMath::Max(Keys[Index + 1].Time - Keys[Index].Time, KINDA_SMALL_NUMBER);
	const float Alpha = FMath::Clamp((Time - Keys[Index].Time) / Span, 0.0f, 1.0f);
	using TerRideShotPrivate::Spline;
	FTerRideShotKey Out;
	Out.Time = Time;
	Out.OrbitYaw = Spline(Keys, Index, Alpha, &FTerRideShotKey::OrbitYaw);
	Out.OrbitPitch = Spline(Keys, Index, Alpha, &FTerRideShotKey::OrbitPitch);
	Out.Distance = Spline(Keys, Index, Alpha, &FTerRideShotKey::Distance);
	Out.TargetFocusWeight = FMath::Clamp(Spline(Keys, Index, Alpha, &FTerRideShotKey::TargetFocusWeight), 0.0f, 1.0f);
	Out.TrackTargetWeight = FMath::Clamp(Spline(Keys, Index, Alpha, &FTerRideShotKey::TrackTargetWeight), 0.0f, 1.0f);
	Out.FieldOfView = Spline(Keys, Index, Alpha, &FTerRideShotKey::FieldOfView);
	return Out;
}

FVector UTerCameraMode_RideShot::ResolvePivot(const FTerRideShot& Shot) const
{
	return GetPivotLocation() + FVector(0.0, 0.0, Shot.FocusHeightOffset);
}

void UTerCameraMode_RideShot::SampleHandheld(const FTerRideShotHandheld& Profile, const double Time, const float Scale,
	FRotator& OutRotation, FVector& OutTranslation)
{
	OutRotation = FRotator::ZeroRotator;
	OutTranslation = FVector::ZeroVector;
	if (Scale <= 0.0f)
	{
		return;
	}
	// 채널마다 노이즈 위상을 떨어뜨려 축끼리 같이 움직이지 않게 한다.
	const auto Noise = [Time](const int32 Channel, const float Frequency)
	{
		return FMath::PerlinNoise1D(static_cast<float>(FMath::Fmod(Time * Frequency, 4096.0)) + 37.17f * (Channel + 1));
	};
	const float Low = Profile.LowFrequency;
	const float High = Profile.HighFrequency;
	OutRotation.Pitch = (Noise(0, Low) * Profile.LowRotation.Pitch + Noise(6, High) * Profile.HighRotation.Pitch) * Scale;
	OutRotation.Yaw = (Noise(1, Low) * Profile.LowRotation.Yaw + Noise(7, High) * Profile.HighRotation.Yaw) * Scale;
	OutRotation.Roll = (Noise(2, Low) * Profile.LowRotation.Roll + Noise(8, High) * Profile.HighRotation.Roll) * Scale;
	OutTranslation.X = (Noise(3, Low) * Profile.LowTranslation.X + Noise(9, High) * Profile.HighTranslation.X) * Scale;
	OutTranslation.Y = (Noise(4, Low) * Profile.LowTranslation.Y + Noise(10, High) * Profile.HighTranslation.Y) * Scale;
	OutTranslation.Z = (Noise(5, Low) * Profile.LowTranslation.Z + Noise(11, High) * Profile.HighTranslation.Z) * Scale;
}

void UTerCameraMode_RideShot::StepSpring(FVector& Position, FVector& Velocity, const FVector& Target, const float Frequency,
	const float DampingRatio, const float DeltaTime)
{
	if (Frequency <= 0.0f)
	{
		Position = Target;
		Velocity = FVector::ZeroVector;
		return;
	}
	const float Omega = UE_TWO_PI * Frequency;
	float Remaining = FMath::Clamp(DeltaTime, 0.0f, 0.1f);
	constexpr float MaxStep = 1.0f / 120.0f;
	while (Remaining > 0.0f)
	{
		// 반암시적 오일러: 속도를 먼저 갱신해 쓰므로 작은 스텝에서 안정하다.
		const float Step = FMath::Min(Remaining, MaxStep);
		const FVector Acceleration = (Target - Position) * (Omega * Omega) - Velocity * (2.0f * DampingRatio * Omega);
		Velocity += Acceleration * Step;
		Position += Velocity * Step;
		Remaining -= Step;
	}
}

float UTerCameraMode_RideShot::ResolveShotDelta(const float DeltaTime, const double RealTimeSeconds, const bool bPaused)
{
	const double Previous = LastRealTimeSeconds;
	LastRealTimeSeconds = RealTimeSeconds;
	if (!ActiveShot.bUseRealTime)
	{
		return DeltaTime;
	}
	if (bPaused)
	{
		return 0.0f;
	}
	return Previous >= 0.0 ? static_cast<float>(FMath::Max(RealTimeSeconds - Previous, 0.0)) : DeltaTime;
}

void UTerCameraMode_RideShot::UpdateView(const float DeltaTime)
{
	const FTerCameraRequest* Request = GetTerCameraComponent()->GetWinningRequestForMode(GetClass());
	FTerRideShot RequestedShot;
	bool bAdvance = true;
	if (Request && ResolveShot(Request->ProfileTag, RequestedShot))
	{
		if (Request->Id != ActiveRequestId)
		{
			ActiveShot = RequestedShot;
			StartShot(ActiveShot, Request->Id, Request->TargetActor.Get());
			bAdvance = false;
		}
	}
	else if (ActiveRequestId == INDEX_NONE)
	{
		Super::UpdateView(DeltaTime);
		return;
	}
	// 요청이 빠져 블렌드아웃되는 동안에도 마지막 샷(끝 자세)으로 캐릭터를 계속 따라간다.
	const UWorld* World = GetWorld();
	const float ShotDelta = ResolveShotDelta(DeltaTime, World ? World->GetRealTimeSeconds() : 0.0, World && World->IsPaused());
	if (bAdvance)
	{
		Elapsed += ShotDelta;
	}
	NoiseTime += ShotDelta;
	const FTerRideShot& Shot = ActiveShot;
	const AActor* Owner = GetTargetActor();

	if (Shot.bFollowTargetLook)
	{
		// 대상(드론)이 지금 실제로 바라보는 방향을 기준으로 캐릭터 어깨 너머에 둔다.
		const AActor* Target = ShotTarget.Get();
		const ITerRideable* Rideable = Cast<ITerRideable>(ShotTarget.Get());
		FRotator Look = Rideable ? Rideable->GetRideLookRotation() : (Target ? Target->GetActorRotation() : FRotator::ZeroRotator);
		Look.Roll = 0.0;
		const FVector Pivot = Owner ? Owner->GetActorLocation() : FVector::ZeroVector;
		View.Location = Pivot + FRotator(0.0, Look.Yaw, 0.0).RotateVector(Shot.FollowOffset);
		FRotator CameraRotation = Look + Shot.FollowRotationOffset;
		CameraRotation.Pitch = FMath::ClampAngle(CameraRotation.Pitch, ViewPitchMin, ViewPitchMax);
		CameraRotation.Roll = 0.0;
		View.Rotation = CameraRotation;
		View.FieldOfView = Shot.FollowFieldOfView;
	}
	else
	{
		const FTerRideShotKey Key = Evaluate(Shot, Elapsed);
		// 카메라 위치는 캐릭터 주위를 (지연을 두고) 돌고, 시선은 지연 없이 캐릭터·대상 사이의 점을 본다.
		const FVector Pivot = ResolvePivot(Shot);
		Focus = Shot.FocusLagSpeed > 0.0f ? FMath::VInterpTo(Focus, Pivot, ShotDelta, Shot.FocusLagSpeed) : Pivot;
		// 대상이 사라지면(드론이 터짐) 마지막으로 본 위치를 그대로 쓴다(시선이 튀지 않게).
		if (const AActor* Target = ShotTarget.Get())
		{
			LastTargetLocation = Target->GetActorLocation();
			bHasLastTargetLocation = true;
		}
		const FVector TargetLocation = bHasLastTargetLocation ? LastTargetLocation : Pivot;
		// 고정 카메라는 자리가 움직이지 않으므로 지연은 시선(늦게 따라오는 피벗)에 준다.
		const FVector LookTarget = FMath::Lerp(Shot.bFixedWorldCamera ? Focus : Pivot, TargetLocation, Key.TargetFocusWeight);

		float OrbitReferenceYaw = ReferenceYaw;
		if (Request && Request->ProfileTag == TerCameraTags::Profile_Ride_Mount)
		{
			if (const AActor* Target = ShotTarget.Get())
			{
				// 탑승 중에도 드론은 선회한다. 샷 끝에서는 현재 진행 방향의 뒤까지 돌아 조종 시점으로 이어진다.
				const FVector Velocity = Target->GetVelocity();
				const float HeadingYaw = Velocity.IsNearlyZero(1.0f) ? Target->GetActorRotation().Yaw : Velocity.Rotation().Yaw;
				const float Alpha = FMath::SmoothStep(0.0f, 1.0f,
					FMath::Clamp(Elapsed / FMath::Max(Shot.GetDuration(), KINDA_SMALL_NUMBER), 0.0f, 1.0f));
				OrbitReferenceYaw += FMath::FindDeltaAngleDegrees(ReferenceYaw, HeadingYaw) * Alpha;
			}
		}
		const FVector ToTarget = TargetLocation - Pivot;
		if (Key.TrackTargetWeight > 0.0f && ToTarget.SizeSquared2D() > 1.0)
		{
			const float TargetYaw = static_cast<float>(ToTarget.Rotation().Yaw);
			OrbitReferenceYaw += FMath::FindDeltaAngleDegrees(ReferenceYaw, TargetYaw) * Key.TrackTargetWeight;
		}
		const FRotator OrbitRotation(Key.OrbitPitch, OrbitReferenceYaw + Key.OrbitYaw, 0.0f);
		View.Location = Shot.bFixedWorldCamera ? FixedCameraLocation : Focus + OrbitRotation.Vector() * Key.Distance;
		FVector LookAt = LookTarget;
		if (Shot.LookSpringFrequency > 0.0f)
		{
			if (!bLookInitialized)
			{
				// 컷 첫 프레임: 화면 평면에서 살짝 어긋난 곳을 보다가 스프링이 프레이밍을 다시 잡는다.
				const FVector Forward = (LookTarget - View.Location).GetSafeNormal();
				const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
				const FVector Up = FVector::CrossProduct(Forward, Side);
				LookPoint = LookTarget + (Side * FMath::Cos(ReframeAngle) + Up * FMath::Sin(ReframeAngle)) * Shot.ReframeDistance;
				LookVelocity = FVector::ZeroVector;
				bLookInitialized = true;
			}
			else
			{
				StepSpring(LookPoint, LookVelocity, LookTarget, Shot.LookSpringFrequency, Shot.LookDampingRatio, ShotDelta);
			}
			LookAt = LookPoint;
		}
		FRotator LookRotation = (LookAt - View.Location).Rotation();
		LookRotation.Roll = 0.0;
		View.FieldOfView = Key.FieldOfView;
		// 사람이 든 카메라: 회전과 카메라 기준 위치에 잔 떨림을 더한다(노이즈 시간은 컷이 바뀌어도 이어진다).
		FRotator ShakeRotation;
		FVector ShakeTranslation;
		SampleHandheld(Handheld, NoiseTime, Shot.HandheldScale, ShakeRotation, ShakeTranslation);
		View.Location += LookRotation.RotateVector(ShakeTranslation);
		View.Rotation = LookRotation + ShakeRotation;
	}

	if (bShotBlending && Owner)
	{
		ShotBlendElapsed += ShotDelta;
		const float Alpha = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(ShotBlendElapsed / ShotBlendDuration, 0.0f, 1.0f));
		View.Location = FMath::Lerp(Owner->GetActorLocation() + ShotBlendFromOffset, View.Location, Alpha);
		View.Rotation = FQuat::Slerp(ShotBlendFromRotation.Quaternion(), View.Rotation.Quaternion(), Alpha).Rotator();
		View.Rotation.Roll = 0.0;
		View.FieldOfView = FMath::Lerp(ShotBlendFromFov, View.FieldOfView, Alpha);
		bShotBlending = Alpha < 1.0f;
	}
	// 요청이 끝나 블렌드아웃하는 동안에는 플레이어의 시점 입력을 더 이상 덮어쓰지 않는다.
	View.ControlRotation = Request ? FRotator(View.Rotation.Pitch, View.Rotation.Yaw, 0.0) : GetPivotRotation();
	View.bPreserveMovementReferenceYaw = false;
}
