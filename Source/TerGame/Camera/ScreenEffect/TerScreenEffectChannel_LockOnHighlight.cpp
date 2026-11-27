#include "Camera/ScreenEffect/TerScreenEffectChannel_LockOnHighlight.h"

#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Camera/Modifier/TerCameraModifier_InventoryEntry.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/ScreenEffect/TerScreenEffectPostProcess.h"
#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Components/MeshComponent.h"
#include "Containers/BitArray.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/TerPlayerController.h"
#include "Suget/TerSuget.h"
#include "VFX/TerSharedStencil.h"

namespace TerLockOnHighlight
{
	constexpr int32 MaxHurtBoxes = 8;

	struct FBoxParameters
	{
		FName Center;
		FName AxisX;
		FName AxisY;
		FName AxisZ;
	};

	TArray<FBoxParameters> MakeBoxParameters()
	{
		TArray<FBoxParameters> Parameters;
		for (int32 Index = 0; Index < MaxHurtBoxes; ++Index)
		{
			Parameters.Add({
				FName(*FString::Printf(TEXT("BoxCenter%d"), Index)),
				FName(*FString::Printf(TEXT("BoxAxisX%d"), Index)),
				FName(*FString::Printf(TEXT("BoxAxisY%d"), Index)),
				FName(*FString::Printf(TEXT("BoxAxisZ%d"), Index))});
		}
		return Parameters;
	}
}

// --- 채널 시작, 갱신, 합성과 종료 -----------------------------

bool UTerScreenEffectChannel_LockOnHighlight::Start(
	const FTerScreenEffectContext& Context, const FTerScreenEffectState& State)
{
	Stop();
	const auto* Definition = Cast<UTerScreenEffectPostProcessMaterial>(State.Definition);
	APawn* Pawn = Context.GetTargetPawn();
	UTerLockOnComponent* LockOn = Pawn ? Pawn->FindComponentByClass<UTerLockOnComponent>() : nullptr;
	if (!Definition || !Definition->Material || !LockOn || !LockOn->GetLockOnTarget())
	{
		return false;
	}
	if (!HighlightMaterial || HighlightMaterial->Parent != Definition->Material.Get())
	{
		HighlightMaterial = UMaterialInstanceDynamic::Create(Definition->Material, this);
	}
	if (!HighlightMaterial)
	{
		return false;
	}
	Definition->Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("WorldBrightness")), WorldBrightness);
	Definition->Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("WorldSaturation")), WorldSaturation);
	Definition->Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("HologramStrength")), HologramStrength);
	PostProcessSettings.WeightedBlendables.Array.Emplace(1.0f, HighlightMaterial.Get());
	LocalPlayer = Context.Controller;
	LockOnComponent = LockOn;
	HighlightMaterial->SetScalarParameterValue(TEXT("ArmorBoxCount"), 0.0f);
	SelectedTarget = LockOn->GetLockOnTarget();
	SelectedArmorEntry = LockOn->GetHighlightArmorEntry();
	RefreshArmorMask(LockOn->IsHighlightingEntry());
	return true;
}

void UTerScreenEffectChannel_LockOnHighlight::Update(
	const FTerScreenEffectContext& Context, const FTerScreenEffectState& State)
{
	SubmitWeight = 0.0f;
	if (IsInventoryEffectActive())
	{
		return;
	}

	const float FadeDuration = State.Definition->StopBlendTime;
	const UWorld* World = Context.GetEffectWorld();
	float Alpha = 0.0f;
	if (State.IsStopping())
	{
		if (bMasksApplied && FadeDuration > 0.0f)
		{
			const float Progress = FMath::Clamp(State.StopAge / FadeDuration, 0.0f, 1.0f);
			Alpha = ActiveAlpha * (1.0f - Progress);
			if (ScheduledEndTime >= 0.0 && World)
			{
				const float Remaining = static_cast<float>(ScheduledEndTime - World->GetTimeSeconds());
				Alpha = FMath::Min(Alpha, FMath::Clamp(Remaining / FadeDuration, 0.0f, 1.0f));
			}
		}
	}
	else
	{
		const UTerLockOnComponent* LockOn = LockOnComponent.Get();
		if (!LockOn || !SelectedTarget.IsValid() || LockOn->GetLockOnTarget() != SelectedTarget.Get())
		{
			RestoreMasks();
			return;
		}

		const float Remaining = LockOn->GetHighlightRemainingTime();
		if (World && Remaining < MAX_flt)
		{
			ScheduledEndTime = World->GetTimeSeconds() + Remaining;
		}
		if (Remaining > 0.0f)
		{
			Alpha = FadeDuration > 0.0f ? FMath::Clamp(Remaining / FadeDuration, 0.0f, 1.0f) : 1.0f;
			if (!bMasksApplied) ApplyMasks();
		}
		ActiveAlpha = Alpha;
		ActiveWeight = State.Definition->GetOutputWeight(Context, State);
	}

	if (Alpha <= 0.0f || !bMasksApplied)
	{
		RestoreMasks();
		return;
	}
	if (bHighlightGlobalArmor || !ArmorHurtBoxes.IsEmpty())
	{
		UpdateArmorMask();
	}
	HighlightMaterial->SetScalarParameterValue(TEXT("WorldBrightness"), FMath::Lerp(1.0f, WorldBrightness, Alpha));
	HighlightMaterial->SetScalarParameterValue(TEXT("WorldSaturation"), FMath::Lerp(1.0f, WorldSaturation, Alpha));
	HighlightMaterial->SetScalarParameterValue(TEXT("HologramStrength"), HologramStrength * Alpha);
	SubmitWeight = ActiveWeight;
}

