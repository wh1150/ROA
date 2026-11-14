#include "Camera/Sequence/TerSequenceCameraRail.h"

#include "CineCameraActor.h"
#include "CineCameraComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/World.h"

ATerSequenceCameraRail::ATerSequenceCameraRail(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ATerSequenceCameraRail::SetCurrentPositionOnRail(float Value)
{
	CurrentPositionOnRail = FMath::Clamp(Value, 0.0f, 1.0f);
	RefreshPreview();
}

void ATerSequenceCameraRail::SetInfluence(float Value)
{
	Influence = FMath::Clamp(Value, 0.0f, 1.0f);
	RefreshPreview();
}

void ATerSequenceCameraRail::SetTargetOffset(FVector Value)
{
	TargetOffset = Value;
	RefreshPreview();
}

#if WITH_EDITOR
// --- 레벨 뷰포트가 비활성이어도 시퀀서 프리뷰는 갱신한다. -----------------------------
void ATerSequenceCameraRail::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!IsTemplate() && GetWorld() && !GetWorld()->IsGameWorld() && !EditorPreviewTicker.IsValid())
	{
		EditorPreviewTicker = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &ThisClass::TickEditorPreview));
	}
}

void ATerSequenceCameraRail::StopEditorPreview()
{
	FTSTicker::RemoveTicker(EditorPreviewTicker);
	EditorPreviewTicker.Reset();
	PreviewCamera.Reset();
}

void ATerSequenceCameraRail::PostUnregisterAllComponents()
{
	StopEditorPreview();
	Super::PostUnregisterAllComponents();
}

void ATerSequenceCameraRail::BeginDestroy()
{
	StopEditorPreview();
	Super::BeginDestroy();
}

bool ATerSequenceCameraRail::TickEditorPreview(float DeltaSeconds)
{
	if (IsActorBeingDestroyed() || !GetWorld() || GetWorld()->IsGameWorld())
	{
		EditorPreviewTicker.Reset();
		return false;
	}
	RefreshPreview();
	return true;
}

void ATerSequenceCameraRail::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	RefreshPreview();
}
#endif

// --- 스플라인과 진행도에서 직접 평가해 액터 Tick 순서에 의존하지 않는다. -----------------------------
FTransform ATerSequenceCameraRail::GetRailCameraTransform() const
{
	if (!RailSplineComponent)
	{
		return GetActorTransform();
	}
	const float Distance = FMath::Clamp(CurrentPositionOnRail, 0.0f, 1.0f) * RailSplineComponent->GetSplineLength();
	const FVector Location = RailSplineComponent->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
	const FRotator Rotation = bLockOrientationToRail
		? RailSplineComponent->GetRotationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World)
		: GetActorRotation();
	return FTransform(Rotation, Location);
}

// --- 시퀀서에서도 게임과 같은 구도 계산으로 프리뷰 -----------------------------
void ATerSequenceCameraRail::RefreshPreview()
{
#if WITH_EDITOR
	if (IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld() || !PreviewTarget.IsValid())
	{
		return;
	}
	ACineCameraActor* Camera = PreviewCamera.Get();
	if (!Camera || Camera->GetAttachParentActor() != this)
	{
		PreviewCamera.Reset();
		TArray<AActor*> AttachedActors;
		GetAttachedActors(AttachedActors);
		for (AActor* AttachedActor : AttachedActors)
		{
			if (ACineCameraActor* Candidate = Cast<ACineCameraActor>(AttachedActor))
			{
				PreviewCamera = Candidate;
				break;
			}
		}
		Camera = PreviewCamera.Get();
	}
	if (!Camera)
	{
		return;
	}

	const AActor* Target = PreviewTarget.Get();
	const FTransform SubjectOrigin(FRotator(0.0f, Target->GetActorRotation().Yaw, 0.0f), Target->GetActorLocation());
	const FTransform RailView = GetRailCameraTransform();
	const FVector Location = SubjectOrigin.TransformPosition(GetActorTransform().InverseTransformPosition(RailView.GetLocation()));
	const FQuat RelativeRotation = GetActorQuat().Inverse() * RailView.GetRotation();
	const FRotator BaseRotation = (SubjectOrigin.GetRotation() * RelativeRotation).Rotator();
	const UCineCameraComponent* CineCamera = Camera->GetCineCameraComponent();
	Camera->SetActorLocationAndRotation(Location, CalculateFramedRotation(Target, Location,
		BaseRotation, CineCamera->FieldOfView, CineCamera->AspectRatio));
#endif
}

// --- 대상 기준점이 지정한 화면 좌표에 오도록 회전 -----------------------------
FRotator ATerSequenceCameraRail::CalculateFramedRotation(const AActor* Target, FVector CameraLocation,
	FRotator AuthoredRotation, float HorizontalFieldOfView, float AspectRatio) const
{
	const float Weight = FMath::Clamp(Influence, 0.0f, 1.0f);
	if (!IsValid(Target) || Weight <= 0.0f || AspectRatio <= UE_SMALL_NUMBER)
	{
		return AuthoredRotation;
	}

	const FVector Direction = Target->GetActorTransform().TransformPosition(TargetOffset) - CameraLocation;
	if (Direction.IsNearlyZero())
	{
		return AuthoredRotation;
	}

	const double HalfWidth = FMath::Tan(FMath::DegreesToRadians(
		FMath::Clamp(HorizontalFieldOfView, 1.0f, 179.0f) * 0.5f));
	const FVector ScreenRay(1.0,
		(2.0 * FMath::Clamp(TargetScreenPosition.X, 0.0, 1.0) - 1.0) * HalfWidth,
		(1.0 - 2.0 * FMath::Clamp(TargetScreenPosition.Y, 0.0, 1.0)) * HalfWidth / AspectRatio);
	const FQuat RayRotation = FQuat::FindBetweenNormals(FVector::ForwardVector, ScreenRay.GetSafeNormal());
	const FQuat TargetRotation = Direction.Rotation().Quaternion() * RayRotation.Inverse();
	return FQuat::Slerp(AuthoredRotation.Quaternion(), TargetRotation, Weight).GetNormalized().Rotator();
}
