// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerDecalComponent.h"

#include "Map/TerDecalSettings.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneProxies/DeferredDecalProxy.h"
#include "TerLogChannels.h"

#if WITH_EDITORONLY_DATA
#include "Components/BillboardComponent.h"
#include "Engine/Texture2D.h"
#endif

#if WITH_EDITOR
#include "Framework/Notifications/NotificationManager.h"
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"
#include "Widgets/Notifications/SNotificationList.h"
#endif

const FName UTerDecalComponent::OffsetUName(TEXT("Offset U"));
const FName UTerDecalComponent::OffsetVName(TEXT("Offset V"));
const FName UTerDecalComponent::RotationName(TEXT("Rotation"));
const FName UTerDecalComponent::ClipLeftName(TEXT("Clip Left"));
const FName UTerDecalComponent::ClipRightName(TEXT("Clip Right"));
const FName UTerDecalComponent::ClipTopName(TEXT("Clip Top"));
const FName UTerDecalComponent::ClipBottomName(TEXT("Clip Bottom"));
const FName UTerDecalComponent::OwnerBoxCountName(TEXT("Owner Box Count"));

FName UTerDecalComponent::GetOwnerBoxParameterName(int32 Index, int32 Axis)
{
	static const TArray<FName> Names = []
	{
		TArray<FName> Result;
		for (int32 Box = 0; Box < MaxOwnerBoxes; ++Box)
		{
			for (const TCHAR* Letter : { TEXT("X"), TEXT("Y"), TEXT("Z") })
			{
				Result.Add(FName(*FString::Printf(TEXT("Owner Box %d %s"), Box, Letter)));
			}
		}
		return Result;
	}();
	return Names[Index * 3 + Axis];
}

namespace TerDecalOwner
{
	/**
	 * World transform of a component built from the relative transforms up the attachment chain. The cached component
	 * transform is not used: siblings may register after the decal, and when the actor moves the decal is updated
	 * before the meshes after it. Sockets and absolute transforms fall back to the cached transform.
	 */
	FTransform GetWorldTransform(const USceneComponent* Component)
	{
		if (!Component)
		{
			return FTransform::Identity;
		}
		const USceneComponent* Parent = Component->GetAttachParent();
		if (!Parent)
		{
			return Component->GetRelativeTransform();
		}
		if (Component->GetAttachSocketName() != NAME_None || Component->IsUsingAbsoluteLocation()
			|| Component->IsUsingAbsoluteRotation() || Component->IsUsingAbsoluteScale())
		{
			return Component->GetComponentTransform();
		}
		return Component->GetRelativeTransform() * GetWorldTransform(Parent);
	}

	/** Oriented box of LocalBox placed by Transform, grown by Padding on every side. */
	FTerDecalOwnerBox MakeBox(const FBox& LocalBox, const FTransform& Transform, float Padding)
	{
		FTerDecalOwnerBox Box;
		Box.Center = Transform.TransformPosition(LocalBox.GetCenter());
		const FVector Scale = Transform.GetScale3D().GetAbs();
		const FVector LocalExtent = LocalBox.GetExtent();
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Box.Axes[Axis] = Transform.TransformVectorNoScale(Axis == 0 ? FVector::XAxisVector : Axis == 1 ? FVector::YAxisVector : FVector::ZAxisVector);
			Box.Extent[Axis] = LocalExtent[Axis] * Scale[Axis] + Padding;
		}
		return Box;
	}

	/** Axis-aligned bounds of Box in Frame (a transform without scale). */
	FBox BoundsInFrame(const FTerDecalOwnerBox& Box, const FTransform& Frame)
	{
		const FVector Center = Frame.InverseTransformPositionNoScale(Box.Center);
		FVector Half = FVector::ZeroVector;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Half += Frame.InverseTransformVectorNoScale(Box.Axes[Axis]).GetAbs() * Box.Extent[Axis];
		}
		return FBox(Center - Half, Center + Half);
	}
}

UTerDecalComponent::UTerDecalComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Only Owner Components keeps world-space owner boxes, which follow the decal when it moves.
	bWantsOnUpdateTransform = true;
