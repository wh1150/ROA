#include "VFX/TerArmorVFXComponent.h"

#include "Boss/TerBossArmorComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "VFX/TerArmorVFXProfile.h"

namespace
{
void ApplyParameters(UNiagaraComponent* Component, const FTerArmorVFXEffect& Effect)
{
	for (const auto& Parameter : Effect.FloatParameters) Component->SetVariableFloat(Parameter.Key, Parameter.Value);
	for (const auto& Parameter : Effect.ColorParameters) Component->SetVariableLinearColor(Parameter.Key, Parameter.Value);
}
}

UTerArmorVFXComponent::UTerArmorVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

USkeletalMeshComponent* UTerArmorVFXComponent::ResolveMesh() const
{
	const AActor* Owner = GetOwner();
	if (const ACharacter* Character = Cast<ACharacter>(Owner)) return Character->GetMesh();
	return Owner ? Owner->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
}

void UTerArmorVFXComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!Profile || !Profile->Effects || !GetOwner() || GetNetMode() == NM_DedicatedServer) return;
	Mesh = ResolveMesh();
	Armor = GetOwner()->FindComponentByClass<UBossArmorComponent>();
	if (!Mesh || !Armor) return;
	RuntimeParts.SetNum(Profile->Parts.Num());
	Armor->OnArmorEntryChanged.AddUniqueDynamic(this, &ThisClass::HandleArmorChanged);
	// Armor may have initialized before this component's BeginPlay. Do not replay old explosions.
	for (int32 Index = 0; Index < Profile->Parts.Num(); ++Index)
	{
		FBossArmorEntryState State;
		if (Armor->GetArmorEntryState(Profile->Parts[Index].EntryId, State) && State.bValid)
		{
			UpdatePart(Index, State.MaxArmor > 0.0f && State.CurrentArmor <= 0.0f, false);
		}
	}
}

void UTerArmorVFXComponent::HandleArmorChanged(FName EntryId, float CurrentArmor, float MaxArmor)
{
	if (!Profile) return;
	for (int32 Index = 0; Index < Profile->Parts.Num(); ++Index)
	{
		if (Profile->Parts[Index].EntryId != EntryId) continue;
		UpdatePart(Index, MaxArmor > 0.0f && CurrentArmor <= 0.0f, true);
		break;
	}
}

void UTerArmorVFXComponent::UpdatePart(int32 Index, bool bBroken, bool bAllowBreakBurst)
{
	if (!RuntimeParts.IsValidIndex(Index)) return;
	FTerArmorVFXRuntimePart& Runtime = RuntimeParts[Index];
	if (bAllowBreakBurst && Runtime.bHasArmorState && !Runtime.bBroken && bBroken)
	{
		SpawnBreak(Profile->Parts[Index]);
	}
	Runtime.bHasArmorState = true;
	Runtime.bBroken = bBroken;
	SetDamageShown(Index, bBroken || bShowDamageWhileIntact);
}

UNiagaraComponent* UTerArmorVFXComponent::SpawnAttached(
	const FTerArmorVFXEffect& Effect, const FTerArmorVFXAttachment& Attachment)
{
	if (!Effect.System || !Mesh || !Mesh->DoesSocketExist(Attachment.SocketName)) return nullptr;
	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAttached(Effect.System, Mesh,
		Attachment.SocketName, Attachment.Offset.GetLocation(), Attachment.Offset.Rotator(),
		EAttachLocation::KeepRelativeOffset, false, false, ENCPoolMethod::None, false);
	if (!Component) return nullptr;
	Component->SetRelativeScale3D(Attachment.Offset.GetScale3D());
	ApplyParameters(Component, Effect);
	Component->Activate(true);
	return Component;
}

void UTerArmorVFXComponent::SetDamageShown(int32 Index, bool bShow)
{
	if (!Profile || !Profile->Effects || !RuntimeParts.IsValidIndex(Index)) return;
	FTerArmorVFXRuntimePart& Runtime = RuntimeParts[Index];
	if (Runtime.bDamageShown == bShow) return;
	Runtime.bDamageShown = bShow;
	if (!bShow)
	{
		if (IsValid(Runtime.Smoke)) Runtime.Smoke->Deactivate();
		if (IsValid(Runtime.Sparks)) Runtime.Sparks->Deactivate();
		return;
	}
	const FTerArmorVFXPart& Part = Profile->Parts[Index];
	if (IsValid(Runtime.Smoke)) Runtime.Smoke->Activate(true);
	else Runtime.Smoke = SpawnAttached(Profile->Effects->SmokeEffect, Part.Smoke);
	if (IsValid(Runtime.Sparks)) Runtime.Sparks->Activate(true);
	else Runtime.Sparks = SpawnAttached(Profile->Effects->SparksEffect, Part.Sparks);
}

void UTerArmorVFXComponent::SpawnBreak(const FTerArmorVFXPart& Part)
{
	if (!Profile || !Profile->Effects || !Mesh || !Mesh->DoesSocketExist(Part.Break.SocketName)) return;
	const FTerArmorVFXEffect& Effect = Profile->Effects->BreakEffect;
	if (!Effect.System) return;
	const FTransform Transform = Part.Break.Offset * Mesh->GetSocketTransform(Part.Break.SocketName);
	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect.System,
		Transform.GetLocation(), Transform.Rotator(), Transform.GetScale3D(), true, false, ENCPoolMethod::None, false);
	if (Component)
	{
		ApplyParameters(Component, Effect);
		Component->Activate(true);
	}
}

void UTerArmorVFXComponent::SetShowDamageWhileIntact(bool bShow)
{
	bShowDamageWhileIntact = bShow;
	for (int32 Index = 0; Index < RuntimeParts.Num(); ++Index)
	{
		if (RuntimeParts[Index].bHasArmorState) SetDamageShown(Index, bShow || RuntimeParts[Index].bBroken);
	}
}

void UTerArmorVFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Armor) Armor->OnArmorEntryChanged.RemoveDynamic(this, &ThisClass::HandleArmorChanged);
	for (auto& Part : RuntimeParts)
	{
		if (IsValid(Part.Smoke)) Part.Smoke->DestroyComponent();
		if (IsValid(Part.Sparks)) Part.Sparks->DestroyComponent();
	}
	RuntimeParts.Reset();
	Super::EndPlay(EndPlayReason);
}

void UTerArmorVFXComponent::RefreshEditorPreview()
{
#if WITH_EDITOR
	if (!Profile || !GetOwner() || !GetWorld() || GetWorld()->IsGameWorld()) return;
	USkeletalMeshComponent* PreviewMesh = ResolveMesh();
	if (!PreviewMesh) return;
	for (const auto& Part : Profile->Parts)
	{
		if (!PreviewMesh->DoesSocketExist(Part.Break.SocketName)) continue;
		const FName MarkerName(*(TEXT("ArmorBreakVFX_") + Part.EntryId.ToString()));
		UArrowComponent* Marker = FindObjectFast<UArrowComponent>(GetOwner(), MarkerName);
		if (!Marker) continue;
		Marker->AttachToComponent(PreviewMesh, FAttachmentTransformRules::KeepRelativeTransform, Part.Break.SocketName);
		Marker->SetRelativeTransform(Part.Break.Offset);
		if (Profile->Effects)
		{
			const FName PreviewName(*(TEXT("ArmorBreakPreview_") + Part.EntryId.ToString()));
			if (UNiagaraComponent* Preview = FindObjectFast<UNiagaraComponent>(GetOwner(), PreviewName))
			{
				Preview->SetAsset(Profile->Effects->BreakEffect.System);
			}
		}
	}
#endif
}
