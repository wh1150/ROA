#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/ScreenEffect/TerScreenEffectChannel_LockOnHighlight.h"

#include "Camera/ScreenEffect/TerScreenEffectPostProcess.h"

#include "Camera/TerPlayerCameraManager.h"
#include "Camera/TerCameraTags.h"
#include "Camera/TerCameraSettings.h"
#include "Camera/CameraShakeBase.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneView.h"

namespace TerScreenEffectRuntimePrivate
{
	struct FEntryPath
	{
		FGameplayTag Tag;
		const FEntryPath* Parent = nullptr;
	};

	// Mirrors Expand's enable/reference rules without constructing states, MIDs or a path array.
	bool CheckEnabledOutput(const ATerPlayerCameraManager* Camera, FGameplayTag Tag,
		const FEntryPath* Parent, bool& bHasOutput)
	{
		const FTerScreenEffectEntry* Entry = Camera ? Camera->FindScreenEffectEntry(Tag) : nullptr;
		if (!Entry)
		{
			return false;
		}
		if (!Entry->bEnabled)
		{
			return true;
		}
		for (const FEntryPath* Ancestor = Parent; Ancestor; Ancestor = Ancestor->Parent)
		{
			if (Ancestor->Tag == Tag)
			{
				return false;
			}
		}
		const FEntryPath Path
		{
			Tag, Parent
		};
		for (const UTerScreenEffectElement* Element : Entry->Elements)
		{
			if (!IsValid(Element) || !Element->bEnabled)
			{
				continue;
			}
			if (const UTerScreenEffectEntryReference* Reference = Cast<UTerScreenEffectEntryReference>(Element))
			{
				if (!CheckEnabledOutput(Camera, Reference->EntryTag, &Path, bHasOutput))
				{
					return false;
				}
			}
			else
			{
				bHasOutput = true;
			}
		}
		return true;
	}

	bool ShouldIgnoreWeakerRequest(const FTerScreenEffectPlayback& Playback, float RadiusAttenuation,
		bool bStopRequested)
	{
		if (bStopRequested || RadiusAttenuation >= Playback.RadiusAttenuation)
		{
			return false;
		}

		return Playback.Elements.ContainsByPredicate([](const FTerScreenEffectState& State)
		{
			// Stop marks roots immediately; descendants inherit it during the next update.
			return State.Parent == INDEX_NONE && !State.bDone && !State.IsStopping();
		});
	}
}

bool FTerScreenEffectState::IsStopping() const
{
	return bStopping || bParentStopping;
}

void FTerScreenEffectState::ResetShake(bool bReleaseInstance)
{
	if (Shake && bShakeStarted)
	{
		// Claim cleanup before engine callbacks can reenter the runtime.
		bShakeStarted = false;
		Shake->StopShake(true);
		Shake->TeardownShake();
	}
	if (bReleaseInstance)
	{
		Shake = nullptr;
	}
}

void FTerScreenEffectState::ResetRuntimeEffects(bool bReleaseShake)
{
	Claim.Release();
	ResetShake(bReleaseShake);
}

UTerCameraModifier_ScreenEffect::UTerCameraModifier_ScreenEffect()
{
	Priority = 101;
	DisableModifier(true);
}

bool UTerCameraModifier_ScreenEffect::Expand(const ATerPlayerCameraManager* Camera,
	FTerScreenEffectPlayback& Playback, FGameplayTag Tag, int32 Parent, TArray<FGameplayTag>& Path)
{
	const FTerScreenEffectEntry* Entry = Camera ? Camera->FindScreenEffectEntry(Tag) : nullptr;
	if (!Entry)
	{
		return false;
	}
	if (!Entry->bEnabled)
	{
		return true;
	}
	if (Path.Contains(Tag))
	{
		return false;
	}

	Path.Add(Tag);
	for (int32 SourceIndex = 0; SourceIndex < Entry->Elements.Num(); ++SourceIndex)
	{
		UTerScreenEffectElement* Element = Entry->Elements[SourceIndex];
		if (!IsValid(Element) || !Element->bEnabled)
		{
			continue;
		}

		const int32 Index = Playback.Elements.AddDefaulted();
		FTerScreenEffectState& State = Playback.Elements[Index];
		State.Definition = Element;
		State.EntryTag = Tag;
		State.Parent = Parent;
		State.SourceIndex = SourceIndex;
		if (Element->IsA<UTerScreenEffectFOV>())
		{
			State.Kind = ETerScreenEffectKind::FOV;
		}
		else if (Element->IsA<UTerScreenEffectOffset>())
		{
			State.Kind = ETerScreenEffectKind::Offset;
		}
		else if (Element->IsA<UTerScreenEffectAlign>())
		{
			State.Kind = ETerScreenEffectKind::Align;
		}
		else if (Element->IsA<UTerScreenEffectShake>())
		{
			State.Kind = ETerScreenEffectKind::Shake;
		}
		else if (const UTerScreenEffectPostProcessMaterial* Material = Cast<UTerScreenEffectPostProcessMaterial>(Element))
		{
			State.Kind = ETerScreenEffectKind::PostProcessMaterial;
			State.MaterialIndex = FindOrCreateMaterial(Material->Material);
		}
		else if (const UTerScreenEffectEntryReference* Reference = Cast<UTerScreenEffectEntryReference>(Element))
		{
			State.Kind = ETerScreenEffectKind::Reference;
			if (!Expand(Camera, Playback, Reference->EntryTag, Index, Path))
			{
				Path.Pop();
				return false;
			}
			if (Playback.Elements.Num() == Index + 1)
			{
				// An empty/disabled subtree must not make an otherwise silent request playable.
				Playback.Elements.RemoveAt(Index);
			}
		}
	}
	Path.Pop();
	return true;
}

