#include "TerInstantReplayPipeline.h"

#include "TerInstantReplayProcess.h"
#include "TerInstantReplayRecovery.h"
#include "TerInstantReplaySession.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace TerInstantReplayPipelinePrivate
{
    FString Quote(const FString& Value)
    {
        return TEXT("\"") + Value.Replace(TEXT("\""), TEXT("")) + TEXT("\"");
    }

    TArray<FString> EncoderOrder(bool bHardware)
    {
        if (bHardware)
        {
            return
            {
                TEXT("h264_nvenc"), TEXT("h264_amf"), TEXT("h264_qsv"), TEXT("h264_mf"), TEXT("libx264")
            };
        }
        return
        {
            TEXT("libx264")
        };
    }

    FString RecordingArguments(const FTerInstantReplaySessionConfig& Config, const FString& Encoder, const FString& Directory)
    {
        const FString Rate = FString::Printf(TEXT("%dM"), Config.BitrateMbps);
        FString Codec;
        if (Encoder == TEXT("h264_nvenc"))
        {
            Codec = TEXT("-c:v h264_nvenc -preset p1 -tune ll -rc cbr");
        }
        else if (Encoder == TEXT("h264_amf"))
        {
            Codec = FString::Printf(TEXT("-pix_fmt nv12 -c:v h264_amf -usage lowlatency -rc cbr -forced_idr 1 -header_spacing %d"), Config.FramesPerSecond);
        }
        else if (Encoder == TEXT("h264_qsv"))
        {
            Codec = TEXT("-pix_fmt nv12 -c:v h264_qsv -preset veryfast");
        }
        else if (Encoder == TEXT("h264_mf"))
        {
            Codec = TEXT("-pix_fmt nv12 -c:v h264_mf -hw_encoding 1");
        }
        else
        {
            Codec = TEXT("-pix_fmt yuv420p -c:v libx264 -preset ultrafast -tune zerolatency -maxrate ") + Rate + TEXT(" -bufsize 2M");
        }
        const int32 Count = Config.BufferLengthSeconds + 10;
        return FString::Printf(
            TEXT("-hide_banner -loglevel warning -y -f rawvideo -pix_fmt bgra -s %dx%d -framerate %d -i - -an %s -b:v %s -g %d -bf 0 -force_key_frames \"expr:gte(t,n_forced*1)\" -f segment -segment_time 1 -segment_wrap %d -segment_format mpegts -segment_list %s -segment_list_type csv -segment_list_size %d -reset_timestamps 0 %s"),
            Config.OutputResolution.X, Config.OutputResolution.Y, Config.FramesPerSecond, *Codec, *Rate,
            Config.FramesPerSecond, Count, *Quote(FPaths::Combine(Directory, TEXT("seg.csv"))), Count,
            *Quote(FPaths::Combine(Directory, TEXT("buf_%03d.ts"))));
    }

    FString ConcatArguments(const FString& List, const FString& Output)
    {
        return TEXT("-hide_banner -loglevel warning -n -f concat -safe 0 -i ") + Quote(List)
            + TEXT(" -c copy -movflags +faststart -avoid_negative_ts make_zero ") + Quote(Output);
    }

    FString ManualArguments(const FTerInstantReplaySessionConfig& Config, const FString& Encoder, const FString& Output)
    {
        FString Arguments = RecordingArguments(Config, Encoder, FString());
        Arguments.LeftInline(Arguments.Find(TEXT(" -force_key_frames")));
        Arguments.ReplaceInline(TEXT(" -y "), TEXT(" -n "));
        return Arguments + TEXT(" -movflags +faststart ") + Quote(Output);
    }

    int64 ManualFrameCount(double Start, double End, int32 FPS)
    {
        return FMath::Max<int64>(1, FMath::CeilToInt64(FMath::Max(0.0, End - Start) * FPS));
    }

    double ManualFinalizeTimeout(double RecordingSeconds)
    {
        return 30.0 + FMath::Max(0.0, RecordingSeconds) / 10.0;
    }

    bool WriteMetadata(const FTerReplayMetadata& Metadata, const FString& Output, const TAtomic<bool>& Cancel)
    {
        FString Commit;
        const FString GitLog = Output + TEXT(".git.tmp");
        FTerReplayProcess Git;
        if (Git.Start(TEXT("git.exe"), TEXT("-C ") + Quote(Metadata.ProjectDirectory)
            + TEXT(" rev-parse --short HEAD"), GitLog, false) && Git.Finish(Cancel, 5))
        {
            FFileHelper::LoadFileToString(Commit, *GitLog);
        }
        IFileManager::Get().Delete(*GitLog);
        return FFileHelper::SaveStringToFile(SerializeMetadata(Metadata, Commit),
            *FPaths::ChangeExtension(Output, TEXT("json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }

    int64 FramesDue(double Elapsed, int32 FPS, int64 Written)
    {
        return FMath::Max<int64>(0, FMath::FloorToInt64(FMath::Max(0.0, Elapsed) * FPS) + 1 - Written);
    }

    TArray<FTerReplaySegment> SelectSegments(const FString& CSV, double Cutoff, double Length)
    {
        TArray<FString> Lines;
        CSV.ParseIntoArrayLines(Lines);
        TArray<FTerReplaySegment> Available;
        for (const FString& Line : Lines)
        {
            TArray<FString> Fields;
            Line.ParseIntoArray(Fields, TEXT(","), false);
            if (Fields.Num() != 3)
            {
                continue;
            }
            const FString File = Fields[0].TrimQuotes();
            const double Start = FCString::Atod(*Fields[1]);
            const double End = FCString::Atod(*Fields[2]);
            if (FPaths::GetCleanFilename(File) != File || !File.StartsWith(TEXT("buf_")) || !File.EndsWith(TEXT(".ts"))
                || End <= Start || End > Cutoff + 0.001)
            {
                continue;
            }
            Available.Add(
            {
                File, Start, End
            });
        }
        Available.Sort([](const FTerReplaySegment& A, const FTerReplaySegment& B)
        {
            return A.Start < B.Start;
        });
        double Duration = 0;
        int32 First = Available.Num();
        while (First > 0 && Duration < Length)
        {
            --First;
            Duration += Available[First].End - Available[First].Start;
        }
        Available.RemoveAt(0, First);
        return Available;
    }

    bool CanQueueSave(int32 Outstanding)
    {
        return Outstanding < 2;
    }

    FString OutputName(const FString& Map, const FDateTime& Time, const FGuid& Id, const FString& Extension)
    {
        return FPaths::MakeValidFileName(Map) + TEXT("_") + Time.ToString(TEXT("%Y%m%d_%H%M%S"))
            + TEXT("_") + Id.ToString(EGuidFormats::Digits) + TEXT(".") + Extension;
    }

    FString SerializeMetadata(const FTerReplayMetadata& Data, const FString& GitCommit)
    {
        TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
        Object->SetStringField(TEXT("map"), Data.Map);
        Object->SetStringField(TEXT("git_commit"), GitCommit.TrimStartAndEnd());
        Object->SetStringField(TEXT("saved_at"), Data.SavedAt);
        Object->SetNumberField(TEXT("pie_elapsed_seconds"), Data.PIESeconds);
        Object->SetNumberField(TEXT("clip_duration_seconds"), Data.Duration);
        Object->SetStringField(TEXT("encoder"), Data.Encoder);
        Object->SetNumberField(TEXT("actual_capture_fps"), Data.CaptureFPS);
        Object->SetNumberField(TEXT("repeated_frames"), Data.Repeats);
        Object->SetNumberField(TEXT("dropped_frames"), Data.Drops);
        Object->SetStringField(TEXT("engine_version"), FEngineVersion::Current().ToString());
        Object->SetStringField(TEXT("plugin_version"), TEXT("0.1.0"));
        if (Data.bHasPawn)
        {
            TSharedRef<FJsonObject> Pawn = MakeShared<FJsonObject>();
            Pawn->SetNumberField(TEXT("x"), Data.Location.X);
            Pawn->SetNumberField(TEXT("y"), Data.Location.Y);
            Pawn->SetNumberField(TEXT("z"), Data.Location.Z);
            Pawn->SetNumberField(TEXT("pitch"), Data.Rotation.Pitch);
            Pawn->SetNumberField(TEXT("yaw"), Data.Rotation.Yaw);
            Pawn->SetNumberField(TEXT("roll"), Data.Rotation.Roll);
            Object->SetObjectField(TEXT("player"), Pawn);
        }
        FString JSON;
        FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&JSON));
        return JSON;
    }

    FString ReadCSV(const FString& Path)
    {
        TArray<uint8> Bytes;
        if (!TerInstantReplayProcessPrivate::ReadShared(Path, Bytes))
        {
            return FString();
        }
        Bytes.Add(0);
        return FString(UTF8_TO_TCHAR(reinterpret_cast<const char*>(Bytes.GetData())));
    }

    void RemoveOwnedBuffer(const FString& Directory, int32 Count)
    {
        for (int32 Index = 0; Index < Count; ++Index)
        {
            IFileManager::Get().Delete(*FPaths::Combine(Directory, FString::Printf(TEXT("buf_%03d.ts"), Index)));
        }
        IFileManager::Get().Delete(*FPaths::Combine(Directory, TEXT("seg.csv")));
        IFileManager::Get().Delete(*FPaths::Combine(Directory, TEXT("seg.csv.tmp")));
        TArray<FString> Saves;
        IFileManager::Get().FindFiles(Saves, *FPaths::Combine(Directory, TEXT("Save_*")), false, true);
        for (const FString& Save : Saves)
        {
            FGuid Id;
            if (!Save.StartsWith(TEXT("Save_")) || !FGuid::ParseExact(Save.Mid(5), EGuidFormats::Digits, Id))
            {
                continue;
            }
            const FString SaveDirectory = FPaths::Combine(Directory, Save);
            for (int32 Index = 0; Index < Count; ++Index)
            {
                IFileManager::Get().Delete(*FPaths::Combine(SaveDirectory, FString::Printf(TEXT("part_%03d.ts"), Index)));
            }
            IFileManager::Get().Delete(*FPaths::Combine(SaveDirectory, TEXT("list.txt")));
            IFileManager::Get().Delete(*FPaths::Combine(SaveDirectory, TEXT("recovered.mp4")));
            IFileManager::Get().Delete(*FPaths::Combine(SaveDirectory, TEXT("recovered.json")));
            IFileManager::Get().DeleteDirectory(*SaveDirectory, false, false);
        }
        const FString Marker = FPaths::Combine(Directory, TEXT("TerInstantReplay.buffer"));
        IFileManager::Get().Delete(*Marker);
        IFileManager::Get().Delete(*FPaths::Combine(Directory, TEXT("TerInstantReplay.buffer.tmp")));
        IFileManager::Get().Delete(*FPaths::Combine(Directory, TEXT("recovery.claim")));
        if (!IFileManager::Get().FileExists(*Marker))
        {
            IFileManager::Get().Delete(*FPaths::Combine(Directory, TEXT("normal.exit")));
        }
        IFileManager::Get().DeleteDirectory(*Directory, false, false);
    }

}

FTerReplayPipeline::FTerReplayPipeline(const FTerInstantReplaySessionConfig& Config, const FString& InExecutable, const FGuid& SessionId)
    : Resolution(Config.OutputResolution)
    , FPS(Config.FramesPerSecond)
    , Bitrate(Config.BitrateMbps)
    , BufferSeconds(Config.BufferLengthSeconds)
    , bHardware(Config.bUseHardwareEncoder)
    , Executable(InExecutable)
    , Directory(FPaths::Combine(Config.SaveDirectory, TEXT("Buffer"), SessionId.ToString(EGuidFormats::Digits)))
{
    for (TArray<uint8>& Frame : Frames)
    {
        Frame.SetNumZeroed(Resolution.X * Resolution.Y * 4);
    }
}

FTerReplayPipeline::~FTerReplayPipeline() = default;

void FTerReplayPipeline::CleanBufferFiles()
{
    TerInstantReplayPipelinePrivate::RemoveOwnedBuffer(Directory, BufferSeconds + 10);
}

void FTerReplayPipeline::Publish(const uint8* Pixels, int32 PitchPixels)
{
    int32 Slot = INDEX_NONE;
    {
        FScopeLock Lock(&Mutex);
        for (int32 Index = 0; Index < 4; ++Index)
        {
            if (FrameState[Index] == 0)
            {
                FrameState[Index] = 1;
                Slot = Index;
                break;
            }
        }
    }
    if (Slot == INDEX_NONE)
    {
        Dropped.AddExchange(1);
        return;
    }
    for (int32 Row = 0; Row < Resolution.Y; ++Row)
    {
        FMemory::Memcpy(Frames[Slot].GetData() + Row * Resolution.X * 4,
            Pixels + Row * PitchPixels * 4, Resolution.X * 4);
    }
    {
        FScopeLock Lock(&Mutex);
        if (Latest != INDEX_NONE && FrameState[Latest] == 2)
        {
            FrameState[Latest] = 0;
            Dropped.AddExchange(1);
        }
        FrameState[Slot] = 2;
        Latest = Slot;
    }
    Captured.AddExchange(1);
}

void FTerReplayPipeline::Report(FTerReplayResult Result)
{
    FScopeLock Lock(&Mutex);
    Results.Add(MoveTemp(Result));
}

void FTerReplayPipeline::BeginManual(FTerReplaySaveRequest Request)
{
    FScopeLock Lock(&Mutex);
    if (!bManualRequested && !bManualActive.Load())
    {
        bManualFailed.Store(false);
        ManualRequest = MoveTemp(Request);
        bManualRequested = true;
        bManualPending = true;
        ManualStopSeconds = 0;
    }
}

void FTerReplayPipeline::EndManual()
{
    FScopeLock Lock(&Mutex);
    bManualRequested = false;
    ManualStopSeconds = FPlatformTime::Seconds();
}

bool FTerReplayPipeline::QueueSave(FTerReplaySaveRequest Request)
{
    FScopeLock Lock(&Mutex);
    if (bStop.Load() || bFailed.Load() || !TerInstantReplayPipelinePrivate::CanQueueSave(OutstandingSaves))
    {
        return false;
    }
    Saves.Add(MoveTemp(Request));
    ++OutstandingSaves;
    if (!bSaveWorkerRunning)
    {
        bSaveWorkerRunning = true;
        SaveTasks.RemoveAll([](const FGraphEventRef& Task)
        {
            return Task->IsComplete();
        });
        const TSharedRef<FTerReplayPipeline, ESPMode::ThreadSafe> Self = AsShared();
        SaveTask = FFunctionGraphTask::CreateAndDispatchWhenReady([Self]()
        {
            for (;;)
            {
                FTerReplaySaveRequest Next;
                {
                    FScopeLock QueueLock(&Self->Mutex);
                    if (Self->Saves.IsEmpty())
                    {
                        Self->bSaveWorkerRunning = false;
                        break;
                    }
                    Next = MoveTemp(Self->Saves[0]);
                    Self->Saves.RemoveAt(0);
                }
                Self->Save(Next);
                {
                    FScopeLock QueueLock(&Self->Mutex);
                    --Self->OutstandingSaves;
                }
            }
        }, TStatId(), nullptr, ENamedThreads::AnyBackgroundThreadNormalTask);
        SaveTasks.Add(SaveTask);
    }
    return true;
}

void FTerReplayPipeline::Run()
{
    using namespace TerInstantReplayPipelinePrivate;
    using namespace TerInstantReplayRecoveryPrivate;
    CleanAbandonedBuffers(FPaths::GetPath(Directory));
    IFileManager::Get().MakeDirectory(*Directory, true);
    FTerReplayBufferClaim Claim(Directory);
    if (!Claim.IsOwned())
    {
        bFailed.Store(true);
        bDone.Store(true);
        Report(
        {
            TEXT("Cannot acquire replay buffer ownership."), FString(), true
        });
        return;
    }
    FTerReplayBufferMarker Marker;
    Marker.EditorPID = FPlatformProcess::GetCurrentProcessId();
    Marker.EditorStart = ProcessStart(Marker.EditorPID);
    Marker.SegmentCount = BufferSeconds + 10;
    Marker.Map = Map;
    Marker.StartedAt = SessionStartedAt.IsEmpty() ? FDateTime::UtcNow().ToIso8601() : SessionStartedAt;
    Marker.EngineVersion = FEngineVersion::Current().ToString();
    Marker.PluginVersion = TEXT("0.1.0");
    FTerInstantReplaySessionConfig Config;
    Config.OutputResolution = Resolution;
    Config.FramesPerSecond = FPS;
    Config.BitrateMbps = Bitrate;
    Config.BufferLengthSeconds = BufferSeconds;
    TUniquePtr<FTerReplayProcess> Process;
    FString ActiveEncoderLog;
    for (const FString& Candidate : EncoderOrder(bHardware))
    {
        if (bStop.Load() || bCancel.Load())
        {
            break;
        }
        const FString Log = FPaths::Combine(FPaths::GetPath(FPaths::GetPath(Directory)),
            TEXT("encoder_") + FPaths::GetCleanFilename(Directory) + TEXT("_") + Candidate + TEXT(".log"));
        Process = MakeUnique<FTerReplayProcess>();
        Marker.bWriterPending = true;
        Marker.Encoder = Candidate;
        bool bOK = WriteMarker(Directory, Marker)
            && Process->Start(Executable, RecordingArguments(Config, Candidate, Directory), Log, true);
        if (bOK)
        {
            Marker.WriterPID = Process->GetProcessId();
            Marker.WriterStart = ProcessStart(Marker.WriterPID);
            Marker.bWriterPending = Marker.WriterStart.IsEmpty();
            bOK = !Marker.bWriterPending && WriteMarker(Directory, Marker);
        }
        for (int32 Frame = 0; bOK && Frame <= FPS; ++Frame)
        {
            bOK = Process->Write(Frames[0].GetData(), Frames[0].Num(), bStop) && Process->IsRunning();
        }
        // Closing stdin verifies delayed initialization errors too. Probe output is discarded.
        bOK = bOK && Process->Finish(bCancel, 5);
        Process.Reset();
        CleanBufferFiles();
        IFileManager::Get().MakeDirectory(*Directory, true);
        if (bOK)
        {
            Process = MakeUnique<FTerReplayProcess>();
            Marker.bWriterPending = true;
            if (WriteMarker(Directory, Marker)
                && Process->Start(Executable, RecordingArguments(Config, Candidate, Directory), Log, true))
            {
                Marker.WriterPID = Process->GetProcessId();
                Marker.WriterStart = ProcessStart(Marker.WriterPID);
                Marker.bWriterPending = Marker.WriterStart.IsEmpty();
                if (!Marker.bWriterPending && WriteMarker(Directory, Marker))
                {
                    FScopeLock Lock(&Mutex);
                    Encoder = Candidate;
                    ActiveEncoderLog = Log;
                    break;
                }
            }
            Process.Reset();
        }
    }
    if (!Process && !bStop.Load())
    {
        bFailed.Store(true);
        Report(
        {
            TEXT("All FFmpeg encoders failed. See encoder logs in the output folder."), FString(), true
        });
    }
    if (Process)
    {
        bAcceptFrames.Store(true);
        int32 Held = INDEX_NONE;
        int64 Written = 0;
        bool bFreshHeld = false;
        double LastInventory = 0;
        TUniquePtr<FTerReplayProcess> ManualProcess;
        FTerReplaySaveRequest Manual;
        double ManualStart = 0;
        int64 ManualWritten = 0;
        bool bManualOK = true;
        const auto FinalizeManual = [&]()
        {
            if (!ManualProcess)
            {
                return;
            }
            const double RecordingSeconds = static_cast<double>(ManualWritten) / FPS;
            bManualOK = ManualProcess->Finish(bCancel, ManualFinalizeTimeout(RecordingSeconds)) && bManualOK;
            ManualProcess.Reset();
            Manual.Metadata.Duration = static_cast<double>(ManualWritten) / FPS;
            Manual.Metadata.Encoder = Encoder;
            Manual.Metadata.CaptureFPS = Captured.Load() / FMath::Max(0.001, FPlatformTime::Seconds() - StartSeconds.Load());
            Manual.Metadata.Repeats = Repeated.Load();
            Manual.Metadata.Drops = Dropped.Load();
            bManualOK = bManualOK && WriteMetadata(Manual.Metadata, Manual.Output, bCancel);
            if (!bManualOK)
            {
                bManualFailed.Store(true);
                IFileManager::Get().Delete(*Manual.Output);
                IFileManager::Get().Delete(*FPaths::ChangeExtension(Manual.Output, TEXT("json")));
            }
            Report(
            {
                bManualOK ? FString::Printf(TEXT("Saved manual recording: %.2f seconds"), Manual.Metadata.Duration)
                : TEXT("Manual recording failed. See output log."), bManualOK ? Manual.Output : FString(), !bManualOK
            });
            // Publish failure before allowing the next BeginManual to clear it.
            bManualActive.Store(false);
        };
        while (!bStop.Load() && !bCancel.Load())
        {
            {
                FScopeLock Lock(&Mutex);
                if (Latest != INDEX_NONE && FrameState[Latest] == 2)
                {
                    if (Held != INDEX_NONE)
                    {
                        FrameState[Held] = 0;
                        if (bFreshHeld)
                        {
                            Dropped.AddExchange(1);
                        }
                    }
                    Held = Latest;
                    FrameState[Held] = 3;
                    bFreshHeld = true;
                }
            }
            if (!Process->IsRunning())
            {
                bFailed.Store(true);
                break;
            }
            if (Held == INDEX_NONE)
            {
                FPlatformProcess::SleepNoStats(0.002f);
                continue;
            }
            if (!bStarted.Load())
            {
                StartSeconds.Store(FPlatformTime::Seconds());
                bStarted.Store(true);
            }
            const double Elapsed = FPlatformTime::Seconds() - StartSeconds.Load();
            bool bStartManual = false;
            bool bKeepManual = false;
            double RequestedStop = 0;
            {
                FScopeLock Lock(&Mutex);
                bKeepManual = bManualRequested;
                RequestedStop = ManualStopSeconds;
                if (bManualPending)
                {
                    Manual = ManualRequest;
                    bManualPending = false;
                    bStartManual = true;
                }
            }
            if (bStartManual && !ManualProcess)
            {
                ManualStart = FPlatformTime::Seconds();
                ManualWritten = 0;
                if (IFileManager::Get().FileExists(*Manual.Output))
                {
                    bManualOK = false;
                    bManualFailed.Store(true);
                    Report(
                    {
                        TEXT("Manual output already exists; choose a new recording."), FString(), true
                    });
                }
                else
                {
                    ManualProcess = MakeUnique<FTerReplayProcess>();
                    bManualOK = ManualProcess->Start(Executable, ManualArguments(Config, Encoder, Manual.Output), Manual.Output + TEXT(".log"), true);
                }
                bManualActive.Store(bManualOK);
                if (ManualProcess && !bManualOK)
                {
                    FinalizeManual();
                }
            }
            if (ManualProcess)
            {
                const double End = bKeepManual ? FPlatformTime::Seconds() : RequestedStop;
                const int64 Target = ManualFrameCount(ManualStart, End, FPS);
                // Supply from the same bounded latest-frame pool, with its own wall-clock CFR timeline.
                while (ManualWritten < Target && bManualOK && !bCancel.Load())
                {
                    bManualOK = ManualProcess->Write(Frames[Held].GetData(), Frames[Held].Num(), bStop);
                    ++ManualWritten;
                }
                if (!bKeepManual || !bManualOK)
                {
                    FinalizeManual();
                }
            }
            if (FramesDue(Elapsed, FPS, Written) == 0)
            {
                FPlatformProcess::SleepNoStats(0.001f);
                continue;
            }
            if (!Process->Write(Frames[Held].GetData(), Frames[Held].Num(), bStop))
            {
                bFailed.Store(!bStop.Load());
                break;
            }
            ++Written;
            if (!bFreshHeld)
            {
                Repeated.AddExchange(1);
            }
            bFreshHeld = false;
            if (Elapsed - LastInventory >= 1.0)
            {
                LastInventory = Elapsed;
                const TArray<FTerReplaySegment> Segments = SelectSegments(ReadCSV(FPaths::Combine(Directory, TEXT("seg.csv"))), MAX_dbl, BufferSeconds + 10);
                int64 Bytes = 0;
                for (const FTerReplaySegment& Segment : Segments)
                {
                    Bytes += FMath::Max<int64>(0, IFileManager::Get().FileSize(*FPaths::Combine(Directory, Segment.File)));
                }
                FScopeLock Lock(&Mutex);
                SegmentCount = Segments.Num();
                BufferBytes = Bytes;
            }
        }
        // Persist normal intent before slow manual/encoder finalization and cleanup.
        MarkNormal(Directory);
        // Fill the last sub-frame interval through the GT stop timestamp before closing manual stdin.
        if (ManualProcess && Held != INDEX_NONE && !bCancel.Load())
        {
            double StopTime;
            {
                FScopeLock Lock(&Mutex);
                StopTime = ManualStopSeconds > 0 ? ManualStopSeconds : FPlatformTime::Seconds();
            }
            const int64 Target = ManualFrameCount(ManualStart, StopTime, FPS);
            while (ManualWritten < Target && bManualOK)
            {
                bManualOK = ManualProcess->Write(Frames[Held].GetData(), Frames[Held].Num(), bCancel);
                ++ManualWritten;
            }
        }
        FinalizeManual();
        const bool bFinished = Process->Finish(bCancel, 3);
        Process.Reset();
        if (bFinished && !bFailed.Load() && IFileManager::Get().FileSize(*ActiveEncoderLog) == 0)
        {
            IFileManager::Get().Delete(*ActiveEncoderLog);
        }
        if (bFailed.Load())
        {
            Report(
            {
                TEXT("FFmpeg stopped or pipe write failed. Recording stopped; see encoder log."), FString(), true
            });
        }
    }
    bool bUnstartedManual;
    FGraphEventArray PendingSaves;
    {
        FScopeLock Lock(&Mutex);
        bStop.Store(true);
        bUnstartedManual = bManualPending;
        bManualPending = false;
        PendingSaves = SaveTasks;
    }
    if (bUnstartedManual)
    {
        Report(
        {
            TEXT("Manual recording ended before a frame was ready; no clip was written."), FString(), true
        });
    }
    if (!PendingSaves.IsEmpty())
    {
        FTaskGraphInterface::Get().WaitUntilTasksComplete(PendingSaves);
    }
    MarkNormal(Directory);
    CleanBufferFiles();
    bDone.Store(true);
}

void FTerReplayPipeline::Save(const FTerReplaySaveRequest& Request)
{
    using namespace TerInstantReplayPipelinePrivate;
    const TArray<FTerReplaySegment> Segments = SelectSegments(ReadCSV(FPaths::Combine(Directory, TEXT("seg.csv"))), Request.Cutoff, BufferSeconds);
    const FString Temp = FPaths::Combine(Directory, TEXT("Save_") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
    IFileManager::Get().MakeDirectory(*Temp, true);
    const bool bOutputExisted = IFileManager::Get().FileExists(*Request.Output);
    bool bOK = !Segments.IsEmpty() && !bCancel.Load() && !bOutputExisted;
    FString List;
    double Duration = 0;
    for (int32 Index = 0; bOK && Index < Segments.Num(); ++Index)
    {
        const FTerReplaySegment& Segment = Segments[Index];
        const FString Name = FString::Printf(TEXT("part_%03d.ts"), Index);
        bOK = TerInstantReplayProcessPrivate::CopyShared(FPaths::Combine(Directory, Segment.File), FPaths::Combine(Temp, Name));
        List += TEXT("file '") + Name + TEXT("'\n");
        Duration += Segment.End - Segment.Start;
    }
    const TArray<FTerReplaySegment> Current = SelectSegments(ReadCSV(FPaths::Combine(Directory, TEXT("seg.csv"))), MAX_dbl, BufferSeconds + 10);
    for (const FTerReplaySegment& Segment : Segments)
    {
        bOK = bOK && Current.ContainsByPredicate([&Segment](const FTerReplaySegment& Item)
        {
            return Item.File == Segment.File && FMath::IsNearlyEqual(Item.Start, Segment.Start, 0.0001);
        });
        // FFmpeg may already be overwriting the oldest filename before its replacement enters CSV.
        bOK = bOK && !Current.IsEmpty() && Current.Last().End - Segment.Start < BufferSeconds + 9.0;
    }
    const FString ListPath = FPaths::Combine(Temp, TEXT("list.txt"));
    bOK = bOK && FFileHelper::SaveStringToFile(List, *ListPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    if (bOK)
    {
        FTerReplayProcess Export;
        bOK = Export.Start(Executable, ConcatArguments(ListPath, Request.Output), Request.Output + TEXT(".log"), false)
            && Export.Finish(bCancel, 120);
    }
    if (bOK)
    {
        FTerReplayMetadata Metadata = Request.Metadata;
        Metadata.Duration = Duration;
        bOK = WriteMetadata(Metadata, Request.Output, bCancel);
    }
    for (int32 Index = 0; Index < Segments.Num(); ++Index)
    {
        IFileManager::Get().Delete(*FPaths::Combine(Temp, FString::Printf(TEXT("part_%03d.ts"), Index)));
    }
    IFileManager::Get().Delete(*ListPath);
    IFileManager::Get().DeleteDirectory(*Temp, false, false);
    if (!bOK && !bOutputExisted)
    {
        IFileManager::Get().Delete(*Request.Output);
        IFileManager::Get().Delete(*FPaths::ChangeExtension(Request.Output, TEXT("json")));
    }
    Report(
    {
        bOK ? FString::Printf(TEXT("Saved %.2f seconds"), Duration)
        : TEXT("Replay save failed (no completed segments, expired snapshot, IO or FFmpeg error). See output log."),
        bOK ? Request.Output : FString(), !bOK
    });
}
