#include "VFX/TerFluidInteractionReceiverComponent.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "VFX/TerFluidInteractionSubsystem.h"
#include "Engine/World.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraDataChannelPublic.h"
#include "NiagaraDataChannelAccessor.h"
#include "UObject/UnrealType.h"

namespace
{
	const FName OwnerTag(TEXT("TerFluidSourceOwner"));
	template<typename T> T ReadFluid(UObject* Object, FName Name, T Default)
	{
		const FProperty* Property = Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr;
		if constexpr (std::is_floating_point_v<T>)
		{
			const FNumericProperty* Numeric = CastField<FNumericProperty>(Property);
			return Numeric ? static_cast<T>(Numeric->GetFloatingPointPropertyValue(Property->ContainerPtrToValuePtr<void>(Object))) : Default;
		}
		else
		{
			return Property ? *Property->ContainerPtrToValuePtr<T>(Object) : Default;
		}
	}
	void SetFilter(UNiagaraComponent* Component, int32 Value)
	{
		if (FIntProperty* P = FindFProperty<FIntProperty>(Component->GetClass(), TEXT("SelectivelyKillBrushDensityKeepVelocity"))) { P->SetPropertyValue_InContainer(Component, Value); }
		Component->SetVariableInt(TEXT("Painter.SelectivelyKillBrushDensityKeepVelocity"), Value);
	}
	void SetTexture(UNiagaraComponent* Component, UTexture* Texture, UObject* RenderTarget)
	{
		Component->SetVariableTexture(TEXT("VelocityDensityInputTexture"), Texture);
		if (FObjectPropertyBase* P = FindFProperty<FObjectPropertyBase>(Component->GetClass(), TEXT("VelocityDensityInputRenderTarget"))) { P->SetObjectPropertyValue_InContainer(Component, RenderTarget); }
	}
	float RadiusAt(const FTerFluidInteractionInstance& I)
	{
		const auto& P = *I.Profile;
		const float Expansion = P.GetExpansion(I.Age / FMath::Max(P.ExpansionTime, .05f));
		const float Recovery = P.GetRecovery((I.Age - FMath::Max(P.ExpansionTime, .05f) - FMath::Max(P.HoldTime, 0.f)) / FMath::Max(P.RecoveryTime, .1f));
		return FMath::Max(P.Radius, 10.f) * Expansion * (1.f - Recovery);
	}
}

UTerFluidInteractionReceiverComponent::UTerFluidInteractionReceiverComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UTerFluidInteractionReceiverComponent::BeginPlay()
{
	Super::BeginPlay();
	GetWorld()->GetSubsystem<UTerFluidInteractionSubsystem>()->RegisterReceiver(this);
}

float UTerFluidInteractionReceiverComponent::GetInteractionRadius() const
{
	return Active.IsEmpty() ? 0.f : RadiusAt(Active[0]);
}

bool UTerFluidInteractionReceiverComponent::ResolveSimulation()
{
	AActor* Target = NinjaLiveActor ? NinjaLiveActor.Get() : GetOwner();
	if (!IsValid(Target) || !InputChannel || !DensityInputMaterial) { return false; }
	if (IsValid(NinjaComponent) && NinjaComponent->GetOwner() != Target)
	{
		StopInteractions();
		NinjaComponent = nullptr;
		MaskMID = nullptr;
		MaskTargets.Reset();
	}
	TArray<UNiagaraComponent*> Components;
	Target->GetComponents(Components);
	for (auto* C : Components)
	{
		if (C->GetClass()->FindPropertyByName(TEXT("VelocityDensityInputTexture"))) { NinjaComponent = C; break; }
	}
	if (!NinjaComponent) { return false; }
	// The current bitmap source mapping is stationary, horizontal and unscaled.
	if (!NinjaComponent->GetComponentQuat().Equals(FQuat::Identity, .001f) || !NinjaComponent->GetComponentScale().Equals(FVector::OneVector, .001f))
	{
		UE_LOG(LogTemp, Warning, TEXT("TerFluid: receiver requires an unrotated, unscaled XY NinjaLive."));
		NinjaComponent = nullptr;
		return false;
	}
	SimCenter = NinjaComponent->GetComponentLocation();
	SimSize = ReadFluid<FVector>(NinjaComponent, TEXT("ExtentsXYZ"), FVector(32, 32, 4)) * 100;
	if (SimSize.X <= 0 || SimSize.Y <= 0) { NinjaComponent = nullptr; return false; }
	return true;
}

