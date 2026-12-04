#pragma once

#include "EdGraphUtilities.h"

/** Shows Table / Key dropdowns (filled from the registered NKM authoring sources) on Blueprint pins of type FNKMTextRef. */
class FNKMTextRefPinFactory : public FGraphPanelPinFactory
{
public:
	virtual TSharedPtr<class SGraphPin> CreatePin(class UEdGraphPin* Pin) const override;
};
