#include "TerInstantReplayCommands.h"

#include "InputCoreTypes.h"
#include "TerInstantReplayStyle.h"

#define LOCTEXT_NAMESPACE "TerInstantReplayCommands"

FTerInstantReplayCommands::FTerInstantReplayCommands()
    : TCommands<FTerInstantReplayCommands>(
        TEXT("TerInstantReplay"),
        LOCTEXT("Context", "Ter Instant Replay"),
        NAME_None,
        FTerInstantReplayStyle::GetStyleSetName())
{
}

void FTerInstantReplayCommands::RegisterCommands()
{
    UI_COMMAND(
        SaveReplay,
        "Save Replay",
        "Save the recent completed PIE replay segments.",
        EUserInterfaceActionType::Button,
        FInputChord(EModifierKey::Control | EModifierKey::Alt, EKeys::F8));
    UI_COMMAND(
        ToggleManualRecording,
        "Manual Recording",
        "Start or stop a manual PIE recording.",
        EUserInterfaceActionType::ToggleButton,
        FInputChord(EModifierKey::Control | EModifierKey::Alt, EKeys::F9));
    UI_COMMAND(
        Screenshot,
        "PIE Screenshot",
        "Save a native-resolution PNG of the PIE viewport. FFmpeg is not required.",
        EUserInterfaceActionType::Button,
        FInputChord(EModifierKey::Control | EModifierKey::Alt, EKeys::F10));
}

#undef LOCTEXT_NAMESPACE