bool UTerFluidInteractionReceiverComponent::InitializeFluid()
{
	if (!ResolveSimulation()) { return false; }
	if (!MaskMID)
	{
		for (int32 I = 0; I < 2; ++I) { MaskTargets.Add(UKismetRenderingLibrary::CreateRenderTarget2D(this, FMath::Clamp(MaskResolution, 64, 1024), FMath::Clamp(MaskResolution, 64, 1024), RTF_RGBA16f)); }
		MaskMID = UMaterialInstanceDynamic::Create(DensityInputMaterial, this);
	}
	MaskMID->SetVectorParameterValue(TEXT("SimCenterSize"), FLinearColor(SimCenter.X, SimCenter.Y, SimSize.X, SimSize.Y));
	return true;
}

bool UTerFluidInteractionReceiverComponent::TriggerInteraction(UTerFluidInteractionProfile* Profile, FTransform Transform)
{
	return TriggerRegisteredInteraction(Profile, Transform, FGuid::NewGuid());
}

bool UTerFluidInteractionReceiverComponent::CanAffect(UTerFluidInteractionProfile* Profile, const FTransform& Transform)
{
	if (!IsValid(Profile) || !ResolveSimulation()) { return false; }
	const FTransform Adjusted = Profile->LocalOffset * Transform;
	const FVector Delta = Adjusted.GetLocation() - SimCenter;
	const float Radius = FMath::Max(Profile->Radius, 10.f) * Adjusted.GetScale3D().GetAbsMax();
	return FMath::Abs(Delta.X) <= SimSize.X * .5 + Radius && FMath::Abs(Delta.Y) <= SimSize.Y * .5 + Radius && FMath::Abs(Delta.Z) <= SimSize.Z * .5;
}

bool UTerFluidInteractionReceiverComponent::TriggerRegisteredInteraction(UTerFluidInteractionProfile* Profile, FTransform Transform, const FGuid& InteractionId)
{
	if (!CanAffect(Profile, Transform) || Active.Num() >= 8 || !InitializeFluid()) { return false; }
	if (Profile->Shape == ETerFluidShape::MeshFootprint && !Profile->HasValidFootprint()) { return false; }
	Transform = Profile->LocalOffset * Transform;
	if (!bBound)
	{
		if (NinjaComponent->ComponentTags.Contains(OwnerTag)) { UE_LOG(LogTemp, Warning, TEXT("TerFluid: another receiver already owns this simulation.")); return false; }
		OriginalTexture = ReadFluid<UTexture*>(NinjaComponent, TEXT("VelocityDensityInputTexture"), nullptr);
		OriginalRenderTarget = ReadFluid<UTexture*>(NinjaComponent, TEXT("VelocityDensityInputRenderTarget"), nullptr);
		if (OriginalRenderTarget) { OriginalTexture = OriginalRenderTarget; }
		if (!OriginalTexture) { return false; }
		OriginalDensityFilter = ReadFluid<int32>(NinjaComponent, TEXT("SelectivelyKillBrushDensityKeepVelocity"), 2);
		if (OriginalDensityFilter != 0 && OriginalDensityFilter != 2 && OriginalDensityFilter != 5)
		{
			UE_LOG(LogTemp, Warning, TEXT("TerFluid: density filter %d cannot be combined with velocity-only DataChannel without changing other inputs."), OriginalDensityFilter);
			OriginalTexture = nullptr;
			OriginalRenderTarget = nullptr;
			return false;
		}
		NinjaComponent->ComponentTags.Add(OwnerTag);
		// DataChannel contributes velocity only: it must not delete or manufacture smoke.
		SetFilter(NinjaComponent, OriginalDensityFilter == 5 ? 5 : 2);
		bBound = true;
	}
	FTerFluidInteractionInstance& Instance = Active.AddDefaulted_GetRef();
	Instance.Profile = Profile;
	Instance.Transform = Transform;
	Instance.InteractionId = InteractionId;
	SetComponentTickEnabled(true);
	return true;
}

