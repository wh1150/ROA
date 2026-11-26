#include "UI/TargetInfo/TerTargetInfoWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/PlayerController.h"
#include "UI/TargetInfo/TerTargetInfoProfile.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

namespace TerTargetArmorLayout
{
    bool ClipSegmentToBox(const FVector2D& Start, const FVector2D& End, const FBox2D& Box, double& Exit)
    {
        if (!Box.bIsValid) return false;
        const FVector2D Delta = End - Start;
        double Entry = 0.0;
        Exit = 1.0;
        for (int32 Axis = 0; Axis < 2; ++Axis)
        {
            if (FMath::Abs(Delta[Axis]) <= UE_SMALL_NUMBER)
            {
                if (Start[Axis] < Box.Min[Axis] || Start[Axis] > Box.Max[Axis]) return false;
                continue;
            }
            const double A = (Box.Min[Axis] - Start[Axis]) / Delta[Axis];
            const double B = (Box.Max[Axis] - Start[Axis]) / Delta[Axis];
            Entry = FMath::Max(Entry, FMath::Min(A, B));
            Exit = FMath::Min(Exit, FMath::Max(A, B));
            if (Exit < Entry) return false;
        }
        return true;
    }

    // 3D 꺾임점: 본에서 몸체 중심 반대쪽(수평 방사 방향)으로 몸체 수평 반경 x Reach만큼 나가고,
    // 몸체 중심 높이에서 멀어지는 쪽(LiftSign=1) 또는 가까워지는 쪽(-1)으로 반높이 x Lift만큼 띄운 월드 위치. 이 점을 화면에 투영한 방향이
    // 리드라인 첫 구간의 방향이라 원근에 따라 3D로 꺾여 보인다. 실패하면 영벡터를 돌려준다.
    FVector2D ProjectLeaderElbow(const APlayerController& Player, const FVector& Bone, const FBox& Body,
        const FRotator& ViewRotation, const FTerTargetInfoScanSequence& Sequence, const FVector2D& BoneScreen,
        const FVector2D& PixelToLocal, double LiftSign, double& OutDistance)
    {
        OutDistance = 0.0;
        if (!Body.IsValid) return FVector2D::ZeroVector;
        const FVector Center = Body.GetCenter();
        const FVector Extent = Body.GetExtent();
        FVector Radial = Bone - Center;
        Radial.Z = 0.0;
        if (!Radial.Normalize())
        {
            Radial = FRotationMatrix(ViewRotation).GetScaledAxis(EAxis::Y);
        }
        const FVector Elbow = Bone
            + Radial * (FMath::Max(Extent.X, Extent.Y) * FMath::Max(0.05f, Sequence.ArmorLeaderReach))
            + FVector::UpVector * (Extent.Z * Sequence.ArmorLeaderLift * LiftSign * (Bone.Z >= Center.Z ? 1.0 : -1.0));
        FVector2D ElbowPixels;
        if (!Player.ProjectWorldLocationToScreen(Elbow, ElbowPixels, false)) return FVector2D::ZeroVector;
        const FVector2D Delta = ElbowPixels * PixelToLocal - BoneScreen;
        if (Delta.IsNearlyZero()) return FVector2D::ZeroVector;
        OutDistance = Delta.Size();
        return Delta / OutDistance;
    }