int32 UTerCameraModifier_ScreenEffect::Play(const FTerScreenEffectRequest& Request,
	float RadiusAttenuation)
{
	if (bClearRequested || !FMath::IsFinite(Request.PlaybackDuration) || Request.PlaybackDuration < 0.0f
		|| (Request.bHasFocus && Request.FocusLocation.ContainsNaN())
		|| (Request.bHasImpactPoint && Request.ImpactPoint.ContainsNaN())
		|| !FMath::IsFinite(RadiusAttenuation) || RadiusAttenuation <= 0.0f || RadiusAttenuation > 1.0f
		|| Request.EntryTag == TerCameraTags::ScreenEffect || !Request.EntryTag.MatchesTag(TerCameraTags::ScreenEffect))
	{
		return 0;
	}

	const ATerPlayerCameraManager* Camera = Cast<ATerPlayerCameraManager>(CameraOwner);
	UTerScreenEffectLibrary* Library = nullptr;
	const FTerScreenEffectEntry* Entry = Camera ? Camera->FindScreenEffectEntry(Request.EntryTag, &Library) : nullptr;
	if (!Entry || !Entry->bEnabled || (bCinematicBlocked && !Entry->bAllowDuringCinematic))
	{
		return 0;
	}

	FTerScreenEffectPlayback Next;
	Next.Library = Library;
	Next.bAllowDuringCinematic = Entry->bAllowDuringCinematic;
	Next.bSuppressAlign = Request.bSuppressAlign;
	Next.EntryTag = Request.EntryTag;
	Next.Instigator = Request.Instigator;
	Next.Target = Request.Target;
	Next.RequestDuration = Request.PlaybackDuration;
	Next.RadiusAttenuation = RadiusAttenuation;
	Next.bHasFocus = Request.bHasFocus;
	Next.FocusLocation = Request.FocusLocation;
	Next.bHasImpactPoint = Request.bHasImpactPoint;
	Next.ImpactPoint = Request.ImpactPoint;

	auto Matches = [&Request](const FTerScreenEffectPlayback& Playback)
	{
		return Playback.EntryTag == Request.EntryTag && Playback.Target.Get() == Request.Target.Get();
	};
	FTerScreenEffectPlayback* Existing = Pending.FindByPredicate(Matches);
	if (!Existing)
	{
		Existing = Active.FindByPredicate(Matches);
	}
	if (Existing && TerScreenEffectRuntimePrivate::ShouldIgnoreWeakerRequest(
		*Existing, RadiusAttenuation, DeferredStops.Contains(Existing->Id)))
	{
		bool bHasOutput = false;
		if (!TerScreenEffectRuntimePrivate::CheckEnabledOutput(Camera, Request.EntryTag, nullptr, bHasOutput)
			|| !bHasOutput)
		{
			return 0;
		}
		// An ignored request retains both the playback Id and its previous focus.
		return Existing->Id;
	}
	TArray<FGameplayTag> Path;
	if (!Expand(Camera, Next, Request.EntryTag, INDEX_NONE, Path) || Next.Elements.IsEmpty())
	{
		return 0;
	}

	if (Existing)
	{
		Next.Id = Existing->Id;
	}
	else
	{
		if (NextId == MAX_int32)
		{
			return 0;
		}
		Next.Id = ++NextId;
	}
	Next.Order = ++NextOrder;
	const int32 Id = Next.Id;
	DeferredStops.Remove(Id);

	// Defer accepted replacements across engine Shake callbacks.
	if (FTerScreenEffectPlayback* Queued = Pending.FindByPredicate(Matches))
	{
		*Queued = MoveTemp(Next);
	}
	else
	{
		Pending.Add(MoveTemp(Next));
	}
	if (Active.IsEmpty())
	{
		LastRealTime = GetWorld()->GetRealTimeSeconds();
	}
	if (!bUpdating)
	{
		bUpdating = true;
		ApplyPendingPlaybacks();
		bUpdating = false;
		if (bClearRequested)
		{
			Clear();
			return 0;
		}
	}
	EnableModifier();
	return Id;
}

void UTerCameraModifier_ScreenEffect::BeginStop(FTerScreenEffectState& State, bool bFromParent)
{
	if (State.bDone || State.bParentStopping || (State.bStopping && !bFromParent))
	{
		return;
	}
	if (!State.bStarted)
	{
		State.bDone = true;
		return;
	}
	State.bStopping = !bFromParent;
	State.bParentStopping = bFromParent;
	State.bFinishAfterApply = false;
	State.StopSample = State.Sample;
	State.StopEnvelope = State.Envelope;
	State.StopWeight = State.Weight;
	State.StopSuppression = State.Suppression;
	State.StopOffset = State.LastOffset;
	State.StopAge = 0.0f;
}

void UTerCameraModifier_ScreenEffect::StopPlayback(FTerScreenEffectPlayback& Playback)
{
	for (FTerScreenEffectState& State : Playback.Elements)
	{
		// Descendants inherit their reference's fade, rather than starting a second fade.
		if (State.Parent == INDEX_NONE)
		{
			BeginStop(State);
		}
	}
}