void UTerFluidInteractionReceiverComponent::RenderSourceMask()
{
	UTexture* Source = OriginalTexture;
	int32 Index = 0;
	for (const auto& I : Active)
	{
		const auto& P = *I.Profile;
		const FVector Center = I.Transform.GetLocation();
		const FVector Scale = I.Transform.GetScale3D();
		const float Radius = RadiusAt(I);
		const float Recovery = FMath::Clamp((I.Age - FMath::Max(P.ExpansionTime, .05f) - FMath::Max(P.HoldTime, 0.f)) / FMath::Max(P.RecoveryTime, .1f), 0.f, 1.f);
		// A fixed feather width would cover the entire hole as its radius gets smaller.
		const float EdgeWidth = P.EdgeWidth * (Recovery > 0 ? Radius / FMath::Max(P.Radius, 10.f) : 1.f);
		const float Radians = FMath::DegreesToRadians(I.Transform.Rotator().Yaw);
		MaskMID->SetTextureParameterValue(TEXT("DensitySource"), Source);
		MaskMID->SetVectorParameterValue(TEXT("SlamCenterRadius"), FLinearColor(Center.X, Center.Y, Radius, EdgeWidth));
		MaskMID->SetVectorParameterValue(TEXT("ShapeTransform"), FLinearColor(FMath::Cos(Radians), FMath::Sin(Radians), FMath::Max(FMath::Abs(Scale.X), .001), FMath::Max(FMath::Abs(Scale.Y), .001)));
		MaskMID->SetScalarParameterValue(TEXT("ShapeMode"), static_cast<uint8>(P.Shape));
		if (P.MeshFootprint) { MaskMID->SetTextureParameterValue(TEXT("ShapeMask"), P.MeshFootprint); }
		// Only the final recovery tail fades the source blocker itself.
		MaskMID->SetScalarParameterValue(TEXT("Suppression"), FMath::Clamp(P.SourceSuppression, 0.f, 1.f) * (1.f - FMath::SmoothStep(.85f, 1.f, Recovery)));
		UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, MaskTargets[Index], MaskMID);
		Source = MaskTargets[Index];
		Index = 1 - Index;
	}
	SetTexture(NinjaComponent, Source, Source);
	CurrentMaskTarget = Cast<UTextureRenderTarget2D>(Source);
}