    // 두 선분이 서로 내부에서 교차하면 true. 끝점이 닿기만 하는 경우는 제외한다.
    bool SegmentsIntersect(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
    {
        const auto Cross = [](const FVector2D& O, const FVector2D& P, const FVector2D& Q)
        {
            return (P.X - O.X) * (Q.Y - O.Y) - (P.Y - O.Y) * (Q.X - O.X);
        };
        const double D1 = Cross(C, D, A);
        const double D2 = Cross(C, D, B);
        const double D3 = Cross(A, B, C);
        const double D4 = Cross(A, B, D);
        constexpr double Epsilon = 1e-6;
        return ((D1 > Epsilon && D2 < -Epsilon) || (D1 < -Epsilon && D2 > Epsilon))
            && ((D3 > Epsilon && D4 < -Epsilon) || (D3 < -Epsilon && D4 > Epsilon));
    }
}

void UTerTargetInfoWidget::UpdateArmorScreenOrder(const FGeometry& Geometry, float DeltaTime,
    const FTerTargetInfoScanSequence& Sequence)
{
    if (OrderedArmorScratch.IsEmpty()) return;
    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    APlayerController* Player = GetOwningPlayer();
    const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(this);
    if (!Target || !Player || Viewport.GetMin() <= 0.0) return;

    const FVector2D PixelToLocal = Geometry.GetLocalSize() / Viewport;
    FVector ViewLocation;
    FRotator ViewRotation;
    Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
    const FVector ViewForward = ViewRotation.Vector();
    const FVector TargetCenter = TargetWorldBounds.IsValid ? TargetWorldBounds.GetCenter() : ViewLocation;
    const double DepthScale = TargetWorldBounds.IsValid
        ? FMath::Max(1.0, FVector::DotProduct(TargetWorldBounds.GetExtent(), ViewForward.GetAbs())) : 1.0;
    bool bHasActiveRoute = false;
    for (UTerTargetInfoWidget* Armor : OrderedArmorScratch)
    {
        Armor->ArmorLeaderAnchor.Reset();
        Armor->ArmorLeaderDirection = FVector2D::ZeroVector;
        Armor->ArmorLeaderElbowDistance = 0.0;
        Armor->ArmorLeaderAltDirection = FVector2D::ZeroVector;
        Armor->ArmorLeaderAltElbowDistance = 0.0;
        Armor->ArmorDepthWeight = 0.0;
        if (UTerArmorInfoViewModel* Model = Target->ArmorViewModels[Armor->ArmorIndex].Get())
        {
            if (Armor->ArmorDockPhase != EArmorDockPhase::Leader
                && Model->EntryId != Target->SelectedArmorEntryId)
            {
                continue;
            }
            bHasActiveRoute = true;
            // 기준점은 지정 본(HUD 리드라인 소켓). 소켓을 비운 파츠는 코너스캔(허트박스 바운드) 중심을 쓴다.
            FVector Location;
            FVector2D Pixels;
            bool bHasSocket = Model->TryGetLeaderWorldLocation(Location);
            FVector BoundsMin, BoundsMax;
            if (!bHasSocket && Model->GetWorldBounds(BoundsMin, BoundsMax))
            {
                Location = (BoundsMin + BoundsMax) * 0.5;
            }
            else if (!bHasSocket)
            {
                continue;
            }
            if (Player->ProjectWorldLocationToScreen(Location, Pixels, false))
            {
                Armor->ArmorLeaderAnchor = !bHasSocket && Armor->ArmorLeaderClipBounds.bIsValid
                    ? Armor->ArmorLeaderClipBounds.GetCenter() : Pixels * PixelToLocal;
                Armor->ArmorLeaderDirection = TerTargetArmorLayout::ProjectLeaderElbow(*Player, Location,
                    TargetWorldBounds, ViewRotation, Sequence, Armor->ArmorLeaderAnchor.GetValue(), PixelToLocal,
                    1.0, Armor->ArmorLeaderElbowDistance);
                Armor->ArmorLeaderAltDirection = TerTargetArmorLayout::ProjectLeaderElbow(*Player, Location,
                    TargetWorldBounds, ViewRotation, Sequence, Armor->ArmorLeaderAnchor.GetValue(), PixelToLocal,
                    -1.0, Armor->ArmorLeaderAltElbowDistance);
                if (Armor->ArmorLeaderDirection.IsNearlyZero())
                {
                    // 몸체 정보가 없거나 투영에 실패하면 화면에서 몸체 중심 반대쪽으로 뻗는다.
                    const FVector2D Away = Armor->ArmorLeaderAnchor.GetValue() - ScreenBounds.GetCenter();
                    Armor->ArmorLeaderDirection = Away.IsNearlyZero() ? FVector2D(1.0, 0.0) : Away.GetSafeNormal();
                    Armor->ArmorLeaderElbowDistance = ScreenBounds.GetExtent().Size() * 0.5;
                }
                if (TargetWorldBounds.IsValid)
                {
                    Armor->ArmorDepthWeight = FMath::Clamp(FVector::DotProduct(TargetCenter - Location, ViewForward)
                        / DepthScale, -1.0, 1.0);
                }
            }
        }
    }

    if (bArmorOrderCaptured && !bHasActiveRoute) return;
    ArmorReorderElapsed += FMath::Max(0.0f, DeltaTime);
    if (bArmorOrderCaptured && ArmorReorderElapsed < FMath::Max(0.01f, Sequence.ArmorReorderInterval))
    {
        return;
    }
    ArmorReorderElapsed = 0.0f;
    bArmorOrderUpdated = true;
    const FVector2D ScreenCenter = ScreenBounds.GetCenter();
    const FVector2D ReferenceExtent = ScreenBounds.GetExtent().ComponentMax(FVector2D(1.0));
    for (UTerTargetInfoWidget* Armor : OrderedArmorScratch)
    {
        Armor->ArmorOrderAnchor = Armor->ArmorLeaderAnchor.Get(
            FVector2D(TNumericLimits<double>::Max(), TNumericLimits<double>::Max()));
        const FVector2D Offset = (Armor->ArmorLeaderAnchor.Get(ScreenCenter) - ScreenCenter) / ReferenceExtent;
        Armor->ArmorPlacementWeight = FVector2D(Offset.X * 3.0, Offset.Y * 2.0 + Armor->ArmorDepthWeight);
    }
    const auto ScreenOrder = [](const UTerTargetInfoWidget& A, const UTerTargetInfoWidget& B)
    {
        if (A.ArmorOrderAnchor.Y != B.ArmorOrderAnchor.Y) return A.ArmorOrderAnchor.Y < B.ArmorOrderAnchor.Y;
        if (A.ArmorOrderAnchor.X != B.ArmorOrderAnchor.X) return A.ArmorOrderAnchor.X < B.ArmorOrderAnchor.X;
        return A.ArmorIndex < B.ArmorIndex;
    };
    const bool bCaptureInitialOrder = !bArmorOrderCaptured;
    if (bCaptureInitialOrder)
    {
        ArmorWidgets.Sort(ScreenOrder);
        for (UTerTargetInfoWidget* Armor : ArmorWidgets)
        {
            Armor->ArmorDockOrder = NextArmorDockOrder++;
        }
        bArmorOrderCaptured = true;
    }

    const auto PlacementOrder = [&ScreenOrder](const UTerTargetInfoWidget& A, const UTerTargetInfoWidget& B)
    {
        const double WeightA = A.ArmorPlacementWeight.GetAbs().X + A.ArmorPlacementWeight.GetAbs().Y;
        const double WeightB = B.ArmorPlacementWeight.GetAbs().X + B.ArmorPlacementWeight.GetAbs().Y;
        return WeightA == WeightB ? ScreenOrder(A, B) : WeightA > WeightB;
    };
    ArmorWidgets.Sort(PlacementOrder);
    OrderedArmorScratch.Sort(PlacementOrder);
    if (bCaptureInitialOrder)
    {
        for (int32 Index = 0; Index < ArmorWidgets.Num(); ++Index)
        {
            ArmorWidgets[Index]->ArmorStartDelay = Index * Sequence.ArmorStartInterval;
        }
    }
}

void UTerTargetInfoWidget::UpdateArmorLeaderLayout(const FGeometry& Geometry,
    const FTerTargetInfoScanSequence& Sequence)
{
    for (UTerTargetInfoWidget* Armor : OrderedArmorScratch)
    {
        Armor->ArmorLeaderGoal.Reset();
    }
    const FVector2D HUDSize = Geometry.GetLocalSize();
    if (!ScreenBounds.bIsValid || HUDSize.GetMin() <= 0.0) return;

    const FBox2D Body = ScreenBounds;
    const double Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const double Gap = FMath::Max(0.0f, Sequence.ArmorLeaderGap) / Scale;
    ArmorLeaderDebugGap = Gap;
    const double RowGap = FMath::Max(0.0f, Sequence.ArmorLeaderRowGap) / Scale;
    const double Landing = FMath::Max(0.0f, Sequence.ArmorLeaderLanding) / Scale;
    const double MinLength = FMath::Max(1.0f, Sequence.ArmorLeaderMinLength) / Scale;

    TArray<UTerTargetInfoWidget*>& Members = ArmorLeaderLayoutScratch;
    Members.Reset();
    FVector2D DefaultSize = FVector2D::ZeroVector;
    for (UTerTargetInfoWidget* Armor : OrderedArmorScratch)
    {
        if (!Armor->InfoPanel || Armor->ArmorDockPhase != EArmorDockPhase::Leader
            || !Armor->ArmorLeaderAnchor.IsSet() || Armor->ArmorLeaderDirection.IsNearlyZero()) continue;
        DefaultSize = DefaultSize.ComponentMax(Armor->InfoPanel->GetDesiredSize());
        Members.Add(Armor);
    }
    if (Members.IsEmpty() || DefaultSize.IsNearlyZero()) return;

    // 좌우는 3D 리드라인이 화면에서 뻗는 방향으로 정한다. 거의 수직이면 몸체 중심 기준, 그래도 애매하면 적은 쪽.
    // 재정렬 주기에만 다시 정해 패널이 몸체를 가로질러 오가지 않게 한다.
    const bool bReassign = bArmorOrderUpdated;
    const double CenterTolerance = Body.GetExtent().X * 0.1;
    int32 SideCounts[2] = { 0, 0 };
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        for (UTerTargetInfoWidget* Armor : Members)
        {
            const double DirectionX = Armor->ArmorLeaderDirection.X;
            const double OffsetX = Armor->ArmorLeaderAnchor->X - Body.GetCenter().X;
            const bool bAmbiguous = FMath::Abs(DirectionX) < 0.15 && FMath::Abs(OffsetX) <= CenterTolerance;
            const bool bKeep = Armor->ArmorLeaderSide != 0 && !bReassign;
            if (Pass == 0 && (bKeep || !bAmbiguous))
            {
                if (!bKeep)
                {
                    Armor->ArmorLeaderSide = FMath::Abs(DirectionX) >= 0.15
                        ? (DirectionX < 0.0 ? -1 : 1) : (OffsetX < 0.0 ? -1 : 1);
                }
                ++SideCounts[Armor->ArmorLeaderSide > 0 ? 1 : 0];
            }
            else if (Pass == 1 && !bKeep && bAmbiguous)
            {
                Armor->ArmorLeaderSide = SideCounts[0] <= SideCounts[1] ? -1 : 1;
                ++SideCounts[Armor->ArmorLeaderSide > 0 ? 1 : 0];
            }
        }
    }

