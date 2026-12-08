#include "Map/TerSlumUtilities.h"
#include "Map/TerPoleActor.h"
#include "Map/TerShantyHouse.h"
#include "Map/TerSplineActor.h"
#include "Components/SplineComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SplineMeshComponent.h"
#include "EngineUtils.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

namespace TerSlumUtilities
{
	void RefreshHousePowerDrop(ATerShantyHouse* House, bool bMarkDirty)
	{
		if (!IsValid(House) || House->IsTemplate() || !House->GetWorld() || !House->GetRootComponent()) { return; }
		static const FName DropTag(TEXT("ShantyPowerDrop"));
#if WITH_EDITOR
		// Destroying components calls Modify() on the house, which dirties its package. Refreshes that are not a
		// user edit (load, Blueprint recompile, deferred construction) must leave a clean package clean.
		UPackage* Package = House->GetPackage();
		const bool bRestoreClean = !bMarkDirty && Package && !Package->IsDirty();
		ON_SCOPE_EXIT { if (bRestoreClean) { Package->SetDirtyFlag(false); } };
#endif
		TArray<USplineMeshComponent*> Old;
		{
			TInlineComponentArray<USplineMeshComponent*> All(House);
			for (USplineMeshComponent* C : All) { if (C->ComponentHasTag(DropTag)) { Old.Add(C); } }
		}
		auto Commit = [House, bMarkDirty]()
		{
#if WITH_EDITOR
			if (bMarkDirty && !House->GetWorld()->IsGameWorld()) { House->MarkPackageDirty(); }
#endif
		};
		auto ClearOld = [&Old, &Commit]()
		{
			if (Old.Num() == 0) { return; }
			for (USplineMeshComponent* C : Old) { C->DestroyComponent(); }
			Old.Reset();
			Commit();
		};
		const USceneComponent* Anchor = Cast<USceneComponent>(House->FindComponentByTag(USceneComponent::StaticClass(), TEXT("ShantyDropWire")));
		if (!Anchor) { ClearOld(); return; }
		const FVector Start = Anchor->GetComponentLocation();
		ATerSplineActor* Nearest = nullptr;
		FVector End = FVector::ZeroVector;
		double Best = TNumericLimits<double>::Max();
		int32 NearestNode = 0;
		// Poles tagged NoServiceDrop (transmission towers) carry no house drops: their sockets are never a drop end.
		static const FName NoDropTag(TEXT("NoServiceDrop"));
		TArray<FVector> NoDropSockets;
		for (TActorIterator<ATerPoleActor> It(House->GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(NoDropTag))
			{
				for (const UTerCableSocketComponent* S : It->GetCableSockets()) { NoDropSockets.Add(S->GetComponentLocation()); }
				NoDropSockets.Add(It->GetActorLocation());
			}
		}
		for (TActorIterator<ATerSplineActor> It(House->GetWorld()); It; ++It)
		{
			ATerSplineActor* Line = *It;
			if (!IsValid(Line) || Line->IsTemplate() || !Line->Spline) { continue; }
			bool bPowerLine = false;
			for (const UClass* Class = Line->GetClass(); Class; Class = Class->GetSuperClass())
			{
				if (Class->GetName().StartsWith(TEXT("BP_PowerLine"))) { bPowerLine = true; break; }
			}
			if (!bPowerLine) { continue; }
			for (int32 Node = 0; Node < Line->Spline->GetNumberOfSplinePoints(); ++Node)
			{
				TArray<int32> Indices;
				TArray<FVector> Points;
				Line->GetNodeSockets(Node, Indices, Points);
				for (const FVector& Local : Points)
				{
					const FVector World = Line->GetActorTransform().TransformPosition(Local);
					if (NoDropSockets.ContainsByPredicate([&World](const FVector& P) { return FVector::DistSquared(P, World) < 1.0; })) { continue; }
					const double Distance = FVector::DistSquared(Start, World);
					if (Distance < Best) { Best = Distance; End = World; Nearest = Line; NearestNode = Node; }
				}
			}
		}
		if (!Nearest || Best < 1) { ClearOld(); return; }
		FTerSplineSegmentStyle Style = Nearest->GetSegmentStyle(FMath::Max(0, NearestNode - 1));
		for (const FTerCableVariant& Variant : Nearest->CableVariants)
		{
			if (Variant.Weight > 0 && Variant.Mesh)
			{
				Style.Mesh = Variant.Mesh; Style.Material = Variant.Material; Style.ForwardAxis = Variant.ForwardAxis;
				Style.CrossScale = Variant.CrossScale; Style.TargetPieceLength = Variant.TargetPieceLength;
				Style.SagRatio = (Variant.SagRatioMin + Variant.SagRatioMax) * 0.5f; Style.MinSag = Variant.MinSag;
				break;
			}
		}
		if (!Style.Mesh) { ClearOld(); return; }
		const FVector Delta = End - Start;
		double Drop = FMath::Max(double(Style.MinSag), double(Style.SagRatio) * Delta.Size());
		if (const UBoxComponent* Bounds = Cast<UBoxComponent>(House->FindComponentByTag(UBoxComponent::StaticClass(), TEXT("ShantyBounds"))))
		{
			// Long service spans must not dip through the floor of the house's lot.
			const double Floor = Bounds->GetComponentLocation().Z - Bounds->GetScaledBoxExtent().Z;
			const double AvailableDrop = FMath::Max(0.0, FMath::Min(Start.Z, End.Z) - Floor - 150.0);
			Drop = FMath::Min(Drop, AvailableDrop);
		}
		// Service drops use fewer sections than the pole bundles; each section uses the same analytic sag curve.
		const double PieceLength = FMath::Max(2000.0, double(Style.TargetPieceLength));
		const int32 Pieces = FMath::Max(1, FMath::CeilToInt(Delta.Size() / PieceLength));
		const FTransform Transform = House->GetActorTransform();
		auto Position = [&](double T) { return Transform.InverseTransformPosition(Start + Delta * T - FVector(0, 0, 4 * Drop * T * (1 - T))); };
		auto Tangent = [&](double T) { return Transform.InverseTransformVector(Delta - FVector(0, 0, 4 * Drop * (1 - 2 * T))) / Pieces; };
		// Keep the existing pieces when they already describe this cable: rebuilding them would only
		// churn component names and float noise, and dirty the house package on every map load.
		if (Old.Num() == Pieces)
		{
			// Loaded components do not keep their creation order, so match each piece against any unused one.
			constexpr double Tolerance = 0.5;
			TArray<bool> Used;
			Used.Init(false, Old.Num());
			bool bSame = true;
			for (int32 I = 0; I < Pieces && bSame; ++I)
			{
				const double T0 = double(I) / Pieces, T1 = double(I + 1) / Pieces;
				const FVector P0(Position(T0)), P1(Position(T1)), V0(Tangent(T0)), V1(Tangent(T1));
				bSame = false;
				for (int32 J = 0; J < Old.Num(); ++J)
				{
					const USplineMeshComponent* C = Old[J];
					if (!Used[J] && C->GetStaticMesh() == Style.Mesh && C->ComponentHasTag(Nearest->GetFName())
						&& (!Style.Material || C->GetMaterial(0) == Style.Material)
						&& C->GetStartPosition().Equals(P0, Tolerance) && C->GetEndPosition().Equals(P1, Tolerance)
						&& C->GetStartTangent().Equals(V0, Tolerance) && C->GetEndTangent().Equals(V1, Tolerance))
					{
						Used[J] = true;
						bSame = true;
						break;
					}
				}
			}
			if (bSame) { return; }
		}
		for (USplineMeshComponent* C : Old) { C->DestroyComponent(); }
		Old.Reset();
		for (int32 I = 0; I < Pieces; ++I)
		{
			const double T0 = double(I) / Pieces, T1 = double(I + 1) / Pieces;
			USplineMeshComponent* C = NewObject<USplineMeshComponent>(House, NAME_None, RF_Transactional);
			C->CreationMethod = EComponentCreationMethod::UserConstructionScript;
			House->BlueprintCreatedComponents.AddUnique(C);  // saved with the house: cooked levels do not rerun construction
			C->ComponentTags.Add(TEXT("TerShantyGenerated")); C->ComponentTags.Add(DropTag); C->ComponentTags.Add(Nearest->GetFName());
			C->SetMobility(EComponentMobility::Static); C->SetupAttachment(House->GetRootComponent());
			C->SetStaticMesh(Style.Mesh); C->SetForwardAxis(Style.ForwardAxis, false);
			C->SetStartAndEnd(Position(T0), Tangent(T0), Position(T1), Tangent(T1), false);
			C->SetStartScale(Style.CrossScale, false); C->SetEndScale(Style.CrossScale, false);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetbNeverNeedsCookedCollisionData(true);
			C->SetCanEverAffectNavigation(false); C->SetCastShadow(House->bCastShadow);
			if (Style.Material) { C->SetMaterial(0, Style.Material); }
			C->RegisterComponent();
		}
		Commit();
	}
}
