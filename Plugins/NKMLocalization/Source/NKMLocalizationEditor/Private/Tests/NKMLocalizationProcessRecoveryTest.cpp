#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationTargetLock.h"
#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationJournal.h"

namespace
{
	FString FixtureRoot(const FString& Id)
	{ return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("Automation/PublicationProcess") / Id; }
	FProcHandle Launch(const FString& Id, const FString& Case, const FString& Extra = FString())
	{
		const FString Root = FixtureRoot(Id);
		IFileManager::Get().MakeDirectory(*Root, true);
		const FString Args = FString::Printf(TEXT("\"%s\" -run=NKMLocalization -Mode=PublicationFixture -Fixture=%s -Case=%s %s -unattended -NoCrashDialog -nop4 -NullRHI -nosound -DDC-ForceMemoryCache -abslog=\"%s\""),
			*FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()), *Id, *Case, *Extra, *(Root / (Case + TEXT(".log"))));
		return FPlatformProcess::CreateProc(FPlatformProcess::ExecutablePath(), *Args, false, true, true, nullptr, 0, nullptr, nullptr);
	}
	bool Wait(FProcHandle& Process, int32& Code)
	{
		if (!Process.IsValid()) { return false; }
		const double Start = FPlatformTime::Seconds();
		while (FPlatformProcess::IsProcRunning(Process) && FPlatformTime::Seconds() - Start < 60.0) { FPlatformProcess::Sleep(0.01f); }
		const bool bFinished = !FPlatformProcess::IsProcRunning(Process);
		if (bFinished) { FPlatformProcess::GetProcReturnCode(Process, &Code); }
		else { FPlatformProcess::TerminateProc(Process, true); FPlatformProcess::WaitForProc(Process); }
		FPlatformProcess::CloseProc(Process); Process.Reset();
		return bFinished;
	}
	FString Read(const FString& Path) { FString Text; FFileHelper::LoadFileToString(Text, *Path); return Text; }
	void Clean(const FString& Fixture, const FString& Journals)
	{
		// These directories are GUID-scoped fixtures, never the project/target roots.
		IFileManager::Get().DeleteDirectory(*FixtureRoot(Fixture), false, true);
		if (!Journals.IsEmpty() && FPaths::IsUnderDirectory(Journals, FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/Transactions")))
		{ IFileManager::Get().DeleteDirectory(*Journals, false, true); }
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMCrossProcessLockTest, "NKM.Localization.Publication.CrossProcessLock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMCrossProcessLockTest::RunTest(const FString& Parameters)
{
	const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TGuardValue<FString> Target(GetMutableDefault<UNKMLocalizationSettings>()->LocalizationTargetName, TEXT("PublicationTest_") + Id);
	FString Error, Journals;
	ON_SCOPE_EXIT { Clean(Id, Journals); };
	FNKMLocalizationTargetLock Lock;
	if (!TestTrue(TEXT("Parent owns target"), Lock.Acquire(Error))) { AddError(Error); return false; }
	Journals = Lock.GetJournalRoot();
	{
		FNKMLocalizationTargetLock Nested;
		TestTrue(TEXT("Same-thread nested publication shares lease"), Nested.Acquire(Error));
		TestFalse(TEXT("Recovery refuses a live in-process publication"), FNKMLocalizationTargetLock::Recover(Error));
	}
	int32 Code = -1;
	FProcHandle Probe = Launch(Id, TEXT("Probe"));
	if (!TestTrue(TEXT("Probe child exits"), Wait(Probe, Code))) { return false; }
	TestEqual(TEXT("Other process denied while lease held"), Read(FixtureRoot(Id) / TEXT("Probe.txt")), FString(TEXT("busy")));
	Lock.Release();
	Probe = Launch(Id, TEXT("Probe"));
	if (!TestTrue(TEXT("Released probe exits"), Wait(Probe, Code))) { return false; }
	TestEqual(TEXT("Other process obtains released target"), Read(FixtureRoot(Id) / TEXT("Probe.txt")), FString(TEXT("available")));
	IFileManager::Get().Delete(*(FixtureRoot(Id) / TEXT("Probe.txt")));
	FProcHandle Holder = Launch(Id, TEXT("Hold"));
	ON_SCOPE_EXIT { if (Holder.IsValid()) { FPlatformProcess::TerminateProc(Holder, true); FPlatformProcess::WaitForProc(Holder); FPlatformProcess::CloseProc(Holder); } };
	const double Start = FPlatformTime::Seconds();
	while (!FPaths::FileExists(FixtureRoot(Id) / TEXT("Probe.txt")) && FPlatformTime::Seconds() - Start < 30.0) { FPlatformProcess::Sleep(0.01f); }
	if (!TestEqual(TEXT("Fixture child owns lock before forced exit"), Read(FixtureRoot(Id) / TEXT("Probe.txt")), FString(TEXT("available")))) { return false; }
	TestFalse(TEXT("Parent cannot acquire child-owned target"), Lock.Acquire(Error));
	FPlatformProcess::TerminateProc(Holder, true); FPlatformProcess::WaitForProc(Holder); FPlatformProcess::CloseProc(Holder); Holder.Reset();
	TestTrue(TEXT("OS releases lock after owning process exits"), Lock.Acquire(Error));
	Lock.Release();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMDurableRecoveryTest, "NKM.Localization.Publication.DurableCrashRecovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMDurableRecoveryTest::RunTest(const FString& Parameters)
{
	const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TGuardValue<FString> Target(GetMutableDefault<UNKMLocalizationSettings>()->LocalizationTargetName, TEXT("PublicationTest_") + Id);
	FString Error, Journals;
	ON_SCOPE_EXIT { Clean(Id, Journals); };
	int32 Code = -1;
	FProcHandle Child = Launch(Id, TEXT("CrashRecorded"));
	if (!TestTrue(TEXT("Crash fixture exits"), Wait(Child, Code)) || !TestEqual(TEXT("Destructors deliberately bypassed"), Code, 37)) { return false; }
	TestEqual(TEXT("Interrupted output still exists before recovery"), Read(FixtureRoot(Id) / TEXT("Existing.txt")), FString(TEXT("stage output")));
	FNKMLocalizationTargetLock Lock;
	if (!TestTrue(TEXT("Next lease recovers pending journal"), Lock.Acquire(Error))) { AddError(Error); return false; }
	Journals = Lock.GetJournalRoot();
	TestEqual(TEXT("Original bytes restored from durable journal"), Read(FixtureRoot(Id) / TEXT("Existing.txt")), FString(TEXT("original")));
	TestFalse(TEXT("New output removed on interrupted rollback"), FPaths::FileExists(FixtureRoot(Id) / TEXT("Created.txt")));
	Lock.Release();
	TestTrue(TEXT("Recovery is idempotent"), FNKMLocalizationTargetLock::Recover(Error));
	Child = Launch(Id, TEXT("CrashNested"));
	if (!TestTrue(TEXT("Nested crash fixture exits"), Wait(Child, Code)) || !TestEqual(TEXT("Nested crash exit"), Code, 37)) { return false; }
	TestEqual(TEXT("Nested pending output exists"), Read(FixtureRoot(Id) / TEXT("Existing.txt")), FString(TEXT("nested output")));
	if (!TestTrue(TEXT("Nested pending journals unwind child before parent"), Lock.Acquire(Error))) { AddError(Error); return false; }
	TestEqual(TEXT("Nested recovery restores enclosing original, not intermediate output"), Read(FixtureRoot(Id) / TEXT("Existing.txt")), FString(TEXT("original")));
	TestFalse(TEXT("Nested recovery also removes enclosing new output"), FPaths::FileExists(FixtureRoot(Id) / TEXT("Created.txt")));
	Lock.Release();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMRecoveryConflictTest, "NKM.Localization.Publication.RecoveryConflictsAndChild",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMRecoveryConflictTest::RunTest(const FString& Parameters)
{
	const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TGuardValue<FString> Target(GetMutableDefault<UNKMLocalizationSettings>()->LocalizationTargetName, TEXT("PublicationTest_") + Id);
	FString Error, Journals;
	ON_SCOPE_EXIT { Clean(Id, Journals); };
	int32 Code = -1;
	FProcHandle Child = Launch(Id, TEXT("CrashLiveChild"), FString::Printf(TEXT("-ChildPID=%u"), FPlatformProcess::GetCurrentProcessId()));
	if (!TestTrue(TEXT("Crash with child marker exits"), Wait(Child, Code)) || !TestEqual(TEXT("Crash exit"), Code, 37)) { return false; }
	FNKMLocalizationTargetLock Lock;
	TestFalse(TEXT("Live child prevents recovery"), Lock.Acquire(Error));
	TestTrue(TEXT("Live child diagnostic"), Error.Contains(TEXT("running child")));
	if (!TestTrue(TEXT("Explicit lease allows fixture inspection, not writes"), Lock.Acquire(Error, false))) { return false; }
	Journals = Lock.GetJournalRoot();
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Journals, TEXT("Journal.json"), true, false);
	if (!TestEqual(TEXT("One pending child journal"), Files.Num(), 1)) { return false; }
	TSharedPtr<FJsonObject> Journal;
	if (!NKMLocalizationJournal::ReadJson(Files[0], Journal)) { return false; }
	Journal->SetNumberField(TEXT("childPid"), 0);
	if (!NKMLocalizationJournal::SaveJson(Files[0], Journal.ToSharedRef())) { return false; }
	Lock.Release();
	const FString Existing = FixtureRoot(Id) / TEXT("Existing.txt");
	FFileHelper::SaveStringToFile(TEXT("translator edit"), *Existing);
	TestFalse(TEXT("Unknown external edit prevents automatic publication/recovery"), Lock.Acquire(Error));
	TestEqual(TEXT("External edit is not overwritten"), Read(Existing), FString(TEXT("translator edit")));
	TestTrue(TEXT("Error identifies backups and explicit recovery option"), Error.Contains(TEXT("RestoreInterruptedFiles")));
	if (!TestTrue(TEXT("Explicit recovery restores reviewed files"), FNKMLocalizationTargetLock::Recover(Error, true))) { AddError(Error); return false; }
	TestEqual(TEXT("Original restored"), Read(Existing), FString(TEXT("original")));
	TArray<FString> Conflicts;
	IFileManager::Get().FindFilesRecursive(Conflicts, *(FPaths::GetPath(Files[0]) / TEXT("Conflicts")), TEXT("Existing.txt"), true, false);
	TestEqual(TEXT("External current file preserved in conflict backup"), Conflicts.Num(), 1);
	if (!Conflicts.IsEmpty()) { TestEqual(TEXT("Conflict bytes preserved"), Read(Conflicts[0]), FString(TEXT("translator edit"))); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMRecoveryIntegrityTest, "NKM.Localization.Publication.JournalIntegrityAndPartialOutputs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMRecoveryIntegrityTest::RunTest(const FString& Parameters)
{
	const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TGuardValue<FString> Target(GetMutableDefault<UNKMLocalizationSettings>()->LocalizationTargetName, TEXT("PublicationTest_") + Id);
	FString Error, Journals;
	ON_SCOPE_EXIT { Clean(Id, Journals); };
	int32 Code = -1;
	FProcHandle Child = Launch(Id, TEXT("CrashUnknown"));
	if (!TestTrue(TEXT("Unrecorded output fixture exits"), Wait(Child, Code)) || !TestEqual(TEXT("Crash exit"), Code, 37)) { return false; }
	FNKMLocalizationTargetLock Lock;
	TestFalse(TEXT("Unrecorded partial output is not guessed to be ours"), Lock.Acquire(Error));
	TestEqual(TEXT("Partial current bytes retained"), Read(FixtureRoot(Id) / TEXT("Existing.txt")), FString(TEXT("stage output")));
	if (!Lock.Acquire(Error, false)) { return false; }
	Journals = Lock.GetJournalRoot();
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Journals, TEXT("Journal.json"), true, false);
	if (!TestEqual(TEXT("Pending partial-output journal exists"), Files.Num(), 1)) { return false; }
	TSharedPtr<FJsonObject> Journal;
	if (!NKMLocalizationJournal::ReadJson(Files[0], Journal)) { return false; }
	const auto Entry = Journal->GetArrayField(TEXT("files"))[0]->AsObject();
	const FString OriginalPath = Entry->GetStringField(TEXT("path"));
	const FString Blob = FPaths::GetPath(Files[0]) / Entry->GetStringField(TEXT("beforeBlob"));
	TArray<uint8> OriginalBytes;
	if (!FFileHelper::LoadFileToArray(OriginalBytes, *Blob)) { return false; }
	Lock.Release();
	Entry->SetStringField(TEXT("path"), TEXT("C:/outside-project/recovery.txt"));
	NKMLocalizationJournal::SaveJson(Files[0], Journal.ToSharedRef());
	TestFalse(TEXT("Even explicit recovery rejects an outside-project path"), FNKMLocalizationTargetLock::Recover(Error, true));
	Entry->SetStringField(TEXT("path"), OriginalPath);
	NKMLocalizationJournal::SaveJson(Files[0], Journal.ToSharedRef());
	FFileHelper::SaveStringToFile(TEXT("corrupt"), *Blob);
	TestFalse(TEXT("Even explicit recovery refuses corrupt original backup"), FNKMLocalizationTargetLock::Recover(Error, true));
	TestTrue(TEXT("Integrity failure diagnostic"), Error.Contains(TEXT("corrupt recovery backup")));
	FFileHelper::SaveArrayToFile(OriginalBytes, *Blob);
	TestTrue(TEXT("Reviewed unknown outputs recover after integrity restored"), FNKMLocalizationTargetLock::Recover(Error, true));
	TestEqual(TEXT("Original source bytes restored"), Read(FixtureRoot(Id) / TEXT("Existing.txt")), FString(TEXT("original")));
	{
		// Mirrors deletion failing/cancelling after its inventory was updated,
		// but before the source could be removed.
		const FString Source = FixtureRoot(Id) / TEXT("Existing.txt"), Inventory = FixtureRoot(Id) / TEXT("Created.txt");
		FNKMLocalizationPublishTransaction Deletion;
		if (!Deletion.CaptureFile(Source, Error, true) || !Deletion.CaptureFile(Inventory, Error, true)) { AddError(Error); return false; }
		FFileHelper::SaveStringToFile(TEXT("source forgotten"), *Inventory);
		TestTrue(TEXT("Inventory write recorded before attempting deletion"), Deletion.RecordFileWrite(Inventory, Error));
		TestTrue(TEXT("Failed deletion unwinds its own inventory change"), Deletion.Rollback(Error));
		TestFalse(TEXT("Originally absent inventory removed again"), FPaths::FileExists(Inventory));
		TestEqual(TEXT("Failed deletion retains source bytes"), Read(Source), FString(TEXT("original")));
	}
	return true;
}

#endif