    // 패널이 덮으면 안 되는 화면 요소: 표시 중인 파츠 코너스캔, 체력 패널, 이미 합류한 아머 행.
    TArray<FBox2D>& Blocks = ArmorLeaderBlockScratch;
    Blocks.Reset();
    for (const UTerTargetInfoWidget* Armor : OrderedArmorScratch)
    {
        if (Armor->ArmorDockPhase == EArmorDockPhase::Leader && Armor->ArmorLeaderClipBounds.bIsValid)
        {
            Blocks.Add(Armor->ArmorLeaderClipBounds);
        }
    }
    const int32 FirstPanelBlock = Blocks.Num();
    if (UsesBossHealthPanel())
    {
        Blocks.Add(GetBossHealthPanelBounds(Geometry));
    }
    else if (InfoPanel && InfoPanel->IsVisible())
    {
        const FVector2D Min = GetInfoPanelPosition(Geometry);
        Blocks.Add(FBox2D(Min, Min + InfoPanel->GetDesiredSize()));
    }
    for (const UTerTargetInfoWidget* Armor : ArmorWidgets)
    {
        if (IsValid(Armor) && Armor->ArmorDockPhase != EArmorDockPhase::Leader
            && Armor->InfoPanel && Armor->InfoPanel->IsVisible())
        {
            const FVector2D Min = Armor->GetInfoPanelPosition(Geometry);
            Blocks.Add(FBox2D(Min, Min + Armor->InfoPanel->GetDesiredSize()));
        }
    }