void UTerCameraModifier_ScreenEffect::Stop(int32 Id)
{
	if (bUpdating)
	{
		DeferredStops.Add(Id);
	}
	for (FTerScreenEffectPlayback& Playback : Pending)
	{
		if (Playback.Id == Id)
		{
			StopPlayback(Playback);
		}
	}
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		if (Playback.Id == Id)
		{
			StopPlayback(Playback);
		}
	}
}

void UTerCameraModifier_ScreenEffect::StopTag(FGameplayTag Tag)
{
	for (FTerScreenEffectPlayback& Playback : Pending)
	{
		if (Playback.EntryTag == Tag)
		{
			if (bUpdating)
			{
				DeferredStops.Add(Playback.Id);
			}
			StopPlayback(Playback);
		}
	}
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		if (Playback.EntryTag == Tag)
		{
			if (bUpdating)
			{
				DeferredStops.Add(Playback.Id);
			}
			StopPlayback(Playback);
		}
	}
}

void UTerCameraModifier_ScreenEffect::SetLookBlocked(APlayerController* Controller, bool bBlocked)
{
	if (LookController.IsValid() && (!bBlocked || LookController.Get() != Controller))
	{
		LookController->SetIgnoreLookInput(false);
		LookController.Reset();
	}
	if (bBlocked && Controller && !LookController.IsValid())
	{
		Controller->SetIgnoreLookInput(true);
		LookController = Controller;
	}
}

void UTerCameraModifier_ScreenEffect::SetCinematicBlocked(bool bBlocked)
{
	bCinematicBlocked = bBlocked;
	bCinematicPruneRequested = bBlocked;
	if (bUpdating || !bBlocked)
	{
		return;
	}
	bUpdating = true;
	PruneCinematicPlaybacks();
	bUpdating = false;
	if (bClearRequested)
	{
		Clear();
	}
}

void UTerCameraModifier_ScreenEffect::PruneCinematicPlaybacks()
{
	bCinematicPruneRequested = false;
	if (!bCinematicBlocked)
	{
		return;
	}
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		if (!Playback.bAllowDuringCinematic)
		{
			for (FTerScreenEffectState& State : Playback.Elements)
			{
				State.bDone = true;
			}
		}
	}
	Pending.RemoveAll([](const FTerScreenEffectPlayback& Playback)
	{
		return !Playback.bAllowDuringCinematic;
	});
	APlayerController* Controller = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
	SetLookBlocked(Controller, FinishPlaybacks());
	if (Active.IsEmpty() && Pending.IsEmpty())
	{
		DisableModifier(true);
	}
}

void UTerCameraModifier_ScreenEffect::Clear()
{
	if (bUpdating)
	{
		bClearRequested = true;
		return;
	}
	bUpdating = true;
	bClearRequested = true;
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		for (FTerScreenEffectState& State : Playback.Elements)
		{
			State.ResetRuntimeEffects();
		}
	}
	for (FTerScreenEffectPlayback& Playback : Pending)
	{
		for (FTerScreenEffectState& State : Playback.Elements)
		{
			State.ResetRuntimeEffects();
		}
	}
	for (const auto& Pair : Channels)
	{
		Pair.Value->Clear();
	}
	Active.Reset();
	Pending.Reset();
	DeferredStops.Reset();
	LastOffsetLocalDelta = FVector::ZeroVector;
	LastOffsetSuppression = 1.0f;
	SetLookBlocked(nullptr, false);
	DisableModifier(true);
	bUpdating = false;
	bClearRequested = false;
}

void UTerCameraModifier_ScreenEffect::ReplacePlayback(FTerScreenEffectPlayback& Previous, FTerScreenEffectPlayback&& Next)
{
	// 부모는 자식보다 앞에 펼쳐지므로 자식 판단 시점에 부모의 유지 여부가 정해져 있다.
	TArray<bool, TInlineAllocator<16>> Kept;
	Kept.SetNumZeroed(Next.Elements.Num());
	for (int32 Index = 0; Index < Previous.Elements.Num(); ++Index)
	{
		FTerScreenEffectState& Old = Previous.Elements[Index];
		if (Next.Elements.IsValidIndex(Index))
		{
			FTerScreenEffectState& Fresh = Next.Elements[Index];
			// 되감기를 끈 요소는 재생 중이면 진행 시간·채널 소유·셰이크 인스턴스를 그대로 이어간다.
			if (Fresh.Definition == Old.Definition && !Fresh.Definition->bRestartOnReplay
				&& Fresh.Parent == Old.Parent && (Fresh.Parent == INDEX_NONE || Kept[Fresh.Parent])
				&& !Old.bDone && !Old.IsStopping())
			{
				Fresh = MoveTemp(Old);
				Old.Claim = FTerScreenEffectClaim();
				Old.Shake = nullptr;
				Old.bShakeStarted = false;
				Kept[Index] = true;
				continue;
			}
			if (Fresh.Definition == Old.Definition && Fresh.Definition->StartDelay <= 0.0f
				&& Fresh.Parent == INDEX_NONE && Old.Parent == INDEX_NONE
				&& !Old.bDone)
			{
				// Keep the old visual until the restarted element can capture its current strength.
				UTerScreenEffectChannel* Channel = Old.Claim.Channel.Get();
				if (Channel && Channel->PrepareHandoff(Old.Claim.Generation))
				{
					Fresh.Claim = Old.Claim;
					Old.Claim = FTerScreenEffectClaim();
				}
			}
		}
		Old.ResetRuntimeEffects(false);
		if (Old.Shake && Next.Elements.IsValidIndex(Index))
		{
			FTerScreenEffectState& Fresh = Next.Elements[Index];
			if (Fresh.Kind == ETerScreenEffectKind::Shake && Fresh.Definition == Old.Definition)
			{
				const UTerScreenEffectShake* Definition = CastChecked<UTerScreenEffectShake>(Fresh.Definition);
				if (Old.Shake->GetClass() == Definition->ShakeClass)
				{
					Fresh.Shake = Old.Shake;
				}
			}
		}
		Old.Shake = nullptr;
	}
	Previous = MoveTemp(Next);
}

