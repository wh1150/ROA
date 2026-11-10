#include "TerInstantReplayRecovery.h"

#include "TerInstantReplayProcess.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "RenderingThread.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Windows/WindowsHWrapper.h"

namespace TerInstantReplayRecoveryPrivate
{
    FString ProcessStart(uint32 PID)
    {
        HANDLE Process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, PID);
        if (!Process)
        {
            return FString();
        }
        FILETIME Created, Exited, Kernel, User;
        const bool bOK = GetProcessTimes(Process, &Created, &Exited, &Kernel, &User) != 0;
        CloseHandle(Process);
        if (!bOK)
        {
            return FString();
        }
        return FString::Printf(TEXT("%08x%08x"), Created.dwHighDateTime, Created.dwLowDateTime);
    }

    bool ProcessAlive(uint32 PID, const FString& Start)
    {
        if (PID == 0)
        {
            return false;
        }
        HANDLE Process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, false, PID);
        if (!Process)
        {
            // Access denied is not proof that a writer has exited.
            return GetLastError() != ERROR_INVALID_PARAMETER;
        }
        const bool bRunning = WaitForSingleObject(Process, 0) != WAIT_OBJECT_0;
        FILETIME Created, Exited, Kernel, User;
        const bool bHasTime = GetProcessTimes(Process, &Created, &Exited, &Kernel, &User) != 0;
        CloseHandle(Process);
        const FString ActualStart = bHasTime
            ? FString::Printf(TEXT("%08x%08x"), Created.dwHighDateTime, Created.dwLowDateTime) : FString();
        return bRunning && (Start.IsEmpty() || ActualStart.IsEmpty() || ActualStart == Start);
    }

    bool ReadMarker(const FString& Directory, FTerReplayBufferMarker& Marker)
    {
        FString Text;
        if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(Directory, TEXT("TerInstantReplay.buffer"))))
        {
            return false;
        }
        TArray<FString> Lines;
        Text.ParseIntoArrayLines(Lines);
        if (Lines.Num() == 3 && Lines[0] == TEXT("TerInstantReplay-v1"))
        {
            Marker.Version = 1;
            Marker.EditorPID = FCString::Strtoui64(*Lines[1], nullptr, 10);
            Marker.SegmentCount = FCString::Atoi(*Lines[2]);
            return Marker.EditorPID != 0 && Marker.SegmentCount >= 11 && Marker.SegmentCount <= 86410;
        }
        TSharedPtr<FJsonObject> Object;
        if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object) || !Object)
        {
            return false;
        }
        FString Format;
        double Editor = 0;
        double Writer = 0;
        const bool bValid = Object->TryGetStringField(TEXT("format"), Format)
            && Format == TEXT("TerInstantReplay-v2")
            && Object->TryGetNumberField(TEXT("editor_pid"), Editor)
            && Object->TryGetStringField(TEXT("editor_start"), Marker.EditorStart)
            && Object->TryGetNumberField(TEXT("writer_pid"), Writer)
            && Object->TryGetStringField(TEXT("writer_start"), Marker.WriterStart)
            && Object->TryGetBoolField(TEXT("writer_pending"), Marker.bWriterPending)
            && Object->TryGetNumberField(TEXT("segment_count"), Marker.SegmentCount)
            && Object->TryGetNumberField(TEXT("attempts"), Marker.Attempts)
            && Object->TryGetStringField(TEXT("map"), Marker.Map)
            && Object->TryGetStringField(TEXT("started_at"), Marker.StartedAt)
            && Object->TryGetStringField(TEXT("encoder"), Marker.Encoder)
            && Object->TryGetStringField(TEXT("engine_version"), Marker.EngineVersion)
            && Object->TryGetStringField(TEXT("plugin_version"), Marker.PluginVersion);
        FDateTime Started;
        if (!bValid || Editor < 1 || Editor > MAX_uint32 || Writer < 0 || Writer > MAX_uint32
            || Marker.EditorStart.IsEmpty() || Marker.SegmentCount < 11 || Marker.SegmentCount > 86410
            || (!Marker.bWriterPending && (Writer == 0 || Marker.WriterStart.IsEmpty()))
            || Marker.Attempts < 0 || !FDateTime::ParseIso8601(*Marker.StartedAt, Started))
        {
            return false;
        }
        Marker.Version = 2;
        Marker.EditorPID = static_cast<uint32>(Editor);
        Marker.WriterPID = static_cast<uint32>(Writer);
        return true;
    }

    bool WriteMarker(const FString& Directory, const FTerReplayBufferMarker& Marker)
    {
        TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
        Object->SetStringField(TEXT("format"), TEXT("TerInstantReplay-v2"));
        Object->SetNumberField(TEXT("editor_pid"), Marker.EditorPID);
        Object->SetStringField(TEXT("editor_start"), Marker.EditorStart);
        Object->SetNumberField(TEXT("writer_pid"), Marker.WriterPID);
        Object->SetStringField(TEXT("writer_start"), Marker.WriterStart);
        Object->SetBoolField(TEXT("writer_pending"), Marker.bWriterPending);
        Object->SetNumberField(TEXT("segment_count"), Marker.SegmentCount);
        Object->SetNumberField(TEXT("attempts"), Marker.Attempts);
        Object->SetStringField(TEXT("map"), Marker.Map);
        Object->SetStringField(TEXT("started_at"), Marker.StartedAt);
        Object->SetStringField(TEXT("encoder"), Marker.Encoder);
        Object->SetStringField(TEXT("engine_version"), Marker.EngineVersion);
        Object->SetStringField(TEXT("plugin_version"), Marker.PluginVersion);
        FString Text;
        FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Text));
        const FString Path = FPaths::Combine(Directory, TEXT("TerInstantReplay.buffer"));
        return FFileHelper::SaveStringToFile(Text, *(Path + TEXT(".tmp")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
            && MoveFileExW(*(Path + TEXT(".tmp")), *Path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }

    bool MarkNormal(const FString& Directory)
    {
        return FFileHelper::SaveStringToFile(TEXT("Normal shutdown or recovery committed\n"),
            *FPaths::Combine(Directory, TEXT("normal.exit")));
    }

    ETerReplayRecoveryAction Decide(int32 Version, bool bEditorAlive, bool bWriterAlive,
        bool bNormal, int32 CompletedSegments, bool bFfmpegAvailable, bool bExpired)
    {
        if (bEditorAlive || bWriterAlive || (Version != 1 && Version != 2))
        {
            return ETerReplayRecoveryAction::Preserve;
        }
        if (Version == 1 || bNormal || CompletedSegments == 0 || bExpired)
        {
            return ETerReplayRecoveryAction::Remove;
        }
        return bFfmpegAvailable ? ETerReplayRecoveryAction::Recover : ETerReplayRecoveryAction::Preserve;
    }

    void Scan(FTerReplayRecoveryJob& Job, bool bCleanupOnly)
    {
        using namespace TerInstantReplayPipelinePrivate;
        const FString BufferRoot = FPaths::Combine(Job.Root, TEXT("Buffer"));
        TArray<FString> Directories;
        IFileManager::Get().FindFiles(Directories, *FPaths::Combine(BufferRoot, TEXT("*")), false, true);
        const FProcessAlive Alive = Job.IsAlive ? Job.IsAlive : FProcessAlive(ProcessAlive);
        for (const FString& Name : Directories)
        {
            if (Job.bCancel.Load())
            {
                break;
            }
            FGuid Id;
            if (!FGuid::ParseExact(Name, EGuidFormats::Digits, Id))
            {
                continue;
            }
            const FString Directory = FPaths::Combine(BufferRoot, Name);
            FTerReplayBufferClaim Claim(Directory);
            FTerReplayBufferMarker Marker;
            if (!Claim.IsOwned() || !ReadMarker(Directory, Marker) || Alive(Marker.EditorPID, Marker.EditorStart))
            {
                continue;
            }
            const bool bNormal = IFileManager::Get().FileExists(*FPaths::Combine(Directory, TEXT("normal.exit")));
            if (Marker.Version == 2 && Alive(Marker.WriterPID, Marker.WriterStart))
            {
                if (!bCleanupOnly)
                {
                    Job.Results.Add(
                    {
                        TEXT("Crash recovery deferred: recorder still running or its identity is incomplete. Buffer: ") + Directory, FString(), true
                    });
                }
                continue;
            }
            FDateTime Started;
            FDateTime::ParseIso8601(*Marker.StartedAt, Started);
            const bool bExpired = Marker.Version == 2
                && (Marker.Attempts >= 3
                    || (FDateTime::UtcNow() - Started > FTimespan::FromDays(7)
                        && (Marker.Attempts > 0 || Job.Executable.IsEmpty())));
            if (bCleanupOnly && Marker.Version == 2 && !bNormal)
            {
                continue;
            }
            FString CSV;
            if (Marker.Version == 2 && !bNormal && (!bExpired || Marker.bWriterPending))
            {
                const FString CSVPath = FPaths::Combine(Directory, TEXT("seg.csv"));
                const DWORD Attributes = GetFileAttributesW(*CSVPath);
                const DWORD AttributeError = GetLastError();
                TArray<uint8> Bytes;
                const bool bMissing = Attributes == INVALID_FILE_ATTRIBUTES
                    && (AttributeError == ERROR_FILE_NOT_FOUND || AttributeError == ERROR_PATH_NOT_FOUND);
                if (!bMissing && !TerInstantReplayProcessPrivate::ReadShared(CSVPath, Bytes))
                {
                    ++Marker.Attempts;
                    WriteMarker(Directory, Marker);
                    Job.Results.Add(
                    {
                        TEXT("Crash recovery could not read seg.csv; buffer preserved: ") + Directory, FString(), true
                    });
                    continue;
                }
                Bytes.Add(0);
                CSV = UTF8_TO_TCHAR(reinterpret_cast<const char*>(Bytes.GetData()));
            }
            const int32 RecoverySeconds = FMath::Min(Job.BufferSeconds, Marker.SegmentCount - 10);
            TArray<FTerReplaySegment> Segments = SelectSegments(CSV, MAX_dbl, RecoverySeconds);
            // Pipeline never feeds stdin before persisting identity. Pending launches normally have zero segments.
            // Unexpected completed data with unknown writer identity is preserved, rather than guessed safe.
            if (Marker.Version == 2 && Marker.bWriterPending && !Segments.IsEmpty())
            {
                if (!bCleanupOnly)
                {
                    Job.Results.Add(
                    {
                        TEXT("Crash recovery deferred: incomplete recorder identity. Buffer: ") + Directory, FString(), true
                    });
                }
                continue;
            }
            if (!Segments.IsEmpty())
            {
                const double LatestCompletedEnd = Segments.Last().End;
                // The oldest filename may have been overwritten before its replacement entered CSV.
                Segments.RemoveAll([LatestCompletedEnd, &Marker](const FTerReplaySegment& Segment)
                {
                    return LatestCompletedEnd - Segment.Start >= Marker.SegmentCount - 1.0;
                });
            }
            const ETerReplayRecoveryAction Action = Decide(Marker.Version, false, false, bNormal, Segments.Num(), !Job.Executable.IsEmpty(), bExpired);
            if (Action == ETerReplayRecoveryAction::Remove)
            {
                if (bExpired && !bNormal && !bCleanupOnly)
                {
                    Job.Results.Add(
                    {
                        TEXT("Crash recovery retention limit reached (3 attempts / 7 days); removing owned buffer files: ") + Directory, FString(), true
                    });
                }
                RemoveOwnedBuffer(Directory, Marker.SegmentCount);
                continue;
            }
            if (Action == ETerReplayRecoveryAction::Preserve)
            {
                if (!bCleanupOnly && !Segments.IsEmpty() && Job.Executable.IsEmpty())
                {
                    Job.Results.Add(
                    {
                        TEXT("Crash recovery requires FFmpeg; buffer preserved: ") + Directory, FString(), true
                    });
                }
                continue;
            }

            const uint32 ClaimPID = GetCurrentProcessId();
            if (!FFileHelper::SaveStringToFile(FString::Printf(TEXT("%u\n%s\n"), ClaimPID, *ProcessStart(ClaimPID)),
                *FPaths::Combine(Directory, TEXT("recovery.claim"))))
            {
                if (!bCleanupOnly)
                {
                    Job.Results.Add(
                    {
                        TEXT("Cannot record recovery ownership; buffer preserved: ") + Directory, FString(), true
                    });
                }
                continue;
            }

            // Count actual attempts only. Missing ffmpeg, live writers and cancellation do not consume retries.
            ++Marker.Attempts;
            if (!WriteMarker(Directory, Marker))
            {
                Job.Results.Add(
                {
                    TEXT("Cannot persist crash recovery attempt; buffer preserved: ") + Directory, FString(), true
                });
                continue;
            }
            const FString Output = FPaths::Combine(Job.Root, OutputName(Marker.Map + TEXT("_Crash"), Started, Id, TEXT("mp4")));
            const FString MetadataPath = FPaths::ChangeExtension(Output, TEXT("json"));
            // Deterministic session filename + committed JSON make retry after a second crash idempotent.
            FString ExistingText;
            TSharedPtr<FJsonObject> Existing;
            FString ExistingId;
            bool bRecovered = false;
            const bool bCommitted = FFileHelper::LoadFileToString(ExistingText, *MetadataPath)
                && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ExistingText), Existing)
                && Existing && Existing->TryGetBoolField(TEXT("crash_recovered"), bRecovered) && bRecovered
                && Existing->TryGetStringField(TEXT("session_id"), ExistingId) && ExistingId == Name
                && IFileManager::Get().FileSize(*Output) > 0;
            bool bOK = bCommitted;
            double Duration = 0;
            const FString Temp = FPaths::Combine(Directory, TEXT("Save_") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
            const FString Partial = FPaths::Combine(Temp, TEXT("recovered.mp4"));
            if (!bCommitted)
            {
                bOK = IFileManager::Get().MakeDirectory(*Temp, true);
                FString List;
                for (int32 Index = 0; bOK && Index < Segments.Num(); ++Index)
                {
                    const FTerReplaySegment& Segment = Segments[Index];
                    const FString Part = FString::Printf(TEXT("part_%03d.ts"), Index);
                    bOK = TerInstantReplayProcessPrivate::CopyShared(FPaths::Combine(Directory, Segment.File), FPaths::Combine(Temp, Part));
                    List += TEXT("file '") + Part + TEXT("'\n");
                    Duration += Segment.End - Segment.Start;
                }
                const FString ListPath = FPaths::Combine(Temp, TEXT("list.txt"));
                bOK = bOK && FFileHelper::SaveStringToFile(List, *ListPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
                if (bOK && !Job.bCancel.Load())
                {
                    FTerReplayProcess Export;
                    bOK = Export.Start(Job.Executable, ConcatArguments(ListPath, Partial), Output + TEXT(".log"), false)
                        && Export.Finish(Job.bCancel, 120);
                }
                else
                {
                    bOK = false;
                }
                TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
                Data->SetBoolField(TEXT("crash_recovered"), true);
                Data->SetStringField(TEXT("session_id"), Name);
                Data->SetStringField(TEXT("map"), Marker.Map);
                Data->SetStringField(TEXT("session_started_at"), Marker.StartedAt);
                Data->SetStringField(TEXT("saved_at"), FDateTime::UtcNow().ToIso8601());
                Data->SetStringField(TEXT("encoder"), Marker.Encoder);
                Data->SetStringField(TEXT("engine_version"), Marker.EngineVersion);
                Data->SetStringField(TEXT("plugin_version"), Marker.PluginVersion);
                Data->SetNumberField(TEXT("clip_duration_seconds"), Duration);
                FString JSON;
                FJsonSerializer::Serialize(Data, TJsonWriterFactory<>::Create(&JSON));
                const FString PartialMetadata = FPaths::Combine(Temp, TEXT("recovered.json"));
                bOK = bOK && FFileHelper::SaveStringToFile(JSON, *PartialMetadata, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
                // A previous interrupted commit may have moved MP4 but not JSON. It belongs to this session ID.
                bOK = bOK && IFileManager::Get().Move(*Output, *Partial, true, false)
                    && IFileManager::Get().Move(*MetadataPath, *PartialMetadata, true, false);
                IFileManager::Get().Delete(*Partial);
                IFileManager::Get().Delete(*PartialMetadata);
                for (int32 Index = 0; Index < Segments.Num(); ++Index)
                {
                    IFileManager::Get().Delete(*FPaths::Combine(Temp, FString::Printf(TEXT("part_%03d.ts"), Index)));
                }
                IFileManager::Get().Delete(*ListPath);
                IFileManager::Get().DeleteDirectory(*Temp, false, false);
            }
            else
            {
                Existing->TryGetNumberField(TEXT("clip_duration_seconds"), Duration);
            }
            if (bOK)
            {
                MarkNormal(Directory);
                RemoveOwnedBuffer(Directory, Marker.SegmentCount);
                Job.Results.Add(
                {
                    FString::Printf(TEXT("Crash recovery saved the last %.2f seconds from the previous editor session."), Duration), Output, false
                });
            }
            else
            {
                if (Job.bCancel.Load())
                {
                    --Marker.Attempts;
                    WriteMarker(Directory, Marker);
                }
                Job.Results.Add(
                {
                    TEXT("Crash recovery failed (segment copy, FFmpeg or output/metadata IO). See output log; buffer preserved: ") + Directory, FString(), true
                });
            }
        }
    }

    void CleanAbandonedBuffers(const FString& BufferRoot)
    {
        FTerReplayRecoveryJob Job;
        Job.Root = FPaths::GetPath(BufferRoot);
        Scan(Job, true);
    }
}

FTerReplayBufferClaim::FTerReplayBufferClaim(const FString& Directory)
{
    check(!IsInGameThread() && !IsInRenderingThread());
    FString Canonical = FPaths::ConvertRelativePathToFull(Directory);
    FPaths::NormalizeDirectoryName(Canonical);
    FPaths::CollapseRelativeDirectories(Canonical);
    Canonical.ToLowerInline();
    // Global scope also serializes editors in different Windows login sessions sharing this root.
    const FString Name = TEXT("Global\\TerReplayBuffer_") + FMD5::HashAnsiString(*Canonical);
    Handle = CreateMutexW(nullptr, false, *Name);
    if (Handle)
    {
        const DWORD Wait = WaitForSingleObject(Handle, 0);
        bOwned = Wait == WAIT_OBJECT_0 || Wait == WAIT_ABANDONED;
    }
}

FTerReplayBufferClaim::~FTerReplayBufferClaim()
{
    if (bOwned)
    {
        ReleaseMutex(Handle);
    }
    if (Handle)
    {
        CloseHandle(Handle);
    }
}

bool FTerReplayBufferClaim::IsOwned() const
{
    return bOwned;
}

void FTerReplayRecoveryJob::Run()
{
    check(!IsInGameThread() && !IsInRenderingThread());
    if (Root.IsEmpty() || BufferSeconds <= 0)
    {
        Results.Add(
        {
            TEXT("Crash recovery requires an output root and a positive buffer length; buffers preserved."), FString(), true
        });
        return;
    }
    TerInstantReplayRecoveryPrivate::Scan(*this, false);
}