    // 놓인 패널과 그 리드라인. 이후 패널은 이것들과 겹치거나 교차하지 않는 자리만 받는다.
    struct FPlacedLeader
    {
        FBox2D Panel = FBox2D(ForceInit);
        FVector2D Start = FVector2D::ZeroVector; // 코너스캔을 빠져나온 지점
        FVector2D Bend = FVector2D::ZeroVector;
        FVector2D Connection = FVector2D::ZeroVector;
    };
    TArray<FPlacedLeader, TInlineAllocator<8>> Placed;
    TArray<UTerTargetInfoWidget*, TInlineAllocator<8>> SideMembers;
    TArray<double, TInlineAllocator<64>> CandidateYs;
    const double BottomLimit = HUDSize.Y - Gap;
    const double FarDistance = HUDSize.Size() * 2.0;
    const FVector2D Inset(0.5);
    const auto Expand = [RowGap](const FBox2D& Box) { return FBox2D(Box.Min - FVector2D(RowGap), Box.Max + FVector2D(RowGap)); };
    const auto SegmentHitsBox = [&Inset](const FVector2D& A, const FVector2D& B, const FBox2D& Box)
    {
        double Exit = 0.0;
        return Box.bIsValid && TerTargetArmorLayout::ClipSegmentToBox(A, B, FBox2D(Box.Min + Inset, Box.Max - Inset), Exit);
    };

