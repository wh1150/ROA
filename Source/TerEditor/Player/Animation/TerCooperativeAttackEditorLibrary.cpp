#include "TerCooperativeAttackEditorLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Channels/MovieSceneDoubleChannel.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Character/TerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "HAL/FileManager.h"
#include "LevelSequence.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "MovieScene.h"
#include "MovieSceneObjectBindingID.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackPattern.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackActor.h"
#include "Sections/MovieScene3DTransformSection.h"
#include "Sections/MovieSceneSpawnSection.h"
#include "Tracks/MovieScene3DTransformTrack.h"
#include "Tracks/MovieSceneSpawnTrack.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace TerCooperativeAttackEditor
{
	const FString Folder = TEXT("/Game/Ter/Player/Combat/CooperativeAttack");
	const TCHAR* PatternNames[] = {TEXT("CrossSlash"), TEXT("TripleThrust"), TEXT("DownwardStrike"), TEXT("SpiralSweep")};

	bool SaveAsset(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Package, Asset, *Filename, Args);
	}

	FVector GetAttackPosition(int32 PatternIndex, int32 BitIndex, int32 KeyIndex, const FVector& Preparation)
	{
		if (KeyIndex == 0)
		{
			return Preparation;
		}
		const double Side = BitIndex == 0 ? -1.0 : 1.0;
		switch (PatternIndex)
		{
		case 0:
			if (KeyIndex == 1) return FVector(-70.0, Side * 140.0, BitIndex == 2 ? 140.0 : 20.0);
			if (KeyIndex == 2) return FVector(20.0, -Side * 25.0, BitIndex == 2 ? 0.0 : 20.0);
			return FVector(110.0, -Side * 140.0, BitIndex == 2 ? -20.0 : 20.0);
		case 1:
			if (KeyIndex == 1) return FVector(-100.0, (BitIndex - 1) * 35.0, 20.0);
			if (KeyIndex == 2) return FVector(50.0, (BitIndex - 1) * 35.0, 20.0);
			return FVector(160.0, (BitIndex - 1) * 45.0, 20.0);
		case 2:
			if (KeyIndex == 1) return FVector(0.0, (BitIndex - 1) * 60.0, 200.0);
			if (KeyIndex == 2) return FVector(20.0, (BitIndex - 1) * 45.0, 0.0);
			return FVector(80.0, (BitIndex - 1) * 80.0, -35.0);
		default:
			const double Angle = BitIndex * 2.0 * PI / 3.0 + KeyIndex * PI * 0.75;
			return FVector(KeyIndex * 35.0, FMath::Cos(Angle) * 130.0, 50.0 + FMath::Sin(Angle) * 100.0);
		}
	}

	ULevelSequence* CreateSequence(int32 PatternIndex, UStaticMesh* Cube, const UTerCooperativeAttackPattern& Pattern)
	{
		const FString Name = FString(TEXT("LS_Coop_")) + PatternNames[PatternIndex];
		const FString PackageName = Folder + TEXT("/") + Name;
		if (FPackageName::DoesPackageExist(PackageName))
		{
			return LoadObject<ULevelSequence>(nullptr, *(PackageName + TEXT(".") + Name));
		}
		UPackage* Package = CreatePackage(*PackageName);
		ULevelSequence* Sequence = NewObject<ULevelSequence>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		Sequence->Initialize();
		UMovieScene* Scene = Sequence->GetMovieScene();
		Scene->SetTickResolutionDirectly(FFrameRate(24000, 1));
		Scene->SetDisplayRate(FFrameRate(60, 1));
		Scene->SetPlaybackRange(0, 24000);
		const TRange<FFrameNumber> Range(FFrameNumber(0), FFrameNumber(24000));
		for (int32 BitIndex = 0; BitIndex < TerCooperativeAttack::BitCount; ++BitIndex)
		{
			AStaticMeshActor* Template = NewObject<AStaticMeshActor>(Sequence, NAME_None, RF_Transactional);
			Template->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Template->GetStaticMeshComponent()->SetStaticMesh(Cube);
			Template->SetActorEnableCollision(false);
			const FGuid Binding = Scene->AddSpawnable(TerCooperativeAttack::BitBindingTags[BitIndex].ToString(), *Template);
			Scene->TagBinding(TerCooperativeAttack::BitBindingTags[BitIndex],
				UE::MovieScene::FFixedObjectBindingID(Binding, MovieSceneSequenceID::Root));
			UMovieSceneSpawnTrack* SpawnTrack = Scene->AddTrack<UMovieSceneSpawnTrack>(Binding);
			UMovieSceneSpawnSection* SpawnSection = CastChecked<UMovieSceneSpawnSection>(SpawnTrack->CreateNewSection());
			SpawnSection->SetRange(Range);
			SpawnSection->GetChannel().SetDefault(true);
			SpawnTrack->AddSection(*SpawnSection);
			UMovieScene3DTransformTrack* Track = Scene->AddTrack<UMovieScene3DTransformTrack>(Binding);
			UMovieScene3DTransformSection* Section = CastChecked<UMovieScene3DTransformSection>(Track->CreateNewSection());
			Section->SetRange(Range);
			Section->EvalOptions.CompletionMode = EMovieSceneCompletionMode::KeepState;
			Track->AddSection(*Section);
			TArrayView<FMovieSceneDoubleChannel*> Channels = Section->GetChannelProxy().GetChannels<FMovieSceneDoubleChannel>();
			Channels[6]->SetDefault(0.4);
			Channels[7]->SetDefault(0.12);
			Channels[8]->SetDefault(0.12);
			const FTransform& Preparation = Pattern.PreparationTransforms[BitIndex];
			const float Times[] = {0.0f, 0.18f, 0.35f, 0.8f};
			for (int32 KeyIndex = 0; KeyIndex < UE_ARRAY_COUNT(Times); ++KeyIndex)
			{
				const FVector Position = GetAttackPosition(PatternIndex, BitIndex, KeyIndex, Preparation.GetLocation());
				const FRotator Rotation = KeyIndex == 0 ? Preparation.Rotator()
					: FRotator(PatternIndex == 2 ? -90.0 : 0.0, PatternIndex == 0 ? (BitIndex == 0 ? 45.0 : -45.0) : 0.0, 0.0);
				const double Values[] = {Position.X, Position.Y, Position.Z, Rotation.Roll, Rotation.Pitch, Rotation.Yaw};
				for (int32 Channel = 0; Channel < UE_ARRAY_COUNT(Values); ++Channel)
				{
					Channels[Channel]->AddCubicKey(FFrameNumber(FMath::RoundToInt(Times[KeyIndex] * 24000.0f)), Values[Channel]);
				}
			}
			for (int32 Channel = 0; Channel < 6; ++Channel)
			{
				Channels[Channel]->AutoSetTangents();
			}
		}
		FAssetRegistryModule::AssetCreated(Sequence);
		return SaveAsset(Sequence) ? Sequence : nullptr;
	}
}

