#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Framework/Commands/UICommandInfo.h"
#include "TerInstantReplayCommands.h"
#include "TerInstantReplayConversion.h"
#include "TerInstantReplayEditorModule.h"
#include "TerInstantReplayFfmpegDiscovery.h"
#include "TerInstantReplayPipeline.h"
#include "TerInstantReplayProcess.h"
#include "TerInstantReplayRecovery.h"
#include "TerInstantReplaySession.h"
#include "TerInstantReplaySettings.h"
#include "TerInstantReplayStyle.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/SlateStyleRegistry.h"
#include "Styling/StyleDefaults.h"
#include "ToolMenus.h"

namespace TerInstantReplayTestsPrivate
{
    constexpr int32 Width = 1280;
    constexpr int32 Height = 720;
    constexpr int32 BarcodeBits = 16;
    constexpr int32 BarcodeX0 = 16;
    constexpr int32 BarcodeY0 = 16;
    constexpr int32 BarcodeSize = 32;
    constexpr int32 BarcodeStep = 40;
    constexpr int32 CropWidth = 680;
    constexpr int32 CropHeight = 64;

    FTerInstantReplaySessionConfig MakeConfig(const FString& SaveDirectory, int32 BufferSeconds)
    {
        FTerInstantReplaySessionConfig Config;
        Config.bAutomaticallyRecordReplay = true;
        Config.BufferLengthSeconds = BufferSeconds;
        Config.OutputResolution = FIntPoint(Width, Height);
        Config.FramesPerSecond = 60;
        Config.BitrateMbps = 8;
        Config.bUseHardwareEncoder = true;
        Config.SaveDirectory = SaveDirectory;
        return Config;
    }

    FString MakeTempDirectory(const TCHAR* Label)
    {
        const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::Combine(
            FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("TerInstantReplay"),
            FString::Printf(TEXT("%s_%s"), Label, *FGuid::NewGuid().ToString(EGuidFormats::Digits))));
        IFileManager::Get().MakeDirectory(*Directory, true);
        return Directory;
    }

    FTerInstantReplayFfmpegResult DiscoverOnWorker(const FTerInstantReplayFfmpegQuery& Query, bool bCancel)
    {
        return Async(EAsyncExecution::Thread, [Query, bCancel]()
        {
            TAtomic<bool> Cancel(bCancel);
            return FTerInstantReplayFfmpegDiscovery::Discover(Query, Cancel);
        }).Get();
    }

    FString FindFfmpeg()
    {
        FTerInstantReplayFfmpegQuery Query;
        Query.TotalTimeoutSeconds = 20.0;
        const FTerInstantReplayFfmpegResult Result = DiscoverOnWorker(Query, false);
        return Result.Status == ETerInstantReplayFfmpegStatus::Available ? Result.ExecutablePath : FString();
    }

    FString ProbePath(const FString& Ffmpeg)
    {
        return FPaths::Combine(FPaths::GetPath(Ffmpeg), TEXT("ffprobe.exe"));
    }

    bool RunTool(const FString& Executable, const FString& Arguments, FString& StdOut, FString& StdErr)
    {
        int32 Code = -1;
        const bool bLaunched = FPlatformProcess::ExecProcess(*Executable, *Arguments, &Code, &StdOut, &StdErr);
        return bLaunched && Code == 0;
    }

    // Full decode; any decoder complaint is a failure (F13: barcode-only checks missed truncated segments).
    bool DecodesCleanly(const FString& Ffmpeg, const FString& Clip, FString& Errors)
    {
        FString Out;
        const bool bOK = RunTool(Ffmpeg, FString::Printf(TEXT("-hide_banner -v error -i \"%s\" -f null -"), *Clip), Out, Errors);
        Errors.TrimStartAndEndInline();
        return bOK && Errors.IsEmpty();
    }

    double ProbeDuration(const FString& Ffmpeg, const FString& File)
    {
        FString Out;
        FString Err;
        if (!RunTool(ProbePath(Ffmpeg), FString::Printf(TEXT("-v error -show_entries format=duration -of csv=p=0 \"%s\""), *File), Out, Err))
        {
            return -1.0;
        }
        return FCString::Atod(*Out.TrimStartAndEnd());
    }

    FString ProbePixelFormat(const FString& Ffmpeg, const FString& File)
    {
        FString Out;
        FString Err;
        RunTool(ProbePath(Ffmpeg), FString::Printf(TEXT("-v error -select_streams v:0 -show_entries stream=pix_fmt -of csv=p=0 \"%s\""), *File), Out, Err);
        return Out.TrimStartAndEnd();
    }

    void DrawFrame(TArray<uint8>& Frame, int32 Index)
    {
        for (int32 Bit = 0; Bit < BarcodeBits; ++Bit)
        {
            const uint8 Value = ((Index >> Bit) & 1) ? 235 : 16;
            const int32 X0 = BarcodeX0 + Bit * BarcodeStep;
            for (int32 Y = BarcodeY0; Y < BarcodeY0 + BarcodeSize; ++Y)
            {
                uint8* Row = Frame.GetData() + (static_cast<int64>(Y) * Width + X0) * 4;
                for (int32 X = 0; X < BarcodeSize; ++X)
                {
                    Row[X * 4 + 0] = Value;
                    Row[X * 4 + 1] = Value;
                    Row[X * 4 + 2] = Value;
                    Row[X * 4 + 3] = 255;
                }
            }
        }
    }

    void FillBackground(TArray<uint8>& Frame)
    {
        Frame.SetNumUninitialized(Width * Height * 4);
        for (int32 Y = 0; Y < Height; ++Y)
        {
            for (int32 X = 0; X < Width; ++X)
            {
                uint8* Pixel = Frame.GetData() + (static_cast<int64>(Y) * Width + X) * 4;
                const bool bBarcodeArea = Y < CropHeight && X < CropWidth;
                Pixel[0] = bBarcodeArea ? 128 : static_cast<uint8>((X * 2 + Y) & 0xFF);
                Pixel[1] = bBarcodeArea ? 128 : static_cast<uint8>((X + Y * 3) & 0xFF);
                Pixel[2] = bBarcodeArea ? 128 : static_cast<uint8>((Y * 2) & 0xFF);
                Pixel[3] = 255;
            }
        }
    }

    int32 ReadBarcode(const uint8* Gray)
    {
        int32 Index = 0;
        for (int32 Bit = 0; Bit < BarcodeBits; ++Bit)
        {
            const int32 X0 = BarcodeX0 + Bit * BarcodeStep + 8;
            const int32 Y0 = BarcodeY0 + 8;
            int32 Sum = 0;
            for (int32 Dy = 0; Dy < 16; ++Dy)
            {
                for (int32 Dx = 0; Dx < 16; ++Dx)
                {
                    Sum += Gray[(Y0 + Dy) * CropWidth + X0 + Dx];
                }
            }
            if (Sum / 256 > 128)
            {
                Index |= (1 << Bit);
            }
        }
        return Index;
    }

    bool ReadBarcodes(const FString& Ffmpeg, const FString& Clip, TArray<int32>& OutIndices)
    {
        const FString Raw = Clip + TEXT(".barcode.raw");
        FString Out;
        FString Err;
        if (!RunTool(Ffmpeg, FString::Printf(TEXT("-hide_banner -v error -y -i \"%s\" -vf crop=%d:%d:0:0,format=gray -f rawvideo \"%s\""),
            *Clip, CropWidth, CropHeight, *Raw), Out, Err))
        {
            return false;
        }
        TArray<uint8> Bytes;
        const bool bRead = FFileHelper::LoadFileToArray(Bytes, *Raw);
        IFileManager::Get().Delete(*Raw);
        if (!bRead)
        {
            return false;
        }
        const int32 FrameBytes = CropWidth * CropHeight;
        for (int32 Offset = 0; Offset + FrameBytes <= Bytes.Num(); Offset += FrameBytes)
        {
            OutIndices.Add(ReadBarcode(Bytes.GetData() + Offset));
        }
        return OutIndices.Num() > 0;
    }

    TSharedPtr<FJsonObject> LoadJson(const FString& Path)
    {
        FString Text;
        if (!FFileHelper::LoadFileToString(Text, *Path))
        {
            return nullptr;
        }
        TSharedPtr<FJsonObject> Object;
        const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
        FJsonSerializer::Deserialize(Reader, Object);
        return Object;
    }

    TArray<FTerReplayResult> CopyResults(FTerReplayPipeline& Pipeline)
    {
        FScopeLock Lock(&Pipeline.Mutex);
        return Pipeline.Results;
    }

    int32 CountResults(FTerReplayPipeline& Pipeline, const TCHAR* Prefix, bool bFailure)
    {
        int32 Count = 0;
        for (const FTerReplayResult& Result : CopyResults(Pipeline))
        {
            if (Result.bFailure == bFailure && Result.Message.StartsWith(Prefix))
            {
                ++Count;
            }
        }
        return Count;
    }

    bool WaitUntil(TFunctionRef<bool()> Condition, double TimeoutSeconds)
    {
        const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
        while (!Condition())
        {
            if (FPlatformTime::Seconds() > Deadline)
            {
                return false;
            }
            FPlatformProcess::Sleep(0.02f);
        }
        return true;
    }

    FString CsvLine(int32 Index, double Start, double End)
    {
        return FString::Printf(TEXT("buf_%03d.ts,%.6f,%.6f\n"), Index % 40, Start, End);
    }
}

