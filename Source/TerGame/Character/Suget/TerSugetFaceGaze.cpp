#include "Character/Suget/TerSugetFaceComponent.h"

#include "Components/MeshComponent.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Actor.h"

// 화면 이동 축으로 눌린 벡터를 눈 회전·크기를 역변환하여 윤곽 좌표로 되돌린다.
static FVector2D SquashGazeVector(
    FVector2D Value, FVector2D Size, float Angle, FVector2D Direction, float Amount)
{
    const float S = FMath::Sin(Angle);
    const float C = FMath::Cos(Angle);
    Value *= Size;
    Value = FVector2D(C * Value.X - S * Value.Y, S * Value.X + C * Value.Y);
    // 이동 축은 (1-Amount)로 수축하고 직교 축은 (1+Amount)로 확장한다.
    Value = Value * (1 + Amount) - Direction * FVector2D::DotProduct(Value, Direction) * 2 * Amount;
    Value = FVector2D(C * Value.X + S * Value.Y, -S * Value.X + C * Value.Y);
    return Value / Size;
}

// 방향 요청은 현재 오프셋에서 시작한다. 추적은 대상만 갱신하고 도착 바운스를 만들지 않는다.
bool UTerSugetFaceComponent::SetGaze(const FTerSugetGazeRequest& Request, ETerSugetFaceEye Eye)
{
    if (!FMath::IsFinite(Request.Distance) || MaxGazeOffset.ContainsNaN()) return false;
    const float Distance = FMath::Clamp(Request.Distance, 0.0f, 1.0f);
    FVector2D Direction = FVector2D::ZeroVector;
    switch (Request.Mode)
    {
    case ETerSugetGazeMode::Default:
        break;
    case ETerSugetGazeMode::Direct:
        if (Request.Direction.ContainsNaN()) return false;
        Direction = Request.Direction;
        if (Direction.SizeSquared() > 1) Direction.Normalize();
        break;
    case ETerSugetGazeMode::ClockDirection:
    {
        // 시각은 회전 애니메이션이 아닌 방향 지정이다. UV의 아래쪽이 +Y다.
        if (!FMath::IsFinite(Request.ClockHour)) return false;
        const float Angle = FMath::Fmod(Request.ClockHour, 12.0f) * PI / 6.0f;
        Direction = FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle));
        break;
    }
    case ETerSugetGazeMode::Converge:
    case ETerSugetGazeMode::Diverge:
        Direction.X = 1;
        break;
    case ETerSugetGazeMode::TrackTarget:
        if (!IsValid(Request.Target) || !FaceMesh) return false;
        if (GazeForwardAxis.ContainsNaN() || GazeRightAxis.ContainsNaN() || GazeUpAxis.ContainsNaN()
            || GazeForwardAxis.IsNearlyZero() || GazeRightAxis.IsNearlyZero()
            || GazeUpAxis.IsNearlyZero())
            return false;
        break;
    default:
        return false;
    }
    const FVector2D Range(FMath::Abs(MaxGazeOffset.X), FMath::Abs(MaxGazeOffset.Y));
    const int32 First = Eye == ETerSugetFaceEye::Right ? 1 : 0;
    const int32 Last = Eye == ETerSugetFaceEye::Left ? 0 : 1;
    for (int32 Index = First; Index <= Last; ++Index)
    {
        FGazeState& State = Gaze[Index];
        FVector2D Goal = Direction * Range * Distance;
        if (Request.Mode == ETerSugetGazeMode::Converge) Goal.X *= Index == 0 ? 1 : -1;
        if (Request.Mode == ETerSugetGazeMode::Diverge) Goal.X *= Index == 0 ? -1 : 1;
        if (Request.Mode == ETerSugetGazeMode::TrackTarget)
        {
            State.Mode = Request.Mode;
            State.Target = Request.Target;
            State.Distance = Distance;
            State.Duration = 0;
            State.bBouncing = false;
            continue;
        }
        if (State.Mode != ETerSugetGazeMode::TrackTarget && State.Goal.Equals(Goal)) continue;
        // 이동 중 재요청은 현재 위치에서 이어지며 동일 목표는 시간을 초기화하지 않는다.
        State.Mode = Request.Mode;
        State.Target.Reset();
        State.Start = State.Current;
        State.Goal = Goal;
        State.ArrivalDirection = (Goal - State.Current).GetSafeNormal();
        State.Elapsed = 0;
        State.Duration = FMath::Max(0.0f, GazeDuration);
        State.bBouncing = false;
        if (State.Duration == 0) State.Current = Goal;
    }
    WriteEyeParameters();
    SetComponentTickEnabled(HasActiveGaze() || bBlinking || PlayingAnimation || EyeDuration[0] > 0
        || EyeDuration[1] > 0);
    return true;
}

