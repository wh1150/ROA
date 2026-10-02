# Viewport HSV Value — 개발 진행 기록

## 2026-10-01

| 페이즈 | 상태 | 근거 |
|---|---|---|
| P0 | 완료 | 최종 화면 HSV V 시각화·키/콘솔 토글 합의 |
| P1 | 코드 작성 완료 | SceneViewExtension + RDG 픽셀 셰이더 |
| P2 | 코드 작성 완료 | Ctrl+Alt+V, ViewportValue.Toggle, 종료 시 등록 해제 |
| P3 | 기본 검증 완료 | UE 5.8 빌드·셰이더 컴파일·TempMap 콘솔 토글·캡처 확인 |

## 변경 파일

- `Plugins/ViewportValue/ViewportValue.uplugin`: Editor 모듈, PostConfigInit 로딩.
- `Source/ViewportValue/ViewportValue.Build.cs`: 에디터·렌더링 의존성.
- `Source/ViewportValue/Private/ViewportValueModule.cpp`: 확장·셰이더 등록·조작.
- `Shaders/Private/ViewportValue.usf`: RGB 최댓값을 회색으로 출력.

## 검증과 남은 작업

TerGameEditor Development Win64 전체 빌드와 최종 ViewportValue 모듈 빌드가 성공했다.
FViewportValuePS 전역 셰이더가 실제로 컴파일된 것을 초기화 로그에서 확인했다.
검증 중 발견한 GEngine 생성 전 뷰 확장 등록과 ScreenPassVS 입력 보간 규격 불일치를 수정했다.
최종 RenderOffscreen 실행에서 L_TempMap을 로드하고 콘솔 ON/OFF 및 고해상도 캡처를 확인했다.
하늘·바닥 장면이 V 회색으로 전환되고 OFF에서 컬러로 복원된다. 좌표축·그리드 오버레이는
후처리 이후에 그려지므로 일부 색이 유지된다. 최종 실행 로그에는 Error/Fatal이 없다.
검증 실행은 종료 코드 0으로 종료했으며 맵·에셋은 저장하지 않았다.

로컬 증거(빌드 산출물이므로 Git 관리 제외):
- `Saved/Logs/ViewportValueVerified.log`
- `Saved/Screenshots/WindowsEditor/HighresScreenshot00004.png`: V ON.
- `Saved/Screenshots/WindowsEditor/HighresScreenshot00005.png`: V OFF.

정확한 RGB 픽셀 수치 비교, 실제 단축키 입력, 멀티 뷰포트 및 AA 모드별 화면 검증은 남아 있다.
HDR은 미지원 범위다.

## PIE 지원 수정

에디터 전용을 편집 뷰포트 전용으로 잘못 제한했던 WorldType 검사를 수정했다.
PIE 게임 뷰포트를 우선 선택하고, 편집 중 활성화된 상태도 PIE에 적용한다.
게임 키보드 포커스에서는 LevelEditor 전역 액션으로 키가 전달되지 않을 수 있으므로
전용 Slate 입력 전처리기로 같은 설정 가능 단축키를 처리한다.
수정된 C++ 컴파일은 통과했다. 현재 열려 있는 에디터에서의 DLL 교체와 PIE 실행 검증은 대기 중이다.

## 2026-10-02 — 게임 UI 포함 3단계 모드

- Off / SceneOnly / SceneAndUI enum과 기존 키·콘솔의 순환 동작을 구현했다.
- UI 포함 모드는 Slate 합성 후 게임 뷰포트 영역에만 적용한다.
- 툴바·Details를 보존하기 위해 창 기준 게임 영역을 매 프레임 계산하고 외부 픽셀은 유지한다.
- 엔진 UE 5.8의 ISlateViewportProvider 백버퍼 API와 PixelStreaming의 영역 계산을 확인했다.
- SingleFile 단독 컴파일을 실행해 성공했다. 이 검증은 DLL 링크·로드 검증이 아니다.
- 실행 중인 에디터가 기존 DLL을 사용하므로 3단계 PIE HUD 결과는 아직 검증하지 않았다.
- 앞의 기본 장면 전환 캡처는 이전 모드의 증거이며 이번 UI 포함 구현의 증거로 간주하지 않는다.
기존 NarshaMCP 플러그인 의존성 경고는 발견했으나 이 기능 범위 밖이므로 수정하지 않았다.
