#include "TerMuleDiveCollider.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Physics/TerPhysics.h"

UTerMuleDiveCollider::UTerMuleDiveCollider(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bWantsInitializeComponent = true;
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
	SetHiddenInGame(true);
	SetVisibility(false);
	SetCastShadow(false);
	SetCanEverAffectNavigation(false);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCollisionObjectType(ECC_Vehicle);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(TerObjectType::Player, ECR_Block);
	SetGenerateOverlapEvents(false);
	CanCharacterStepUpOn = ECB_No;
	SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.0f));
	for (int32 I = 0; I < Sides; ++I)
	{
		const double Angle = I * (2.0 * UE_DOUBLE_PI / Sides);
		Normal[I] = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
	}
}

void UTerMuleDiveCollider::InitializeComponent()
{
	Super::InitializeComponent();
	// Cook the wall topology once. Vertical faces keep movement contacts horizontal.
	Vertices.SetNumUninitialized(2 * Sides);
	TArray<int32> Indices;
	for (int32 I = 0; I < Sides; ++I)
	{
		const int32 J = (I + 1) % Sides;
		Vertices[I] = Normal[I] * 100.0 - FVector::UpVector * 100.0;
		Vertices[I + Sides] = Vertices[I] + FVector::UpVector * 200.0;
		Indices.Append({I, J, J + Sides, I, J + Sides, I + Sides});
	}
	CreateMeshSection(0, Vertices, Indices, {}, {}, {}, {}, true);
}

void UTerMuleDiveCollider::BeginDive(ACharacter& Mule, bool bReplaceBodyCollision)
{
	if (bDiveActive) return;
	bDiveActive = true;
	bRestoreBodyResponses = bReplaceBodyCollision;
	if (bReplaceBodyCollision)
	{
		SavedCapsuleResponse = Mule.GetCapsuleComponent()->GetCollisionResponseToChannel(TerObjectType::Player);
		SavedMeshResponse = Mule.GetMesh()->GetCollisionResponseToChannel(TerObjectType::Player);
		Mule.GetCapsuleComponent()->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Ignore);
		Mule.GetMesh()->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Ignore);
	}
	bFirstPose = true;
}

void UTerMuleDiveCollider::EndDive(ACharacter& Mule)
{
	if (!bDiveActive) return;
	bDiveActive = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (bRestoreBodyResponses)
	{
		Mule.GetCapsuleComponent()->SetCollisionResponseToChannel(TerObjectType::Player, SavedCapsuleResponse);
		Mule.GetMesh()->SetCollisionResponseToChannel(TerObjectType::Player, SavedMeshResponse);
	}
}

void UTerMuleDiveCollider::FitPose(TConstArrayView<FSphere> Armor, double FloorZ, double CoreRadius, double Expansion)
{
	Previous = Current;
	const FVector Origin = GetComponentLocation();
	Current.Bottom = FloorZ;
	Current.Top = FloorZ;
	for (const FSphere& S : Armor)
		Current.Top = FMath::Max(Current.Top, S.Center.Z + S.W);

	for (int32 I = 0; I < Sides; ++I)
	{
		double Limit = -DBL_MAX;
		for (const FSphere& S : Armor)
			Limit = FMath::Max(Limit, FVector::DotProduct(Normal[I], S.Center) + S.W);
		const double Core = FVector::DotProduct(Normal[I], Origin) + CoreRadius;
		Current.Limit[I] = FMath::Lerp(FMath::Min(Core, Limit), Limit, Expansion);
	}

	bool bUpdate = bFirstPose;
	for (int32 I = 0; I < Sides; ++I)
	{
		const int32 J = (I + 1) % Sides;
		const FVector A = Normal[I], B = Normal[J];
		const double U = Current.Limit[I] - FVector::DotProduct(A, Origin);
		const double V = Current.Limit[J] - FVector::DotProduct(B, Origin);
		const double Det = A.X * B.Y - A.Y * B.X;
		const FVector Bottom((U * B.Y - V * A.Y) / Det, (V * A.X - U * B.X) / Det, FloorZ - Origin.Z);
		const FVector Top(Bottom.X, Bottom.Y, Current.Top - Origin.Z);
		if (bFirstPose || !Bottom.Equals(Vertices[I], 0.1) || !Top.Equals(Vertices[I + Sides], 0.1))
		{
			bUpdate = true;
			Vertices[I] = Bottom;
			Vertices[I + Sides] = Top;
		}
	}
	if (bUpdate) UpdateMeshSection(0, Vertices, {}, {}, {}, {});
	if (bFirstPose)
	{
		Previous = Current;
		if (bDiveActive) SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	bFirstPose = false;
}

bool UTerMuleDiveCollider::ClipContact(const FVector& Center, double Radius, double HalfHeight,
	double& Enter, double& Leave, FVector& Push, const FVector& ExitDirection) const
{
	// Clip the frame against the moving faces. Include the small gap left by CharacterMovement sweeps.
	constexpr double Skin = 2.0;
	Enter = 0.0;
	Leave = 1.0;
	Push = FVector::ZeroVector;
	auto Clip = [&](double Before, double After)
	{
		if (Before < 0.0 && After < 0.0) return false;
		if (Before < 0.0) Enter = FMath::Max(Enter, Before / (Before - After));
		if (After < 0.0) Leave = FMath::Min(Leave, Before / (Before - After));
		return Enter <= Leave;
	};
	if (!Clip(Previous.Top - Center.Z + HalfHeight, Current.Top - Center.Z + HalfHeight)
		|| !Clip(Center.Z + HalfHeight - Previous.Bottom, Center.Z + HalfHeight - Current.Bottom)) return false;
	double Depth = DBL_MAX;
	double ForwardExit = DBL_MAX;
	const bool bDirected = !ExitDirection.IsZero();
	int32 Face = 0;
	for (int32 I = 0; I < Sides; ++I)
	{
		const double Edge = FVector::DotProduct(Normal[I], Center) - Radius;
		const double Gap = Current.Limit[I] - Edge;
		if (!Clip(Previous.Limit[I] - Edge + Skin, Gap + Skin)) return false;
		if (bDirected)
		{
			const double Approach = FVector::DotProduct(Normal[I], ExitDirection);
			if (Approach > UE_KINDA_SMALL_NUMBER)
				ForwardExit = FMath::Min(ForwardExit, (Gap + 1.0) / Approach);
		}
		if (Gap < Depth)
		{
			Depth = Gap;
			Face = I;
		}
	}
	if (Leave >= 1.0 && Depth > 0.0)
		Push = bDirected ? ExitDirection * ForwardExit : Normal[Face] * (Depth + 1.0);
	return true;
}