    for (const int8 Side : { int8(-1), int8(1) })
    {
        SideMembers.Reset();
        bool bHasRanks = !bReassign;
        for (UTerTargetInfoWidget* Armor : Members)
        {
            if (Armor->ArmorLeaderSide != Side) continue;
            SideMembers.Add(Armor);
            bHasRanks &= Armor->ArmorLeaderRank != INDEX_NONE;
        }
        // 이전 순서를 유지하고, 처음이면 3D 꺾임점이 높은 파츠부터 자리를 고른다.
        SideMembers.Sort([bHasRanks](const UTerTargetInfoWidget& A, const UTerTargetInfoWidget& B)
        {
            if (bHasRanks && A.ArmorLeaderRank != B.ArmorLeaderRank) return A.ArmorLeaderRank < B.ArmorLeaderRank;
            const double ElbowA = A.ArmorLeaderAnchor->Y + A.ArmorLeaderDirection.Y * A.ArmorLeaderElbowDistance;
            const double ElbowB = B.ArmorLeaderAnchor->Y + B.ArmorLeaderDirection.Y * B.ArmorLeaderElbowDistance;
            return ElbowA != ElbowB ? ElbowA < ElbowB : A.ArmorIndex < B.ArmorIndex;
        });

        int32 Rank = 0;
        for (UTerTargetInfoWidget* Armor : SideMembers)
        {
            const FVector2D Bone = Armor->ArmorLeaderAnchor.GetValue();
            const FVector2D PanelSize = Armor->InfoPanel->GetDesiredSize().IsNearlyZero()
                ? DefaultSize : Armor->InfoPanel->GetDesiredSize();
            const double LineOffset = Armor->GetInfoLinePlacement() == ETerInfoLinePlacement::AboveLine ? PanelSize.Y : 0.0;
            const FBox2D& OwnClip = Armor->ArmorLeaderClipBounds;
            const double PreferredY = Bone.Y + Armor->ArmorLeaderDirection.Y * Armor->ArmorLeaderElbowDistance;

            // 높이 후보: 직전 자리 → 3D 꺾임점 높이 → 반대 3D 꺾임점 높이 → 그 주변을 반 행씩 넓혀 가며 화면 전체.
            CandidateYs.Reset();
            if (Armor->ArmorLeaderLastLineY.IsSet()) CandidateYs.Add(Armor->ArmorLeaderLastLineY.GetValue());
            CandidateYs.Add(PreferredY);
            if (!Armor->ArmorLeaderAltDirection.IsNearlyZero())
            {
                CandidateYs.Add(Bone.Y + Armor->ArmorLeaderAltDirection.Y * Armor->ArmorLeaderAltElbowDistance);
            }
            const double Step = FMath::Max(4.0, (PanelSize.Y + RowGap) * 0.5);
            for (int32 Ring = 1; Ring * Step <= HUDSize.Y && CandidateYs.Num() < 64; ++Ring)
            {
                CandidateYs.Add(PreferredY - Ring * Step);
                CandidateYs.Add(PreferredY + Ring * Step);
            }

            // 방향 후보: 기본 3D 방향 → 반대 3D 방향 → 두 방향의 상하 대칭 → 바깥쪽 45도.
            const FVector2D Primary = Armor->ArmorLeaderDirection;
            const FVector2D Alt = Armor->ArmorLeaderAltDirection;
            const FVector2D Directions[] = { Primary, Alt, FVector2D(Primary.X, -Primary.Y), FVector2D(Alt.X, -Alt.Y),
                FVector2D(Side, -1.0).GetSafeNormal(), FVector2D(Side, 1.0).GetSafeNormal() };

            bool bFound = false;
            for (const double LineY : CandidateYs)
            {
                const double Top = LineY - LineOffset;
                if (Top < Gap || Top + PanelSize.Y > BottomLimit) continue;
                for (int32 DirIndex = 0; DirIndex < UE_ARRAY_COUNT(Directions) && !bFound; ++DirIndex)
                {
                    const FVector2D& Direction = Directions[DirIndex];
                    // 선은 패널 쪽으로 나가야 하고, 연결선 높이에 닿을 수 있어야 한다.
                    if (Direction.IsNearlyZero() || Side * Direction.X < 0.05 || FMath::Abs(Direction.Y) < 0.05) continue;
                    const double T = (LineY - Bone.Y) / Direction.Y;
                    double Exit = 0.0;
                    const double ExitT = TerTargetArmorLayout::ClipSegmentToBox(Bone, Bone + Direction * FarDistance, OwnClip, Exit)
                        ? Exit * FarDistance : 0.0;
                    if (T < ExitT + MinLength) continue;
                    const FVector2D Start = Bone + Direction * ExitT;
                    const FVector2D Bend = Bone + Direction * T;

                    // 패널은 꺾임점 바깥에 착지선만큼 떨어져 놓이고, 코너스캔에 걸리면 그 바깥으로 비킨다.
                    double InnerS = Side * Bend.X + Landing;
                    for (int32 Pass = 0; Pass < FirstPanelBlock + 1; ++Pass)
                    {
                        bool bMoved = false;
                        for (int32 BlockIndex = 0; BlockIndex < FirstPanelBlock; ++BlockIndex)
                        {
                            const FBox2D& Block = Blocks[BlockIndex];
                            if (Block.Max.Y <= Top - RowGap || Block.Min.Y >= Top + PanelSize.Y + RowGap) continue;
                            const double BlockInner = Side > 0 ? Block.Min.X : -Block.Max.X;
                            const double BlockOuter = Side > 0 ? Block.Max.X : -Block.Min.X;
                            if (BlockOuter > InnerS - Gap && BlockInner < InnerS + PanelSize.X)
                            {
                                InnerS = BlockOuter + Gap;
                                bMoved = true;
                            }
                        }
                        if (!bMoved) break;
                    }
                    const double InnerX = Side * InnerS;
                    const double PanelX = Side > 0 ? InnerX : InnerX - PanelSize.X;
                    if (PanelX < Gap || PanelX + PanelSize.X > HUDSize.X - Gap) continue;
                    const FBox2D Panel(FVector2D(PanelX, Top), FVector2D(PanelX, Top) + PanelSize);
                    const FVector2D Connection(InnerX, LineY);

                    bool bClear = true;
                    for (const FBox2D& Block : Blocks)
                    {
                        if (Block.bIsValid && Expand(Block).Intersect(Panel)) { bClear = false; break; }
                    }
                    for (int32 Index = 0; bClear && Index < Placed.Num(); ++Index)
                    {
                        const FPlacedLeader& Other = Placed[Index];
                        bClear = !Expand(Other.Panel).Intersect(Panel)
                            && !SegmentHitsBox(Start, Bend, Other.Panel) && !SegmentHitsBox(Bend, Connection, Other.Panel)
                            && !SegmentHitsBox(Other.Start, Other.Bend, Panel) && !SegmentHitsBox(Other.Bend, Other.Connection, Panel)
                            && !TerTargetArmorLayout::SegmentsIntersect(Start, Bend, Other.Start, Other.Bend)
                            && !TerTargetArmorLayout::SegmentsIntersect(Start, Bend, Other.Bend, Other.Connection)
                            && !TerTargetArmorLayout::SegmentsIntersect(Bend, Connection, Other.Start, Other.Bend);
                    }
                    if (!bClear) continue;

                    Placed.Add({ Panel, Start, Bend, Connection });
                    Armor->ArmorLeaderGoal = Panel.Min;
                    Armor->ArmorLeaderDirection = Direction;
                    Armor->bArmorLeaderUseAlt = DirIndex != 0;
                    Armor->ArmorLeaderLastLineY = LineY;
                    Armor->ArmorLeaderRank = Rank++;
                    Armor->ArmorLeaderLanding = Landing;
                    bFound = true;
                }
                if (bFound) break;
            }
        }
    }
    // 자리를 못 받은 패널은 체력 패널 아래로 합류하고, 다시 배치될 때 처음부터 자리를 고른다.
    for (UTerTargetInfoWidget* Armor : Members)
    {
        if (!Armor->ArmorLeaderGoal.IsSet())
        {
            Armor->ArmorLeaderRank = INDEX_NONE;
            Armor->bArmorLeaderUseAlt = false;
            Armor->ArmorLeaderLastLineY.Reset();
        }
    }
}