FVector2D UTerSugetFaceComponent::GetGazeOffset(ETerSugetFaceEye Eye) const
{
    if (Eye == ETerSugetFaceEye::Left) return Gaze[0].Current;
    if (Eye == ETerSugetFaceEye::Right) return Gaze[1].Current;
    return (Gaze[0].Current + Gaze[1].Current) * 0.5;
}

bool UTerSugetFaceComponent::HasActiveGaze() const
{
    // 정적인 시선 오프셋만 남은 경우에는 Tick이 필요하지 않다.
    for (const FGazeState& State : Gaze)
    {
        if (State.Mode == ETerSugetGazeMode::TrackTarget || State.Duration > 0 || State.bBouncing)
            return true;
    }
    return false;
}

// 바이저 로컬 방향을 화면 UV로 옮긴다. 좌표 범위는 타원 안으로 제한한다.
FVector2D UTerSugetFaceComponent::GetTrackedGaze(const FGazeState& State) const
{
    if (!State.Target.IsValid() || !FaceMesh) return FVector2D::ZeroVector;
    const FVector Local = FaceMesh->GetComponentTransform().InverseTransformVectorNoScale(
        State.Target->GetActorLocation() - FaceMesh->GetComponentLocation());
    if (Local.IsNearlyZero()) return FVector2D::ZeroVector;
    const double Forward = FVector::DotProduct(Local, GazeForwardAxis.GetSafeNormal());
    const double Right = FVector::DotProduct(Local, GazeRightAxis.GetSafeNormal());
    const double Up = FVector::DotProduct(Local, GazeUpAxis.GetSafeNormal());
    const float Angle = FMath::DegreesToRadians(FMath::Clamp(GazeTrackingAngle, 1.0f, 89.0f));
    FVector2D Direction(FMath::Atan2(Right, Forward) / Angle,
        -FMath::Atan2(Up, FMath::Sqrt(Forward * Forward + Right * Right)) / Angle);
    if (Direction.SizeSquared() > 1) Direction.Normalize();
    return Direction * FVector2D(FMath::Abs(MaxGazeOffset.X), FMath::Abs(MaxGazeOffset.Y))
        * State.Distance;
}

