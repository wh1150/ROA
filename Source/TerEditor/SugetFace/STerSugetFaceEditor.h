#pragma once

#include "CoreMinimal.h"

class SDockTab;
class FSpawnTabArgs;

// --- 얼굴 편집 전용 탭. 게임 모듈은 이 편집 UI에 의존하지 않는다.
TSharedRef<SDockTab> SpawnTerSugetFaceEditor(const FSpawnTabArgs& Args);

// --- 콘솔에서 두 얼굴 에셋을 지정해 기존 편집 탭에 불러올 수 있다.
void ConfigureTerSugetFaceEditor(const TSharedPtr<SDockTab>& Tab, const TArray<FString>& Paths);