void UTerCameraModifier_ScreenEffect::ApplyPendingPlaybacks()
{
	if (Pending.IsEmpty() && DeferredStops.IsEmpty())
	{
		return;
	}
	// Teardown callbacks may enqueue further requests, so consume a separate snapshot.
	TArray<FTerScreenEffectPlayback> Requests = MoveTemp(Pending);
	Pending.Reset();
	for (FTerScreenEffectPlayback& Next : Requests)
	{
		FTerScreenEffectPlayback* Previous = Active.FindByPredicate([&Next](const FTerScreenEffectPlayback& Playback)
		{
			return Playback.Id == Next.Id;
		});
		const bool bAllDone = !Next.Elements.ContainsByPredicate([](const FTerScreenEffectState& State)
		{
			return !State.bDone;
		});
		if (bAllDone)
		{
			if (Previous)
			{
				StopPlayback(*Previous);
			}
			continue;
		}
		if (Previous)
		{
			ReplacePlayback(*Previous, MoveTemp(Next));
		}
		else
		{
			Active.Add(MoveTemp(Next));
		}
		bOrderDirty = true;
	}
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		if (DeferredStops.Contains(Playback.Id))
		{
			StopPlayback(Playback);
		}
	}
	for (FTerScreenEffectPlayback& Playback : Pending)
	{
		if (DeferredStops.Contains(Playback.Id))
		{
			StopPlayback(Playback);
		}
	}
	DeferredStops.Reset();
}

void UTerCameraModifier_ScreenEffect::RestartElement(FTerScreenEffectState& State, int32 ParentCycle)
{
	State.ResetRuntimeEffects(false);
	FTerScreenEffectState Fresh;
	Fresh.Definition = State.Definition;
	Fresh.Shake = State.Shake;
	Fresh.Kind = State.Kind;
	Fresh.SourceIndex = State.SourceIndex;
	Fresh.MaterialIndex = State.MaterialIndex;
	Fresh.EntryTag = State.EntryTag;
	Fresh.Parent = State.Parent;
	Fresh.CycleSerial = State.CycleSerial + 1;
	Fresh.ParentCycle = ParentCycle;
	State = MoveTemp(Fresh);
}

bool UTerCameraModifier_ScreenEffect::RefreshDefinition(const ATerPlayerCameraManager* Camera, FTerScreenEffectState& State)
{
	if (!IsValid(State.Definition))
	{
		return false;
	}
	const FTerScreenEffectEntry* Entry = Camera ? Camera->FindScreenEffectEntry(State.EntryTag) : nullptr;
	if (!Entry)
	{
		return false;
	}
	if (Entry->Elements.IsValidIndex(State.SourceIndex) && Entry->Elements[State.SourceIndex] == State.Definition)
	{
		return true;
	}
	// Only structural edits need a linear search; ordinary frame updates use the cached slot.
	State.SourceIndex = Entry->Elements.IndexOfByKey(State.Definition);
	return State.SourceIndex != INDEX_NONE;
}

void UTerCameraModifier_ScreenEffect::AdvanceSample(FTerScreenEffectState& State, float RequestDuration)
{
	const UTerScreenEffectElement* Definition = State.Definition;
	const float Elapsed = FMath::Max(0.0f, State.Age - Definition->StartDelay);
	State.Envelope = 1.0f;
	if (Definition->GetLengthMode() != ETerScreenEffectLength::Persistent)
	{
		const float Duration = Definition->ResolveDuration(RequestDuration);
		if (!FMath::IsFinite(Duration) || Duration <= 0.0f)
		{
			State.bDone = true;
			return;
		}
		State.Sample = FMath::Clamp(Elapsed / Duration, 0.0f, 1.0f);
		State.bFinishAfterApply = Elapsed >= Duration;
		return;
	}
	if (!FMath::IsFinite(Definition->LoopPeriod) || Definition->LoopPeriod <= 0.0f)
	{
		State.bDone = true;
		return;
	}
	if (Elapsed < Definition->StartDuration)
	{
		State.Sample = 0.0f;
		State.Envelope = Elapsed / Definition->StartDuration;
		if (Definition->StartCurve)
		{
			State.Envelope = TerScreenEffect::EvaluateCurve(Definition->StartCurve, Elapsed, Definition->StartDuration);
		}
		return;
	}
	const float BodyTime = Elapsed - Definition->StartDuration;
	const float Loop = FMath::FloorToFloat(BodyTime / Definition->LoopPeriod);
	if (Loop != State.LastLoop)
	{
		State.PreviousProgress = 0.0f;
		State.LastLoop = Loop;
		++State.CycleSerial;
	}
	State.Sample = FMath::Fmod(BodyTime, Definition->LoopPeriod) / Definition->LoopPeriod;
}

