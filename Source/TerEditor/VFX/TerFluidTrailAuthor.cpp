#include "TerFluidTrailAuthor.h"
#include "VFX/TerFluidTrailPath.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "VFX/TerAnimNotifyState_FluidTrail.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"
#include "ScopedTransaction.h"

ATerFluidTrailAuthor::ATerFluidTrailAuthor()
{
	PrimaryActorTick.bCanEverTick = true;
	bIsEditorOnlyActor = true;
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("TrailSpline"));
	SetRootComponent(Spline);
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("PreviewMesh"));
	Mesh->SetupAttachment(Spline);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Mesh->SetUpdateAnimationInEditor(true);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

UAnimSequence* ATerFluidTrailAuthor::SequenceAt(float Time, float& SequenceTime) const
{
	if (!Path || !Path->Montage || Path->Montage->SlotAnimTracks.IsEmpty()) { return nullptr; }
	const FAnimSegment* Segment = Path->Montage->SlotAnimTracks[0].AnimTrack.GetSegmentAtTime(Time);
	if (!Segment) { return nullptr; }
	SequenceTime = Segment->ConvertTrackPosToAnimPos(Time);
	return Cast<UAnimSequence>(Segment->GetAnimReference());
}

bool ATerFluidTrailAuthor::SampleSocket(float Time, FVector& Position, FTransform* Root) const
{
	float SequenceTime = 0;
	const UAnimSequence* Sequence = SequenceAt(Time, SequenceTime);
	if (!Sequence || !Path->PreviewMesh || Sequence->IsValidAdditive() || Sequence->GetSkeleton() != Path->PreviewMesh->GetSkeleton()) { return false; }
	const FReferenceSkeleton& Skeleton = Sequence->GetSkeleton()->GetReferenceSkeleton();
	const USkeletalMeshSocket* Socket = Path->PreviewMesh->FindSocket(Path->SocketName);
	const FName Bone = Socket ? Socket->BoneName : Path->SocketName;
	int32 Index = Skeleton.FindBoneIndex(Bone);
	if (Index == INDEX_NONE) { return false; }
	FTransform Component = Socket ? FTransform(Socket->RelativeRotation, Socket->RelativeLocation, Socket->RelativeScale) : FTransform::Identity;
	while (Index != INDEX_NONE)
	{
		FTransform Local;
		Sequence->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Index), FAnimExtractContext(SequenceTime), true);
		if (Index == 0 && Root) { *Root = Local; }
		Component = Component * Local;
		Index = Skeleton.GetParentIndex(Index);
	}
	Position = Component.GetLocation();
	return !Position.ContainsNaN();
}

bool ATerFluidTrailAuthor::BakeFromAnimation()
{
	if (!Path || !Path->Montage || !Path->Profile || !Path->PreviewMesh || Path->StartTime < 0 || Path->EndTime <= Path->StartTime || Path->EndTime > Path->Montage->GetPlayLength())
	{
		Status = TEXT("Path, montage, mesh, profile and a valid montage time window are required."); return false;
	}
	TArray<FTerFluidTrailPoint> Samples;
	FVector First;
	FTransform Root;
	if (!SampleSocket(Path->StartTime, First, &Root)) { Status = TEXT("Cannot sample socket: use matching skeletons and non-additive sequences on the first montage slot."); return false; }
	const int32 Count = FMath::Clamp(SampleCount, 2, UTerFluidTrailPath::MaxSegments + 1);
	for (int32 I = 0; I < Count; ++I)
	{
		const float Alpha = static_cast<float>(I) / (Count - 1);
		FTerFluidTrailPoint Point;
		Point.Time = Alpha * (Path->EndTime - Path->StartTime);
		FVector Position;
		if (!SampleSocket(Path->StartTime + Point.Time, Position)) { Status = TEXT("Sampling failed; existing points were not changed."); return false; }
		Point.Position = Root.InverseTransformPosition(Position);
		Point.Radius = FMath::Lerp(FMath::Max(StartRadius, 1.f), FMath::Max(EndRadius, 1.f), Alpha);
		Samples.Add(Point);
	}
	const FScopedTransaction Transaction(FText::FromString(TEXT("Bake fluid trail path")));
	Path->Modify();
	Path->Points = MoveTemp(Samples);
	Path->MarkPackageDirty();
	LoadPath();
	Status = FString::Printf(TEXT("Baked %d points. Save the Path asset after editing."), Count);
	return true;
}

