#include "NKMLocalizationSettings.h"

#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "NKMTextRef.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NKMLocalizationSettings)

bool UNKMLocalizationSettings::TryResolveOverride(const FName Alias, FName& OutTableId) const
{
	for (const FNKMStringTableAliasOverride& Override : TableAliasOverrides)
	{
		if (Override.Alias == Alias && Override.TableAsset.IsValid())
		{
			OutTableId = FName(*Override.TableAsset.ToString());
			return true;
		}
	}
	return false;
}

const FNKMTextBindingProfile* UNKMLocalizationSettings::FindTextBindingProfile(const FName ProfileName) const
{
	return TextBindingProfiles.FindByPredicate(
		[ProfileName](const FNKMTextBindingProfile& Profile)
		{
			return Profile.ProfileName == ProfileName;
		});
}

bool UNKMLocalizationSettings::TryMakeTextReference(
	const FName ProfileName,
	const FName RecordId,
	const FName FieldName,
	FNKMTextRef& OutReference) const
{
	const FNKMTextBindingProfile* Profile = FindTextBindingProfile(ProfileName);
	if (!Profile || Profile->TableId.IsNone() || RecordId.IsNone() || FieldName.IsNone())
	{
		return false;
	}
	if (!Profile->Fields.ContainsByPredicate(
		[FieldName](const FNKMTextBindingField& Field) { return Field.FieldName == FieldName; }))
	{
		return false;
	}

	FString Key;
	if (!TryMakeBindingKey(*Profile, RecordId, FieldName, Key)) { return false; }

	OutReference = FNKMTextRef(Profile->TableId, MoveTemp(Key));
	return true;
}

bool UNKMLocalizationSettings::TryMakeBindingKey(const FNKMTextBindingProfile& Profile,
	const FName RecordId, const FName FieldName, FString& OutKey)
{
	if (RecordId.IsNone() || FieldName.IsNone()) { return false; }
	FString Id = RecordId.ToString();
	if (Profile.bEncodeRecordIds)
	{
		bool bAscii = true;
		for (const TCHAR C : Id)
		{ bAscii &= (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_'; }
		if (bAscii) { Id = TEXT("R_") + Id; }
		else
		{
			FTCHARToUTF8 Bytes(*Id);
			Id = TEXT("H_");
			for (int32 I = 0; I < Bytes.Length(); ++I) { Id += FString::Printf(TEXT("%02X"), static_cast<uint8>(Bytes.Get()[I])); }
		}
	}
	OutKey = Profile.KeyPattern;
	OutKey.ReplaceInline(TEXT("{Id}"), *Id, ESearchCase::CaseSensitive);
	OutKey.ReplaceInline(TEXT("{Field}"), *FieldName.ToString(), ESearchCase::CaseSensitive);
	return !OutKey.IsEmpty() && !OutKey.Contains(TEXT("{")) && !OutKey.Contains(TEXT("}"));
}

FText UNKMLocalizationSettings::ResolveBoundText(
	const FName ProfileName,
	const FName RecordId,
	const FName FieldName) const
{
	FNKMTextRef Reference;
	return TryMakeTextReference(ProfileName, RecordId, FieldName, Reference)
		? Reference.Resolve()
		: FText::GetEmpty();
}

bool UNKMLocalizationSettings::IsAllowedTableId(const FString& TableId) const
{
	return TableIdPrefix.IsEmpty()
		|| TableId.Equals(TableIdPrefix, ESearchCase::CaseSensitive)
		|| TableId.StartsWith(TableIdPrefix + TEXT("."), ESearchCase::CaseSensitive);
}

FString UNKMLocalizationSettings::GetNormalizedStringTableAssetRoot() const
{
	FString Result = StringTableAssetRoot.Path.TrimStartAndEnd();
	while (Result.EndsWith(TEXT("/"))) Result.LeftChopInline(1);
	return Result;
}

TArray<FString> UNKMLocalizationSettings::GetGatherAssetRoots() const
{
	TArray<FString> Roots = {GetNormalizedStringTableAssetRoot()};
	for (const FNKMStringTableAliasOverride& Alias : TableAliasOverrides)
	{
		if (!Alias.TableAsset.IsNull()) { Roots.AddUnique(FPackageName::GetLongPackagePath(Alias.TableAsset.GetLongPackageName())); }
	}
	for (const FDirectoryPath& Directory : DataTableAssetRoots)
	{
		FString Root = Directory.Path.TrimStartAndEnd().Replace(TEXT("\\"), TEXT("/"));
		while (Root.EndsWith(TEXT("/"))) { Root.LeftChopInline(1); }
		if (!Root.IsEmpty()) { Roots.AddUnique(Root); }
	}
	Roots.Sort();
	return Roots;
}

FString UNKMLocalizationSettings::GetDefaultAuthoringSourceRoot()
{
	return TEXT("Content/Ter/Localization/Source");
}

bool UNKMLocalizationSettings::TryNormalizeProjectRelativeDirectory(const FString& InPath, FString& OutRelativePath)
{
	FString Path = InPath.TrimStartAndEnd().Replace(TEXT("\\"), TEXT("/"));
	if (Path.IsEmpty())
	{
		return false;
	}

	const FString ProjectDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	FString FullPath = FPaths::IsRelative(Path)
		? FPaths::ConvertRelativePathToFull(ProjectDir, Path)
		: FPaths::ConvertRelativePathToFull(Path);
	FPaths::NormalizeDirectoryName(FullPath);
	FPaths::CollapseRelativeDirectories(FullPath);

	FString ProjectRoot = ProjectDir;
	FPaths::NormalizeDirectoryName(ProjectRoot);
	ProjectRoot += TEXT("/");
	if (!FullPath.StartsWith(ProjectRoot, ESearchCase::IgnoreCase))
	{
		return false;
	}

	OutRelativePath = FullPath.RightChop(ProjectRoot.Len());
	while (OutRelativePath.EndsWith(TEXT("/"))) OutRelativePath.LeftChopInline(1);
	return !OutRelativePath.IsEmpty();
}

FString UNKMLocalizationSettings::GetNormalizedAuthoringSourceRoot() const
{
	FString Result;
	return TryNormalizeProjectRelativeDirectory(AuthoringSourceRoot.Path, Result)
		? Result
		: GetDefaultAuthoringSourceRoot();
}

FString UNKMLocalizationSettings::GetNormalizedLocalizationTargetRoot() const
{
	return TEXT("Content/Ter/Localization/Targets") / LocalizationTargetName;
}

FString UNKMLocalizationSettings::MakeConventionalTablePackagePath(const FName Alias) const
{
	FString AssetName = Alias.ToString().Replace(TEXT("."), TEXT("_"));
	AssetName = StringTableAssetPrefix + AssetName;
	return GetNormalizedStringTableAssetRoot() / AssetName;
}

FString UNKMLocalizationSettings::MakeConventionalTableObjectPath(const FName Alias) const
{
	const FString PackagePath = MakeConventionalTablePackagePath(Alias);
	return FString::Printf(TEXT("%s.%s"), *PackagePath, *FPaths::GetBaseFilename(PackagePath));
}