void UTerCameraModifier_ScreenEffect::AdvanceElement(FTerScreenEffectPlayback& Playback, FTerScreenEffectState& State,
	float GameDelta, float RealDelta)
{
	const UTerScreenEffectElement* Definition = State.Definition;
	float Step = Definition->Clock == ETerScreenEffectClock::RealTime ? RealDelta : GameDelta;
	float RequestDuration = Playback.RequestDuration;
	float ParentWeight = 1.0f;
	if (State.Parent != INDEX_NONE)
	{
		const FTerScreenEffectState& Parent = Playback.Elements[State.Parent];
		if (Parent.bDone)
		{
			State.bDone = true;
			return;
		}
		if (Parent.IsStopping())
		{
			BeginStop(State, true);
		}
		if (!Parent.bStarted || State.bDone)
		{
			return;
		}
		RequestDuration = Parent.Definition->ResolveDuration(Parent.EffectiveRequestDuration);
		if (Parent.Definition->GetLengthMode() == ETerScreenEffectLength::Persistent)
		{
			RequestDuration = Parent.Definition->LoopPeriod;
		}
		ParentWeight = Parent.Weight;
		const float ParentStep = Parent.Definition->Clock == ETerScreenEffectClock::RealTime ? RealDelta : GameDelta;
		if (ParentStep > 0.0f)
		{
			Step *= FMath::Clamp(Parent.ActiveDelta / ParentStep, 0.0f, 1.0f);
		}
	}

	State.EffectiveRequestDuration = RequestDuration;
	State.Age += Step;
	State.ActiveDelta = FMath::Min(Step, FMath::Max(0.0f, State.Age - Definition->StartDelay));
	if (!State.bStarted && State.Age < Definition->StartDelay)
	{
		return;
	}
	State.bStarted = true;
	if (!State.IsStopping())
	{
		AdvanceSample(State, RequestDuration);
	}
	else
	{
		State.Sample = State.StopSample;
		State.Envelope = State.StopEnvelope;
		if (State.bStopping)
		{
			State.StopAge += Step;
			if (Definition->StopBlendTime <= 0.0f || State.StopAge >= Definition->StopBlendTime)
			{
				State.bDone = true;
				return;
			}
			State.Envelope *= 1.0f - FMath::SmoothStep(0.0f, 1.0f, State.StopAge / Definition->StopBlendTime);
		}
	}
	State.Weight = State.Envelope * Definition->StrengthMultiplier * ParentWeight;
}

void UTerCameraModifier_ScreenEffect::AdvancePlaybacks(const ATerPlayerCameraManager* Camera,
	APlayerController* Controller, float GameDelta, float RealDelta)
{
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		const bool bTargetValid = Playback.Target.IsValid() && !Playback.Target->IsActorBeingDestroyed()
			&& Controller && Controller->GetPawn() == Playback.Target.Get();
		for (FTerScreenEffectState& State : Playback.Elements)
		{
			if (State.Parent != INDEX_NONE && !State.bReplaced)
			{
				const FTerScreenEffectState& Parent = Playback.Elements[State.Parent];
				if (!Parent.bDone && !Parent.IsStopping() && Parent.bStarted && State.ParentCycle != Parent.CycleSerial)
				{
					RestartElement(State, Parent.CycleSerial);
				}
			}
			State.bAppliedLookBlock = false;
			if (State.bDone)
			{
				State.ResetRuntimeEffects();
				continue;
			}
			if (!bTargetValid || !RefreshDefinition(Camera, State))
			{
				State.bDone = true;
			}
			if (!State.bDone)
			{
				AdvanceElement(Playback, State, GameDelta, RealDelta);
			}
			if (State.bDone)
			{
				State.ResetRuntimeEffects();
			}
		}
	}
}

int32 UTerCameraModifier_ScreenEffect::FindOrCreateMaterial(UMaterialInterface* Material)
{
	if (!IsValid(Material) || !Material->IsPostProcessMaterial())
	{
		return INDEX_NONE;
	}
	for (int32 Index = 0; Index < Materials.Num(); ++Index)
	{
		if (Materials[Index].Material == Material)
		{
			return Index;
		}
	}

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Material, this);
	if (!MID)
	{
		return INDEX_NONE;
	}
	const int32 Index = Materials.AddDefaulted();
	FTerScreenEffectMaterialState& Cache = Materials[Index];
	Cache.Material = Material;
	Cache.MID = MID;
	Cache.Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, MID));
	return Index;
}