void UTerFluidInteractionReceiverComponent::WriteVelocity(const FTerFluidInteractionInstance& I, float DeltaTime)
{
	const auto& P = *I.Profile;
	const bool bPush = I.Age <= FMath::Max(P.ExpansionTime, .05f);
	const float RecoveryStart = FMath::Max(P.ExpansionTime, .05f) + FMath::Max(P.HoldTime, 0.f);
	if (!bPush && I.Age < RecoveryStart) { return; }
	const float Radius = RadiusAt(I);
	if (Radius < 10) { return; }
	const float Recovery = FMath::Clamp((I.Age - RecoveryStart) / FMath::Max(P.RecoveryTime, .1f), 0.f, 1.f);
	// Smaller holes need proportionally less inflow; a fixed world speed closes them abruptly.
	const float RemainingRadius = FMath::Clamp(Radius / FMath::Max(P.Radius, 10.f), 0.f, 1.f);
	const float Speed = bPush ? FMath::Max(P.PushSpeed, 0.f) : FMath::Max(P.RecoverySpeed, 0.f) * FMath::Sin(PI * Recovery) * RemainingRadius;
	if (Speed < 1) { return; }
	TArray<FVector> Positions, Velocities;
	constexpr int32 Grid = 10;
	const FTransform FlatTransform(FRotator(0, I.Transform.Rotator().Yaw, 0), I.Transform.GetLocation(), FVector(I.Transform.GetScale3D().X, I.Transform.GetScale3D().Y, 1));
	for (int32 Y = 0; Y < Grid; ++Y) for (int32 X = 0; X < Grid; ++X)
	{
		const FVector2D Q((X + .5) / Grid * 2 - 1, (Y + .5) / Grid * 2 - 1);
		const float Distance = Q.Size();
		if (P.SampleShape(Q) < .5f || (P.Shape != ETerFluidShape::MeshFootprint && (Distance < .45 || Distance > 1))) { continue; }
		const FVector Local(Q.X * Radius, Q.Y * Radius, 0);
		const FVector World = FlatTransform.TransformPosition(Local);
		FVector Direction = bPush && P.Flow == ETerFluidFlow::Forward ? FlatTransform.GetUnitAxis(EAxis::X) : (World - FlatTransform.GetLocation()).GetSafeNormal();
		if (!bPush) { Direction *= -1; }
		Positions.Add(World);
		Velocities.Add(Direction * Speed);
	}
	if (Positions.IsEmpty()) { return; }
	if (!GetWorld()->GetSubsystem<UTerFluidInteractionSubsystem>()->ClaimVelocityWrite(I.InteractionId, InputChannel)) { return; }
	FNiagaraDataChannelSearchParameters Search;
	Search.Location = I.Transform.GetLocation();
	Search.bOverrideLocation = true;
	auto* Writer = UNiagaraDataChannelLibrary::WriteToNiagaraDataChannel(this, InputChannel, Search, Positions.Num(), true, true, true, TEXT("TerFluidVelocity"));
	if (!Writer) { return; }
	bool bColor = false;
	for (const auto& Variable : InputChannel->Get()->GetVariables()) { if (Variable.GetName() == TEXT("VelocityAndSize")) { bColor = Variable.GetType() == FNiagaraTypeDefinition::GetColorDef(); break; } }
	const float BrushScale = ReadFluid<float>(NinjaComponent, TEXT("ParticleBrushSize"), 1.f);
	const float BrushSize = Radius * 2.f / Grid * FlatTransform.GetScale3D().GetAbsMax() / FMath::Max(BrushScale, .01f);
	for (int32 N = 0; N < Positions.Num(); ++N)
	{
		Writer->WritePosition(TEXT("Position"), N, Positions[N]);
		Writer->WritePosition(TEXT("PositionPrevious"), N, Positions[N] - Velocities[N] * DeltaTime);
		const auto& V = Velocities[N];
		if (bColor) { Writer->WriteLinearColor(TEXT("VelocityAndSize"), N, FLinearColor(V.X, V.Y, 0, BrushSize)); }
		else { Writer->WriteVector4(TEXT("VelocityAndSize"), N, FVector4(V.X, V.Y, 0, BrushSize)); }
	}
}

void UTerFluidInteractionReceiverComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!IsValid(NinjaComponent)) { StopInteractions(); return; }
	for (auto& I : Active) { I.Age += DeltaTime; }
	Active.RemoveAll([](const auto& I) { return I.Age >= I.Profile->GetDuration(); });
	if (Active.IsEmpty()) { StopInteractions(); return; }
	RenderSourceMask();
	for (const auto& I : Active) { WriteVelocity(I, DeltaTime); }
}

void UTerFluidInteractionReceiverComponent::RestoreInput()
{
	if (bBound && IsValid(NinjaComponent))
	{
		SetTexture(NinjaComponent, OriginalTexture, OriginalRenderTarget);
		SetFilter(NinjaComponent, OriginalDensityFilter);
		NinjaComponent->ComponentTags.Remove(OwnerTag);
	}
	bBound = false;
	OriginalTexture = nullptr;
	OriginalRenderTarget = nullptr;
}

void UTerFluidInteractionReceiverComponent::StopInteractions()
{
	Active.Reset();
	RestoreInput();
	SetComponentTickEnabled(false);
}

void UTerFluidInteractionReceiverComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Registry = GetWorld()->GetSubsystem<UTerFluidInteractionSubsystem>()) { Registry->UnregisterReceiver(this); }
	StopInteractions();
	Super::EndPlay(Reason);
}