// ---------------------------------------------------------------- pure policy

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayArgumentsTest,
    "TerInstantReplay.Policy.Arguments", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayArgumentsTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayPipelinePrivate;

    const TArray<FString> Hardware = EncoderOrder(true);
    TestEqual(TEXT("Hardware order (D9): nvenc, amf, qsv, mf, libx264"), Hardware,
        TArray<FString>{ TEXT("h264_nvenc"), TEXT("h264_amf"), TEXT("h264_qsv"), TEXT("h264_mf"), TEXT("libx264") });
    TestEqual(TEXT("Hardware disabled uses only libx264"), EncoderOrder(false), TArray<FString>{ TEXT("libx264") });

    FTerInstantReplaySessionConfig Config = TerInstantReplayTestsPrivate::MakeConfig(TEXT("C:/Replay Out"), 30);
    Config.BitrateMbps = 12;
    const FString Directory = TEXT("C:/Replay Out/Buffer/abc");
    for (const FString& Encoder : Hardware)
    {
        const FString Args = RecordingArguments(Config, Encoder, Directory);
        TestTrue(Encoder + TEXT(": BGRA rawvideo stdin input at output size and 60fps"),
            Args.Contains(TEXT("-f rawvideo -pix_fmt bgra -s 1280x720 -framerate 60 -i -")));
        TestTrue(Encoder + TEXT(": 1 s keyframes forced (F13)"), Args.Contains(TEXT("-force_key_frames \"expr:gte(t,n_forced*1)\"")));
        TestTrue(Encoder + TEXT(": GOP 60, no B-frames"), Args.Contains(TEXT("-g 60 -bf 0")));
        TestTrue(Encoder + TEXT(": bitrate from config"), Args.Contains(TEXT("-b:v 12M")));
        TestTrue(Encoder + TEXT(": 1 s mpegts segments"), Args.Contains(TEXT("-segment_time 1")) && Args.Contains(TEXT("-segment_format mpegts")));
        TestTrue(Encoder + TEXT(": ring of buffer+10 segments (D12)"),
            Args.Contains(TEXT("-segment_wrap 40")) && Args.Contains(TEXT("-segment_list_size 40")));
        TestTrue(Encoder + TEXT(": paths with spaces are quoted"),
            Args.Contains(TEXT("\"C:/Replay Out/Buffer/abc/seg.csv\"")) && Args.Contains(TEXT("\"C:/Replay Out/Buffer/abc/buf_%03d.ts\"")));
        TestTrue(Encoder + TEXT(": no audio"), Args.Contains(TEXT("-an")));
    }
    TestFalse(TEXT("nvenc receives BGRA directly (GPU colour conversion, F13)"),
        RecordingArguments(Config, TEXT("h264_nvenc"), Directory).Contains(TEXT("-pix_fmt nv12"))
        || RecordingArguments(Config, TEXT("h264_nvenc"), Directory).Contains(TEXT("-pix_fmt yuv420p")));
    TestTrue(TEXT("AMF forces IDR (F13: otherwise one segment only)"),
        RecordingArguments(Config, TEXT("h264_amf"), Directory).Contains(TEXT("-forced_idr 1")));
    TestTrue(TEXT("libx264 outputs 4:2:0 (F13: otherwise 4:4:4)"),
        RecordingArguments(Config, TEXT("libx264"), Directory).Contains(TEXT("-pix_fmt yuv420p -c:v libx264")));

    Config.BufferLengthSeconds = 45;
    TestTrue(TEXT("Ring follows buffer length (45 -> 55)"),
        RecordingArguments(Config, TEXT("libx264"), Directory).Contains(TEXT("-segment_wrap 55")));

    const FString Concat = ConcatArguments(TEXT("C:/A B/list.txt"), TEXT("C:/A B/out.mp4"));
    TestTrue(TEXT("Concat is stream copy with faststart"),
        Concat.Contains(TEXT("-f concat -safe 0 -i \"C:/A B/list.txt\"")) && Concat.Contains(TEXT("-c copy -movflags +faststart")));
    TestTrue(TEXT("Concat never overwrites (-n)"), Concat.Contains(TEXT("-n ")) && !Concat.Contains(TEXT(" -y ")));

    const FString Manual = ManualArguments(Config, TEXT("h264_nvenc"), TEXT("C:/A B/manual.mp4"));
    TestFalse(TEXT("Manual output is a single file, not a segment ring"), Manual.Contains(TEXT("-f segment")));
    TestTrue(TEXT("Manual keeps encoder, faststart and quoted output"),
        Manual.Contains(TEXT("-c:v h264_nvenc")) && Manual.Contains(TEXT("-movflags +faststart \"C:/A B/manual.mp4\"")));
    TestTrue(TEXT("Manual never overwrites"), Manual.Contains(TEXT(" -n ")) && !Manual.Contains(TEXT(" -y ")));

    const FString Gif = TerInstantReplayConversionPrivate::Arguments(TEXT("gif"), TEXT("C:/in.mp4"), TEXT("C:/out.gif"));
    TestTrue(TEXT("GIF uses palette generation"), Gif.Contains(TEXT("palettegen")) && Gif.Contains(TEXT("paletteuse")));
    const FString Webm = TerInstantReplayConversionPrivate::Arguments(TEXT("webm"), TEXT("C:/in.mp4"), TEXT("C:/out.webm"));
    TestTrue(TEXT("WebM uses VP9"), Webm.Contains(TEXT("-c:v libvpx-vp9")));
    TestTrue(TEXT("Unknown conversion format is rejected"),
        TerInstantReplayConversionPrivate::Arguments(TEXT("avi"), TEXT("C:/in.mp4"), TEXT("C:/out.avi")).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplaySegmentsTest,
    "TerInstantReplay.Policy.Segments", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplaySegmentsTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayPipelinePrivate;
    using namespace TerInstantReplayTestsPrivate;

    // 40 completed 1 s segments, written out of order.
    FString CSV;
    for (int32 Index = 39; Index >= 0; --Index)
    {
        CSV += CsvLine(Index, Index, Index + 1);
    }
    TArray<FTerReplaySegment> Selected = SelectSegments(CSV, 39.5, 30.0);
    TestEqual(TEXT("Completed segments ending after the cutoff are excluded; 30 s chosen"), Selected.Num(), 30);
    if (Selected.Num() == 30)
    {
        TestEqual(TEXT("First chosen starts 30 s before the last completed end"), Selected[0].Start, 9.0);
        TestEqual(TEXT("Last chosen ends at the last segment completed before the cutoff"), Selected.Last().End, 39.0);
        bool bSorted = true;
        for (int32 Index = 1; Index < Selected.Num(); ++Index)
        {
            bSorted &= Selected[Index - 1].End <= Selected[Index].Start + 0.0001;
        }
        TestTrue(TEXT("Chosen segments are contiguous and sorted"), bSorted);
    }

    FString Short;
    for (int32 Index = 0; Index < 10; ++Index)
    {
        Short += CsvLine(Index, Index, Index + 1);
    }
    TestEqual(TEXT("Less than the buffer: everything completed is used"), SelectSegments(Short, 100.0, 30.0).Num(), 10);

    const FString Hostile = TEXT("..\\buf_001.ts,0,1\nC:/x/buf_002.ts,1,2\nevil.ts,2,3\nbuf_003.ts,3,3\nbuf_004.ts,4\nbuf_005.ts,5,6\n\"buf_006.ts\",6,7\n");
    const TArray<FTerReplaySegment> Filtered = SelectSegments(Hostile, 100.0, 30.0);
    TestEqual(TEXT("Paths, foreign names, empty and malformed rows are ignored"), Filtered.Num(), 2);
    TestTrue(TEXT("Quoted plain names are accepted"), Filtered.ContainsByPredicate([](const FTerReplaySegment& Segment)
    {
        return Segment.File == TEXT("buf_006.ts");
    }));

    TestTrue(TEXT("Empty CSV yields nothing"), SelectSegments(FString(), 100.0, 30.0).IsEmpty());

    FString Partial;
    Partial += CsvLine(0, 0.0, 1.0);
    Partial += CsvLine(1, 1.0, 1.4);
    TestEqual(TEXT("A short final segment counts by its real length"), SelectSegments(Partial, 100.0, 1.2).Num(), 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayTimingTest,
    "TerInstantReplay.Policy.Timing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayTimingTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayPipelinePrivate;

    TestEqual(TEXT("First frame is due immediately"), FramesDue(0.0, 60, 0), int64(1));
    TestEqual(TEXT("One second later 61 frames are due in total"), FramesDue(1.0, 60, 0), int64(61));
    TestEqual(TEXT("Nothing due when caught up"), FramesDue(1.0, 60, 61), int64(0));
    TestEqual(TEXT("A slow capture is filled with repeats up to wall time"), FramesDue(2.0, 60, 61), int64(60));
    TestEqual(TEXT("Negative elapsed never schedules extra frames"), FramesDue(-1.0, 60, 1), int64(0));

    TestEqual(TEXT("Manual 10 s at 60 fps"), ManualFrameCount(0.0, 10.0, 60), int64(600));
    TestEqual(TEXT("Manual zero-length still writes one frame"), ManualFrameCount(5.0, 5.0, 60), int64(1));
    TestEqual(TEXT("Manual stop before start writes one frame"), ManualFrameCount(5.0, 4.0, 60), int64(1));

    TestTrue(TEXT("Queue accepts the first save"), CanQueueSave(0));
    TestTrue(TEXT("Queue accepts one waiting save"), CanQueueSave(1));
    TestFalse(TEXT("Queue rejects a third (one active + one waiting, D9)"), CanQueueSave(2));

    const FTerInstantReplayBufferBudget Default = UTerInstantReplaySettings::CalculateBufferBudget(30, 12);
    TestEqual(TEXT("Default ring: 40 segments (D12)"), Default.SegmentCount, int64(40));
    TestEqual(TEXT("Default ring: 60 decimal MB (D12)"), Default.EstimatedMegabytes, 60.0);
    const FTerInstantReplayBufferBudget Larger = UTerInstantReplaySettings::CalculateBufferBudget(45, 20);
    TestEqual(TEXT("Ring grows with settings (D12)"), Larger.SegmentCount, int64(55));
    TestEqual(TEXT("Disk estimate grows with bitrate (D12)"), Larger.EstimatedMegabytes, 137.5);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayNamesMetadataTest,
    "TerInstantReplay.Policy.NamesAndMetadata", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayNamesMetadataTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayPipelinePrivate;

    const FDateTime Time(2026, 11, 6, 13, 5, 9);
    const FGuid IdA = FGuid::NewGuid();
    const FGuid IdB = FGuid::NewGuid();
    const FString Name = OutputName(TEXT("L_Test:Map/Sub"), Time, IdA, TEXT("mp4"));
    TestFalse(TEXT("Map names cannot inject path separators"), Name.Contains(TEXT("/")) || Name.Contains(TEXT("\\")) || Name.Contains(TEXT(":")));
    TestTrue(TEXT("Name carries timestamp and extension"), Name.Contains(TEXT("20261106_130509")) && Name.EndsWith(TEXT(".mp4")));
    TestNotEqual(TEXT("Same map and second still produce distinct names"), Name, OutputName(TEXT("L_Test:Map/Sub"), Time, IdB, TEXT("mp4")));
    TestTrue(TEXT("Screenshot extension"), OutputName(TEXT("Map"), Time, IdA, TEXT("png")).EndsWith(TEXT(".png")));

    FTerReplayMetadata Data;
    Data.Map = TEXT("L_Arena");
    Data.SavedAt = TEXT("2026-11-06T13:05:09Z");
    Data.Encoder = TEXT("h264_nvenc");
    Data.PIESeconds = 42.5;
    Data.Duration = 30.0;
    Data.CaptureFPS = 58.0;
    Data.Repeats = 7;
    Data.Drops = 2;
    TSharedPtr<FJsonObject> Object;
    TJsonReaderFactory<>::Create(SerializeMetadata(Data, TEXT(" abc1234\n")));
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SerializeMetadata(Data, TEXT(" abc1234\n"))), Object);
    if (!TestTrue(TEXT("Metadata is valid JSON"), Object.IsValid()))
    {
        return false;
    }
    TestEqual(TEXT("map"), Object->GetStringField(TEXT("map")), FString(TEXT("L_Arena")));
    TestEqual(TEXT("git commit is trimmed"), Object->GetStringField(TEXT("git_commit")), FString(TEXT("abc1234")));
    TestEqual(TEXT("pie elapsed"), Object->GetNumberField(TEXT("pie_elapsed_seconds")), 42.5);
    TestEqual(TEXT("clip duration"), Object->GetNumberField(TEXT("clip_duration_seconds")), 30.0);
    TestEqual(TEXT("encoder"), Object->GetStringField(TEXT("encoder")), FString(TEXT("h264_nvenc")));
    TestEqual(TEXT("capture fps"), Object->GetNumberField(TEXT("actual_capture_fps")), 58.0);
    TestEqual(TEXT("repeats"), Object->GetNumberField(TEXT("repeated_frames")), 7.0);
    TestEqual(TEXT("drops"), Object->GetNumberField(TEXT("dropped_frames")), 2.0);
    TestTrue(TEXT("engine and plugin versions"), Object->HasField(TEXT("engine_version")) && Object->HasField(TEXT("plugin_version")));
    TestFalse(TEXT("No player block without a pawn"), Object->HasField(TEXT("player")));

    Data.bHasPawn = true;
    Data.Location = FVector(1, 2, 3);
    Data.Rotation = FRotator(10, 20, 30);
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SerializeMetadata(Data, FString())), Object);
    const TSharedPtr<FJsonObject>* Player = nullptr;
    if (TestTrue(TEXT("Player block with a pawn"), Object.IsValid() && Object->TryGetObjectField(TEXT("player"), Player)))
    {
        TestEqual(TEXT("player x"), (*Player)->GetNumberField(TEXT("x")), 1.0);
        TestEqual(TEXT("player yaw"), (*Player)->GetNumberField(TEXT("yaw")), 20.0);
    }
    TestEqual(TEXT("Missing git commit is an empty string"), Object->GetStringField(TEXT("git_commit")), FString());
    return true;
}

// ---------------------------------------------------------------- discovery

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayDiscoveryCandidatesTest,
    "TerInstantReplay.Discovery.Candidates", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayDiscoveryCandidatesTest::RunTest(const FString& Parameters)
{
    const FString Root = TerInstantReplayTestsPrivate::MakeTempDirectory(TEXT("Candidates"));
    const FString LocalAppData = FPaths::Combine(Root, TEXT("LocalAppData"));
    IFileManager::Get().MakeDirectory(*FPaths::Combine(LocalAppData, TEXT("Microsoft/WinGet/Packages/Gyan.FFmpeg_Test/ffmpeg-9.0-full_build/bin")), true);

    const TArray<FString> Candidates = FTerInstantReplayFfmpegDiscovery::BuildCandidatePaths(
        TEXT("D:/Tools/custom/ffmpeg.exe"), TEXT("C:/PathA;\"C:/Path B\";;C:/PathA"), LocalAppData);
    TestTrue(TEXT("At least configured, PATH, winget candidates"), Candidates.Num() >= 5);
    if (Candidates.Num() >= 5)
    {
        TestEqual(TEXT("Configured path first (D10)"), Candidates[0], FString(TEXT("D:/Tools/custom/ffmpeg.exe")));
        TestEqual(TEXT("PATH entries next, in order"), Candidates[1], FString(TEXT("C:/PathA/ffmpeg.exe")));
        TestEqual(TEXT("Quoted PATH entry"), Candidates[2], FString(TEXT("C:/Path B/ffmpeg.exe")));
        const int32 Links = Candidates.IndexOfByPredicate([](const FString& Path)
        {
            return Path.EndsWith(TEXT("Microsoft/WinGet/Links/ffmpeg.exe"));
        });
        const int32 Package = Candidates.IndexOfByPredicate([](const FString& Path)
        {
            return Path.Contains(TEXT("Gyan.FFmpeg_Test/ffmpeg-9.0-full_build/bin/ffmpeg.exe"));
        });
        TestTrue(TEXT("WinGet Links follows PATH"), Links > 2);
        TestTrue(TEXT("Gyan package bin found and after Links"), Package > Links);
    }
    int32 PathA = 0;
    for (const FString& Candidate : Candidates)
    {
        PathA += Candidate.Equals(TEXT("C:/PathA/ffmpeg.exe"), ESearchCase::IgnoreCase) ? 1 : 0;
    }
    TestEqual(TEXT("Duplicates removed"), PathA, 1);

    const TArray<FString> NoConfig = FTerInstantReplayFfmpegDiscovery::BuildCandidatePaths(FString(), TEXT("C:/PathA"), FString());
    TestTrue(TEXT("Empty configured path adds nothing"), NoConfig.Num() > 0 && NoConfig[0] == TEXT("C:/PathA/ffmpeg.exe"));

    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayDiscoveryProbeTest,
    "TerInstantReplay.Discovery.Probe", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayDiscoveryProbeTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayTestsPrivate;

    FTerInstantReplayFfmpegQuery Missing;
    Missing.bUseInjectedCandidates = true;
    Missing.CandidatePaths = { TEXT("C:/Ter/does/not/exist/ffmpeg.exe") };
    const FTerInstantReplayFfmpegResult NotFound = DiscoverOnWorker(Missing, false);
    TestEqual(TEXT("Missing candidate -> unavailable"), NotFound.Status, ETerInstantReplayFfmpegStatus::Unavailable);
    TestFalse(TEXT("Unavailable carries a reason"), NotFound.FailureReason.IsEmpty());

    FTerInstantReplayFfmpegQuery NotFfmpeg;
    NotFfmpeg.bUseInjectedCandidates = true;
    NotFfmpeg.CandidatePaths = { FPaths::Combine(FPlatformMisc::GetEnvironmentVariable(TEXT("SystemRoot")), TEXT("System32/where.exe")) };
    const FTerInstantReplayFfmpegResult Wrong = DiscoverOnWorker(NotFfmpeg, false);
    TestEqual(TEXT("A non-ffmpeg executable is rejected by the version check"), Wrong.Status, ETerInstantReplayFfmpegStatus::Unavailable);

    const FTerInstantReplayFfmpegResult Cancelled = DiscoverOnWorker(Missing, true);
    TestEqual(TEXT("Cancel before start -> cancelled"), Cancelled.Status, ETerInstantReplayFfmpegStatus::Cancelled);

    const FString Ffmpeg = FindFfmpeg();
    if (Ffmpeg.IsEmpty())
    {
        AddWarning(TEXT("ffmpeg not installed on this machine; real probe skipped."));
        return true;
    }
    FTerInstantReplayFfmpegQuery Real;
    Real.bUseInjectedCandidates = true;
    Real.CandidatePaths = { TEXT("C:/Ter/does/not/exist/ffmpeg.exe"), Ffmpeg };
    const FTerInstantReplayFfmpegResult Found = DiscoverOnWorker(Real, false);
    TestEqual(TEXT("Falls through to the first working candidate"), Found.Status, ETerInstantReplayFfmpegStatus::Available);
    TestEqual(TEXT("Executable path reported"), Found.ExecutablePath, Ffmpeg);
    TestTrue(TEXT("Version line reported"), Found.Version.StartsWith(TEXT("ffmpeg version")));
    AddInfo(FString::Printf(TEXT("ffmpeg: %s (%s)"), *Found.ExecutablePath, *Found.Version));
    return true;
}