void ATerFluidTrailAuthor::LoadPath()
{
	if (!Path) { return; }
	Spline->ClearSplinePoints(false);
	for (const auto& Point : Path->Points)
	{
		const int32 Index = Spline->GetNumberOfSplinePoints();
		Spline->AddSplinePoint(Point.Position, ESplineCoordinateSpace::Local, false);
		Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
		Spline->SetScaleAtSplinePoint(Index, FVector(Point.Radius / 100.f), false);
	}
	Spline->UpdateSpline();
	PreviewTime = Path->StartTime;
	UpdatePose();
	Status = TEXT("Move spline points; point Scale X is radius / 100. Store Spline Edits writes them to Path.");
}

bool ATerFluidTrailAuthor::StoreSplineEdits()
{
	if (!Path || Spline->GetNumberOfSplinePoints() != Path->Points.Num()) { Status = TEXT("Point count must match Path. Bake or Load Path first."); return false; }
	const FScopedTransaction Transaction(FText::FromString(TEXT("Edit fluid trail path")));
	Path->Modify();
	for (int32 I = 0; I < Path->Points.Num(); ++I)
	{
		Path->Points[I].Position = Spline->GetLocationAtSplinePoint(I, ESplineCoordinateSpace::Local);
		Path->Points[I].Radius = FMath::Max(1.f, Spline->GetScaleAtSplinePoint(I).X * 100.f);
	}
	Path->MarkPackageDirty();
	Status = TEXT("Spline edits stored. Save the Path asset.");
	return true;
}

bool ATerFluidTrailAuthor::ApplyToMontage()
{
	if (!Path || !Path->IsValidPath()) { Status = TEXT("Bake a valid Path first."); return false; }
	UAnimMontage* Montage = Path->Montage;
	const FScopedTransaction Transaction(FText::FromString(TEXT("Apply authored fluid trail")));
	Montage->Modify();
	FAnimNotifyEvent* Event = Montage->Notifies.FindByPredicate([this](const FAnimNotifyEvent& Entry)
	{
		const auto* Notify = Cast<UTerAnimNotifyState_FluidTrail>(Entry.NotifyStateClass);
		return Notify && ((Notify->AuthoredPath == Path) || (Notify->SocketName == Path->SocketName && FMath::IsNearlyEqual(Entry.GetTime(), Path->StartTime, .01f)));
	});
	if (!Event)
	{
		Event = &Montage->Notifies.AddDefaulted_GetRef();
		Event->NotifyStateClass = NewObject<UTerAnimNotifyState_FluidTrail>(Montage);
		Event->Guid = FGuid::NewGuid();
	}
	auto* Notify = CastChecked<UTerAnimNotifyState_FluidTrail>(Event->NotifyStateClass);
	Notify->Modify();
	Notify->AuthoredPath = Path;
	Notify->Profile = Path->Profile;
	Notify->SocketName = Path->SocketName;
	Event->NotifyName = TEXT("TerFluidTrail");
	Event->Link(Montage, Path->StartTime);
	Event->EndLink.Link(Montage, Path->EndTime);
	Event->SetDuration(Path->EndTime - Path->StartTime);
	Event->TriggerTimeOffset = 0;
	Event->EndTriggerTimeOffset = 0;
	Montage->RefreshCacheData();
	Montage->MarkPackageDirty();
	Status = TEXT("Montage notify updated; unrelated notifies preserved. Save the montage.");
	return true;
}

