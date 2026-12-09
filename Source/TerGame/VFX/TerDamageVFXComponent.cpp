#include "VFX/TerDamageVFXComponent.h"
#include "VFX/TerDamageVFXProfile.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"

UTerDamageVFXComponent::UTerDamageVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UTerDamageVFXComponent::Initialize(USkeletalMeshComponent* InMesh)
{
	Mesh = InMesh;
	RefreshPresentation();
}

int32 UTerDamageVFXComponent::FindSite(const FHitResult* Hit, int32 StageIndex, bool bSpreadToUnusedSites) const
{
	if (!Profile || !Mesh || !Profile->Stages.IsValidIndex(StageIndex)) return INDEX_NONE;
	const auto& AllowedSites = Profile->Stages[StageIndex].AllowedSiteIds;
	const EAIHitRegion Region = Hit ? UAIHurtboxComponent::GetHitRegion(*Hit) : EAIHitRegion::Unknown;
	const FVector Impact = Hit ? FVector(Hit->ImpactPoint) : Mesh->GetComponentLocation();
	const FTerDamageVFXState* Anchor = nullptr;
	if (bSpreadToUnusedSites)
	{
		for (const auto& State : States)
		{
			if (!Profile->Sites.IsValidIndex(State.SiteIndex) || !Profile->Stages.IsValidIndex(State.StageIndex)) continue;
			if (!Mesh->DoesSocketExist(Profile->Sites[State.SiteIndex].SocketName)) continue;
			if (!Anchor || Profile->Stages[State.StageIndex].HealthRatio < Profile->Stages[Anchor->StageIndex].HealthRatio) Anchor = &State;
		}
	}
	FVector Origin = Impact;
	if (Anchor)
	{
		const auto& Site = Profile->Sites[Anchor->SiteIndex];
		Origin = Mesh->GetSocketTransform(Site.SocketName).TransformPosition(Site.Offset.GetLocation());
	}
	int32 CandidateCount = 0;
	double FarthestDistance = -1.0;
	int32 Closest = INDEX_NONE, ClosestRegion = INDEX_NONE;
	double Distance = TNumericLimits<double>::Max(), RegionDistance = Distance;
	for (int32 Index = 0; Index < Profile->Sites.Num(); ++Index)
	{
		const FTerDamageVFXSite& Site = Profile->Sites[Index];
		if (!AllowedSites.IsEmpty() && !AllowedSites.Contains(Site.SiteId)) continue;
		if (Site.SocketName.IsNone() || !Mesh->DoesSocketExist(Site.SocketName)) continue;
		if (bSpreadToUnusedSites && States.ContainsByPredicate([Index](const auto& S) { return S.SiteIndex == Index; })) continue;
		const FVector Location = Mesh->GetSocketTransform(Site.SocketName).TransformPosition(Site.Offset.GetLocation());
		if (bSpreadToUnusedSites)
		{
			const double SpreadDistance = FVector::DistSquared(Origin, Location);
			++CandidateCount;
			if (Anchor ? SpreadDistance > FarthestDistance : FMath::RandRange(1, CandidateCount) == 1)
			{
				Closest = Index;
				FarthestDistance = SpreadDistance;
			}
			continue;
		}
		const double D = FVector::DistSquared(Impact, Location);
		if (D < Distance) { Closest = Index; Distance = D; }
		if (Region != EAIHitRegion::Unknown && Site.Region == Region && D < RegionDistance)
		{
			ClosestRegion = Index;
			RegionDistance = D;
		}
	}
	return Profile->bPreferHitRegion && ClosestRegion != INDEX_NONE ? ClosestRegion : Closest;
}