#if WITH_EDITORONLY_DATA
	// A decal draws no clickable geometry, so it gets an editor icon (USceneComponent creates it on register).
	bVisualizeComponent = true;
#endif
}

#if WITH_EDITORONLY_DATA
void UTerDecalComponent::UpdateEditorIcon()
{
	if (!SpriteComponent)
	{
		return;
	}
	static const FSoftObjectPath IconPath(TEXT("/Engine/EditorResources/S_DecalActorIcon.S_DecalActorIcon"));
	if (UTexture2D* Icon = Cast<UTexture2D>(IconPath.TryLoad()); Icon && SpriteComponent->Sprite != Icon)
	{
		SpriteComponent->SetSprite(Icon);
	}
	SpriteComponent->SpriteInfo.Category = TEXT("Decals");
	SpriteComponent->SpriteInfo.DisplayName = NSLOCTEXT("SpriteCategory", "Decals", "Decals");
	// The box centre usually sits on the surface; the decal projects along +X, so -X is the open side of the surface.
	SpriteComponent->SetRelativeLocation(FVector(-0.5 * FMath::Abs(DecalSize.X), 0.0, 0.0));
}
#endif

void UTerDecalComponent::SetTextureOffset(FVector2D NewOffset)
{
	NewOffset.X = FMath::Clamp(NewOffset.X, -1.0, 1.0);
	NewOffset.Y = FMath::Clamp(NewOffset.Y, -1.0, 1.0);
	if (NewOffset != TextureOffset)
	{
		TextureOffset = NewOffset;
		RefreshRenderMaterial();
	}
}

void UTerDecalComponent::SetTextureRotation(float NewRotation)
{
	NewRotation = FMath::Clamp(NewRotation, -180.0f, 180.0f);
	if (!FMath::IsNearlyEqual(NewRotation, TextureRotation))
	{
		TextureRotation = NewRotation;
		RefreshRenderMaterial();
	}
}

void UTerDecalComponent::SetClippingOffset(const FTerDecalClipping& NewClipping)
{
	ClippingOffset.Left = FMath::Clamp(NewClipping.Left, 0.0f, 1.0f);
	ClippingOffset.Right = FMath::Clamp(NewClipping.Right, 0.0f, 1.0f);
	ClippingOffset.Top = FMath::Clamp(NewClipping.Top, 0.0f, 1.0f);
	ClippingOffset.Bottom = FMath::Clamp(NewClipping.Bottom, 0.0f, 1.0f);
	RefreshRenderMaterial();
}

void UTerDecalComponent::SetUseGraffiti(bool bNewUseGraffiti)
{
	// Only decides which family Decal Material may come from; the rendered material does not change.
	bUseGraffiti = bNewUseGraffiti;
}

UMaterialInterface* UTerDecalComponent::GetSourceMaterial() const
{
	return DecalMaterial.Get();
}

bool UTerDecalComponent::IsMaterialInSelectedFamily() const
{
	return GetDefault<UTerDecalSettings>()->IsInFamily(DecalMaterial.Get(), bUseGraffiti);
}

UMaterialInterface* UTerDecalComponent::GetRenderMaterial() const
{
	UMaterialInterface* Source = GetSourceMaterial();
	if (Source && RenderMID && RenderMID->Parent == Source)
	{
		return RenderMID;
	}
	return Source;
}

bool UTerDecalComponent::NeedsRenderMID() const
{
	return bKeepRenderMID || bOwnerFilterActive || !TextureOffset.IsNearlyZero() || !FMath::IsNearlyZero(TextureRotation) || !ClippingOffset.IsZero();
}

void UTerDecalComponent::SetOnlyOwnerComponents(bool bNewOnlyOwnerComponents)
{
	if (bNewOnlyOwnerComponents != bOnlyOwnerComponents)
	{
		bOnlyOwnerComponents = bNewOnlyOwnerComponents;
		RefreshRenderMaterial();
	}
}

