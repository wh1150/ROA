#pragma once

#include "CoreMinimal.h"

class SWidget;
class UTerSugetFaceLibrary;
class UMaterialInterface;
struct FTerSugetEyeSettings;

// --- Face Editor의 윤곽 캔버스. 편집 결과는 라이브러리에 반영하며 디스크 저장은 별도다.
TSharedRef<SWidget> CreateTerSugetContourCanvas(FSimpleDelegate OnEdited, bool bControls);

// --- 지정 포즈의 선택 눈을 복사하여 편집한다. 변경 결과는 같은 이름의 포즈에 반영한다.
void EditTerSugetContourPose(
    const TSharedPtr<SWidget>& Canvas, UTerSugetFaceLibrary* Library, FName Pose, bool bRight);
// --- 재생 중 눈 윤곽을 읽기 전용으로 표시한다. 라이브러리와 편집 중인 포즈는 변경하지 않는다.
void PreviewTerSugetContourEye(const TSharedPtr<SWidget>& Canvas, UMaterialInterface* Material,
    const FTerSugetEyeSettings& Eye);
// --- 선택 점의 핸들 연결 상태를 조회하거나 변경한다. 연결 시 반대 핸들을 대칭으로 맞춘다.
ECheckBoxState TerSugetContourSmoothState(const TSharedPtr<SWidget>& Canvas);
void SetTerSugetContourSmooth(const TSharedPtr<SWidget>& Canvas, ECheckBoxState State);

// --- 현재 편집 눈의 8점 윤곽을 중앙 기준 반사하여 반대 눈에 적용한다.
void MirrorTerSugetContourEye(const TSharedPtr<SWidget>& Canvas);