bool UTerTargetInfoWidget::UsesCombinedArmor() const
{
    const UTerTargetInfoProfile* Profile = GetProfileForOverride(&UTerTargetInfoProfile::bOverridePresentation);
    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    if (const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
        Sequence && Sequence->ArmorPlacement != ETerTargetInfoArmorPlacement::Inherit)
    {
        return Sequence->ArmorPlacement == ETerTargetInfoArmorPlacement::Combined;
    }
    return Profile && (Profile->ShieldMode == ETerTargetInfoShieldMode::Summary
        || (Profile->ShieldMode == ETerTargetInfoShieldMode::Inherit && Target
            && Target->TargetRankTag == TerCombatGameplayTags::Character_Type_Enemy_Normal));
}

void UTerTargetInfoWidget::BuildArmorLeaderRoute(const FVector2D& Position,
    const FVector2D& PanelSize, FVector2D& Start, FVector2D& Bend, FVector2D& End, FVector2D& Connection) const
{
    // 리드라인은 지정 본(= 자기 코너스캔 중심)에서 3D 꺾임점 방향으로 뻗고, 연결선 높이에서 꺾여 패널로 들어간다.
    // 보이는 선은 자기 코너스캔을 빠져나온 지점부터 그린다.
    const FVector2D Bone = ArmorLeaderAnchor.Get(ArmorLeaderClipBounds.bIsValid
        ? ArmorLeaderClipBounds.GetCenter() : ScreenBounds.GetCenter());
    Start = Bone;
    const bool bPanelOnLeft = ArmorLeaderSide != 0 ? ArmorLeaderSide < 0
        : Position.X + PanelSize.X * 0.5 < Start.X;
    const double Side = bPanelOnLeft ? -1.0 : 1.0;
    Connection = Position + FVector2D(bPanelOnLeft ? PanelSize.X : 0.0,
        GetInfoLinePlacement() == ETerInfoLinePlacement::AboveLine ? PanelSize.Y : 0.0);
    End = Connection + FVector2D(Side * PanelSize.X, 0.0);

    const double Rise = Connection.Y - Bone.Y;
    const FVector2D& Direction = ArmorLeaderDirection;
    if (FMath::Abs(Direction.Y) > 0.02 && Rise / Direction.Y > 0.0)
    {
        Bend = Bone + Direction * (Rise / Direction.Y);
    }
    else
    {
        Bend = FVector2D(Bone.X, Connection.Y);
    }
    // 패널 이동 보간 중에도 꺾임점이 패널을 지나 되접히지 않게 연결점 안쪽에 둔다.
    const double MinLanding = FMath::Min(ArmorLeaderLanding, FMath::Max(0.0, Side * (Connection.X - Bone.X)) * 0.5);
    if (Side * (Bend.X - Connection.X) > -MinLanding)
    {
        Bend.X = Connection.X - Side * MinLanding;
    }

    double Exit = 0.0;
    if (TerTargetArmorLayout::ClipSegmentToBox(Bone, Bend, ArmorLeaderClipBounds, Exit))
    {
        Start = FMath::Lerp(Bone, Bend, Exit);
    }
}

bool UTerTargetInfoWidget::IsArmorLeaderRouteClear(const FVector2D& Position,
    const FVector2D& PanelSize) const
{
    FVector2D Start, Bend, End, Connection;
    BuildArmorLeaderRoute(Position, PanelSize, Start, Bend, End, Connection);
    const FVector2D Inset(UE_KINDA_SMALL_NUMBER);
    const FBox2D PanelInterior(Position + Inset, Position + PanelSize - Inset);
    // 선은 본(코너스캔 중심)에서 출발하므로 자기 코너스캔 내부 통과는 허용하고, 패널 관통만 막는다.
    double Exit = 0.0;
    return !TerTargetArmorLayout::ClipSegmentToBox(Start, Bend, PanelInterior, Exit)
        && !TerTargetArmorLayout::ClipSegmentToBox(Bend, End, PanelInterior, Exit);
}