void UTerDecalComponent::UpdateOwnerBoxes()
{
	OwnerBoxes.Reset();
	bOwnerFilterActive = false;
	AActor* Owner = GetOwner();
	if (!bOnlyOwnerComponents || !Owner || HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}

	// Decal frame without scale; the decal box is +-DecalExtent in it.
	const FTransform DecalTransform = TerDecalOwner::GetWorldTransform(this);
	const FTransform DecalFrame(DecalTransform.GetRotation(), DecalTransform.GetLocation());
	const FVector DecalExtent = DecalSize * DecalTransform.GetScale3D().GetAbs();
	const FBox DecalLocalBox(-DecalExtent, DecalExtent);

	struct FCandidate
	{
		FTerDecalOwnerBox Box;
		/** The box's bounds in the decal frame, cut to the decal box (only that part can be drawn on). */
		FBox Clipped;
	};
	TArray<FCandidate> Candidates;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(Owner);
	for (const UStaticMeshComponent* Mesh : Meshes)
	{
		if (!Mesh || !Mesh->GetStaticMesh() || !Mesh->bReceivesDecals)
		{
			continue;
		}
		bOwnerFilterActive = true;
		const FBox LocalBox = Mesh->GetStaticMesh()->GetBoundingBox();
		const FTransform MeshTransform = TerDecalOwner::GetWorldTransform(Mesh);
		auto AddCandidate = [&](const FTransform& Transform)
		{
			const FTerDecalOwnerBox Box = TerDecalOwner::MakeBox(LocalBox, Transform, OwnerBoxPadding);
			const FBox InDecal = TerDecalOwner::BoundsInFrame(Box, DecalFrame);
			if (InDecal.Intersect(DecalLocalBox))
			{
				Candidates.Add({ Box, InDecal.Overlap(DecalLocalBox) });
			}
		};
		if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Mesh))
		{
			for (int32 Index = 0; Index < Instanced->GetInstanceCount(); ++Index)
			{
				FTransform InstanceTransform;
				if (Instanced->GetInstanceTransform(Index, InstanceTransform, false))
				{
					AddCandidate(InstanceTransform * MeshTransform);
				}
			}
		}
		else
		{
			AddCandidate(MeshTransform);
		}
	}

	if (Candidates.Num() <= MaxOwnerBoxes)
	{
		for (const FCandidate& Candidate : Candidates)
		{
			OwnerBoxes.Add(Candidate.Box);
		}
		return;
	}

	// Too many meshes (a house is many planks): merge the cut boxes, always the pair that adds the least volume,
	// until MaxOwnerBoxes are left. A merged box covers all its meshes, so no owner surface is lost; it may also
	// cover a little of another actor's surface between them.
	TArray<FBox> Merged;
	for (const FCandidate& Candidate : Candidates)
	{
		Merged.Add(Candidate.Clipped);
	}
	while (Merged.Num() > MaxOwnerBoxes)
	{
		int32 BestA = 0, BestB = 1;
		double BestGrowth = TNumericLimits<double>::Max();
		for (int32 A = 0; A < Merged.Num(); ++A)
		{
			for (int32 B = A + 1; B < Merged.Num(); ++B)
			{
				const double Growth = (Merged[A] + Merged[B]).GetVolume() - Merged[A].GetVolume() - Merged[B].GetVolume();
				if (Growth < BestGrowth)
				{
					BestGrowth = Growth;
					BestA = A;
					BestB = B;
				}
			}
		}
		Merged[BestA] += Merged[BestB];
		Merged.RemoveAtSwap(BestB);
	}
	for (const FBox& Box : Merged)
	{
		FTerDecalOwnerBox OwnerBox;
		OwnerBox.Center = DecalFrame.TransformPosition(Box.GetCenter());
		OwnerBox.Axes[0] = DecalFrame.GetUnitAxis(EAxis::X);
		OwnerBox.Axes[1] = DecalFrame.GetUnitAxis(EAxis::Y);
		OwnerBox.Axes[2] = DecalFrame.GetUnitAxis(EAxis::Z);
		OwnerBox.Extent = Box.GetExtent();
		OwnerBoxes.Add(OwnerBox);
	}
}

