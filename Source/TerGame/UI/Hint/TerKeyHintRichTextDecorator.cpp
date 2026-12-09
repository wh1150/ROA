#include "UI/Hint/TerKeyHintRichTextDecorator.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/RichTextBlock.h"
#include "Components/TextBlock.h"
#include "InputAction.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerKeyHintRichTextDecorator)

namespace TerKeyHintRichTextDecoratorPrivate
{
	const TCHAR* KeyTag = TEXT("key");
	const TCHAR* IdAttribute = TEXT("id");
	// --- Slate 리치 텍스트 속성 이름에는 하이픈을 사용할 수 없다.
	const TCHAR* SkillCountAttribute = TEXT("skillcount");

	class FKeyHintRun : public FRichTextDecorator
	{
	public:
		FKeyHintRun(URichTextBlock* InOwner, UTerKeyHintRichTextDecorator* InDecorator)
			: FRichTextDecorator(InOwner)
			, Decorator(InDecorator)
		{
		}

		virtual bool Supports(const FTextRunParseResults& RunParseResult, const FString& Text) const override
		{
			return RunParseResult.Name == KeyTag && RunParseResult.MetaData.Contains(IdAttribute);
		}

	protected:
		virtual TSharedPtr<SWidget> CreateDecoratorWidget(const FTextRunInfo& RunInfo, const FTextBlockStyle& TextStyle) const override
		{
			const FString* Id = RunInfo.MetaData.Find(IdAttribute);
			const UTerKeyHintRichTextDecorator* Source = Decorator.Get();
			UInputAction* Action = Source && Id ? Source->Actions.FindRef(FName(**Id)).Get() : nullptr;
			const FString* CountValue = RunInfo.MetaData.Find(SkillCountAttribute);
			UClass* SkillClass = CountValue ? GetDefault<UTerKeyHintRichTextDecorator>()->SkillKeyHintClass.Get() : nullptr;
			if (CountValue && !SkillClass)
			{
				return nullptr;
			}
			UClass* EntryClass = SkillClass ? SkillClass : (Source ? Source->KeyHintClass.Get() : nullptr);
			const FText RepeatText = CountValue && (CountValue->StartsWith(TEXT("x"), ESearchCase::IgnoreCase))
				? FText::FromString(*CountValue)
				: FText::GetEmpty();
			// The key widget joins the user widget that owns the text block, so it shares its player and world.
			UUserWidget* Parent = Owner ? Owner->GetTypedOuter<UUserWidget>() : nullptr;
			if (Action && EntryClass && Parent && Parent->WidgetTree)
			{
				// Axis actions (movement W A S D) get one widget per bound key; each one picks its own key per device
				// and collapses when the device has fewer keys (a single stick on a gamepad).
				const int32 KeyCount = Action->ValueType == EInputActionValueType::Boolean ? 1 : FMath::Max(Source->MaxKeysPerAction, 1);
				TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
				for (int32 KeyIndex = 0; KeyIndex < KeyCount; ++KeyIndex)
				{
					// The Slate wrapper (SObjectWidget) keeps the UMG widget alive while the text layout holds this run.
					if (UTerKeyHintWidget* KeyHint = CreateWidget<UTerKeyHintWidget>(Parent, EntryClass))
					{
						UTerKeyHintWidget* InputHint = KeyHint;
						if (SkillClass && KeyHint->WidgetTree)
						{
							KeyHint->WidgetTree->ForEachWidget([KeyHint, &InputHint](UWidget* Widget)
							{
								if (UTerKeyHintWidget* Nested = Cast<UTerKeyHintWidget>(Widget); Nested && InputHint == KeyHint)
								{
									InputHint = Nested;
								}
							});
						}
						if (SkillClass)
						{
							// --- 엔트리의 미리보기 아이콘보다 태그의 실제 입력 매핑을 우선한다.
							InputHint->KeyIconOverride.Reset();
							InputHint->SetIconOverride(nullptr);
							InputHint->SetPlayerMappingName(NAME_None);
						}
						InputHint->SetInputActionKey(Action, KeyIndex);
						UTextBlock* RepeatLabel = SkillClass
							? Cast<UTextBlock>(KeyHint->GetWidgetFromName(GetDefault<UTerKeyHintRichTextDecorator>()->SkillRepeatTextWidget)) : nullptr;
						if (RepeatLabel)
						{
							const bool bShowRepeat = KeyIndex == 0 && !RepeatText.IsEmpty();
							RepeatLabel->SetText(bShowRepeat ? RepeatText : FText::GetEmpty());
							RepeatLabel->SetVisibility(bShowRepeat ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
						}
						Row->AddSlot()
							.AutoWidth()
							.VAlign(VAlign_Center)
							.Padding(KeyIndex > 0 ? FMargin(Source->KeySpacing, 0.f, 0.f, 0.f) : FMargin(0.f))
							[
								KeyHint->TakeWidget()
							];
					}
				}
				if (Row->NumSlots() > 0)
				{
					return SNew(SBox)
						.VAlign(VAlign_Center)
						[
							Row
						];
				}
			}

			return SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("[%s]"), Id ? **Id : TEXT("?"))))
				.TextStyle(&TextStyle);
		}

	private:
		TWeakObjectPtr<UTerKeyHintRichTextDecorator> Decorator;
	};
}

UTerKeyHintRichTextDecorator::UTerKeyHintRichTextDecorator(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedPtr<ITextDecorator> UTerKeyHintRichTextDecorator::CreateDecorator(URichTextBlock* InOwner)
{
	return MakeShared<TerKeyHintRichTextDecoratorPrivate::FKeyHintRun>(InOwner, this);
}
