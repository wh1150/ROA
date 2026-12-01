#include "UI/Guide/TerUIGuideLayout.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "UI/Guide/TerUIGuideTargetProvider.h"

UWidget* TerUIGuideLayout::FindTargetWidget(const UUserWidget* Screen, FName TargetId)
{
	if (!Screen || TargetId.IsNone())
	{
		return nullptr;
	}

	if (const ITerUIGuideTargetProvider* Provider = Cast<const ITerUIGuideTargetProvider>(Screen))
	{
		if (UWidget* Target = Provider->FindGuideTarget(TargetId))
		{
			return Target;
		}
	}

	TArray<FString> Names;
	TargetId.ToString().ParseIntoArray(Names, TEXT("."));
	const UUserWidget* Current = Screen;
	UWidget* Found = nullptr;
	for (int32 Index = 0; Index < Names.Num(); ++Index)
	{
		if (!Current || !Current->WidgetTree)
		{
			return nullptr;
		}
		Found = Current->WidgetTree->FindWidget(FName(*Names[Index]));
		if (!Found)
		{
			return nullptr;
		}
		Current = Cast<UUserWidget>(Found);
	}
	return Found;
}

FVector2D TerUIGuideLayout::ComputeAttachedPosition(const FBox2D& Target, const FVector2D& BoxSize,
	ETerUIGuideAttachSide Side, float Padding, const FVector2D& CanvasSize)
{
	const FVector2D Center = Target.GetCenter();
	FVector2D Position(Center.X - BoxSize.X * 0.5, Center.Y - BoxSize.Y * 0.5);
	switch (Side)
	{
	case ETerUIGuideAttachSide::Above:
		Position.Y = Target.Min.Y - Padding - BoxSize.Y;
		break;
	case ETerUIGuideAttachSide::Below:
		Position.Y = Target.Max.Y + Padding;
		break;
	case ETerUIGuideAttachSide::Left:
		Position.X = Target.Min.X - Padding - BoxSize.X;
		break;
	case ETerUIGuideAttachSide::Right:
		Position.X = Target.Max.X + Padding;
		break;
	}

	Position.X = FMath::Clamp(Position.X, 0.0, FMath::Max(0.0, CanvasSize.X - BoxSize.X));
	Position.Y = FMath::Clamp(Position.Y, 0.0, FMath::Max(0.0, CanvasSize.Y - BoxSize.Y));
	return Position;
}
