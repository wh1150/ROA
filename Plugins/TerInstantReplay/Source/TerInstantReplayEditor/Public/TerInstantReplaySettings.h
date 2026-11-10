#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "TerInstantReplaySettings.generated.h"

struct FTerInstantReplayBufferBudget
{
    int64 SegmentCount = 0;
    double EstimatedMegabytes = 0.0;
};

UCLASS(Config=EditorPerProjectUserSettings, meta=(DisplayName="Ter Instant Replay"))
class TERINSTANTREPLAYEDITOR_API UTerInstantReplaySettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    UTerInstantReplaySettings();

    virtual FName GetCategoryName() const override;
    virtual void PostInitProperties() override;
    virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;

    static FTerInstantReplayBufferBudget CalculateBufferBudget(int32 LengthSeconds, int32 MegabitsPerSecond);

    UPROPERTY(Config, EditAnywhere, Category="Replay", meta=(ToolTip="Automatically record the replay buffer during PIE. Commands remain available. Changes apply to the next PIE session."))
    bool bAutomaticallyRecordReplay = true;

    UPROPERTY(Config, EditAnywhere, Category="Replay", meta=(ClampMin="1", UIMin="1", ToolTip="Replay duration in seconds. The disk ring retains this duration plus ten seconds. Applies to the next PIE session."))
    int32 BufferLengthSeconds = 30;

    UPROPERTY(Config, EditAnywhere, Category="Video", meta=(ClampMin="1280", UIMin="1280", ToolTip="Output width, with aspect ratio preserved by letterboxing. Applies to the next PIE session."))
    int32 OutputWidth = 1280;

    UPROPERTY(Config, EditAnywhere, Category="Video", meta=(ClampMin="720", UIMin="720", ToolTip="Output height. Applies to the next PIE session."))
    int32 OutputHeight = 720;

    UPROPERTY(Config, EditAnywhere, Category="Video", meta=(ClampMin="60", UIMin="60", ToolTip="Constant output frame rate. Slower capture repeats the last frame. Applies to the next PIE session."))
    int32 FramesPerSecond = 60;

    UPROPERTY(Config, EditAnywhere, Category="Video", meta=(ClampMin="1", UIMin="1", DisplayName="Bitrate (Mbps)", ToolTip="Target video bitrate in megabits per second. Applies to the next PIE session."))
    int32 BitrateMbps = 12;

    UPROPERTY(Config, EditAnywhere, Category="Video", meta=(ToolTip="Try hardware encoders before the software encoder. Applies to the next PIE session."))
    bool bUseHardwareEncoder = true;

    UPROPERTY(Config, EditAnywhere, Category="Manual Recording", meta=(ClampMin="1", ClampMax="3600", ToolTip="Maximum manual recording length in seconds. Automatically stops and saves at this limit, or when PIE ends. Applies to the next PIE session."))
    int32 ManualMaximumSeconds = 300;

    UPROPERTY(VisibleAnywhere, Transient, Category="Replay", meta=(DisplayName="Estimated Disk Usage (decimal MB)", ToolTip="Estimated disk ring size: bitrate times (buffer seconds + 10) / 8. Decimal MB; an estimate, not a hard byte limit."))
    double EstimatedDiskUsageMB = 60.0;

    UPROPERTY(Config, EditAnywhere, Category="Files", meta=(ToolTip="Output folder. Defaults to this project's Saved/TerInstantReplay. Applies to the next PIE session."))
    FDirectoryPath SaveDirectory;

    UPROPERTY(Config, EditAnywhere, Category="FFmpeg", meta=(FilePathFilter="Executable files (*.exe)|*.exe", ToolTip="Optional ffmpeg.exe path. Empty searches PATH and common installations. Changing this starts a new background probe; existing PIE settings remain unchanged."))
    FFilePath FfmpegPath;
};
