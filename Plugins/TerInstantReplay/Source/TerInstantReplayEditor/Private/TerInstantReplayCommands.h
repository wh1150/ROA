#pragma once

#include "Framework/Commands/Commands.h"

class FTerInstantReplayCommands : public TCommands<FTerInstantReplayCommands>
{
public:
    FTerInstantReplayCommands();

    virtual void RegisterCommands() override;

    TSharedPtr<FUICommandInfo> SaveReplay;
    TSharedPtr<FUICommandInfo> ToggleManualRecording;
    TSharedPtr<FUICommandInfo> Screenshot;
};