bool UTerCooperativeAttackEditorLibrary::CreateCooperativeAttackTestAssets(UBlueprint* PlayerBlueprint, FString& OutError)
{
	OutError.Reset();
	ATerCharacter* PlayerDefaults = PlayerBlueprint && PlayerBlueprint->GeneratedClass
		? Cast<ATerCharacter>(PlayerBlueprint->GeneratedClass->GetDefaultObject()) : nullptr;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!PlayerDefaults || !Cube)
	{
		OutError = TEXT("Select a TerCharacter Blueprint; the engine Cube mesh must be available.");
		return false;
	}
	TArray<TObjectPtr<UTerCooperativeAttackPattern>> Patterns;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TerCooperativeAttackEditor::PatternNames); ++Index)
	{
		const FString Name = FString(TEXT("DA_Coop_")) + TerCooperativeAttackEditor::PatternNames[Index];
		const FString PackageName = TerCooperativeAttackEditor::Folder + TEXT("/") + Name;
		UTerCooperativeAttackPattern* Pattern = nullptr;
		if (FPackageName::DoesPackageExist(PackageName))
		{
			Pattern = LoadObject<UTerCooperativeAttackPattern>(nullptr, *(PackageName + TEXT(".") + Name));
		}
		else
		{
			Pattern = NewObject<UTerCooperativeAttackPattern>(CreatePackage(*PackageName), *Name,
				RF_Public | RF_Standalone | RF_Transactional);
			Pattern->Sequence = TerCooperativeAttackEditor::CreateSequence(Index, Cube, *Pattern);
			if (Index == 1)
			{
				Pattern->Hits[0].Shape = ETerAttackAreaShape::Box;
				Pattern->Hits[0].BoxSize = FVector(260.0, 140.0, 140.0);
			}
			if (Index == 3)
			{
				Pattern->Hits[0].Radius = 160.0f;
			}
			FAssetRegistryModule::AssetCreated(Pattern);
			if (!Pattern->IsUsable() || !TerCooperativeAttackEditor::SaveAsset(Pattern))
			{
				OutError = TEXT("Could not create a valid test pattern: ") + PackageName;
				return false;
			}
		}
		if (!Pattern || !Pattern->IsUsable())
		{
			OutError = TEXT("An existing asset is not a usable cooperative attack pattern: ") + PackageName;
			return false;
		}
		Patterns.Add(Pattern);
	}
	const FString BlueprintName = TEXT("BP_CooperativeAttack");
	const FString BlueprintPackage = TerCooperativeAttackEditor::Folder + TEXT("/") + BlueprintName;
	UBlueprint* CooperativeBlueprint = nullptr;
	if (FPackageName::DoesPackageExist(BlueprintPackage))
	{
		CooperativeBlueprint = LoadObject<UBlueprint>(nullptr, *(BlueprintPackage + TEXT(".") + BlueprintName));
	}
	else
	{
		CooperativeBlueprint = FKismetEditorUtilities::CreateBlueprint(ATerCooperativeAttackActor::StaticClass(),
			CreatePackage(*BlueprintPackage), *BlueprintName, BPTYPE_Normal,
			UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		if (CooperativeBlueprint)
		{
			FAssetRegistryModule::AssetCreated(CooperativeBlueprint);
		}
	}
	ATerCooperativeAttackActor* CooperativeDefaults = CooperativeBlueprint && CooperativeBlueprint->GeneratedClass
		? Cast<ATerCooperativeAttackActor>(CooperativeBlueprint->GeneratedClass->GetDefaultObject()) : nullptr;
	if (!CooperativeDefaults)
	{
		OutError = TEXT("Could not create or load BP_CooperativeAttack with the cooperative attack parent class.");
		return false;
	}
	CooperativeBlueprint->Modify();
	CooperativeDefaults->Modify();
	CooperativeDefaults->TestPatterns = MoveTemp(Patterns);
	CooperativeDefaults->BitMesh = Cube;
	CooperativeDefaults->Cooldown = 1.0f;
	if (!TerCooperativeAttackEditor::SaveAsset(CooperativeBlueprint))
	{
		OutError = TEXT("Could not save BP_CooperativeAttack.");
		return false;
	}
	PlayerBlueprint->Modify();
	PlayerDefaults->Modify();
	PlayerDefaults->CooperativeAttackClass = CooperativeBlueprint->GeneratedClass;
	if (!TerCooperativeAttackEditor::SaveAsset(PlayerBlueprint))
	{
		OutError = TEXT("Could not save the player Blueprint.");
		return false;
	}
	return true;
}