void UTerCameraModifier_ScreenEffect::ApplyPostProcessMaterial(const UTerScreenEffectPostProcessMaterial& Definition,
	const FTerScreenEffectContext& Context, FTerScreenEffectState& State)
{
	if (!CameraOwner || !Materials.IsValidIndex(State.MaterialIndex))
	{
		return;
	}
	FTerScreenEffectMaterialState& Cache = Materials[State.MaterialIndex];
	if (Cache.SelectionSerial != MaterialSelectionSerial || Cache.SelectedState != &State || !Cache.MID)
	{
		return;
	}
	const float Weight = TerScreenEffectPostProcess::EvaluateWeight(Definition.WeightCurve, State.Sample,
		Definition.GetOutputWeight(Context, State));
	if (Weight <= 0.0f)
	{
		return;
	}

	FVector2D FocusUV = FVector2D::ZeroVector;
	if (!Definition.FocusParameterName.IsNone())
	{
		FVector FocusLocation = FVector::ZeroVector;
		FMatrix ViewProjection;
		FIntRect ViewRect;
		FVector2D Screen;
		if (!Context.GetFocusLocation(Definition.FocusSource, FocusLocation) || !Context.GetProjection(ViewProjection, ViewRect)
			|| !FSceneView::ProjectWorldToScreen(FocusLocation, ViewRect, ViewProjection, Screen))
		{
			return;
		}
		FocusUV = FVector2D((Screen.X - ViewRect.Min.X) / ViewRect.Width(),
			(Screen.Y - ViewRect.Min.Y) / ViewRect.Height());
		if (FocusUV.ContainsNaN() || FocusUV.X < 0.0 || FocusUV.X > 1.0 || FocusUV.Y < 0.0 || FocusUV.Y > 1.0)
		{
			// No blend submission means zero weight for an offscreen/behind-camera focus.
			return;
		}
	}

	bool bBindingsChanged = Cache.ParameterNames.Num() != Definition.Parameters.Num()
		|| Cache.FocusParameterName != Definition.FocusParameterName;
	if (!bBindingsChanged)
	{
		for (int32 Index = 0; Index < Definition.Parameters.Num(); ++Index)
		{
			FName BoundName = NAME_None;
			if (Definition.Parameters[Index].Curve)
			{
				BoundName = Definition.Parameters[Index].Name;
			}
			if (Cache.ParameterNames[Index] != BoundName)
			{
				bBindingsChanged = true;
				break;
			}
		}
	}
	if (bBindingsChanged)
	{
		// Restore authored defaults for names removed by a winner change or PIE edit.
		Cache.MID->ClearParameterValues();
		Cache.FocusParameterName = Definition.FocusParameterName;
		Cache.ParameterNames.SetNum(Definition.Parameters.Num());
		Cache.ParameterValues.SetNum(Definition.Parameters.Num());
		for (int32 Index = 0; Index < Definition.Parameters.Num(); ++Index)
		{
			Cache.ParameterNames[Index] = NAME_None;
			if (Definition.Parameters[Index].Curve)
			{
				Cache.ParameterNames[Index] = Definition.Parameters[Index].Name;
			}
			Cache.ParameterValues[Index].Reset();
		}
	}
	for (int32 Index = 0; Index < Definition.Parameters.Num(); ++Index)
	{
		const FTerScreenEffectScalarParameter& Parameter = Definition.Parameters[Index];
		if (Parameter.Name.IsNone() || !Parameter.Curve)
		{
			continue;
		}
		const float Value = TerScreenEffectPostProcess::SampleCurve(Parameter.Curve, State.Sample, 0.0f);
		TOptional<float>& CachedValue = Cache.ParameterValues[Index];
		if (!CachedValue.IsSet() || CachedValue.GetValue() != Value)
		{
			Cache.MID->SetScalarParameterValue(Parameter.Name, Value);
			CachedValue = Value;
		}
	}
	if (!Definition.FocusParameterName.IsNone())
	{
		Cache.MID->SetVectorParameterValue(Definition.FocusParameterName,
			FLinearColor(FocusUV.X, FocusUV.Y, 0.0f, 0.0f));
	}
	CameraOwner->AddCachedPPBlend(Cache.Settings, Weight);
}

void UTerCameraModifier_ScreenEffect::SubmitPostProcessMaterials(APlayerController* Controller, FMinimalViewInfo& POV)
{
	FTerScreenEffectContext Context;
	Context.Camera = Cast<ATerPlayerCameraManager>(CameraOwner);
	Context.Runtime = this;
	Context.Controller = Controller;
	Context.POV = &POV;
	// Preserve playback/element submission order while deferring projection until POV is final here.
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		if (bClearRequested)
		{
			return;
		}
		if (bCinematicBlocked && !Playback.bAllowDuringCinematic)
		{
			continue;
		}
		Context.Playback = &Playback;
		Context.RadiusAttenuation = Playback.RadiusAttenuation;
		for (FTerScreenEffectState& State : Playback.Elements)
		{
			if (!State.bDone && State.bStarted && State.Kind == ETerScreenEffectKind::PostProcessMaterial
				&& State.EntryTag != TerCameraTags::ScreenEffect_Player_LockOn)
			{
				State.Definition->Apply(Context, State);
			}
		}
	}
}

