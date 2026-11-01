#include "Camera/ScreenEffect/TerScreenEffectChannel_DashScreen.h"

#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/ScreenEffect/TerScreenEffectSpecialized.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "SceneView.h"

FVector2D UTerScreenEffectChannel_DashScreen::GetDirectionAxis(
	const FVector& Direction, const FRotator& CameraRotation)
{
	const FRotationMatrix Basis(FRotator(0.0f, CameraRotation.Yaw, 0.0f));
	const float Forward = FVector::DotProduct(Direction, Basis.GetUnitAxis(EAxis::X));
	const float Right = FVector::DotProduct(Direction, Basis.GetUnitAxis(EAxis::Y));
	if (FMath::Abs(Right) >= FMath::Abs(Forward))
	{
		return FVector2D(Right >= 0.0f ? 1.0 : -1.0, 0.0);
	}
	return FVector2D(0.0, Forward >= 0.0f ? -1.0 : 1.0);
}

FVector2D UTerScreenEffectChannel_DashScreen::GetEllipseCenter(const FVector2D& PlayerCenter,
	const FVector2D& Axis, float Offset, float AspectRatio)
{
	return PlayerCenter - Axis * FVector2D(Offset / AspectRatio, Offset);
}

bool UTerScreenEffectChannel_DashScreen::ProjectBounds(const FBox& Bounds, const FMatrix& ViewProjection,
	const FIntRect& Rect, FVector2D& Center, float& AspectRatio)
{
	if (!Bounds.IsValid || Rect.Width() <= 0 || Rect.Height() <= 0)
	{
		return false;
	}

	FBox2D ScreenBounds(ForceInit);
	for (int32 Corner = 0; Corner < 8; ++Corner)
	{
		const FVector Point((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
			(Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
			(Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
		FVector2D Screen;
		if (!FSceneView::ProjectWorldToScreen(Point, Rect, ViewProjection, Screen))
		{
			return false;
		}
		ScreenBounds += Screen;
	}
	Center = (ScreenBounds.GetCenter() - FVector2D(Rect.Min)) / FVector2D(Rect.Size());
	AspectRatio = float(Rect.Width()) / Rect.Height();
	return true;
}

bool UTerScreenEffectChannel_DashScreen::CanReplace(bool bContinuing, bool bCurrentPerfect, bool bIncomingPerfect)
{
	return !bContinuing || !bCurrentPerfect || bIncomingPerfect;
}

float UTerScreenEffectChannel_DashScreen::EvaluateStrength(const FTerDashScreenChannel& Channel,
	float SampleAge, float InitialVisible, float StartWeight, float CurrentWeight)
{
	if (Channel.Duration <= 0.0f || SampleAge >= Channel.Duration || Channel.Strength <= 0.0f
		|| CurrentWeight <= 0.0f)
	{
		return 0.0f;
	}

	const float Time = FMath::Clamp(SampleAge / Channel.Duration, 0.0f, 1.0f);
	float Carry = 0.0f;
	if (StartWeight > 0.0f)
	{
		// InitialVisible already contains the old weight. Only subsequent weight changes scale it.
		Carry = InitialVisible * (CurrentWeight / StartWeight);
	}
	const float Body = Channel.Evaluate(SampleAge, 0.0f) * CurrentWeight;
	return FMath::Min(FMath::Max(Channel.Strength * CurrentWeight, Carry), Carry * (1.0f - Time) + Body);
}

bool UTerScreenEffectChannel_DashScreen::Start(const FTerScreenEffectContext& Context,
	const FTerScreenEffectState& State)
{
	const UTerScreenEffectDashScreen* Definition = CastChecked<UTerScreenEffectDashScreen>(State.Definition);
	APawn* Pawn = Context.GetTargetPawn();
	const UTerCharacterMovementComponent* Movement = Pawn
		? Cast<UTerCharacterMovementComponent>(Pawn->GetMovementComponent()) : nullptr;
	if (!Movement || !Context.GetEffectWorld() || !IsValid(Definition->Material)
		|| !Definition->Material->IsPostProcessMaterial())
	{
		return false;
	}

	const bool bContinuing = MaterialIndex != INDEX_NONE && Target.Get() == Pawn
		&& Age < FMath::Max(Profile.Blur.Duration, Profile.Chromatic.Duration);
	if (!CanReplace(bContinuing, bPerfectActive, Definition->bPerfect))
	{
		return false;
	}

	const int32 PreviousMaterial = MaterialIndex;
	int32 NextMaterialIndex = Materials.IndexOfByPredicate([Definition](const FTerDashScreenMaterialCache& Entry)
	{
		return Entry.MID && Entry.MID->Parent == Definition->Material;
	});
	if (NextMaterialIndex == INDEX_NONE)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Definition->Material, this);
		if (!MID)
		{
			return false;
		}
		NextMaterialIndex = Materials.AddDefaulted();
		Materials[NextMaterialIndex].MID = MID;
	}
	MaterialIndex = NextMaterialIndex;
	InitialBlur = bContinuing ? VisibleBlur : 0.0f;
	InitialChromatic = bContinuing ? VisibleChromatic : 0.0f;
	InitialWeight = Definition->GetOutputWeight(Context, State);
	if (PreviousMaterial != MaterialIndex || PostProcess.WeightedBlendables.Array.IsEmpty())
	{
		PostProcess.WeightedBlendables.Array.Reset(1);
		PostProcess.WeightedBlendables.Array.Emplace(1.0f, Materials[MaterialIndex].MID);
	}

	Target = Pawn;
	DirectionAxis = GetDirectionAxis(Movement->GetDashWorldDirection(), Context.GetCameraRotation());
	if (DirectionAxis.X != 0.0)
	{
		Ellipse = Definition->HorizontalEllipse;
	}
	else
	{
		Ellipse = Definition->VerticalEllipse;
	}
	const double Radius = (DirectionAxis.X != 0.0 ? Ellipse.Size.X : Ellipse.Size.Y) * 0.5;
	Ellipse.PlayerOffset = FMath::Clamp(Ellipse.PlayerOffset, 0.0f, float(FMath::Max(0.0, Radius * 0.95)));
	Profile = Definition->Profile;
	Age = 0.0f;
	bPerfectActive = Definition->bPerfect;
	return true;
}

void UTerScreenEffectChannel_DashScreen::Update(const FTerScreenEffectContext& Context,
	const FTerScreenEffectState& State)
{
	const UTerScreenEffectDashScreen* Definition = CastChecked<UTerScreenEffectDashScreen>(State.Definition);
	Profile = Definition->Profile;
	Age = State.Sample * Definition->ResolveDuration(State.EffectiveRequestDuration);
	Weight = Definition->GetOutputWeight(Context, State);
}

int32 UTerScreenEffectChannel_DashScreen::GetSubmissionOrder() const
{
	return 110;
}

void UTerScreenEffectChannel_DashScreen::Submit(const FTerScreenEffectContext& Context)
{
	VisibleBlur = 0.0f;
	VisibleChromatic = 0.0f;
	if (!Target.IsValid() || MaterialIndex == INDEX_NONE)
	{
		return;
	}

	FBox Bounds;
	FMatrix ViewProjection;
	FIntRect Rect;
	FVector2D PlayerCenter;
	float AspectRatio;
	if (!Context.GetTargetBounds(Target.Get(), Bounds) || !Context.GetProjection(ViewProjection, Rect)
		|| !ProjectBounds(Bounds, ViewProjection, Rect, PlayerCenter, AspectRatio))
	{
		return;
	}

	const float Blur = EvaluateStrength(Profile.Blur, Age, InitialBlur, InitialWeight, Weight);
	const float Chromatic = EvaluateStrength(Profile.Chromatic, Age, InitialChromatic, InitialWeight, Weight);
	static const FName BlurName(TEXT("BlurPixels"));
	static const FName ChromaticName(TEXT("ChromaticPixels"));
	static const FName RadiiName(TEXT("EllipseRadii"));
	static const FName FeatherName(TEXT("Feather"));
	static const FName CenterName(TEXT("EllipseCenter"));
	static const FName AspectName(TEXT("ViewportAspect"));
	FTerDashScreenMaterialCache& Cache = Materials[MaterialIndex];
	if (Cache.Blur != Blur)
	{
		Cache.MID->SetScalarParameterValue(BlurName, Blur);
		Cache.Blur = Blur;
	}
	if (Cache.Chromatic != Chromatic)
	{
		Cache.MID->SetScalarParameterValue(ChromaticName, Chromatic);
		Cache.Chromatic = Chromatic;
	}
	if (Blur <= 0.0f && Chromatic <= 0.0f)
	{
		return;
	}

	const FVector2D Radii(FMath::Max(0.005, Ellipse.Size.X * 0.5), FMath::Max(0.005, Ellipse.Size.Y * 0.5));
	const float Feather = FMath::Max(0.01f, Ellipse.Feather);
	const FVector2D Center = GetEllipseCenter(PlayerCenter, DirectionAxis, Ellipse.PlayerOffset, AspectRatio);
	if (Cache.Radii != Radii)
	{
		Cache.MID->SetVectorParameterValue(RadiiName, FLinearColor(Radii.X, Radii.Y, 0.0f));
		Cache.Radii = Radii;
	}
	if (Cache.Feather != Feather)
	{
		Cache.MID->SetScalarParameterValue(FeatherName, Feather);
		Cache.Feather = Feather;
	}
	if (Cache.Center != Center)
	{
		Cache.MID->SetVectorParameterValue(CenterName, FLinearColor(Center.X, Center.Y, 0.0f));
		Cache.Center = Center;
	}
	if (Cache.AspectRatio != AspectRatio)
	{
		Cache.MID->SetScalarParameterValue(AspectName, AspectRatio);
		Cache.AspectRatio = AspectRatio;
	}
	Context.SubmitPostProcess(PostProcess, 1.0f);
	VisibleBlur = Blur;
	VisibleChromatic = Chromatic;
}

void UTerScreenEffectChannel_DashScreen::Stop()
{
	Target.Reset();
	MaterialIndex = INDEX_NONE;
	PostProcess.WeightedBlendables.Array.Reset();
	VisibleBlur = 0.0f;
	VisibleChromatic = 0.0f;
	bPerfectActive = false;
}
