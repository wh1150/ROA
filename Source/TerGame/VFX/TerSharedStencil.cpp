#include "VFX/TerSharedStencil.h"

#include "Components/PrimitiveComponent.h"
#include "UObject/UObjectIterator.h"

namespace TerSharedStencil
{
	struct FLease
	{
		int32 Stencil = 0;
		int32 References = 0;
		int32 PreviousStencil = 0;
		ERendererStencilMask PreviousWriteMask = ERendererStencilMask::ERSM_Default;
		bool bPreviousCustomDepth = false;
	};

	static TMap<TWeakObjectPtr<UPrimitiveComponent>, FLease> Leases;

	TBitArray<> CollectOccupied(const UWorld* World)
	{
		TBitArray<> Occupied(false, 256);
		Occupied[0] = true;
		Occupied[255] = true;
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && It->bRenderCustomDepth)
			{
				Occupied[FMath::Clamp(It->CustomDepthStencilValue, 0, 255)] = true;
			}
		}
		for (auto It = Leases.CreateIterator(); It; ++It)
		{
			const UPrimitiveComponent* Component = It.Key().Get();
			if (!Component)
			{
				It.RemoveCurrent();
			}
			else if (Component->GetWorld() == World)
			{
				Occupied[It.Value().Stencil] = true;
			}
		}
		return Occupied;
	}

	int32 Acquire(UPrimitiveComponent* Component, TBitArray<>* Occupied)
	{
		if (!IsValid(Component) || !Component->GetWorld()) return 0;
		if (FLease* Lease = Leases.Find(Component))
		{
			++Lease->References;
			return Lease->Stencil;
		}

		TBitArray<> LocalOccupied;
		if (!Occupied)
		{
			LocalOccupied = CollectOccupied(Component->GetWorld());
			Occupied = &LocalOccupied;
		}
		for (int32 Stencil = 254; Stencil > 0; --Stencil)
		{
			if ((*Occupied)[Stencil]) continue;
			(*Occupied)[Stencil] = true;
			FLease& Lease = Leases.Add(Component);
			Lease.Stencil = Stencil;
			Lease.References = 1;
			Lease.PreviousStencil = Component->CustomDepthStencilValue;
			Lease.PreviousWriteMask = Component->CustomDepthStencilWriteMask;
			Lease.bPreviousCustomDepth = Component->bRenderCustomDepth != 0;
			Component->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_Default);
			Component->SetCustomDepthStencilValue(Stencil);
			Component->SetRenderCustomDepth(true);
			return Stencil;
		}
		return 0;
	}

	void Release(TWeakObjectPtr<UPrimitiveComponent> Component)
	{
		FLease* Lease = Leases.Find(Component);
		if (!Lease || --Lease->References > 0) return;

		if (UPrimitiveComponent* Mesh = Component.Get(); Mesh
			&& Mesh->CustomDepthStencilValue == Lease->Stencil
			&& Mesh->CustomDepthStencilWriteMask == ERendererStencilMask::ERSM_Default)
		{
			Mesh->SetCustomDepthStencilValue(Lease->PreviousStencil);
			Mesh->SetCustomDepthStencilWriteMask(Lease->PreviousWriteMask);
			Mesh->SetRenderCustomDepth(Lease->bPreviousCustomDepth);
		}
		Leases.Remove(Component);
	}
}