void UTerDamageVFXComponent::ProcessHealthDamage(float HealthBefore, float HealthAfter, float MaxHealth, const FHitResult* Hit)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	if (HealthAfter <= 0.0f)
	{
		bool bChanged = false;
		for (auto& State : States)
		{
			if (State.bOwnerDead) continue;
			State.bOwnerDead = true;
			bChanged = true;
		}
		if (bChanged) { RefreshPresentation(); GetOwner()->ForceNetUpdate(); }
		return;
	}
	if (!Profile || !Mesh || MaxHealth <= 0.0f || HealthAfter >= HealthBefore) return;
	const float Before = HealthBefore / MaxHealth, After = HealthAfter / MaxHealth;
	int32 SelectedStage = INDEX_NONE;
	for (int32 Index = 0; Index < Profile->Stages.Num(); ++Index)
	{
		const float Threshold = Profile->Stages[Index].HealthRatio;
		if (Before > Threshold && After <= Threshold && !ConsumedStages.Contains(Index))
		{
			ConsumedStages.Add(Index);
			if (SelectedStage == INDEX_NONE || Threshold < Profile->Stages[SelectedStage].HealthRatio) SelectedStage = Index;
		}
	}
	if (SelectedStage == INDEX_NONE) return;
	const auto& Stage = Profile->Stages[SelectedStage];
	TArray<int32, TInlineAllocator<4>> SelectedSites;
	if (Stage.RandomSiteCount > 0)
	{
		TArray<int32, TInlineAllocator<4>> Candidates;
		for (int32 Index = 0; Index < Profile->Sites.Num(); ++Index)
		{
			const auto& Site = Profile->Sites[Index];
			if (!Stage.AllowedSiteIds.IsEmpty() && !Stage.AllowedSiteIds.Contains(Site.SiteId)) continue;
			if (Site.SocketName.IsNone() || !Mesh->DoesSocketExist(Site.SocketName)) continue;
			if (States.ContainsByPredicate([Index](const auto& S) { return S.SiteIndex == Index; })) continue;
			Candidates.Add(Index);
		}
		while (SelectedSites.Num() < Stage.RandomSiteCount && !Candidates.IsEmpty())
		{
			int32 Pick = FMath::RandHelper(Candidates.Num());
			if (Stage.bSpreadToUnusedSites && !SelectedSites.IsEmpty())
			{
				double FarthestDistance = -1.0;
				for (int32 Candidate = 0; Candidate < Candidates.Num(); ++Candidate)
				{
					const auto& Site = Profile->Sites[Candidates[Candidate]];
					const FVector Location = Mesh->GetSocketTransform(Site.SocketName).TransformPosition(Site.Offset.GetLocation());
					double NearestDistance = TNumericLimits<double>::Max();
					for (const int32 Selected : SelectedSites)
					{
						const auto& Other = Profile->Sites[Selected];
						const FVector OtherLocation = Mesh->GetSocketTransform(Other.SocketName).TransformPosition(Other.Offset.GetLocation());
						NearestDistance = FMath::Min(NearestDistance, FVector::DistSquared(Location, OtherLocation));
					}
					if (NearestDistance > FarthestDistance)
					{
						FarthestDistance = NearestDistance;
						Pick = Candidate;
					}
				}
			}
			SelectedSites.Add(Candidates[Pick]);
			Candidates.RemoveAtSwap(Pick);
		}
	}
	else
	{
		int32 SiteIndex = FindSite(Hit, SelectedStage, Stage.bSpreadToUnusedSites);
		if (SiteIndex == INDEX_NONE && Stage.bSpreadToUnusedSites) SiteIndex = FindSite(Hit, SelectedStage);
		if (SiteIndex != INDEX_NONE) SelectedSites.Add(SiteIndex);
	}
	bool bChanged = false;
	for (const int32 SiteIndex : SelectedSites)
	{
		FTerDamageVFXState* State = States.FindByPredicate([SiteIndex](const auto& S) { return S.SiteIndex == SiteIndex; });
		if (!State)
		{
			State = &States.AddDefaulted_GetRef();
			State->SiteIndex = SiteIndex;
		}
		if (State->StageIndex == INDEX_NONE || Stage.HealthRatio < Profile->Stages[State->StageIndex].HealthRatio)
		{
			State->StageIndex = SelectedStage;
			bChanged = true;
		}
	}
	if (bChanged)
	{
		RefreshPresentation();
		GetOwner()->ForceNetUpdate();
	}
}

void UTerDamageVFXComponent::ResetDamageVFX()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	States.Reset();
	ConsumedStages.Reset();
	ClearPresentation(false);
	GetOwner()->ForceNetUpdate();
}