void UTerDecalComponent::WriteOwnerBoxes() const
{
	if (!RenderMID)
	{
		return;
	}
	// The material keeps a pixel when |Row . (P, 1)| <= 1 on all three rows of any box. Unused boxes get a row
	// that is never inside (w = 2). With the filter active but no overlapping mesh, nothing is drawn.
	RenderMID->SetScalarParameterValue(OwnerBoxCountName, bOwnerFilterActive ? FMath::Max(OwnerBoxes.Num(), 1) : 0);
	for (int32 Index = 0; Index < MaxOwnerBoxes; ++Index)
	{
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			FLinearColor Row(0.0f, 0.0f, 0.0f, 2.0f);
			if (OwnerBoxes.IsValidIndex(Index))
			{
				const FTerDecalOwnerBox& Box = OwnerBoxes[Index];
				const FVector Scaled = Box.Axes[Axis] / Box.Extent[Axis];
				Row = FLinearColor(Scaled.X, Scaled.Y, Scaled.Z, -(Scaled | Box.Center));
			}
			RenderMID->SetVectorParameterValue(GetOwnerBoxParameterName(Index, Axis), Row);
		}
	}
}

void UTerDecalComponent::OnUpdateTransform(EUpdateTransformFlags UpdateTransformFlags, ETeleportType Teleport)
{
	Super::OnUpdateTransform(UpdateTransformFlags, Teleport);
	// Moving the decal (or the actor it sits in) moves the world-space owner boxes with it.
	if (!bOnlyOwnerComponents || HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}
	const bool bWasNeeded = NeedsRenderMID();
	UpdateOwnerBoxes();
	if (bWasNeeded != NeedsRenderMID() || (NeedsRenderMID() && !RenderMID))
	{
		RefreshRenderMaterial();
	}
	else
	{
		WriteOwnerBoxes();
	}
}

void UTerDecalComponent::RefreshRenderMaterial()
{
	// Templates (class defaults, Blueprint archetypes) never render, so they never need an instance.
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}
	UpdateRenderMID();
	MarkRenderStateDirty();
}

void UTerDecalComponent::CreateRenderState_Concurrent(FRegisterComponentContext* Context)
{
	// UDecalComponent::SetDecalMaterial is not virtual: it swaps DecalMaterial and only marks the render state dirty,
	// leaving RenderMID on the old material, so the decal would draw without its offset and clipping. Rebuild the
	// instance here, just before the proxy is made. UObjects are created on the game thread only; elsewhere the
	// decal draws its source material until the next recreate.
	UMaterialInterface* Source = GetSourceMaterial();
	if (Source && NeedsRenderMID() && (!RenderMID || RenderMID->Parent != Source) && IsInGameThread()
		&& !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		UpdateRenderMID();
	}
	Super::CreateRenderState_Concurrent(Context);
}

void UTerDecalComponent::UpdateRenderMID()
{
	UpdateOwnerBoxes();
	UMaterialInterface* Source = GetSourceMaterial();
	const bool bHasOffset = !TextureOffset.IsNearlyZero() || !FMath::IsNearlyZero(TextureRotation) || !ClippingOffset.IsZero();
	if (!Source || !NeedsRenderMID())
	{
		// No offset, rotation or clipping: draw the source material itself, no instance needed.
		RenderMID = nullptr;
	}
	else
	{
		if (!RenderMID || RenderMID->Parent != Source)
		{
			RenderMID = UMaterialInstanceDynamic::Create(Source, this);
		}
		RenderMID->SetScalarParameterValue(OffsetUName, TextureOffset.X);
		RenderMID->SetScalarParameterValue(OffsetVName, TextureOffset.Y);
		RenderMID->SetScalarParameterValue(RotationName, TextureRotation);
		RenderMID->SetScalarParameterValue(ClipLeftName, ClippingOffset.Left);
		RenderMID->SetScalarParameterValue(ClipRightName, ClippingOffset.Right);
		RenderMID->SetScalarParameterValue(ClipTopName, ClippingOffset.Top);
		RenderMID->SetScalarParameterValue(ClipBottomName, ClippingOffset.Bottom);
		WriteOwnerBoxes();

#if WITH_EDITOR
		float Unused = 0.0f;
		if (bHasOffset && !Source->GetScalarParameterValue(FHashedMaterialParameterInfo(OffsetUName), Unused))
		{
			UE_LOG(LogTer, Warning, TEXT("%s: '%s' has no 'Offset U'/'Offset V'/'Rotation' parameters, so Texture Offset and Rotation have no effect."),
				*GetPathNameSafe(this), *Source->GetName());
		}
#endif
	}
}