void UTerScreenEffectChannel_LockOnHighlight::Submit(const FTerScreenEffectContext& Context)
{
	if (SubmitWeight > 0.0f)
	{
		Context.SubmitPostProcess(PostProcessSettings, SubmitWeight);
	}
}

void UTerScreenEffectChannel_LockOnHighlight::Stop()
{
	RestoreMasks();
	SubmitWeight = 0.0f;
	ActiveAlpha = 0.0f;
	ActiveWeight = 0.0f;
	ScheduledEndTime = -1.0;
	PostProcessSettings.WeightedBlendables.Array.Reset();
	SelectedTarget.Reset();
	LocalPlayer.Reset();
	LockOnComponent.Reset();
	ArmorHurtBoxes.Reset();
}

// --- 스텐실과 아머 마스크 -----------------------------

bool UTerScreenEffectChannel_LockOnHighlight::IsInventoryEffectActive() const
{
	const ATerPlayerController* Player = Cast<ATerPlayerController>(LocalPlayer.Get());
	APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager.Get() : nullptr;
	return Player && (Player->IsInventoryOpen() || (Camera
		&& Camera->FindCameraModifierByClass(UTerCameraModifier_InventoryEntry::StaticClass())));
}

void UTerScreenEffectChannel_LockOnHighlight::ApplyMasks()
{
	APawn* Pawn = LocalPlayer.IsValid() ? LocalPlayer->GetPawn() : nullptr;
	AActor* Target = SelectedTarget.Get();
	UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
	if (!Pawn || !Target || !World)
	{
		return;
	}
	TBitArray<> Occupied = TerSharedStencil::CollectOccupied(World);

	TArray<AActor*> Actors;
	Pawn->GetAttachedActors(Actors, false, true);
	Actors.Add(Pawn);
	const ATerPlayerController* Player = Cast<ATerPlayerController>(LocalPlayer.Get());
	if (ATerSuget* Suget = Player ? Player->GetActiveSuget() : nullptr; IsValid(Suget))
	{
		Suget->GetAttachedActors(Actors, false, true);
		Actors.Add(Suget);
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->IsOwnedBy(Pawn)) Actors.Add(*It);
	}
	TArray<AActor*> Targets;
	Target->GetAttachedActors(Targets, false, true);
	Targets.Add(Target);
	Actors.Append(Targets);

	// Shader parameters encode each of the 256 possible stencil IDs as one bit.
	uint16 ProtectedBits[16] = {};
	uint16 TargetBits[16] = {};
	TSet<UMeshComponent*> Seen;
	for (AActor* Actor : Actors)
	{
		if (!IsValid(Actor)) continue;
		const bool bTarget = Targets.Contains(Actor);
		for (UMeshComponent* Mesh : TInlineComponentArray<UMeshComponent*>(Actor))
		{
			if (!Mesh || !Mesh->IsRegistered() || Seen.Contains(Mesh)) continue;
			Seen.Add(Mesh);
			const int32 Stencil = TerSharedStencil::Acquire(Mesh, &Occupied);
			if (Stencil == 0) continue;
			MeshMasks.Add(Mesh);
			uint16* Bits = bTarget ? TargetBits : ProtectedBits;
			Bits[Stencil / 16] |= uint16(1u << (Stencil % 16));
		}
	}
	static const FName ProtectedNames[] = {TEXT("ProtectedStencilBits0"), TEXT("ProtectedStencilBits1"),
		TEXT("ProtectedStencilBits2"), TEXT("ProtectedStencilBits3")};
	static const FName TargetNames[] = {TEXT("TargetStencilBits0"), TEXT("TargetStencilBits1"),
		TEXT("TargetStencilBits2"), TEXT("TargetStencilBits3")};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TargetNames); ++Index)
	{
		const int32 Offset = Index * 4;
		HighlightMaterial->SetVectorParameterValue(ProtectedNames[Index],
			FLinearColor(ProtectedBits[Offset], ProtectedBits[Offset + 1], ProtectedBits[Offset + 2], ProtectedBits[Offset + 3]));
		HighlightMaterial->SetVectorParameterValue(TargetNames[Index],
			FLinearColor(TargetBits[Offset], TargetBits[Offset + 1], TargetBits[Offset + 2], TargetBits[Offset + 3]));
	}
	bMasksApplied = !MeshMasks.IsEmpty();
}