void UTerDamageVFXComponent::OnRep_States() { RefreshPresentation(); }

void UTerDamageVFXComponent::RefreshPresentation()
{
	if (!Profile || !Mesh || GetNetMode() == NM_DedicatedServer) return;
	for (int32 Index = Presentation.Num() - 1; Index >= 0; --Index)
	{
		const auto& Rendered = Presentation[Index];
		const auto* State = States.FindByPredicate([&Rendered](const auto& S)
		{
			return S.SiteIndex == Rendered.SiteIndex && S.StageIndex == Rendered.StageIndex;
		});
		if (State)
		{
			if (State->bOwnerDead && Profile->Stages.IsValidIndex(State->StageIndex))
			{
				for (UNiagaraComponent* Effect : Rendered.Effects)
				{
					if (!IsValid(Effect)) continue;
					const auto* Layer = Profile->Stages[State->StageIndex].Layers.FindByPredicate([Effect](const auto& L)
					{
						return L.DeathSystem && L.DeathSystem != L.System && Effect->GetAsset() == L.System;
					});
					if (!Layer) continue;
					Effect->SetAsset(Layer->DeathSystem);
					for (const auto& Parameter : Layer->FloatParameters) Effect->SetVariableFloat(Parameter.Key, Parameter.Value);
					for (const auto& Parameter : Layer->ColorParameters) Effect->SetVariableLinearColor(Parameter.Key, Parameter.Value);
					Effect->Activate(true);
				}
			}
			continue;
		}
		for (UNiagaraComponent* Effect : Rendered.Effects)
		{
			if (IsValid(Effect)) { Effect->SetAutoDestroy(true); Effect->Deactivate(); }
		}
		Presentation.RemoveAt(Index);
	}
	for (const auto& State : States)
	{
		if (!Profile->Sites.IsValidIndex(State.SiteIndex) || !Profile->Stages.IsValidIndex(State.StageIndex)) continue;
		if (Presentation.ContainsByPredicate([&State](const auto& R) { return R.SiteIndex == State.SiteIndex && R.StageIndex == State.StageIndex; })) continue;
		const auto& Site = Profile->Sites[State.SiteIndex];
		if (!Mesh->DoesSocketExist(Site.SocketName)) continue;
		auto& Rendered = Presentation.AddDefaulted_GetRef();
		Rendered.SiteIndex = State.SiteIndex;
		Rendered.StageIndex = State.StageIndex;
		for (const auto& Layer : Profile->Stages[State.StageIndex].Layers)
		{
			UNiagaraSystem* System = State.bOwnerDead && Layer.DeathSystem ? Layer.DeathSystem.Get() : Layer.System.Get();
			if (!System) continue;
			const FTransform Transform = Layer.Offset * Site.Offset;
			UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAttached(System, Mesh, Site.SocketName,
				Transform.GetLocation(), Transform.Rotator(), EAttachLocation::KeepRelativeOffset, false, false, ENCPoolMethod::None, false);
			if (!Effect) continue;
			Effect->SetRelativeScale3D(Transform.GetScale3D());
			for (const auto& Parameter : Layer.FloatParameters) Effect->SetVariableFloat(Parameter.Key, Parameter.Value);
			for (const auto& Parameter : Layer.ColorParameters) Effect->SetVariableLinearColor(Parameter.Key, Parameter.Value);
			Effect->Activate(true);
			Rendered.Effects.Add(Effect);
		}
	}
}

void UTerDamageVFXComponent::ClearPresentation(bool bImmediate)
{
	for (auto& Rendered : Presentation)
	{
		for (UNiagaraComponent* Effect : Rendered.Effects)
		{
			if (!IsValid(Effect)) continue;
			if (bImmediate) Effect->DestroyComponent();
			else { Effect->SetAutoDestroy(true); Effect->Deactivate(); }
		}
	}
	Presentation.Reset();
}

void UTerDamageVFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearPresentation(true);
	Super::EndPlay(EndPlayReason);
}

void UTerDamageVFXComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTerDamageVFXComponent, States);
}