// ---------------------------------------------------------------- editor registration and session gates

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRegistrationTest,
    "TerInstantReplay.Editor.Registration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRegistrationTest::RunTest(const FString& Parameters)
{
    FTerInstantReplayEditorModule* Module = FModuleManager::GetModulePtr<FTerInstantReplayEditorModule>(TEXT("TerInstantReplayEditor"));
    if (!TestNotNull(TEXT("Editor module loaded (EnabledByDefault, PostEngineInit)"), Module))
    {
        return false;
    }
    const FTerInstantReplayRegistrationState State = Module->GetRegistrationState();
    TestTrue(TEXT("SaveReplay mapped in GlobalPlayWorldActions"), State.bSaveCommandMapped);
    TestTrue(TEXT("Manual recording mapped"), State.bManualCommandMapped);
    TestTrue(TEXT("Screenshot mapped"), State.bScreenshotCommandMapped);
    TestTrue(TEXT("Save console command registered"), State.bConsoleCommandRegistered);
    for (const TCHAR* Command : { TEXT("TerInstantReplay.Save"), TEXT("TerInstantReplay.Record"), TEXT("TerInstantReplay.Screenshot"), TEXT("TerInstantReplay.Convert") })
    {
        TestNotNull(FString(TEXT("Console object ")) + Command, IConsoleManager::Get().FindConsoleObject(Command));
    }
    TestTrue(TEXT("PIE delegates bound"), State.bPIEDelegatesRegistered);
    TestTrue(TEXT("Engine pre-exit delegate bound"), State.bExitDelegateRegistered);
    AddInfo(FString::Printf(TEXT("Toolbar entry registered: %s"), State.bToolbarRegistered ? TEXT("yes") : TEXT("no (ToolMenus UI may be absent headless)")));

    // Outside PIE: zero recurring work (D9, D11).
    TestFalse(TEXT("No session outside PIE"), State.bSessionPresent);
    TestFalse(TEXT("No recording outside PIE"), State.bRecordingActive);
    TestFalse(TEXT("No capture callback outside PIE"), State.bCaptureDelegateRegistered);
    TestFalse(TEXT("No frame hook outside PIE"), State.bFrameDelegateRegistered);
    TestFalse(TEXT("No throttle override outside PIE"), State.bThrottleDelegateRegistered);

    const UTerInstantReplaySettings* Defaults = GetDefault<UTerInstantReplaySettings>();
    TestNotNull(TEXT("Settings CDO"), Defaults);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplaySessionGatesTest,
    "TerInstantReplay.Session.Gates", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplaySessionGatesTest::RunTest(const FString& Parameters)
{
    const FString Root = TerInstantReplayTestsPrivate::MakeTempDirectory(TEXT("Session"));
    TArray<FTerReplayResult> Results;

    FTerInstantReplayFfmpegResult Available;
    Available.Status = ETerInstantReplayFfmpegStatus::Available;
    Available.ExecutablePath = TEXT("C:/Ter/never/started/ffmpeg.exe");
    FTerInstantReplayFfmpegResult Unavailable;
    Unavailable.Status = ETerInstantReplayFfmpegStatus::Unavailable;
    Unavailable.FailureReason = TEXT("not installed");

    {
        FTerInstantReplaySessionConfig Config = TerInstantReplayTestsPrivate::MakeConfig(Root, 30);
        FTerInstantReplaySession Session(Config, 5);
        Session.OnResult = [&Results](const FTerReplayResult& Result)
        {
            Results.Add(Result);
        };
        TestEqual(TEXT("Waits for discovery"), Session.GetState(), ETerInstantReplaySessionState::WaitingForFfmpeg);
        Session.ApplyFfmpegResult(4, Available);
        TestEqual(TEXT("Stale discovery generation ignored"), Session.GetState(), ETerInstantReplaySessionState::WaitingForFfmpeg);
        Session.ApplyFfmpegResult(5, Unavailable);
        TestEqual(TEXT("No ffmpeg -> unavailable"), Session.GetState(), ETerInstantReplaySessionState::FfmpegUnavailable);
        TestFalse(TEXT("No ffmpeg -> not recording (D11)"), Session.IsRecordingActive());
        TestFalse(TEXT("No ffmpeg -> no throttle override"), Session.IsThrottleDelegateRegistered());
        TestFalse(TEXT("No ffmpeg -> no capture callback"), Session.IsCaptureRegistered());
        TestFalse(TEXT("No ffmpeg -> no frame hook"), Session.IsFrameDelegateRegistered());

        Results.Reset();
        Session.ToggleManualRecording();
        TestTrue(TEXT("Manual recording without ffmpeg shows install guidance (D11)"),
            Results.Num() == 1 && Results[0].bFailure && Results[0].Message.Contains(TEXT("winget install Gyan.FFmpeg")));
        TestFalse(TEXT("Manual recording not started"), Session.IsManualRecording());

        Results.Reset();
        Session.SaveReplay();
        TestTrue(TEXT("Save without a recording buffer reports a failure"), Results.Num() == 1 && Results[0].bFailure);

        Results.Reset();
        Session.Screenshot();
        TestTrue(TEXT("Screenshot is attempted without ffmpeg and reports missing PIE viewport here"),
            Results.Num() == 1 && Results[0].bFailure && Results[0].Message.Contains(TEXT("viewport")));

        Session.Stop();
        TestEqual(TEXT("Stopped"), Session.GetState(), ETerInstantReplaySessionState::Stopped);
        Session.ApplyFfmpegResult(5, Available);
        TestEqual(TEXT("Discovery after stop is ignored"), Session.GetState(), ETerInstantReplaySessionState::Stopped);
    }

    {
        FTerInstantReplaySessionConfig Config = TerInstantReplayTestsPrivate::MakeConfig(Root, 30);
        Config.bAutomaticallyRecordReplay = false;
        FTerInstantReplaySession Session(Config, 9);
        Session.ApplyFfmpegResult(9, Available);
        TestEqual(TEXT("ffmpeg available -> ready"), Session.GetState(), ETerInstantReplaySessionState::Ready);
        TestFalse(TEXT("Automatic replay off -> does not start (D11)"), Session.CanStartAutomaticReplay());
        TestFalse(TEXT("Automatic replay off -> not recording"), Session.IsRecordingActive());
        TestFalse(TEXT("Automatic replay off -> no throttle override"), Session.IsThrottleDelegateRegistered());
        TestFalse(TEXT("Automatic replay off -> no capture callback"), Session.IsCaptureRegistered());
        TestTrue(TEXT("Idle session is finished"), Session.IsFinished());
    }

    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}

// ---------------------------------------------------------------- process and pipeline (real ffmpeg)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayDeadChildTest,
    "TerInstantReplay.Process.DeadChild", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayDeadChildTest::RunTest(const FString& Parameters)
{
    const FString Ffmpeg = TerInstantReplayTestsPrivate::FindFfmpeg();
    if (Ffmpeg.IsEmpty())
    {
        AddWarning(TEXT("ffmpeg not installed; dead-child pipe test skipped."));
        return true;
    }
    const FString Root = TerInstantReplayTestsPrivate::MakeTempDirectory(TEXT("DeadChild"));
    struct FOutcome
    {
        bool bStarted = false;
        bool bWriteFailed = false;
        bool bFinishOK = true;
        double Seconds = 0;
    };
    const FOutcome Outcome = Async(EAsyncExecution::Thread, [Ffmpeg, Root]()
    {
        FOutcome Result;
        FTerReplayProcess Process;
        TAtomic<bool> Stop(false);
        Result.bStarted = Process.Start(Ffmpeg,
            TEXT("-hide_banner -loglevel error -f rawvideo -pix_fmt bgra -s 16x16 -framerate 60 -i - -c:v ter_no_such_encoder -f null -"),
            FPaths::Combine(Root, TEXT("dead.log")), true);
        // 1 MiB writes exceed the 4 MiB pipe quota quickly, so writes must observe the child's exit
        // instead of all landing in the buffer before ffmpeg has even failed. Bounded at 10 s.
        TArray<uint8> Frame;
        Frame.SetNumZeroed(1024 * 1024);
        const double Start = FPlatformTime::Seconds();
        while (Result.bStarted && FPlatformTime::Seconds() - Start < 10.0)
        {
            if (!Process.Write(Frame.GetData(), Frame.Num(), Stop))
            {
                Result.bWriteFailed = true;
                break;
            }
        }
        Result.Seconds = FPlatformTime::Seconds() - Start;
        Result.bFinishOK = Process.Finish(Stop, 5);
        return Result;
    }).Get();
    TestTrue(TEXT("Process starts"), Outcome.bStarted);
    TestTrue(TEXT("Writing to an exited ffmpeg fails instead of hanging (R1 item 6)"), Outcome.bWriteFailed);
    TestTrue(TEXT("Failure detected within 8 s"), Outcome.Seconds < 8.0);
    TestFalse(TEXT("Non-zero exit is reported"), Outcome.bFinishOK);
    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayEncoderFailureTest,
    "TerInstantReplay.Pipeline.EncoderFailure", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayEncoderFailureTest::RunTest(const FString& Parameters)
{
    const FString Root = TerInstantReplayTestsPrivate::MakeTempDirectory(TEXT("EncoderFailure"));
    const TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> Pipeline = MakeShared<FTerReplayPipeline, ESPMode::ThreadSafe>(
        TerInstantReplayTestsPrivate::MakeConfig(Root, 5), TEXT("C:/Ter/does/not/exist/ffmpeg.exe"), FGuid::NewGuid());
    TFuture<void> Run = Async(EAsyncExecution::Thread, [Pipeline]()
    {
        Pipeline->Run();
    });
    const bool bFinished = Run.WaitFor(FTimespan::FromSeconds(30));
    TestTrue(TEXT("Run returns when every encoder fails"), bFinished);
    if (!bFinished)
    {
        Pipeline->bCancel.Store(true);
        Run.Wait();
    }
    TestTrue(TEXT("Failure flagged"), Pipeline->bFailed.Load());
    TestTrue(TEXT("Done flagged"), Pipeline->bDone.Load());
    TestFalse(TEXT("Frames never accepted"), Pipeline->bAcceptFrames.Load());
    TestEqual(TEXT("One failure result for the user"), TerInstantReplayTestsPrivate::CountResults(*Pipeline, TEXT("All FFmpeg encoders failed"), true), 1);
    TestFalse(TEXT("Buffer directory cleaned"), IFileManager::Get().DirectoryExists(*Pipeline->Directory));
    TestFalse(TEXT("Save rejected after failure"), Pipeline->QueueSave(FTerReplaySaveRequest()));
    TArray<FString> Logs;
    IFileManager::Get().FindFiles(Logs, *FPaths::Combine(Root, TEXT("encoder_*.log")), true, false);
    TestTrue(TEXT("Failed encoder logs are kept for diagnosis (L1)"), Logs.Num() > 0);
    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayEndToEndTest,
    "TerInstantReplay.Pipeline.EndToEnd", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayEndToEndTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayTestsPrivate;

    const FString Ffmpeg = FindFfmpeg();
    if (Ffmpeg.IsEmpty())
    {
        AddWarning(TEXT("ffmpeg not installed; end-to-end recording test skipped."));
        return true;
    }
    const FString Root = MakeTempDirectory(TEXT("EndToEnd"));
    const int32 BufferSeconds = 5;
    const TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> Pipeline = MakeShared<FTerReplayPipeline, ESPMode::ThreadSafe>(
        MakeConfig(Root, BufferSeconds), Ffmpeg, FGuid::NewGuid());

    TFuture<void> Run = Async(EAsyncExecution::Thread, [Pipeline]()
    {
        Pipeline->Run();
    });

    // Synthetic 60 fps capture with a frame-number barcode (stands in for the render-thread readback).
    TAtomic<bool> bFeed(true);
    TAtomic<int32> Published(-1);
    TFuture<void> Feeder = Async(EAsyncExecution::Thread, [Pipeline, &bFeed, &Published]()
    {
        TArray<uint8> Frame;
        FillBackground(Frame);
        int32 Index = 0;
        double Next = 0;
        while (bFeed.Load())
        {
            if (!Pipeline->bAcceptFrames.Load())
            {
                FPlatformProcess::Sleep(0.005f);
                continue;
            }
            const double Now = FPlatformTime::Seconds();
            if (Next == 0)
            {
                Next = Now;
            }
            if (Now < Next)
            {
                FPlatformProcess::Sleep(FMath::Max(0.0f, static_cast<float>(Next - Now) - 0.001f));
                continue;
            }
            DrawFrame(Frame, Index);
            Pipeline->Publish(Frame.GetData(), Width);
            Published.Store(Index);
            ++Index;
            Next += 1.0 / 60.0;
        }
    });

    const auto StopAll = [&]()
    {
        bFeed.Store(false);
        Pipeline->bStop.Store(true);
        Feeder.Wait();
        if (!Run.WaitFor(FTimespan::FromSeconds(60)))
        {
            Pipeline->bCancel.Store(true);
            Run.Wait();
        }
    };

    if (!TestTrue(TEXT("Encoder probe succeeds and recording starts"), WaitUntil([&]()
    {
        return Pipeline->bStarted.Load() || Pipeline->bDone.Load();
    }, 60.0) && Pipeline->bStarted.Load()))
    {
        StopAll();
        return false;
    }
    FString Encoder;
    {
        FScopeLock Lock(&Pipeline->Mutex);
        Encoder = Pipeline->Encoder;
    }
    AddInfo(FString::Printf(TEXT("Selected encoder: %s"), *Encoder));
    TestFalse(TEXT("Encoder selected"), Encoder.IsEmpty());

    // Record longer than the buffer so the ring has wrapped once.
    FPlatformProcess::Sleep(BufferSeconds + 4.0f);

    const FString ClipA = FPaths::Combine(Root, TEXT("ClipA.mp4"));
    const FString ClipB = FPaths::Combine(Root, TEXT("ClipB.mp4"));
    FTerReplaySaveRequest Request;
    Request.Metadata.Map = TEXT("AutomationMap");
    Request.Metadata.ProjectDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
    Request.Metadata.bHasPawn = true;
    Request.Metadata.Location = FVector(100, 200, 300);
    // Replay saves get encoder/stat fields from FTerInstantReplaySession::CaptureMetadata on the game thread; mirror that here.
    Request.Metadata.Encoder = Encoder;
    Request.Cutoff = FPlatformTime::Seconds() - Pipeline->StartSeconds.Load();
    const int32 PublishedAtSave = Published.Load();
    Request.Output = ClipA;
    TestTrue(TEXT("First save accepted"), Pipeline->QueueSave(Request));
    Request.Output = ClipB;
    TestTrue(TEXT("Second save waits in the queue"), Pipeline->QueueSave(Request));
    Request.Output = FPaths::Combine(Root, TEXT("ClipC.mp4"));
    TestFalse(TEXT("Third save rejected while one is active and one waits (D9)"), Pipeline->QueueSave(Request));

    // Manual recording runs alongside the replay ring.
    const FString Manual = FPaths::Combine(Root, TEXT("Manual.mp4"));
    FTerReplaySaveRequest ManualRequest;
    ManualRequest.Metadata.Map = TEXT("AutomationMap");
    ManualRequest.Metadata.ProjectDirectory = Request.Metadata.ProjectDirectory;
    ManualRequest.Output = Manual;
    Pipeline->BeginManual(ManualRequest);
    TestTrue(TEXT("Manual recording becomes active"), WaitUntil([&]()
    {
        return Pipeline->bManualActive.Load();
    }, 10.0));
    FPlatformProcess::Sleep(3.0f);
    Pipeline->EndManual();

    TestTrue(TEXT("Both replay saves report success"), WaitUntil([&]()
    {
        return CountResults(*Pipeline, TEXT("Saved "), false) - CountResults(*Pipeline, TEXT("Saved manual"), false) >= 2;
    }, 60.0));
    TestTrue(TEXT("Manual recording reports success"), WaitUntil([&]()
    {
        return CountResults(*Pipeline, TEXT("Saved manual recording"), false) == 1;
    }, 30.0));
    TestTrue(TEXT("Recording still running after saves"), !Pipeline->bFailed.Load() && !Pipeline->bDone.Load());

    StopAll();
    TestTrue(TEXT("Run finished"), Pipeline->bDone.Load());
    TestFalse(TEXT("No pipeline failure"), Pipeline->bFailed.Load());
    TestFalse(TEXT("Buffer directory removed after stop"), IFileManager::Get().DirectoryExists(*Pipeline->Directory));
    for (const FTerReplayResult& Result : CopyResults(*Pipeline))
    {
        if (Result.bFailure)
        {
            AddError(FString::Printf(TEXT("Unexpected failure result: %s"), *Result.Message));
        }
    }

    for (const FString& Clip : { ClipA, ClipB })
    {
        if (!TestTrue(Clip + TEXT(" exists"), IFileManager::Get().FileExists(*Clip)))
        {
            continue;
        }
        FString Errors;
        TestTrue(Clip + TEXT(" decodes without errors (completed segments only, F13)"), DecodesCleanly(Ffmpeg, Clip, Errors));
        if (!Errors.IsEmpty())
        {
            AddError(Errors.Left(400));
        }
        const double Duration = ProbeDuration(Ffmpeg, Clip);
        TestTrue(FString::Printf(TEXT("%s duration %.2f within [buffer, buffer+1.5]"), *Clip, Duration),
            Duration >= BufferSeconds - 0.05 && Duration <= BufferSeconds + 1.5);
        TestEqual(Clip + TEXT(" is 4:2:0"), ProbePixelFormat(Ffmpeg, Clip), FString(TEXT("yuv420p")));

        TArray<int32> Indices;
        if (TestTrue(Clip + TEXT(" barcodes readable"), ReadBarcodes(Ffmpeg, Clip, Indices)))
        {
            int32 Backwards = 0;
            int32 MaxJump = 0;
            for (int32 Index = 1; Index < Indices.Num(); ++Index)
            {
                Backwards += Indices[Index] < Indices[Index - 1] ? 1 : 0;
                MaxJump = FMath::Max(MaxJump, Indices[Index] - Indices[Index - 1]);
            }
            AddInfo(FString::Printf(TEXT("%s: frames=%d first=%d last=%d publishedAtSave=%d maxJump=%d"),
                *Clip, Indices.Num(), Indices[0], Indices.Last(), PublishedAtSave, MaxJump));
            TestEqual(Clip + TEXT(" never goes back in time"), Backwards, 0);
            TestTrue(Clip + TEXT(" no large gaps (<= 6 published frames)"), MaxJump <= 6);
            TestTrue(Clip + TEXT(" starts after the ring wrapped (old frames evicted)"), Indices[0] > 60);
            TestTrue(Clip + TEXT(" ends no later than the save request"), Indices.Last() <= PublishedAtSave + 1);
            TestTrue(Clip + TEXT(" ends within ~1.5 s of the save request"), Indices.Last() >= PublishedAtSave - 90);
        }
    }

    const TSharedPtr<FJsonObject> Json = LoadJson(FPaths::ChangeExtension(ClipA, TEXT("json")));
    if (TestTrue(TEXT("Metadata JSON written next to the clip (D8)"), Json.IsValid()))
    {
        TestEqual(TEXT("metadata map"), Json->GetStringField(TEXT("map")), FString(TEXT("AutomationMap")));
        TestEqual(TEXT("metadata encoder"), Json->GetStringField(TEXT("encoder")), Encoder);
        TestTrue(TEXT("metadata duration"), Json->GetNumberField(TEXT("clip_duration_seconds")) >= BufferSeconds);
        TestTrue(TEXT("metadata player"), Json->HasField(TEXT("player")));
        const FString Commit = Json->GetStringField(TEXT("git_commit"));
        AddInfo(FString::Printf(TEXT("git_commit='%s'"), *Commit));
        if (Commit.IsEmpty())
        {
            AddWarning(TEXT("git_commit empty (git.exe not on PATH of the editor process?)"));
        }
    }

    if (TestTrue(TEXT("Manual clip exists"), IFileManager::Get().FileExists(*Manual)))
    {
        FString Errors;
        TestTrue(TEXT("Manual clip decodes without errors"), DecodesCleanly(Ffmpeg, Manual, Errors));
        const double Duration = ProbeDuration(Ffmpeg, Manual);
        TestTrue(FString::Printf(TEXT("Manual duration %.2f about 3 s"), Duration), Duration >= 2.5 && Duration <= 4.0);
        TestTrue(TEXT("Manual metadata JSON"), IFileManager::Get().FileExists(*FPaths::ChangeExtension(Manual, TEXT("json"))));
    }

    if (IFileManager::Get().FileExists(*ClipA))
    {
        for (const TCHAR* Format : { TEXT("gif"), TEXT("webm") })
        {
            const TSharedRef<FTerReplayConversionJob, ESPMode::ThreadSafe> Job = MakeShared<FTerReplayConversionJob, ESPMode::ThreadSafe>();
            Job->Executable = Ffmpeg;
            Job->Format = Format;
            Job->Input = ClipA;
            Job->Output = FPaths::ChangeExtension(ClipA, Format);
            Async(EAsyncExecution::Thread, [Job]()
            {
                Job->Run();
            }).Wait();
            TestFalse(FString(Format) + TEXT(" conversion succeeds"), Job->Result.bFailure);
            TestTrue(FString(Format) + TEXT(" output exists"), IFileManager::Get().FileExists(*Job->Output));
            TestTrue(FString(Format) + TEXT(" output has a duration"), ProbeDuration(Ffmpeg, Job->Output) > 1.0);

            const TSharedRef<FTerReplayConversionJob, ESPMode::ThreadSafe> Again = MakeShared<FTerReplayConversionJob, ESPMode::ThreadSafe>();
            Again->Executable = Ffmpeg;
            Again->Format = Format;
            Again->Input = ClipA;
            Again->Output = Job->Output;
            Async(EAsyncExecution::Thread, [Again]()
            {
                Again->Run();
            }).Wait();
            TestTrue(FString(Format) + TEXT(" refuses to overwrite and keeps the existing file"),
                Again->Result.bFailure && IFileManager::Get().FileExists(*Job->Output));
        }
    }

    if (!HasAnyErrors())
    {
        IFileManager::Get().DeleteDirectory(*Root, false, true);
    }
    else
    {
        AddInfo(FString::Printf(TEXT("Artifacts kept for diagnosis: %s"), *Root));
    }
    return true;
}

// ---------------------------------------------------------------- R0~R4 review fixes

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayManualFinalizeTimeoutTest,
    "TerInstantReplay.Policy.ManualFinalizeTimeout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayManualFinalizeTimeoutTest::RunTest(const FString& Parameters)
{
    using TerInstantReplayPipelinePrivate::ManualFinalizeTimeout;

    TestEqual(TEXT("Empty recording still gets 30 s (M3)"), ManualFinalizeTimeout(0.0), 30.0);
    TestEqual(TEXT("Negative length clamps to 30 s"), ManualFinalizeTimeout(-5.0), 30.0);
    TestEqual(TEXT("Default maximum 300 s gets 60 s"), ManualFinalizeTimeout(300.0), 60.0);
    TestEqual(TEXT("Setting maximum 3600 s gets 390 s"), ManualFinalizeTimeout(3600.0), 390.0);
    TestTrue(TEXT("Grows with recording length"), ManualFinalizeTimeout(600.0) > ManualFinalizeTimeout(60.0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayManualFailureFlagTest,
    "TerInstantReplay.Pipeline.ManualFailureFlag", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayManualFailureFlagTest::RunTest(const FString& Parameters)
{
    // No Run(): only the BeginManual/EndManual state machine (M1). The constructor touches no files.
    const TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> Pipeline = MakeShared<FTerReplayPipeline, ESPMode::ThreadSafe>(
        TerInstantReplayTestsPrivate::MakeConfig(FPaths::Combine(FPaths::AutomationTransientDir(), TEXT("TerInstantReplay"), TEXT("Unused")), 5),
        TEXT("C:/Ter/unused/ffmpeg.exe"), FGuid::NewGuid());
    FTerReplaySaveRequest Request;
    Request.Output = TEXT("C:/Ter/unused/Manual.mp4");

    Pipeline->bManualFailed.Store(true);
    Pipeline->BeginManual(Request);
    TestFalse(TEXT("A new manual recording clears the previous failure (M1)"), Pipeline->bManualFailed.Load());
    {
        FScopeLock Lock(&Pipeline->Mutex);
        TestTrue(TEXT("New request accepted"), Pipeline->bManualRequested && Pipeline->bManualPending);
    }

    // Previous recording stopped but still finalizing: a new start is refused and must not erase that recording's failure.
    Pipeline->EndManual();
    Pipeline->bManualActive.Store(true);
    Pipeline->bManualFailed.Store(true);
    Pipeline->BeginManual(Request);
    TestTrue(TEXT("Start refused while finalizing keeps the finishing recording's failure"), Pipeline->bManualFailed.Load());
    {
        FScopeLock Lock(&Pipeline->Mutex);
        TestFalse(TEXT("Refused start is not requested"), Pipeline->bManualRequested);
    }

    Pipeline->bManualActive.Store(false);
    Pipeline->BeginManual(Request);
    TestFalse(TEXT("Start after finalize clears the failure"), Pipeline->bManualFailed.Load());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayManualRetryTest,
    "TerInstantReplay.Pipeline.ManualRetryAfterFailure", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayManualRetryTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayTestsPrivate;

    const FString Ffmpeg = FindFfmpeg();
    if (Ffmpeg.IsEmpty())
    {
        AddWarning(TEXT("ffmpeg not installed; manual retry test skipped."));
        return true;
    }
    const FString Root = MakeTempDirectory(TEXT("ManualRetry"));
    const TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> Pipeline = MakeShared<FTerReplayPipeline, ESPMode::ThreadSafe>(
        MakeConfig(Root, 5), Ffmpeg, FGuid::NewGuid());
    TFuture<void> Run = Async(EAsyncExecution::Thread, [Pipeline]()
    {
        Pipeline->Run();
    });
    TAtomic<bool> bFeed(true);
    TFuture<void> Feeder = Async(EAsyncExecution::Thread, [Pipeline, &bFeed]()
    {
        TArray<uint8> Frame;
        FillBackground(Frame);
        int32 Index = 0;
        while (bFeed.Load())
        {
            if (Pipeline->bAcceptFrames.Load())
            {
                DrawFrame(Frame, Index++);
                Pipeline->Publish(Frame.GetData(), Width);
            }
            FPlatformProcess::Sleep(1.0f / 60.0f);
        }
    });
    const auto StopAll = [&]()
    {
        bFeed.Store(false);
        Pipeline->bStop.Store(true);
        Feeder.Wait();
        if (!Run.WaitFor(FTimespan::FromSeconds(60)))
        {
            Pipeline->bCancel.Store(true);
            Run.Wait();
        }
    };

    if (!TestTrue(TEXT("Recording starts"), WaitUntil([&]()
    {
        return Pipeline->bStarted.Load() || Pipeline->bDone.Load();
    }, 60.0) && Pipeline->bStarted.Load()))
    {
        StopAll();
        return false;
    }

    // 1) The first manual recording fails: its output file already exists.
    const FString Blocked = FPaths::Combine(Root, TEXT("Blocked.mp4"));
    FFileHelper::SaveStringToFile(TEXT("existing"), *Blocked);
    FTerReplaySaveRequest First;
    First.Metadata.Map = TEXT("AutomationMap");
    First.Metadata.ProjectDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
    First.Output = Blocked;
    Pipeline->BeginManual(First);
    TestTrue(TEXT("First manual recording fails and raises the failure flag"), WaitUntil([&]()
    {
        return Pipeline->bManualFailed.Load() && !Pipeline->bManualActive.Load();
    }, 10.0));
    TestEqual(TEXT("One failure result for the existing output"), CountResults(*Pipeline, TEXT("Manual output already exists"), true), 1);
    TestTrue(TEXT("Existing user file is not deleted"), IFileManager::Get().FileExists(*Blocked));

    // 2) The session toggles off on the failure, then the user starts again (M1).
    Pipeline->EndManual();
    const FString Retry = FPaths::Combine(Root, TEXT("Retry.mp4"));
    FTerReplaySaveRequest Second = First;
    Second.Output = Retry;
    Pipeline->BeginManual(Second);
    TestFalse(TEXT("Starting again clears the previous failure (M1)"), Pipeline->bManualFailed.Load());
    TestTrue(TEXT("Retry becomes active"), WaitUntil([&]()
    {
        return Pipeline->bManualActive.Load();
    }, 10.0));
    FPlatformProcess::Sleep(2.0f);
    TestFalse(TEXT("The old failure does not stop the retry"), Pipeline->bManualFailed.Load());
    Pipeline->EndManual();
    TestTrue(TEXT("Retry reports success"), WaitUntil([&]()
    {
        return CountResults(*Pipeline, TEXT("Saved manual recording"), false) == 1;
    }, 45.0));
    TestFalse(TEXT("No failure flag after a successful retry"), Pipeline->bManualFailed.Load());

    StopAll();
    TestFalse(TEXT("No pipeline failure"), Pipeline->bFailed.Load());
    if (TestTrue(TEXT("Retry clip exists"), IFileManager::Get().FileExists(*Retry)))
    {
        FString Errors;
        TestTrue(TEXT("Retry clip decodes without errors"), DecodesCleanly(Ffmpeg, Retry, Errors));
        const double Duration = ProbeDuration(Ffmpeg, Retry);
        TestTrue(FString::Printf(TEXT("Retry duration %.2f about 2 s"), Duration), Duration >= 1.5 && Duration <= 3.5);
    }

    // L1: after a clean stop no empty encoder log is left in the save folder.
    TArray<FString> Logs;
    IFileManager::Get().FindFiles(Logs, *FPaths::Combine(Root, TEXT("encoder_*.log")), true, false);
    for (const FString& Log : Logs)
    {
        TestTrue(Log + TEXT(" is kept only because it has content (L1)"), IFileManager::Get().FileSize(*FPaths::Combine(Root, Log)) > 0);
    }
    AddInfo(FString::Printf(TEXT("Encoder logs left after clean stop: %d"), Logs.Num()));

    if (!HasAnyErrors())
    {
        IFileManager::Get().DeleteDirectory(*Root, false, true);
    }
    else
    {
        AddInfo(FString::Printf(TEXT("Artifacts kept for diagnosis: %s"), *Root));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayIconsTest,
    "TerInstantReplay.Editor.Icons", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayIconsTest::RunTest(const FString& Parameters)
{
    if (!TestTrue(TEXT("Commands registered"), FTerInstantReplayCommands::IsRegistered()))
    {
        return false;
    }
    const ISlateStyle* Style = FSlateStyleRegistry::FindSlateStyle(FTerInstantReplayStyle::GetStyleSetName());
    if (!TestNotNull(TEXT("Plugin Slate style registered (N4)"), Style))
    {
        return false;
    }

    const FTerInstantReplayCommands& Commands = FTerInstantReplayCommands::Get();
    const TSharedPtr<FUICommandInfo> Infos[] =
    {
        Commands.SaveReplay, Commands.ToggleManualRecording, Commands.Screenshot
    };
    for (const TSharedPtr<FUICommandInfo>& Info : Infos)
    {
        if (!TestTrue(TEXT("Command info valid"), Info.IsValid()))
        {
            continue;
        }
        const FString Label = Info->GetCommandName().ToString();
        const FSlateIcon& Icon = Info->GetIcon();
        TestEqual(Label + TEXT(" icon uses the plugin style"), Icon.GetStyleSetName(), FTerInstantReplayStyle::GetStyleSetName());
        const FSlateBrush* Brush = Icon.GetIcon();
        if (TestTrue(Label + TEXT(" icon is not the empty brush (N4)"), Brush && Brush != FStyleDefaults::GetNoBrush()))
        {
            const FString File = Brush->GetResourceName().ToString();
            TestTrue(Label + TEXT(" icon file exists: ") + File, IFileManager::Get().FileExists(*File));
        }
        // GetSmallIcon() falls back to the large icon, so query the .Small key directly.
        const FSlateBrush* Small = Style->GetOptionalBrush(Icon.GetSmallStyleName(), nullptr, FStyleDefaults::GetNoBrush());
        TestTrue(Label + TEXT(" small icon registered"), Small && Small != FStyleDefaults::GetNoBrush());
    }

    UToolMenu* Menu = UToolMenus::IsToolMenuUIEnabled() ? UToolMenus::Get()->FindMenu(TEXT("LevelEditor.LevelEditorToolBar.PlayToolBar")) : nullptr;
    FToolMenuSection* Section = Menu ? Menu->FindSection(TEXT("Play")) : nullptr;
    const FToolMenuEntry* SaveEntry = Section ? Section->FindEntry(TEXT("TerInstantReplay.SaveReplay")) : nullptr;
    if (SaveEntry)
    {
        TestTrue(TEXT("Save Replay toolbar entry no longer forces Icons.Save"),
            !SaveEntry->Icon.IsSet() || SaveEntry->Icon.Get().GetStyleSetName() == FTerInstantReplayStyle::GetStyleSetName());
    }
    else
    {
        AddInfo(TEXT("Play toolbar entry not found headless; toolbar icon override not checked."));
    }
    return true;
}

// ---------------------------------------------------------------- R5 crash recovery

namespace TerInstantReplayRecoveryTestsPrivate
{
    using namespace TerInstantReplayTestsPrivate;
    using namespace TerInstantReplayRecoveryPrivate;

    // Far above any real Windows PID: OpenProcess fails with ERROR_INVALID_PARAMETER, so the OS check reports "dead".
    constexpr uint32 DeadPID = 0xFFFFFFFCu;
    const TCHAR* const MissingFfmpeg = TEXT("C:/TerInstantReplayAutomation/missing/ffmpeg.exe");

    FTerReplayBufferMarker CrashMarker(int32 BufferSeconds)
    {
        FTerReplayBufferMarker Marker;
        Marker.EditorPID = DeadPID;
        Marker.EditorStart = TEXT("0000000000000001");
        Marker.WriterPID = DeadPID;
        Marker.WriterStart = TEXT("0000000000000002");
        Marker.bWriterPending = false;
        Marker.SegmentCount = BufferSeconds + 10;
        Marker.Map = TEXT("AutoMap");
        Marker.StartedAt = FDateTime::UtcNow().ToIso8601();
        Marker.Encoder = TEXT("libx264");
        Marker.EngineVersion = TEXT("automation");
        Marker.PluginVersion = TEXT("0.1.0");
        return Marker;
    }

    FString NewBuffer(const FString& Root, FGuid& OutId)
    {
        OutId = FGuid::NewGuid();
        const FString Directory = FPaths::Combine(Root, TEXT("Buffer"), OutId.ToString(EGuidFormats::Digits));
        IFileManager::Get().MakeDirectory(*Directory, true);
        return Directory;
    }

    // Placeholder ring: listed in seg.csv but not decodable. Enough for every path that does not export.
    void WriteFakeSegments(const FString& Directory, int32 Count)
    {
        FString CSV;
        for (int32 Index = 0; Index < Count; ++Index)
        {
            FFileHelper::SaveStringToFile(TEXT("placeholder"), *FPaths::Combine(Directory, FString::Printf(TEXT("buf_%03d.ts"), Index)));
            CSV += CsvLine(Index, Index, Index + 1.0);
        }
        FFileHelper::SaveStringToFile(CSV, *FPaths::Combine(Directory, TEXT("seg.csv")));
    }

    void WriteV1Marker(const FString& Directory, uint32 EditorPID, int32 Count)
    {
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("TerInstantReplay-v1\n%u\n%d\n"), EditorPID, Count),
            *FPaths::Combine(Directory, TEXT("TerInstantReplay.buffer")));
    }

    // FTerReplayRecoveryJob::Run and the buffer claim are worker-only.
    TArray<FTerReplayResult> RunRecovery(const FString& Root, const FString& Executable, int32 BufferSeconds,
        FProcessAlive IsAlive = FProcessAlive())
    {
        return Async(EAsyncExecution::Thread, [Root, Executable, BufferSeconds, IsAlive]()
        {
            FTerReplayRecoveryJob Job;
            Job.Root = Root;
            Job.Executable = Executable;
            Job.BufferSeconds = BufferSeconds;
            Job.IsAlive = IsAlive;
            Job.Run();
            return Job.Results;
        }).Get();
    }

    void RunCleanup(const FString& Root)
    {
        Async(EAsyncExecution::Thread, [Root]()
        {
            CleanAbandonedBuffers(FPaths::Combine(Root, TEXT("Buffer")));
        }).Wait();
    }

    bool HasResult(const TArray<FTerReplayResult>& Results, const TCHAR* Fragment, bool bFailure)
    {
        return Results.ContainsByPredicate([Fragment, bFailure](const FTerReplayResult& Result)
        {
            return Result.bFailure == bFailure && Result.Message.Contains(Fragment);
        });
    }

    bool Exists(const FString& Directory)
    {
        return IFileManager::Get().DirectoryExists(*Directory);
    }

    int32 Attempts(const FString& Directory)
    {
        FTerReplayBufferMarker Marker;
        return ReadMarker(Directory, Marker) ? Marker.Attempts : -1;
    }

    FString JoinResults(const TArray<FTerReplayResult>& Results)
    {
        FString Text;
        for (const FTerReplayResult& Result : Results)
        {
            Text += (Result.bFailure ? TEXT("[fail] ") : TEXT("[ok] ")) + Result.Message + TEXT(" | ");
        }
        return Text;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRecoveryDecideTest,
    "TerInstantReplay.Recovery.Decide", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRecoveryDecideTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayRecoveryPrivate;
    using EAction = ETerReplayRecoveryAction;
    const auto Check = [this](const TCHAR* What, EAction Actual, EAction Expected)
    {
        TestEqual(What, static_cast<int32>(Actual), static_cast<int32>(Expected));
    };
    // Decide(Version, EditorAlive, WriterAlive, Normal, CompletedSegments, FfmpegAvailable, Expired)
    Check(TEXT("Live editor is preserved"), Decide(2, true, false, false, 5, true, false), EAction::Preserve);
    Check(TEXT("Live recorder is preserved"), Decide(2, false, true, false, 5, true, false), EAction::Preserve);
    Check(TEXT("Live recorder outlives the retention limit"), Decide(2, false, true, false, 5, true, true), EAction::Preserve);
    Check(TEXT("Live editor with a v1 marker is preserved"), Decide(1, true, false, false, 0, true, false), EAction::Preserve);
    Check(TEXT("Unknown marker version is preserved"), Decide(3, false, false, false, 5, true, false), EAction::Preserve);
    Check(TEXT("Dead v1 buffer is removed, never recovered"), Decide(1, false, false, false, 5, true, false), EAction::Remove);
    Check(TEXT("Normal shutdown residue is removed"), Decide(2, false, false, true, 5, true, false), EAction::Remove);
    Check(TEXT("Crash with zero completed segments is removed"), Decide(2, false, false, false, 0, true, false), EAction::Remove);
    Check(TEXT("Expired crash buffer is removed"), Decide(2, false, false, false, 5, true, true), EAction::Remove);
    Check(TEXT("Crash with completed segments and FFmpeg is recovered"), Decide(2, false, false, false, 5, true, false), EAction::Recover);
    Check(TEXT("Crash without FFmpeg is preserved"), Decide(2, false, false, false, 5, false, false), EAction::Preserve);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRecoveryMarkerTest,
    "TerInstantReplay.Recovery.Marker", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRecoveryMarkerTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayRecoveryTestsPrivate;
    const FString Root = MakeTempDirectory(TEXT("RecoveryMarker"));
    FGuid Id;
    const FString Directory = NewBuffer(Root, Id);
    const FString MarkerPath = FPaths::Combine(Directory, TEXT("TerInstantReplay.buffer"));

    FTerReplayBufferMarker Written = CrashMarker(30);
    Written.Attempts = 2;
    TestTrue(TEXT("v2 marker written"), WriteMarker(Directory, Written));
    TestFalse(TEXT("Temporary marker was moved into place"), IFileManager::Get().FileExists(*(MarkerPath + TEXT(".tmp"))));
    FTerReplayBufferMarker Read;
    if (TestTrue(TEXT("v2 marker parsed"), ReadMarker(Directory, Read)))
    {
        TestEqual(TEXT("Version"), Read.Version, 2);
        TestEqual(TEXT("Editor PID"), Read.EditorPID, Written.EditorPID);
        TestEqual(TEXT("Editor start"), Read.EditorStart, Written.EditorStart);
        TestEqual(TEXT("Writer PID"), Read.WriterPID, Written.WriterPID);
        TestEqual(TEXT("Writer start"), Read.WriterStart, Written.WriterStart);
        TestFalse(TEXT("Writer identity complete"), Read.bWriterPending);
        TestEqual(TEXT("Segment count"), Read.SegmentCount, 40);
        TestEqual(TEXT("Attempts"), Read.Attempts, 2);
        TestEqual(TEXT("Map"), Read.Map, Written.Map);
        TestEqual(TEXT("Session start"), Read.StartedAt, Written.StartedAt);
        TestEqual(TEXT("Encoder"), Read.Encoder, Written.Encoder);
    }

    FTerReplayBufferMarker Pending = CrashMarker(30);
    Pending.bWriterPending = true;
    Pending.WriterPID = 0;
    Pending.WriterStart.Empty();
    WriteMarker(Directory, Pending);
    TestTrue(TEXT("Pending writer identity is a valid marker"), ReadMarker(Directory, Read) && Read.bWriterPending);

    FTerReplayBufferMarker Broken = CrashMarker(30);
    Broken.WriterStart.Empty();
    WriteMarker(Directory, Broken);
    TestFalse(TEXT("Complete writer identity without a start time is rejected"), ReadMarker(Directory, Read));
    Broken = CrashMarker(30);
    Broken.SegmentCount = 5;
    WriteMarker(Directory, Broken);
    TestFalse(TEXT("Segment count below the ring minimum is rejected"), ReadMarker(Directory, Read));
    Broken = CrashMarker(30);
    Broken.StartedAt = TEXT("yesterday");
    WriteMarker(Directory, Broken);
    TestFalse(TEXT("Unparseable session start is rejected"), ReadMarker(Directory, Read));

    WriteV1Marker(Directory, 1234, 40);
    FTerReplayBufferMarker V1;
    TestTrue(TEXT("v1 marker is still recognized"), ReadMarker(Directory, V1) && V1.Version == 1 && V1.EditorPID == 1234 && V1.SegmentCount == 40);
    FFileHelper::SaveStringToFile(TEXT("garbage"), *MarkerPath);
    TestFalse(TEXT("Garbage marker is rejected"), ReadMarker(Directory, Read));

    // PID reuse guard: the start time must match.
    const uint32 Self = FPlatformProcess::GetCurrentProcessId();
    const FString SelfStart = ProcessStart(Self);
    TestFalse(TEXT("Own process start time is readable"), SelfStart.IsEmpty());
    TestTrue(TEXT("Own process is alive with its start time"), ProcessAlive(Self, SelfStart));
    TestFalse(TEXT("Same PID with a different start time counts as dead (PID reuse)"), ProcessAlive(Self, TEXT("0000000000000001")));
    TestFalse(TEXT("Nonexistent PID is dead"), ProcessAlive(DeadPID, FString()));
    TestFalse(TEXT("PID 0 is dead"), ProcessAlive(0, FString()));

    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRecoveryPolicyTest,
    "TerInstantReplay.Recovery.Policy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRecoveryPolicyTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayRecoveryTestsPrivate;
    const int32 Buffer = 5;
    TArray<FString> Roots;
    struct FCase
    {
        FString Root;
        FString Directory;
        FGuid Id;
    };
    const auto MakeCase = [&Roots, Buffer](const TCHAR* Label, int32 Segments, TFunctionRef<void(FTerReplayBufferMarker&)> Edit)
    {
        FCase Case;
        Case.Root = MakeTempDirectory(Label);
        Roots.Add(Case.Root);
        Case.Directory = NewBuffer(Case.Root, Case.Id);
        if (Segments > 0)
        {
            WriteFakeSegments(Case.Directory, Segments);
        }
        FTerReplayBufferMarker Marker = CrashMarker(Buffer);
        Edit(Marker);
        WriteMarker(Case.Directory, Marker);
        return Case;
    };
    const auto NoEdit = [](FTerReplayBufferMarker&)
    {
    };
    const FProcessAlive NobodyAlive = [](uint32, const FString&)
    {
        return false;
    };

    {
        const FCase Case = MakeCase(TEXT("RecoveryLiveEditor"), 8, [](FTerReplayBufferMarker& Marker)
        {
            Marker.EditorPID = 1000;
        });
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, [](uint32 PID, const FString&)
        {
            return PID == 1000;
        });
        TestEqual(TEXT("Live editor: no result"), Results.Num(), 0);
        TestEqual(TEXT("Live editor: buffer untouched"), Attempts(Case.Directory), 0);
    }
    {
        const FCase Case = MakeCase(TEXT("RecoveryLiveWriter"), 8, [](FTerReplayBufferMarker& Marker)
        {
            Marker.WriterPID = 2000;
        });
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, [](uint32 PID, const FString&)
        {
            return PID == 2000;
        });
        TestTrue(TEXT("Live recorder: deferred notice"), HasResult(Results, TEXT("recorder still running"), true));
        TestEqual(TEXT("Live recorder: buffer preserved without consuming a retry"), Attempts(Case.Directory), 0);
    }
    {
        const FCase Case = MakeCase(TEXT("RecoveryNormal"), 8, NoEdit);
        MarkNormal(Case.Directory);
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestEqual(TEXT("Normal residue: no notification"), Results.Num(), 0);
        TestFalse(TEXT("Normal residue: buffer removed"), Exists(Case.Directory));
    }
    {
        const FCase Case = MakeCase(TEXT("RecoveryZeroSegments"), 0, NoEdit);
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestEqual(TEXT("Zero segments: no notification"), Results.Num(), 0);
        TestFalse(TEXT("Zero segments: buffer removed"), Exists(Case.Directory));
    }
    {
        const FCase Case = MakeCase(TEXT("RecoveryNoFfmpeg"), 8, NoEdit);
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, FString(), Buffer, NobodyAlive);
        TestTrue(TEXT("No FFmpeg: notice"), HasResult(Results, TEXT("requires FFmpeg"), true));
        TestEqual(TEXT("No FFmpeg: buffer preserved without consuming a retry"), Attempts(Case.Directory), 0);
    }
    {
        const FCase Case = MakeCase(TEXT("RecoveryV1"), 8, NoEdit);
        WriteV1Marker(Case.Directory, DeadPID, Buffer + 10);
        // Default liveness: real OS lookup.
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer);
        TestEqual(TEXT("v1: no notification"), Results.Num(), 0);
        TestFalse(TEXT("v1: removed, not recovered"), Exists(Case.Directory));
    }
    {
        const FCase Case = MakeCase(TEXT("RecoveryUnknownFile"), 8, NoEdit);
        MarkNormal(Case.Directory);
        const FString Unknown = FPaths::Combine(Case.Directory, TEXT("notes.txt"));
        FFileHelper::SaveStringToFile(TEXT("user file"), *Unknown);
        RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestTrue(TEXT("Unknown file preserved"), IFileManager::Get().FileExists(*Unknown));
        TestFalse(TEXT("Owned files removed around it"), IFileManager::Get().FileExists(*FPaths::Combine(Case.Directory, TEXT("seg.csv"))));
    }
    {
        const FCase Case = MakeCase(TEXT("RecoveryGarbageMarker"), 8, NoEdit);
        FFileHelper::SaveStringToFile(TEXT("garbage"), *FPaths::Combine(Case.Directory, TEXT("TerInstantReplay.buffer")));
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestEqual(TEXT("Invalid marker: no notification"), Results.Num(), 0);
        TestTrue(TEXT("Invalid marker: preserved"), IFileManager::Get().FileExists(*FPaths::Combine(Case.Directory, TEXT("seg.csv"))));
    }
    {
        const FCase Case = MakeCase(TEXT("RecoveryPendingWithData"), 8, [](FTerReplayBufferMarker& Marker)
        {
            Marker.bWriterPending = true;
            Marker.WriterPID = 0;
            Marker.WriterStart.Empty();
        });
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestTrue(TEXT("Pending identity with data: deferred notice"), HasResult(Results, TEXT("incomplete recorder identity"), true));
        TestTrue(TEXT("Pending identity with data: preserved"), Exists(Case.Directory));
    }
    {
        const FCase Case = MakeCase(TEXT("RecoveryPendingEmpty"), 0, [](FTerReplayBufferMarker& Marker)
        {
            Marker.bWriterPending = true;
            Marker.WriterPID = 0;
            Marker.WriterStart.Empty();
        });
        RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestFalse(TEXT("Crash before the recorder started: removed"), Exists(Case.Directory));
    }
    {
        // Real failed attempts: 3 failures, then the 4th startup removes the buffer with a notice.
        const FCase Case = MakeCase(TEXT("RecoveryRetryLimit"), 8, NoEdit);
        for (int32 Attempt = 1; Attempt <= 3; ++Attempt)
        {
            const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
            TestTrue(FString::Printf(TEXT("Failed attempt %d reported"), Attempt), HasResult(Results, TEXT("Crash recovery failed"), true));
            TestEqual(FString::Printf(TEXT("Failed attempt %d counted"), Attempt), Attempts(Case.Directory), Attempt);
        }
        TArray<FString> Saves;
        IFileManager::Get().FindFiles(Saves, *FPaths::Combine(Case.Directory, TEXT("Save_*")), false, true);
        TestEqual(TEXT("Failed attempts leave no temporary save folders"), Saves.Num(), 0);
        TArray<FString> Clips;
        IFileManager::Get().FindFiles(Clips, *FPaths::Combine(Case.Root, TEXT("*.mp4")), true, false);
        TestEqual(TEXT("Failed attempts leave no clip"), Clips.Num(), 0);
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestTrue(TEXT("Retry limit: notice"), HasResult(Results, TEXT("retention limit"), true));
        TestFalse(TEXT("Retry limit: buffer removed"), Exists(Case.Directory));
    }
    {
        // A previous recovery committed MP4 + JSON and then crashed before cleanup: idempotent success, no re-export.
        const FCase Case = MakeCase(TEXT("RecoveryCommitted"), 8, NoEdit);
        FTerReplayBufferMarker Marker;
        ReadMarker(Case.Directory, Marker);
        FDateTime Started;
        FDateTime::ParseIso8601(*Marker.StartedAt, Started);
        const FString Output = FPaths::Combine(Case.Root, TerInstantReplayPipelinePrivate::OutputName(Marker.Map + TEXT("_Crash"), Started, Case.Id, TEXT("mp4")));
        FFileHelper::SaveStringToFile(TEXT("committed clip"), *Output);
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"crash_recovered\":true,\"session_id\":\"%s\",\"clip_duration_seconds\":5.5}"),
            *Case.Id.ToString(EGuidFormats::Digits)), *FPaths::ChangeExtension(Output, TEXT("json")));
        const TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestTrue(TEXT("Committed: success reported with the existing clip"), Results.Num() == 1 && !Results[0].bFailure && Results[0].Output == Output);
        FString Content;
        FFileHelper::LoadFileToString(Content, *Output);
        TestEqual(TEXT("Committed: clip not rewritten"), Content, FString(TEXT("committed clip")));
        TestFalse(TEXT("Committed: buffer removed"), Exists(Case.Directory));
    }
    {
        // R5-fix M1 (U-R5-1 = A): an old buffer gets one real attempt when FFmpeg is configured; age applies afterwards.
        const auto Old = [](FTerReplayBufferMarker& Marker)
        {
            Marker.StartedAt = (FDateTime::UtcNow() - FTimespan::FromDays(8)).ToIso8601();
        };
        const FCase Case = MakeCase(TEXT("RecoveryOldUnattempted"), 8, Old);
        TArray<FTerReplayResult> Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestTrue(TEXT("8-day-old, never attempted, FFmpeg configured: recovery is attempted"), HasResult(Results, TEXT("Crash recovery failed"), true));
        TestFalse(TEXT("8-day-old, never attempted: no retention removal"), HasResult(Results, TEXT("retention limit"), true));
        TestEqual(TEXT("8-day-old: the attempt is counted"), Attempts(Case.Directory), 1);
        Results = RunRecovery(Case.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestTrue(TEXT("8-day-old after a failed attempt: retention notice"), HasResult(Results, TEXT("retention limit"), true));
        TestFalse(TEXT("8-day-old after a failed attempt: removed"), Exists(Case.Directory));

        const FCase NoFfmpeg = MakeCase(TEXT("RecoveryOldNoFfmpeg"), 8, Old);
        Results = RunRecovery(NoFfmpeg.Root, FString(), Buffer, NobodyAlive);
        TestTrue(TEXT("8-day-old without FFmpeg: retention notice"), HasResult(Results, TEXT("retention limit"), true));
        TestFalse(TEXT("8-day-old without FFmpeg: removed"), Exists(NoFfmpeg.Directory));
    }
    {
        // R5-fix L3: a recovery.claim that cannot be written blocks Recover only; Remove paths still clean up.
        const auto BlockClaim = [](const FString& Directory)
        {
            IFileManager::Get().MakeDirectory(*FPaths::Combine(Directory, TEXT("recovery.claim")), true);
        };
        const FString MarkerFile = TEXT("TerInstantReplay.buffer");

        const FCase Normal = MakeCase(TEXT("RecoveryClaimBlockedNormal"), 8, NoEdit);
        MarkNormal(Normal.Directory);
        BlockClaim(Normal.Directory);
        TArray<FTerReplayResult> Results = RunRecovery(Normal.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestEqual(TEXT("Claim blocked, normal residue: no notification"), Results.Num(), 0);
        TestFalse(TEXT("Claim blocked, normal residue: marker removed"), IFileManager::Get().FileExists(*FPaths::Combine(Normal.Directory, MarkerFile)));
        TestFalse(TEXT("Claim blocked, normal residue: segments removed"), IFileManager::Get().FileExists(*FPaths::Combine(Normal.Directory, TEXT("seg.csv"))));

        const FCase Empty = MakeCase(TEXT("RecoveryClaimBlockedEmpty"), 0, NoEdit);
        BlockClaim(Empty.Directory);
        RunRecovery(Empty.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestFalse(TEXT("Claim blocked, zero segments: marker removed"), IFileManager::Get().FileExists(*FPaths::Combine(Empty.Directory, MarkerFile)));

        const FCase V1 = MakeCase(TEXT("RecoveryClaimBlockedV1"), 8, NoEdit);
        WriteV1Marker(V1.Directory, DeadPID, Buffer + 10);
        BlockClaim(V1.Directory);
        RunRecovery(V1.Root, MissingFfmpeg, Buffer);
        TestFalse(TEXT("Claim blocked, v1: marker removed"), IFileManager::Get().FileExists(*FPaths::Combine(V1.Directory, MarkerFile)));

        const FCase Limit = MakeCase(TEXT("RecoveryClaimBlockedLimit"), 8, [](FTerReplayBufferMarker& Marker)
        {
            Marker.Attempts = 3;
        });
        BlockClaim(Limit.Directory);
        Results = RunRecovery(Limit.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestTrue(TEXT("Claim blocked, retry limit: notice"), HasResult(Results, TEXT("retention limit"), true));
        TestFalse(TEXT("Claim blocked, retry limit: marker removed"), IFileManager::Get().FileExists(*FPaths::Combine(Limit.Directory, MarkerFile)));

        const FCase Crash = MakeCase(TEXT("RecoveryClaimBlockedCrash"), 8, NoEdit);
        BlockClaim(Crash.Directory);
        Results = RunRecovery(Crash.Root, MissingFfmpeg, Buffer, NobodyAlive);
        TestTrue(TEXT("Claim blocked, recoverable crash: ownership notice"), HasResult(Results, TEXT("Cannot record recovery ownership"), true));
        TestEqual(TEXT("Claim blocked, recoverable crash: preserved without consuming a retry"), Attempts(Crash.Directory), 0);
        TestTrue(TEXT("Claim blocked, recoverable crash: segments kept"), IFileManager::Get().FileExists(*FPaths::Combine(Crash.Directory, TEXT("seg.csv"))));
    }

    for (const FString& Root : Roots)
    {
        IFileManager::Get().DeleteDirectory(*Root, false, true);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRecoveryCleanupTest,
    "TerInstantReplay.Recovery.RecordingStartCleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRecoveryCleanupTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayRecoveryTestsPrivate;
    const int32 Buffer = 5;
    const FString Root = MakeTempDirectory(TEXT("RecoveryCleanup"));
    FGuid Id;

    const FString Crash = NewBuffer(Root, Id);
    WriteFakeSegments(Crash, 8);
    WriteMarker(Crash, CrashMarker(Buffer));

    const FString Expired = NewBuffer(Root, Id);
    WriteFakeSegments(Expired, 8);
    FTerReplayBufferMarker ExpiredMarker = CrashMarker(Buffer);
    ExpiredMarker.Attempts = 3;
    WriteMarker(Expired, ExpiredMarker);

    const FString Normal = NewBuffer(Root, Id);
    WriteFakeSegments(Normal, 8);
    WriteMarker(Normal, CrashMarker(Buffer));
    MarkNormal(Normal);

    const FString Old = NewBuffer(Root, Id);
    WriteFakeSegments(Old, 8);
    WriteV1Marker(Old, DeadPID, Buffer + 10);

    const FString Live = NewBuffer(Root, Id);
    WriteFakeSegments(Live, 8);
    FTerReplayBufferMarker LiveMarker = CrashMarker(Buffer);
    LiveMarker.EditorPID = FPlatformProcess::GetCurrentProcessId();
    LiveMarker.EditorStart = ProcessStart(LiveMarker.EditorPID);
    WriteMarker(Live, LiveMarker);

    RunCleanup(Root);
    TestTrue(TEXT("Unrecovered v2 crash buffer kept"), Exists(Crash) && Attempts(Crash) == 0);
    TestTrue(TEXT("Expired v2 crash buffer kept (removal belongs to startup recovery)"), Exists(Expired));
    TestFalse(TEXT("Normal v2 residue removed"), Exists(Normal));
    TestFalse(TEXT("Dead v1 buffer removed"), Exists(Old));
    TestTrue(TEXT("Live editor buffer kept"), Exists(Live) && Attempts(Live) == 0);

    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRecoveryClaimTest,
    "TerInstantReplay.Recovery.Claim", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRecoveryClaimTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayRecoveryTestsPrivate;
    const int32 Buffer = 5;
    const FString Root = MakeTempDirectory(TEXT("RecoveryClaim"));
    FGuid Id;
    const FString Directory = NewBuffer(Root, Id);
    WriteFakeSegments(Directory, 8);
    WriteMarker(Directory, CrashMarker(Buffer));
    MarkNormal(Directory);  // Any owner would delete this buffer, so survival proves the claim blocked it.

    // Another owner (different thread, differently spelled path) holds the claim.
    const FString Variant = Directory.ToUpper().Replace(TEXT("/"), TEXT("\\")) + TEXT("\\");
    TAtomic<bool> bAttempted(false);
    TAtomic<bool> bOwned(false);
    TAtomic<bool> bRelease(false);
    TFuture<void> Holder = Async(EAsyncExecution::Thread, [Variant, &bAttempted, &bOwned, &bRelease]()
    {
        FTerReplayBufferClaim Claim(Variant);
        bOwned.Store(Claim.IsOwned());
        bAttempted.Store(true);
        while (!bRelease.Load())
        {
            FPlatformProcess::Sleep(0.01f);
        }
    });
    WaitUntil([&]()
    {
        return bAttempted.Load();
    }, 10.0);
    TestTrue(TEXT("Holder owns the claim"), bOwned.Load());

    const FProcessAlive NobodyAlive = [](uint32, const FString&)
    {
        return false;
    };
    const TArray<FTerReplayResult> Results = RunRecovery(Root, MissingFfmpeg, Buffer, NobodyAlive);
    TestEqual(TEXT("Claimed buffer skipped by startup recovery"), Results.Num(), 0);
    TestTrue(TEXT("Claimed buffer survives startup recovery"), Exists(Directory));
    RunCleanup(Root);
    TestTrue(TEXT("Claimed buffer survives recording-start cleanup"), Exists(Directory));

    bRelease.Store(true);
    Holder.Wait();
    RunRecovery(Root, MissingFfmpeg, Buffer, NobodyAlive);
    TestFalse(TEXT("Released claim (abandoned owner) can be taken over"), Exists(Directory));

    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRecoveryEndToEndTest,
    "TerInstantReplay.Recovery.EndToEnd", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRecoveryEndToEndTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayRecoveryTestsPrivate;
    const FString Ffmpeg = FindFfmpeg();
    if (Ffmpeg.IsEmpty())
    {
        AddWarning(TEXT("ffmpeg not installed; crash recovery end-to-end test skipped."));
        return true;
    }
    const int32 Buffer = 5;
    const FString Root = MakeTempDirectory(TEXT("RecoveryEndToEnd"));
    FGuid Id;
    const FString Directory = NewBuffer(Root, Id);

    // Leave a ring exactly as the plugin's recorder would after its editor died: same segment muxer arguments,
    // synthetic input instead of the stdin pipe, longer than the ring so it has wrapped.
    FTerInstantReplaySessionConfig Config = MakeConfig(Root, Buffer);
    Config.OutputResolution = FIntPoint(640, 360);
    const FString Stdin = TEXT("-f rawvideo -pix_fmt bgra -s 640x360 -framerate 60 -i -");
    FString Arguments = TerInstantReplayPipelinePrivate::RecordingArguments(Config, TEXT("libx264"), Directory);
    if (!TestTrue(TEXT("Recording arguments read raw frames from stdin"), Arguments.Contains(Stdin)))
    {
        return false;
    }
    Arguments.ReplaceInline(*Stdin, TEXT("-f lavfi -i testsrc2=size=640x360:rate=60 -t 22"));
    FString Out;
    FString Err;
    if (!TestTrue(TEXT("Synthetic ring recorded with the plugin's segment arguments"), RunTool(Ffmpeg, Arguments, Out, Err)))
    {
        AddInfo(Err);
        IFileManager::Get().DeleteDirectory(*Root, false, true);
        return false;
    }
    FTerReplayBufferMarker Marker = CrashMarker(Buffer);
    WriteMarker(Directory, Marker);

    // Default liveness: the marker's editor and recorder PIDs are checked against the OS.
    const TArray<FTerReplayResult> Results = RunRecovery(Root, Ffmpeg, Buffer);
    AddInfo(JoinResults(Results));
    if (!TestTrue(TEXT("Exactly one successful recovery"), Results.Num() == 1 && !Results[0].bFailure))
    {
        IFileManager::Get().DeleteDirectory(*Root, false, true);
        return false;
    }
    const FString Clip = Results[0].Output;
    const FString Name = FPaths::GetCleanFilename(Clip);
    TestTrue(TEXT("Clip saved in the output root"), FPaths::IsSamePath(FPaths::GetPath(Clip), Root) && IFileManager::Get().FileSize(*Clip) > 0);
    TestTrue(TEXT("File name marks the crash and the session: ") + Name,
        Name.StartsWith(TEXT("AutoMap_Crash_")) && Name.Contains(Id.ToString(EGuidFormats::Digits)) && Name.EndsWith(TEXT(".mp4")));
    FString Errors;
    TestTrue(TEXT("Full decode has no errors"), DecodesCleanly(Ffmpeg, Clip, Errors));
    if (!Errors.IsEmpty())
    {
        AddInfo(Errors);
    }
    const double Duration = ProbeDuration(Ffmpeg, Clip);
    AddInfo(FString::Printf(TEXT("Recovered duration %.3f s (buffer %d s)"), Duration, Buffer));
    TestTrue(TEXT("Duration within buffer..buffer+1 s"), Duration >= Buffer - 0.05 && Duration <= Buffer + 1.05);

    const TSharedPtr<FJsonObject> Json = LoadJson(FPaths::ChangeExtension(Clip, TEXT("json")));
    if (TestTrue(TEXT("Metadata JSON written"), Json.IsValid()))
    {
        bool bRecovered = false;
        TestTrue(TEXT("crash_recovered = true"), Json->TryGetBoolField(TEXT("crash_recovered"), bRecovered) && bRecovered);
        TestEqual(TEXT("session_id"), Json->GetStringField(TEXT("session_id")), Id.ToString(EGuidFormats::Digits));
        TestEqual(TEXT("map"), Json->GetStringField(TEXT("map")), Marker.Map);
        TestEqual(TEXT("session_started_at"), Json->GetStringField(TEXT("session_started_at")), Marker.StartedAt);
        TestEqual(TEXT("encoder"), Json->GetStringField(TEXT("encoder")), Marker.Encoder);
        TestTrue(TEXT("engine_version / plugin_version present"), Json->HasField(TEXT("engine_version")) && Json->HasField(TEXT("plugin_version")));
        const double JsonDuration = Json->GetNumberField(TEXT("clip_duration_seconds"));
        TestTrue(TEXT("clip_duration_seconds matches the clip"), FMath::Abs(JsonDuration - Duration) < 0.2);
    }
    TestFalse(TEXT("Buffer removed after success"), Exists(Directory));
    AddInfo(FString::Printf(TEXT("Export log next to the clip: %s"),
        IFileManager::Get().FileExists(*(Clip + TEXT(".log"))) ? TEXT("present (same as normal saves)") : TEXT("absent")));

    TestEqual(TEXT("Next startup finds nothing to recover"), RunRecovery(Root, Ffmpeg, Buffer).Num(), 0);

    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRecoveryLengthPolicyTest,
    "TerInstantReplay.Recovery.LengthPolicy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRecoveryLengthPolicyTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayRecoveryTestsPrivate;
    const FString Ffmpeg = FindFfmpeg();
    if (Ffmpeg.IsEmpty())
    {
        AddWarning(TEXT("ffmpeg not installed; recovery length policy test skipped."));
        return true;
    }
    const int32 SessionBuffer = 5;  // Crash marker ring = 15 segments.
    TArray<FString> Roots;
    // Wrapped ring recorded with the plugin's segment arguments, plus a crash marker. Returns the buffer directory.
    const auto MakeRing = [&](const TCHAR* Label, FString& OutRoot)
    {
        OutRoot = MakeTempDirectory(Label);
        Roots.Add(OutRoot);
        FGuid Id;
        const FString Directory = NewBuffer(OutRoot, Id);
        FTerInstantReplaySessionConfig Config = MakeConfig(OutRoot, SessionBuffer);
        Config.OutputResolution = FIntPoint(640, 360);
        FString Arguments = TerInstantReplayPipelinePrivate::RecordingArguments(Config, TEXT("libx264"), Directory);
        Arguments.ReplaceInline(TEXT("-f rawvideo -pix_fmt bgra -s 640x360 -framerate 60 -i -"), TEXT("-f lavfi -i testsrc2=size=640x360:rate=60 -t 18"));
        FString Out;
        FString Err;
        if (!RunTool(Ffmpeg, Arguments, Out, Err))
        {
            AddError(TEXT("Synthetic ring failed: ") + Err);
            return FString();
        }
        WriteMarker(Directory, CrashMarker(SessionBuffer));
        return Directory;
    };
    const auto Recover = [&](const FString& Root, int32 SettingSeconds, double& OutDuration)
    {
        const TArray<FTerReplayResult> Results = RunRecovery(Root, Ffmpeg, SettingSeconds);
        if (Results.Num() != 1 || Results[0].bFailure)
        {
            AddError(TEXT("Recovery did not succeed: ") + JoinResults(Results));
            return false;
        }
        FString Errors;
        TestTrue(TEXT("Full decode has no errors"), DecodesCleanly(Ffmpeg, Results[0].Output, Errors));
        OutDuration = ProbeDuration(Ffmpeg, Results[0].Output);
        return true;
    };

    FString Root;
    double Duration = 0;
    if (!MakeRing(TEXT("RecoveryLengthRaised"), Root).IsEmpty() && Recover(Root, 60, Duration))
    {
        AddInfo(FString::Printf(TEXT("Setting 60 s, session 5 s: %.3f s"), Duration));
        TestTrue(TEXT("Raised setting is capped by the crashed session's buffer (5..6 s)"), Duration >= SessionBuffer - 0.05 && Duration <= SessionBuffer + 1.05);
    }
    if (!MakeRing(TEXT("RecoveryLengthLowered"), Root).IsEmpty() && Recover(Root, 3, Duration))
    {
        AddInfo(FString::Printf(TEXT("Setting 3 s, session 5 s: %.3f s"), Duration));
        TestTrue(TEXT("Lowered setting is honored (3..4 s)"), Duration >= 2.95 && Duration <= 4.05);
    }

    // Overwrite guard: among the last 5 CSV entries, the oldest is moved a full ring (20 s) back. Selection for 5 s
    // still reaches it, and the guard must drop it, leaving about 4 s instead of 5 s.
    const FString Guarded = MakeRing(TEXT("RecoveryLengthGuard"), Root);
    if (!Guarded.IsEmpty())
    {
        const FString CSVPath = FPaths::Combine(Guarded, TEXT("seg.csv"));
        FString CSV;
        FFileHelper::LoadFileToString(CSV, *CSVPath);
        TArray<FString> Lines;
        CSV.ParseIntoArrayLines(Lines);
        if (TestTrue(TEXT("Ring has at least 5 completed segments"), Lines.Num() >= 5))
        {
            TArray<FString> Kept(Lines.GetData() + Lines.Num() - 5, 5);
            TArray<FString> Fields;
            Kept[0].ParseIntoArray(Fields, TEXT(","), false);
            if (TestEqual(TEXT("CSV line has file,start,end"), Fields.Num(), 3))
            {
                Kept[0] = FString::Printf(TEXT("%s,%.6f,%.6f"), *Fields[0], FCString::Atod(*Fields[1]) - 20.0, FCString::Atod(*Fields[2]) - 20.0);
                FFileHelper::SaveStringToFile(FString::Join(Kept, TEXT("\n")) + TEXT("\n"), *CSVPath);
                if (Recover(Root, SessionBuffer, Duration))
                {
                    AddInfo(FString::Printf(TEXT("Guard case: %.3f s"), Duration));
                    TestTrue(TEXT("Entry a full ring behind the newest segment is excluded (about 4 s, not 5)"), Duration >= 3.85 && Duration <= 4.15);
                }
            }
        }
    }

    for (const FString& Each : Roots)
    {
        IFileManager::Get().DeleteDirectory(*Each, false, true);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRecoveryPipelineMarkerTest,
    "TerInstantReplay.Recovery.PipelineMarker", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRecoveryPipelineMarkerTest::RunTest(const FString& Parameters)
{
    using namespace TerInstantReplayRecoveryTestsPrivate;
    const FString Ffmpeg = FindFfmpeg();
    if (Ffmpeg.IsEmpty())
    {
        AddWarning(TEXT("ffmpeg not installed; recorder marker test skipped."));
        return true;
    }
    const int32 Buffer = 5;
    const FString Root = MakeTempDirectory(TEXT("RecoveryPipelineMarker"));
    FGuid Id;
    const FString Crash = NewBuffer(Root, Id);
    WriteFakeSegments(Crash, 8);
    WriteMarker(Crash, CrashMarker(Buffer));
    const FString Old = NewBuffer(Root, Id);
    WriteFakeSegments(Old, 8);
    WriteV1Marker(Old, DeadPID, Buffer + 10);

    const FGuid SessionId = FGuid::NewGuid();
    const TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> Pipeline = MakeShared<FTerReplayPipeline, ESPMode::ThreadSafe>(
        MakeConfig(Root, Buffer), Ffmpeg, SessionId);
    Pipeline->Map = TEXT("AutoMap");
    Pipeline->SessionStartedAt = FDateTime::UtcNow().ToIso8601();
    TFuture<void> Run = Async(EAsyncExecution::Thread, [Pipeline]()
    {
        Pipeline->Run();
    });
    const auto Stop = [&]()
    {
        Pipeline->bStop.Store(true);
        if (!Run.WaitFor(FTimespan::FromSeconds(60)))
        {
            Pipeline->bCancel.Store(true);
            Run.Wait();
        }
    };
    if (!TestTrue(TEXT("Recorder started"), WaitUntil([&]()
    {
        return Pipeline->bAcceptFrames.Load() || Pipeline->bDone.Load();
    }, 60.0) && Pipeline->bAcceptFrames.Load()))
    {
        Stop();
        IFileManager::Get().DeleteDirectory(*Root, false, true);
        return false;
    }

    TestTrue(TEXT("Recording-start cleanup kept the unrecovered crash buffer"), Exists(Crash));
    TestFalse(TEXT("Recording-start cleanup removed the dead v1 buffer"), Exists(Old));

    const FString Live = FPaths::Combine(Root, TEXT("Buffer"), SessionId.ToString(EGuidFormats::Digits));
    const uint32 Self = FPlatformProcess::GetCurrentProcessId();
    FTerReplayBufferMarker Marker;
    if (TestTrue(TEXT("Live buffer has a v2 marker"), ReadMarker(Live, Marker) && Marker.Version == 2))
    {
        TestEqual(TEXT("Editor PID"), Marker.EditorPID, Self);
        TestEqual(TEXT("Editor start"), Marker.EditorStart, ProcessStart(Self));
        TestFalse(TEXT("Recorder identity persisted before frames are fed"), Marker.bWriterPending);
        TestTrue(TEXT("Recorder PID/start identify a live process"), Marker.WriterPID != 0 && ProcessAlive(Marker.WriterPID, Marker.WriterStart));
        TestEqual(TEXT("Map"), Marker.Map, FString(TEXT("AutoMap")));
        TestEqual(TEXT("Session start"), Marker.StartedAt, Pipeline->SessionStartedAt);
        TestEqual(TEXT("Segment count = buffer + 10"), Marker.SegmentCount, Buffer + 10);
        FString Encoder;
        {
            FScopeLock Lock(&Pipeline->Mutex);
            Encoder = Pipeline->Encoder;
        }
        TestEqual(TEXT("Encoder recorded"), Marker.Encoder, Encoder);
    }
    TestFalse(TEXT("No normal.exit while recording"), IFileManager::Get().FileExists(*FPaths::Combine(Live, TEXT("normal.exit"))));

    // Startup recovery racing a live recorder: even with liveness forced to "dead", the recorder's claim protects it.
    IFileManager::Get().DeleteDirectory(*Crash, false, true);
    const TArray<FTerReplayResult> Results = RunRecovery(Root, MissingFfmpeg, Buffer, [](uint32, const FString&)
    {
        return false;
    });
    TestEqual(TEXT("Live recorder buffer skipped"), Results.Num(), 0);
    TestTrue(TEXT("Live recorder buffer intact"), ReadMarker(Live, Marker));

    Stop();
    TestFalse(TEXT("Normal stop removes the buffer, marker and normal.exit"), Exists(Live));

    IFileManager::Get().DeleteDirectory(*Root, false, true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInstantReplayRecoveryStartupTest,
    "TerInstantReplay.Recovery.StartupScheduled", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInstantReplayRecoveryStartupTest::RunTest(const FString& Parameters)
{
    FTerInstantReplayEditorModule* Module = FModuleManager::GetModulePtr<FTerInstantReplayEditorModule>(TEXT("TerInstantReplayEditor"));
    if (!TestNotNull(TEXT("Editor module loaded"), Module))
    {
        return false;
    }
    const FTerInstantReplayRegistrationState State = Module->GetRegistrationState();
    if (FApp::IsUnattended() || GIsAutomationTesting)
    {
        // R5-fix L2: headless/automation editors must not consume a user's crash buffer.
        TestFalse(TEXT("Unattended editor does not schedule startup recovery"), State.bStartupRecoveryScheduled);
        TestFalse(TEXT("Unattended editor has no pending startup recovery"), State.bStartupRecoveryPending);
        AddInfo(FString::Printf(TEXT("Unattended=%s, FFmpeg status=%d"), FApp::IsUnattended() ? TEXT("yes") : TEXT("no"), static_cast<int32>(State.FfmpegStatus)));
    }
    else if (State.FfmpegStatus == ETerInstantReplayFfmpegStatus::Available || State.FfmpegStatus == ETerInstantReplayFfmpegStatus::Unavailable)
    {
        TestTrue(TEXT("Interactive editor schedules startup recovery once FFmpeg discovery finished"), State.bStartupRecoveryScheduled);
    }
    else
    {
        AddInfo(TEXT("FFmpeg discovery not finished yet; startup recovery scheduling not checked."));
    }
    TestFalse(TEXT("No recording outside PIE"), State.bRecordingActive);
    return true;
}

#endif
