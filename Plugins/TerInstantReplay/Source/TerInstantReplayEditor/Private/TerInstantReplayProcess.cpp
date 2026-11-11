#include "TerInstantReplayProcess.h"

#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "RenderingThread.h"
#include "Windows/WindowsHWrapper.h"

FTerReplayProcess::~FTerReplayProcess()
{
    Kill();
}

uint32 FTerReplayProcess::GetProcessId() const
{
    return Process ? ::GetProcessId(Process) : 0;
}

bool FTerReplayProcess::Start(const FString& Executable, const FString& Arguments, const FString& Log, bool bStdin)
{
    check(!IsInGameThread() && !IsInRenderingThread());
    SECURITY_ATTRIBUTES Attributes
    {
        sizeof(SECURITY_ATTRIBUTES), nullptr, true
    };
    HANDLE ChildInput = INVALID_HANDLE_VALUE;

    if (bStdin)
    {
        const FString PipeName = TEXT("\\\\.\\pipe\\TerReplay-") + FGuid::NewGuid().ToString();
        Input = CreateNamedPipeW(*PipeName, PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE | PIPE_WAIT, 1, 4 * 1024 * 1024, 4096, 0, nullptr);
        if (Input == INVALID_HANDLE_VALUE)
        {
            Input = nullptr;
            return false;
        }

        ChildInput = CreateFileW(*PipeName, GENERIC_READ, 0, &Attributes, OPEN_EXISTING, 0, nullptr);
        if (ChildInput == INVALID_HANDLE_VALUE)
        {
            Kill();
            return false;
        }
        // CreateFile connects this instance before ConnectNamedPipe; complete the server handshake.
        OVERLAPPED Connection
        {
        };
        Connection.hEvent = CreateEventW(nullptr, true, false, nullptr);
        const bool bConnected = ConnectNamedPipe(Input, &Connection) != 0 || GetLastError() == ERROR_PIPE_CONNECTED;
        CloseHandle(Connection.hEvent);
        if (!bConnected)
        {
            if (ChildInput != INVALID_HANDLE_VALUE)
            {
                CloseHandle(ChildInput);
            }
            Kill();
            return false;
        }
    }
    else
    {
        ChildInput = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
            &Attributes, OPEN_EXISTING, 0, nullptr);
    }

    HANDLE Output = CreateFileW(*Log, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        &Attributes, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (ChildInput == INVALID_HANDLE_VALUE || Output == INVALID_HANDLE_VALUE)
    {
        if (ChildInput != INVALID_HANDLE_VALUE)
        {
            CloseHandle(ChildInput);
        }
        if (Output != INVALID_HANDLE_VALUE)
        {
            CloseHandle(Output);
        }
        Kill();
        return false;
    }

    STARTUPINFOW Startup
    {
    };
    Startup.cb = sizeof(Startup);
    Startup.dwFlags = STARTF_USESTDHANDLES;
    Startup.hStdInput = ChildInput;
    Startup.hStdOutput = Output;
    Startup.hStdError = Output;
    PROCESS_INFORMATION Info
    {
    };
    FString Command = TEXT("\"") + Executable + TEXT("\" ") + Arguments;
    const bool bCreated = CreateProcessW(nullptr, Command.GetCharArray().GetData(), nullptr, nullptr,
        true, CREATE_NO_WINDOW, nullptr, nullptr, &Startup, &Info) != false;
    CloseHandle(ChildInput);
    CloseHandle(Output);

    if (!bCreated)
    {
        Kill();
        return false;
    }

    CloseHandle(Info.hThread);
    Process = Info.hProcess;
    return true;
}

bool FTerReplayProcess::Write(const uint8* Data, int32 Size, const TAtomic<bool>& Stop)
{
    if (!Input || !Process)
    {
        return false;
    }

    OVERLAPPED Overlap
    {
    };
    Overlap.hEvent = CreateEventW(nullptr, true, false, nullptr);
    int32 Offset = 0;
    bool bSuccess = true;
    while (Offset < Size)
    {
        ResetEvent(Overlap.hEvent);
        DWORD Written = 0;
        const DWORD Chunk = FMath::Min(Size - Offset, 1024 * 1024);
        const bool bImmediate = WriteFile(Input, Data + Offset, Chunk, &Written, &Overlap) != false;
        if (!bImmediate && GetLastError() == ERROR_IO_PENDING)
        {
            const double Deadline = FPlatformTime::Seconds() + 5.0;
            while (WaitForSingleObject(Overlap.hEvent, 20) == WAIT_TIMEOUT)
            {
                if (Stop.Load() || !IsRunning() || FPlatformTime::Seconds() > Deadline)
                {
                    CancelIoEx(Input, &Overlap);
                    bSuccess = false;
                    break;
                }
            }
            if (!GetOverlappedResult(Input, &Overlap, &Written, true))
            {
                bSuccess = false;
            }
        }
        else if (!bImmediate)
        {
            bSuccess = false;
        }

        if (!bSuccess || Written == 0)
        {
            bSuccess = false;
            break;
        }
        Offset += Written;
    }
    CloseHandle(Overlap.hEvent);
    return bSuccess;
}

bool FTerReplayProcess::IsRunning() const
{
    return Process && WaitForSingleObject(Process, 0) == WAIT_TIMEOUT;
}

bool FTerReplayProcess::Finish(const TAtomic<bool>& Cancel, double TimeoutSeconds)
{
    if (Input)
    {
        CloseHandle(Input);
        Input = nullptr;
    }
    const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
    while (IsRunning())
    {
        if (Cancel.Load() || FPlatformTime::Seconds() >= Deadline)
        {
            Kill();
            return false;
        }
        WaitForSingleObject(Process, 20);
    }

    DWORD Code = 1;
    if (Process)
    {
        GetExitCodeProcess(Process, &Code);
        CloseHandle(Process);
        Process = nullptr;
    }
    return Code == 0;
}

void FTerReplayProcess::Kill()
{
    if (Input)
    {
        CloseHandle(Input);
        Input = nullptr;
    }
    if (Process)
    {
        if (IsRunning())
        {
            TerminateProcess(Process, 1);
            WaitForSingleObject(Process, 2000);
        }
        CloseHandle(Process);
        Process = nullptr;
    }
}

bool TerInstantReplayProcessPrivate::ReadShared(const FString& Path, TArray<uint8>& Bytes)
{
    HANDLE File = CreateFileW(*Path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (File == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    LARGE_INTEGER Size
    {
    };
    bool bSuccess = GetFileSizeEx(File, &Size) && Size.QuadPart <= MAX_int32;
    if (bSuccess)
    {
        Bytes.SetNumUninitialized(static_cast<int32>(Size.QuadPart));
        DWORD Read = 0;
        bSuccess = ReadFile(File, Bytes.GetData(), Bytes.Num(), &Read, nullptr) && Read == Bytes.Num();
    }
    CloseHandle(File);
    return bSuccess;
}

bool TerInstantReplayProcessPrivate::CopyShared(const FString& Source, const FString& Destination)
{
    TArray<uint8> Bytes;
    return ReadShared(Source, Bytes) && FFileHelper::SaveArrayToFile(Bytes, *Destination);
}
