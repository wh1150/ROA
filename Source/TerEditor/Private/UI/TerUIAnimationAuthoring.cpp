#include "UI/TerUIAnimationAuthoring.h"

#include "Animation/WidgetAnimation.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "MovieScene.h"
#include "Sections/MovieSceneFloatSection.h"
#include "Tracks/MovieSceneFloatTrack.h"
#include "WidgetBlueprint.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerUIAnimationAuthoring)

namespace
{
	UWidgetAnimation* FindAnimation(UWidgetBlueprint* Blueprint, const FName Name)
	{
		for (UWidgetAnimation* Animation : Blueprint->Animations)
		{
			if (Animation && Animation->GetFName() == Name) { return Animation; }
		}
		return nullptr;
	}

	UWidgetAnimation* FindOrAddAnimation(UWidgetBlueprint* Blueprint, const FName Name)
	{
		if (UWidgetAnimation* Existing = FindAnimation(Blueprint, Name)) { return Existing; }
		UWidgetAnimation* Animation = NewObject<UWidgetAnimation>(Blueprint, Name, RF_Transactional);
		Animation->SetDisplayLabel(Name.ToString());
		Animation->MovieScene = NewObject<UMovieScene>(Animation, Name, RF_Transactional);
		Animation->MovieScene->SetDisplayRate(FFrameRate(60, 1));
		Animation->MovieScene->SetPlaybackRange(TRange<FFrameNumber>(FFrameNumber(0), FFrameNumber(1)));
		Blueprint->Animations.Add(Animation);
		// Every widget and animation variable needs a GUID entry, as when added in the designer.
		Blueprint->OnVariableAdded(Name);
		return Animation;
	}

	FGuid FindOrAddBinding(UWidgetBlueprint* Blueprint, UWidgetAnimation* Animation, const FName WidgetName)
	{
		const bool bRoot = WidgetName.IsNone();
		for (const FWidgetAnimationBinding& Binding : Animation->AnimationBindings)
		{
			if (Binding.bIsRootWidget == bRoot && (bRoot || Binding.WidgetName == WidgetName)) { return Binding.AnimationGuid; }
		}
		UClass* BoundClass = nullptr;
		if (bRoot) { BoundClass = Blueprint->GeneratedClass ? Blueprint->GeneratedClass.Get() : Blueprint->ParentClass.Get(); }
		else if (UWidget* Widget = Blueprint->WidgetTree ? Blueprint->WidgetTree->FindWidget(WidgetName) : nullptr) { BoundClass = Widget->GetClass(); }
		if (!BoundClass) { return FGuid(); }

		const FString DisplayName = bRoot ? Blueprint->GetName() : WidgetName.ToString();
		const FGuid Guid = Animation->MovieScene->AddPossessable(DisplayName, BoundClass);
		FWidgetAnimationBinding Binding;
		Binding.AnimationGuid = Guid;
		Binding.WidgetName = bRoot ? Blueprint->GetFName() : WidgetName;
		Binding.bIsRootWidget = bRoot;
		Animation->AnimationBindings.Add(Binding);
		return Guid;
	}
}