UMaterialInstanceDynamic* UTerDecalComponent::CreateDynamicMaterialInstance()
{
	// The engine version replaces Decal Material with the instance. Keep the user's material and
	// return the render instance instead, so Blueprint parameter tweaks still reach the decal.
	bKeepRenderMID = true;
	RefreshRenderMaterial();
	return RenderMID;
}

void UTerDecalComponent::GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials) const
{
	Super::GetUsedMaterials(OutMaterials, bGetDebugMaterials);
	if (RenderMID)
	{
		OutMaterials.AddUnique(RenderMID);
	}
}

FDeferredDecalProxy* UTerDecalComponent::CreateSceneProxy()
{
	UMaterialInterface* RenderMaterial = GetRenderMaterial();
	if (!RenderMaterial)
	{
		// No material: draw nothing rather than the engine's default decal.
		return nullptr;
	}

	FDeferredDecalProxy* Proxy = Super::CreateSceneProxy();
	if (Proxy && RenderMaterial != DecalMaterial)
	{
		const UMaterial* BaseMaterial = RenderMaterial->GetMaterial();
		if (BaseMaterial && BaseMaterial->MaterialDomain == MD_DeferredDecal)
		{
			Proxy->DecalMaterial = RenderMaterial;
		}
	}
	return Proxy;
}

void UTerDecalComponent::SetMaterial(int32 ElementIndex, UMaterialInterface* InMaterial)
{
	Super::SetMaterial(ElementIndex, InMaterial);
	RefreshRenderMaterial();
}

void UTerDecalComponent::OnRegister()
{
	Super::OnRegister();
	RefreshRenderMaterial();
#if WITH_EDITORONLY_DATA
	UpdateEditorIcon();
#endif
}

#if WITH_EDITOR
void UTerDecalComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	RefreshRenderMaterial();
	UpdateEditorIcon();

	// A material dropped from the Content Browser, or a flipped Use Graffiti, can leave the other family in the slot.
	const FName Changed = PropertyChangedEvent.GetMemberPropertyName();
	if ((Changed == GET_MEMBER_NAME_CHECKED(UTerDecalComponent, bUseGraffiti) || Changed == FName(TEXT("DecalMaterial")))
		&& !IsMaterialInSelectedFamily())
	{
		const FSoftObjectPath Parent = GetDefault<UTerDecalSettings>()->GetFamilyParent(bUseGraffiti);
		FNotificationInfo Info(FText::Format(NSLOCTEXT("TerDecal", "WrongFamily", "'{0}' is not an instance of {1}."),
			FText::FromString(GetNameSafe(DecalMaterial)), FText::FromString(Parent.GetAssetName())));
		Info.SubText = bUseGraffiti
			? NSLOCTEXT("TerDecal", "WrongFamilyGraffiti", "Use Graffiti is on: pick a graffiti decal material, or turn Use Graffiti off.")
			: NSLOCTEXT("TerDecal", "WrongFamilyDecal", "Use Graffiti is off: pick a regular decal material, or turn Use Graffiti on.");
		Info.ExpireDuration = 6.0f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}
}

void UTerDecalComponent::CheckForErrors()
{
	Super::CheckForErrors();
	if (!IsMaterialInSelectedFamily())
	{
		FMessageLog(TEXT("MapCheck")).Warning()
			->AddToken(FUObjectToken::Create(GetOwner()))
			->AddToken(FTextToken::Create(FText::Format(NSLOCTEXT("TerDecal", "MapCheckWrongFamily",
				"{0}: Decal Material '{1}' does not match Use Graffiti ({2})."),
				FText::FromString(GetName()), FText::FromString(GetNameSafe(DecalMaterial)),
				bUseGraffiti ? NSLOCTEXT("TerDecal", "On", "on") : NSLOCTEXT("TerDecal", "Off", "off"))));
	}
}
#endif