void UTerCameraModifier_ScreenEffect::SelectElements(FTerScreenEffectState*& Offset, FTerScreenEffectState*& Align)
{
	++MaterialSelectionSerial;
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		for (FTerScreenEffectState& State : Playback.Elements)
		{
			if (State.bDone || !State.bStarted)
			{
				continue;
			}
			if (State.Kind == ETerScreenEffectKind::Offset)
			{
				Offset = &State;
			}
			else if (State.Kind == ETerScreenEffectKind::Align && !Playback.bSuppressAlign)
			{
				Align = &State;
			}
			else if (State.Kind == ETerScreenEffectKind::PostProcessMaterial)
			{
				const UTerScreenEffectPostProcessMaterial* Definition = CastChecked<UTerScreenEffectPostProcessMaterial>(State.Definition);
				if (!IsValid(Definition->Material) || !Definition->Material->IsPostProcessMaterial())
				{
					State.MaterialIndex = INDEX_NONE;
					continue;
				}
				// Repair the cache only when the material is edited during PIE.
				if (!Materials.IsValidIndex(State.MaterialIndex)
					|| Materials[State.MaterialIndex].Material != Definition->Material)
				{
					State.MaterialIndex = FindOrCreateMaterial(Definition->Material);
				}
				float Weight = State.Weight;
				if (Definition->bApplyRadiusAttenuation)
				{
					Weight *= Playback.RadiusAttenuation;
				}
				if (Materials.IsValidIndex(State.MaterialIndex)
					&& TerScreenEffectPostProcess::EvaluateWeight(Definition->WeightCurve, State.Sample, Weight) > 0.0f)
				{
					Materials[State.MaterialIndex].SelectedState = &State;
					Materials[State.MaterialIndex].SelectionSerial = MaterialSelectionSerial;
				}
			}
		}
	}
	if (!Offset)
	{
		LastOffsetLocalDelta = FVector::ZeroVector;
		LastOffsetSuppression = 1.0f;
		return;
	}
	if (!Offset->bOffsetSelected)
	{
		Offset->SelectionAge = 0.0f;
		Offset->OffsetFrom = LastOffsetLocalDelta;
		Offset->Suppression = LastOffsetSuppression;
	}
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		for (FTerScreenEffectState& State : Playback.Elements)
		{
			if (&State != Offset && State.Kind == ETerScreenEffectKind::Offset && State.bStarted && !State.bDone)
			{
				// Replacing a reference child ends only that element, never its siblings or parent.
				State.bDone = true;
				State.bReplaced = true;
			}
		}
	}
	Offset->bOffsetSelected = true;
}

void UTerCameraModifier_ScreenEffect::ApplyPlaybacks(APlayerController* Controller, FMinimalViewInfo& POV,
	FTerScreenEffectState* Offset, FTerScreenEffectState* Align)
{
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		if (bCinematicBlocked && !Playback.bAllowDuringCinematic)
		{
			continue;
		}
		FTerScreenEffectContext Context;
		Context.Camera = Cast<ATerPlayerCameraManager>(CameraOwner);
		Context.Runtime = this;
		Context.Controller = Controller;
		Context.Playback = &Playback;
		Context.RadiusAttenuation = Playback.RadiusAttenuation;
		Context.POV = &POV;
		bool bAppliedFOV = false;
		for (FTerScreenEffectState& State : Playback.Elements)
		{
			if (bClearRequested || (bCinematicBlocked && !Playback.bAllowDuringCinematic))
			{
				return;
			}
			if (State.bDone || !State.bStarted)
			{
				continue;
			}
			Context.DeltaTime = State.ActiveDelta;
			Context.bApplyOffset = &State == Offset;
			Context.bApplyAlign = &State == Align;
			Context.bBlockLook = false;
			State.SelectionAge += Context.DeltaTime;
			const FVector BeforeOffset = POV.Location;
			const TSubclassOf<UTerScreenEffectChannel> ChannelClass = State.Definition->GetChannelClass();
			if (State.EntryTag == TerCameraTags::ScreenEffect_Player_LockOn
				&& State.Kind == ETerScreenEffectKind::PostProcessMaterial)
			{
				FindOrCreateChannel(UTerScreenEffectChannel_LockOnHighlight::StaticClass())->Drive(Context, State);
			}
			else if (ChannelClass)
			{
				FindOrCreateChannel(ChannelClass)->Drive(Context, State);
			}
			else if (State.Kind != ETerScreenEffectKind::PostProcessMaterial)
			{
				State.Definition->Apply(Context, State);
			}
			State.bAppliedLookBlock = Context.bBlockLook;
			bAppliedFOV |= State.Kind == ETerScreenEffectKind::FOV;
			if (Context.bApplyOffset)
			{
				LastOffsetLocalDelta = POV.Rotation.UnrotateVector(POV.Location - BeforeOffset);
				State.LastOffset = LastOffsetLocalDelta;
				LastOffsetSuppression = State.Suppression;
			}
		}
		if (bAppliedFOV)
		{
			const UTerCameraSettings* Settings = GetDefault<UTerCameraSettings>();
			POV.FOV = FMath::Clamp(POV.FOV, Settings->MinimumFOV, Settings->MaximumFOV);
		}
	}
}

bool UTerCameraModifier_ScreenEffect::FinishPlaybacks()
{
	bool bBlockLook = false;
	bool bHasOffset = false;
	for (FTerScreenEffectPlayback& Playback : Active)
	{
		for (FTerScreenEffectState& State : Playback.Elements)
		{
			if (State.bFinishAfterApply || (State.Parent != INDEX_NONE && Playback.Elements[State.Parent].bDone))
			{
				// Natural completion has no StopBlendTime tail, including Offset and references.
				State.bDone = true;
				State.bFinishAfterApply = false;
			}
			if (State.bDone)
			{
				State.ResetRuntimeEffects();
			}
			else
			{
				bBlockLook |= State.bAppliedLookBlock;
				bHasOffset |= State.bOffsetSelected && State.Kind == ETerScreenEffectKind::Offset;
			}
		}
	}
	const int32 Removed = Active.RemoveAll([](const FTerScreenEffectPlayback& Playback)
	{
		return !Playback.Elements.ContainsByPredicate([](const FTerScreenEffectState& State)
		{
			return !State.bDone;
		});
	});
	bOrderDirty |= Removed > 0;
	if (!bHasOffset)
	{
		LastOffsetLocalDelta = FVector::ZeroVector;
		LastOffsetSuppression = 1.0f;
	}
	return bBlockLook;
}