void ATerFluidTrailAuthor::UpdatePose()
{
	if (!Path || !Path->PreviewMesh) { return; }
	float SequenceTime = 0;
	UAnimSequence* Sequence = SequenceAt(FMath::Clamp(PreviewTime, Path->StartTime, Path->EndTime), SequenceTime);
	if (!Sequence) { return; }
	if (Mesh->GetSkeletalMeshAsset() != Path->PreviewMesh) { Mesh->SetSkeletalMesh(Path->PreviewMesh); }
	if (!Mesh->GetSingleNodeInstance() || Mesh->GetSingleNodeInstance()->GetCurrentAsset() != Sequence) { Mesh->SetAnimation(Sequence); }
	if (auto* Instance = Mesh->GetSingleNodeInstance())
	{
		Instance->SetRootMotionMode(ERootMotionMode::NoRootMotionExtraction);
		Instance->SetPlaying(false);
	}
	FVector First;
	SampleSocket(Path->StartTime, First, &PreviewRoot);
	Mesh->SetRelativeTransform(PreviewRoot.Inverse());
	Mesh->SetPosition(SequenceTime, false);
	Mesh->TickAnimation(0, false);
	Mesh->RefreshBoneTransforms();
	// A sequence may force its preview root to stay locked. Reapply its sampled
	// root here so the pose and the baked world-space sweep use the same frame.
	FTransform SampledRoot;
	if (SampleSocket(FMath::Clamp(PreviewTime, Path->StartTime, Path->EndTime), First, &SampledRoot))
	{
		const FName RootBone = Path->PreviewMesh->GetRefSkeleton().GetBoneName(0);
		const FTransform DisplayedRoot = Mesh->GetSocketTransform(RootBone, RTS_Component);
		Mesh->SetRelativeTransform(DisplayedRoot.Inverse() * SampledRoot * PreviewRoot.Inverse());
	}
}

void ATerFluidTrailAuthor::DrawPreview() const
{
	if (!Path || !Path->IsValidPath()) { return; }
	const float Elapsed = PreviewTime - Path->StartTime;
	const auto& P = *Path->Profile;
	const float Recovery = bPreviewRecovery ? FMath::Clamp((PreviewTime - Path->EndTime - P.HoldTime) / FMath::Max(P.RecoveryTime, .1f), 0.f, 1.f) : 0.f;
	for (int32 I = 0; I + 1 < Path->Points.Num(); ++I)
	{
		const auto& A = Path->Points[I];
		const auto& B = Path->Points[I + 1];
		const float Progress = FMath::Clamp((Elapsed - A.Time) / (B.Time - A.Time), 0.f, 1.f);
		const float Strength = Path->GetSegmentStrength(I, Recovery);
		const FVector Start = GetActorTransform().TransformPosition(A.Position);
		const FVector End = GetActorTransform().TransformPosition(FMath::Lerp(A.Position, B.Position, Progress));
		const FVector Axis = End - Start;
		const FColor Color = Progress > 0 && Strength > .01f ? FColor::Cyan : FColor(65, 65, 65);
		DrawDebugLine(GetWorld(), Start, GetActorTransform().TransformPosition(B.Position), Color, false, 0, 0, 2);
		if (Progress <= 0 || Strength <= .01f) { continue; }
		const float Scale = GetActorScale3D().GetAbsMax();
		const float SegmentStartRadius = A.Radius * Scale;
		const float SegmentEndRadius = FMath::Lerp(A.Radius, B.Radius, Progress) * Scale;
		const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Axis.GetSafeNormal(SMALL_NUMBER, FVector::UpVector));
		DrawDebugSphere(GetWorld(), Start, SegmentStartRadius, 12, Color, false, 0);
		DrawDebugSphere(GetWorld(), End, SegmentEndRadius, 12, Color, false, 0);
		for (int32 Side = 0; Side < 8; ++Side)
		{
			const float Angle = Side * PI * .25f;
			const FVector Normal = Rotation.RotateVector(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0));
			DrawDebugLine(GetWorld(), Start + Normal * SegmentStartRadius, End + Normal * SegmentEndRadius, Color, false, 0);
		}
	}
}

void ATerFluidTrailAuthor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetWorld()->IsGameWorld()) { return; }
	// Single-node animation instances are transient; restore the pose after a map reload.
	if (Path && (!Mesh->GetSingleNodeInstance() || !Mesh->GetSingleNodeInstance()->GetCurrentAsset())) { UpdatePose(); }
	if (Path && bPlayPreview)
	{
		PreviewTime += DeltaSeconds;
		const float End = Path->EndTime + (bPreviewRecovery && Path->Profile ? Path->Profile->HoldTime + Path->Profile->RecoveryTime : 0.f);
		if (PreviewTime > End) { PreviewTime = Path->StartTime; }
		UpdatePose();
	}
	DrawPreview();
}

void ATerFluidTrailAuthor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	if (Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(ATerFluidTrailAuthor, Path)) { LoadPath(); }
	else { UpdatePose(); }
}
