#include "UI/TerUICommonButtonBase.h"

#include "CommonTextBlock.h"

UTerUICommonButtonBase::UTerUICommonButtonBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTerUICommonButtonBase::SetButtonLabel(const FText& InText)
{
	if (UCommonTextBlock* Label = Cast<UCommonTextBlock>(GetWidgetFromName(TEXT("ButtonText"))))
	{
		Label->SetText(InText);
	}
}

void UTerUICommonButtonBase::NativeConstruct()
{
	Super::NativeConstruct();
	ReceiveBindViewModel();
}