bool UTerCameraModifier_ScreenEffect::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	if (Active.IsEmpty() && Pending.IsEmpty())
	{
		return false;
	}
	bUpdating = true;
	ApplyPendingPlaybacks();
	if (bCinematicPruneRequested)
	{
		PruneCinematicPlaybacks();
	}
	if (bOrderDirty)
	{
		Active.Sort([](const FTerScreenEffectPlayback& A, const FTerScreenEffectPlayback& B)
		{
			return A.Order < B.Order;
		});
		bOrderDirty = false;
	}

	APlayerController* Controller = CameraOwner ? CameraOwner->GetOwningPlayerController() : nullptr;
	const double Now = GetWorld()->GetRealTimeSeconds();
	const float RealDelta = FMath::Max(0.0, Now - LastRealTime);
	LastRealTime = Now;
	const ATerPlayerCameraManager* Camera = Cast<ATerPlayerCameraManager>(CameraOwner);
	AdvancePlaybacks(Camera, Controller, FMath::Max(0.0f, DeltaTime), RealDelta);
	FTerScreenEffectState* Offset = nullptr;
	FTerScreenEffectState* Align = nullptr;
	SelectElements(Offset, Align);
	ApplyPlaybacks(Controller, InOutPOV, Offset, Align);
	if (bCinematicPruneRequested)
	{
		PruneCinematicPlaybacks();
	}
	if (!bClearRequested)
	{
		SubmitChannels(Controller, InOutPOV);
		// Focus UV must see all transforms/FOV in this modifier, independent of element order.
		SubmitPostProcessMaterials(Controller, InOutPOV);
	}
	const bool bBlockLook = FinishPlaybacks();
	SetLookBlocked(Controller, bBlockLook);
	bUpdating = false;
	if (bClearRequested)
	{
		Clear();
		return false;
	}
	if (Active.IsEmpty() && Pending.IsEmpty())
	{
		DisableModifier(true);
	}
	return false;
}

void UTerCameraModifier_ScreenEffect::DrawDebug(UCanvas* Canvas) const
{
	FDisplayDebugManager& Display = Canvas->DisplayDebugManager;
	Display.DrawString(TEXT("   Screen presentation:"));
	for (const FTerScreenEffectPlayback& Playback : Active)
	{
		Display.DrawString(FString::Printf(TEXT("      #%d %s library=%s"),
			Playback.Id, *Playback.EntryTag.ToString(), *GetNameSafe(Playback.Library)));
		if (Playback.bHasFocus)
		{
			Display.DrawString(FString::Printf(TEXT("         focus=(%.1f, %.1f, %.1f)"),
				Playback.FocusLocation.X, Playback.FocusLocation.Y, Playback.FocusLocation.Z));
		}
		else
		{
			Display.DrawString(TEXT("         focus=none"));
		}
		if (Playback.bHasImpactPoint)
		{
			Display.DrawString(FString::Printf(TEXT("         impact=(%.1f, %.1f, %.1f)"),
				Playback.ImpactPoint.X, Playback.ImpactPoint.Y, Playback.ImpactPoint.Z));
		}
		else
		{
			Display.DrawString(TEXT("         impact=none"));
		}
		for (const FTerScreenEffectState& State : Playback.Elements)
		{
			if (!State.bDone)
			{
				const TCHAR* Phase = TEXT("delayed");
				if (State.IsStopping())
				{
					Phase = TEXT("stopping");
				}
				else if (State.bStarted)
				{
					Phase = TEXT("playing");
				}
				Display.DrawString(FString::Printf(TEXT("         %s [%s] %s age=%.2f sample=%.2f weight=%.2f"),
					*GetNameSafe(State.Definition), *GetNameSafe(State.Definition ? State.Definition->GetTypedOuter<UTerScreenEffectLibrary>() : nullptr), Phase,
					State.Age, State.Sample, State.Weight));
			}
		}
	}
}

UTerScreenEffectChannel* UTerCameraModifier_ScreenEffect::FindOrCreateChannel(TSubclassOf<UTerScreenEffectChannel> Type)
{
	if (const TObjectPtr<UTerScreenEffectChannel>* Existing = Channels.Find(Type))
	{
		return Existing->Get();
	}

	UTerScreenEffectChannel* Channel = NewObject<UTerScreenEffectChannel>(this, Type);
	Channels.Add(Type, Channel);
	const int32 InsertIndex = SubmissionChannels.IndexOfByPredicate([Channel](const UTerScreenEffectChannel* Existing)
	{
		return Existing->GetSubmissionOrder() > Channel->GetSubmissionOrder();
	});
	if (InsertIndex == INDEX_NONE)
	{
		SubmissionChannels.Add(Channel);
	}
	else
	{
		SubmissionChannels.Insert(Channel, InsertIndex);
	}
	return Channel;
}

void UTerCameraModifier_ScreenEffect::SubmitChannels(APlayerController* Controller, FMinimalViewInfo& POV)
{
	FTerScreenEffectContext Context;
	Context.Camera = Cast<ATerPlayerCameraManager>(CameraOwner);
	Context.Runtime = this;
	Context.Controller = Controller;
	Context.POV = &POV;
	for (UTerScreenEffectChannel* Channel : SubmissionChannels)
	{
		Channel->Submit(Context);
	}
}
