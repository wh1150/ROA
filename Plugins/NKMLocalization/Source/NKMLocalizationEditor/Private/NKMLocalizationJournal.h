#pragma once

#include "HAL/PlatformFileManager.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Hash/Blake3.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace NKMLocalizationJournal
{
	inline FString ProjectRoot() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()); }
	inline bool IsManagedPath(const FString& Path)
	{
		FString Canonical = FPaths::ConvertRelativePathToFull(Path);
		FPaths::NormalizeFilename(Canonical);
		if (!FPaths::CollapseRelativeDirectories(Canonical) || !FPaths::IsSamePath(Path, Canonical)) { return false; }
		for (const TCHAR* Root : {TEXT("Content"), TEXT("Config"), TEXT("Saved"), TEXT("Plugins")})
		{ if (FPaths::IsUnderDirectory(Canonical, ProjectRoot() / Root)) { return true; } }
		return false;
	}
	inline FString Hash(const TArray<uint8>& Bytes) { return LexToString(FBlake3::HashBuffer(Bytes.GetData(), Bytes.Num())); }
	inline bool SaveBytes(const FString& Path, const TArray<uint8>& Bytes)
	{
		auto& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
		if (!PlatformFile.CreateDirectoryTree(*FPaths::GetPath(Path))) { return false; }
		TUniquePtr<IFileHandle> File(PlatformFile.OpenWrite(*Path));
		return File && (Bytes.IsEmpty() || File->Write(Bytes.GetData(), Bytes.Num())) && File->Flush(true);
	}
	inline bool SaveJson(const FString& Path, const TSharedRef<FJsonObject>& Root)
	{
		FString Json;
		if (!FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json))) { return false; }
		FTCHARToUTF8 Utf8(*Json);
		TArray<uint8> Bytes;
		Bytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		return SaveBytes(Path + TEXT(".tmp"), Bytes)
			&& IFileManager::Get().Move(*Path, *(Path + TEXT(".tmp")), true, true, false, true);
	}
	inline bool ReadJson(const FString& Path, TSharedPtr<FJsonObject>& Root)
	{
		FString Json;
		return FFileHelper::LoadFileToString(Json, *Path)
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) && Root.IsValid();
	}
}