bool UTerUIAnimationAuthoring::SetFloatTrack(UWidgetBlueprint* Blueprint, const FName AnimationName, const FName WidgetName,
	const FName PropertyName, const TArray<FTerUIAnimKey>& Keys)
{
	if (!Blueprint || AnimationName.IsNone() || PropertyName.IsNone() || Keys.IsEmpty()) { return false; }
	Blueprint->Modify();
	UWidgetAnimation* Animation = FindOrAddAnimation(Blueprint, AnimationName);
	UMovieScene* MovieScene = Animation->MovieScene;
	MovieScene->Modify();
	const FGuid Guid = FindOrAddBinding(Blueprint, Animation, WidgetName);
	if (!Guid.IsValid()) { return false; }

	UMovieSceneFloatTrack* Track = nullptr;
	for (UMovieSceneTrack* Existing : MovieScene->FindBinding(Guid)->GetTracks())
	{
		UMovieSceneFloatTrack* FloatTrack = Cast<UMovieSceneFloatTrack>(Existing);
		if (FloatTrack && FloatTrack->GetPropertyName() == PropertyName) { Track = FloatTrack; break; }
	}
	if (!Track)
	{
		Track = MovieScene->AddTrack<UMovieSceneFloatTrack>(Guid);
		Track->SetPropertyNameAndPath(PropertyName, PropertyName.ToString());
	}
	Track->Modify();
	Track->RemoveAllAnimationData();

	UMovieSceneFloatSection* Section = Cast<UMovieSceneFloatSection>(Track->CreateNewSection());
	Section->SetRange(TRange<FFrameNumber>::All());
	Track->AddSection(*Section);
	FMovieSceneFloatChannel* Channel = Section->GetChannelProxy().GetChannel<FMovieSceneFloatChannel>(0);
	if (!Channel) { return false; }

	const FFrameRate TickResolution = MovieScene->GetTickResolution();
	FFrameNumber LastFrame(0);
	for (const FTerUIAnimKey& Key : Keys)
	{
		const FFrameNumber Frame = (Key.Time * TickResolution).RoundToFrame();
		switch (Key.Interp)
		{
		case ETerUIAnimKeyInterp::Constant: Channel->AddConstantKey(Frame, Key.Value); break;
		case ETerUIAnimKeyInterp::Linear: Channel->AddLinearKey(Frame, Key.Value); break;
		default: Channel->AddCubicKey(Frame, Key.Value, RCTM_Auto); break;
		}
		LastFrame = FMath::Max(LastFrame, Frame);
	}
	// The section's default holds the first key before it starts.
	Channel->SetDefault(Keys[0].Value);

	const FFrameNumber End = FMath::Max(MovieScene->GetPlaybackRange().GetUpperBoundValue(), LastFrame + 1);
	MovieScene->SetPlaybackRange(TRange<FFrameNumber>(FFrameNumber(0), End));
	MovieScene->GetEditorData().WorkStart = 0.0;
	MovieScene->GetEditorData().WorkEnd = TickResolution.AsSeconds(End);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	return true;
}

bool UTerUIAnimationAuthoring::RemoveAnimation(UWidgetBlueprint* Blueprint, const FName AnimationName)
{
	UWidgetAnimation* Animation = Blueprint ? FindAnimation(Blueprint, AnimationName) : nullptr;
	if (!Animation) { return false; }
	Blueprint->Modify();
	Blueprint->Animations.Remove(Animation);
	Blueprint->OnVariableRemoved(AnimationName);
	Animation->Rename(*MakeUniqueObjectName(GetTransientPackage(), UWidgetAnimation::StaticClass(), AnimationName).ToString(), GetTransientPackage());
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	return true;
}

int32 UTerUIAnimationAuthoring::RemoveMissingWidgetBindings(UWidgetBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->WidgetTree) { return 0; }
	int32 Removed = 0;
	for (UWidgetAnimation* Animation : Blueprint->Animations)
	{
		if (!Animation || !Animation->MovieScene) { continue; }
		for (int32 Index = Animation->AnimationBindings.Num() - 1; Index >= 0; --Index)
		{
			const FWidgetAnimationBinding& Binding = Animation->AnimationBindings[Index];
			if (Binding.bIsRootWidget || Blueprint->WidgetTree->FindWidget(Binding.WidgetName)) { continue; }
			Blueprint->Modify();
			Animation->Modify();
			Animation->MovieScene->Modify();
			if (!Animation->MovieScene->RemovePossessable(Binding.AnimationGuid)) { Animation->MovieScene->RemoveSpawnable(Binding.AnimationGuid); }
			Animation->AnimationBindings.RemoveAt(Index);
			++Removed;
		}
	}
	if (Removed > 0) { FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint); }
	return Removed;
}

bool UTerUIAnimationAuthoring::SetRootWidget(UWidgetBlueprint* Blueprint, const TSubclassOf<UWidget> WidgetClass, const FName WidgetName)
{
	if (!Blueprint || !Blueprint->WidgetTree || !WidgetClass || Blueprint->WidgetTree->RootWidget) { return false; }
	Blueprint->Modify();
	Blueprint->WidgetTree->Modify();
	UWidget* Root = Blueprint->WidgetTree->ConstructWidget<UWidget>(WidgetClass, WidgetName);
	Root->SetFlags(RF_Transactional);
	Blueprint->WidgetTree->RootWidget = Root;
	Blueprint->OnVariableAdded(WidgetName);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	return true;
}

bool UTerUIAnimationAuthoring::SetNamedSlotContent(UUserWidget* Widget, const FName SlotName, UWidget* Content)
{
	if (!Widget || SlotName.IsNone()) { return false; }
	Widget->Modify();
	if (Content) { Content->Modify(); }
	Widget->SetContentForSlot(SlotName, Content);
	return true;
}