void UTerScreenEffectChannel_LockOnHighlight::RestoreMasks()
{
	for (const TWeakObjectPtr<UPrimitiveComponent>& Mask : MeshMasks)
	{
		TerSharedStencil::Release(Mask);
	}
	MeshMasks.Reset();
	bMasksApplied = false;
}

void UTerScreenEffectChannel_LockOnHighlight::RefreshArmorMask(bool bHighlightAllArmor)
{
	ArmorHurtBoxes.Reset();
	bHighlightGlobalArmor = false;
	const AActor* Target = SelectedTarget.Get();
	const UBossArmorComponent* Armor = Target && (bHighlightAllArmor || !SelectedArmorEntry.IsNone())
		? Target->FindComponentByClass<UBossArmorComponent>() : nullptr;
	if (!Armor)
	{
		return;
	}

	TArray<FName, TInlineAllocator<8>> EntryIds;
	if (bHighlightAllArmor)
	{
		for (const FBossArmorEntryState& State : Armor->GetArmorEntryStates())
		{
			if (State.bValid && State.CurrentArmor > 0.0f)
			{
				EntryIds.Add(State.EntryId);
			}
		}
	}
	else
	{
		EntryIds.Add(SelectedArmorEntry);
	}

	for (FName EntryId : EntryIds)
	{
		FBossArmorEntryRuntimeView Entry;
		if (!Armor->GetArmorEntryRuntimeView(EntryId, Entry))
		{
			continue;
		}
		bHighlightGlobalArmor |= Entry.bGlobal;
		for (const TWeakObjectPtr<UAIHurtboxComponent>& Box : Entry.HurtBoxes)
		{
			ArmorHurtBoxes.AddUnique(Box);
		}
	}
}

void UTerScreenEffectChannel_LockOnHighlight::UpdateArmorMask()
{
	static const TArray<TerLockOnHighlight::FBoxParameters> Parameters = TerLockOnHighlight::MakeBoxParameters();
	const AActor* Target = SelectedTarget.Get();
	int32 Count = 0;
	FBox CombinedBounds(ForceInit);
	if (bHighlightGlobalArmor && Target)
	{
		CombinedBounds = Target->GetComponentsBoundingBox(true, true);
		if (CombinedBounds.IsValid) CombinedBounds = CombinedBounds.ExpandBy(1.0);
	}
	else
	{
		for (const TWeakObjectPtr<UAIHurtboxComponent>& Ref : ArmorHurtBoxes)
		{
			const UAIHurtboxComponent* Box = Ref.Get();
			if (!Box || Box->GetOwner() != Target || !Box->IsRegistered()) continue;
			if (ArmorHurtBoxes.Num() > TerLockOnHighlight::MaxHurtBoxes
				&& Count == TerLockOnHighlight::MaxHurtBoxes - 1)
			{
				CombinedBounds += Box->Bounds.GetBox();
				continue;
			}
			const TerLockOnHighlight::FBoxParameters& Names = Parameters[Count++];
			const FVector Extent = Box->GetScaledBoxExtent().ComponentMax(FVector(0.01));
			const FQuat Rotation = Box->GetComponentQuat();
			HighlightMaterial->SetVectorParameterValue(Names.Center, Box->GetComponentLocation());
			HighlightMaterial->SetVectorParameterValue(Names.AxisX, Rotation.GetAxisX() / Extent.X);
			HighlightMaterial->SetVectorParameterValue(Names.AxisY, Rotation.GetAxisY() / Extent.Y);
			HighlightMaterial->SetVectorParameterValue(Names.AxisZ, Rotation.GetAxisZ() / Extent.Z);
		}
	}
	if (CombinedBounds.IsValid)
	{
		const TerLockOnHighlight::FBoxParameters& Names = Parameters[Count++];
		const FVector Extent = CombinedBounds.GetExtent().ComponentMax(FVector(0.01));
		HighlightMaterial->SetVectorParameterValue(Names.Center, CombinedBounds.GetCenter());
		HighlightMaterial->SetVectorParameterValue(Names.AxisX, FVector(1.0 / Extent.X, 0.0, 0.0));
		HighlightMaterial->SetVectorParameterValue(Names.AxisY, FVector(0.0, 1.0 / Extent.Y, 0.0));
		HighlightMaterial->SetVectorParameterValue(Names.AxisZ, FVector(0.0, 0.0, 1.0 / Extent.Z));
	}
	HighlightMaterial->SetScalarParameterValue(TEXT("ArmorBoxCount"), Count);
}