void UTerSugetFaceComponent::UpdateGaze(float DeltaTime)
{
    // 좌우 상태를 따로 갱신하여 한 눈의 재요청이나 대상 소멸이 반대 눈을 바꾸지 않게 한다.
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FGazeState& State = Gaze[Index];
        if (State.Mode == ETerSugetGazeMode::TrackTarget)
        {
            if (State.Target.IsValid() && FaceMesh)
            {
                // 지수 보간은 동일 시간의 반응을 유지한다. 추적에는 반복 도착 바운스가 없다.
                const float Alpha
                    = GazeTrackingTime <= 0 ? 1 : 1 - FMath::Exp(-DeltaTime / GazeTrackingTime);
                State.Current = FMath::Lerp(State.Current, GetTrackedGaze(State), Alpha);
                continue;
            }
            // 대상 소멸은 해당 눈만 정면으로 복귀시키며 충돌 연출을 생략한다.
            State.Mode = ETerSugetGazeMode::Default;
            State.Target.Reset();
            State.Start = State.Current;
            State.Goal = FVector2D::ZeroVector;
            State.Elapsed = 0;
            State.Duration = FMath::Max(0.0f, GazeDuration);
            State.ArrivalDirection = FVector2D::ZeroVector;
            if (State.Duration == 0) State.Current = State.Goal;
        }
        if (State.Duration > 0)
        {
            State.Elapsed += DeltaTime;
            const float Progress = FMath::Clamp(State.Elapsed / State.Duration, 0.0f, 1.0f);
            const float Alpha = GazeMoveCurve
                ? FMath::Clamp(GazeMoveCurve->GetFloatValue(Progress), 0.0f, 1.0f)
                : Progress * Progress * (3 - 2 * Progress);
            State.Current
                = Progress >= 1 ? State.Goal : FMath::Lerp(State.Start, State.Goal, Alpha);
            if (Progress >= 1)
            {
                // 이동 완료 프레임에서 초과한 시간을 바운스로 넘겨 프레임률 의존을 줄인다.
                State.BounceElapsed = State.Elapsed - State.Duration;
                State.Duration = 0;
                State.bBouncing = !State.ArrivalDirection.IsNearlyZero() && GazeBounceStrength > 0
                    && GazeBounceDuration > State.BounceElapsed;
            }
        }
        else if (State.bBouncing)
        {
            State.BounceElapsed += DeltaTime;
            State.bBouncing = State.BounceElapsed < GazeBounceDuration;
        }
    }
}

// 가장 마지막 표시 레이어에 합성한다. 다음 표정 요청은 이 일시 변형을 원본으로 저장하지 않는다.
FTerSugetFacePreset UTerSugetFaceComponent::GetGazePose() const
{
    FTerSugetFacePreset Result = GetDisplayedPose();
    const double Aspect = FMath::Max(0.0001f, UVAspectRatio);
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const FGazeState& State = Gaze[Index];
        FTerSugetEyeSettings& Eye = Index == 0 ? Result.LeftEye : Result.RightEye;
        Eye.Center += State.Current;
        if (!State.bBouncing || GazeBounceDuration <= 0) continue;
        const float Progress = FMath::Clamp(State.BounceElapsed / GazeBounceDuration, 0.0f, 1.0f);
        const float Envelope = Progress <= 0 || Progress >= 1 ? 0
            : GazeBounceCurve ? GazeBounceCurve->GetFloatValue(Progress)
                              : FMath::Sin(PI * Progress);
        const float Amount
            = FMath::Clamp(Envelope, 0.0f, 1.0f) * FMath::Clamp(GazeBounceStrength, 0.0f, 0.45f);
        const FVector2D Direction = (State.ArrivalDirection * FVector2D(Aspect, 1)).GetSafeNormal();
        // 셰이더의 0.2/0.32 윤곽 기준 반경과 크기·회전을 역으로 적용하여 화면 축을 맞춘다.
        const FVector2D Size(FMath::Max(0.0001, Eye.HalfSize.X) * Aspect / 0.2,
            FMath::Max(0.0001, Eye.HalfSize.Y) / 0.32);
        const float Angle = FMath::DegreesToRadians(Eye.Rotation);
        for (FTerSugetContourPoint& Point : Eye.ContourPoints)
        {
            Point.Position = FVector2D(0.5, 0.5)
                + SquashGazeVector(
                    Point.Position - FVector2D(0.5, 0.5), Size, Angle, Direction, Amount);
            Point.Incoming = SquashGazeVector(Point.Incoming, Size, Angle, Direction, Amount);
            Point.Outgoing = SquashGazeVector(Point.Outgoing, Size, Angle, Direction, Amount);
        }
    }
    return Result;
}
