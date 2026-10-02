# Viewport HSV Value — AI 개발 공유

## 계약

플러그인 경로: `Plugins/ViewportValue`.
Editor 모듈 하나와 전역 픽셀 셰이더 하나로 구현한다. 별도 UObject·BP·에셋은 필요 없다.
프로젝트의 EngineAssociation은 5.8이며 이번 구현은 설치된 UE 5.8 API를 기준으로 한다.

## 개발 페이즈

| 페이즈 | 작업 | 완료 조건 |
|---|---|---|
| P0 | 입력 색·적용 대상·조작 계약 | 최종 표시 계열 RGB의 HSV V로 합의 |
| P1 | 렌더링 확장·V 셰이더 | 후처리 출력 RGB의 max를 회색으로 출력 |
| P2 | 단축키·콘솔·수명 관리 | 선택 뷰포트만 토글, 종료 시 등록 해제 |
| P3 | 빌드·셰이더·화면 검증 | 빌드 통과와 실제 화면 ON/OFF 검증을 구분 기록 |

## 실행 흐름

`PostConfigInit`에서 셰이더 경로를 매핑한다. SceneViewExtension은 첫 토글에서 생성한다.
LevelEditor 모듈이 준비되면 전역 액션 목록에 키 바인딩을 등록한다.
`ViewportValue.Toggle` 또는 Ctrl+Alt+V는 게임 스레드에서 TargetViewportClient를 변경한다.
뷰 확장 활성화 판단은 같은 게임 스레드에서 선택 편집 뷰포트 또는 GetPIEViewport의 클라이언트를
확인한다. Editor World와 PIE World를 지원하고 게임 실행 중에는 PIE 뷰포트를 우선 선택한다.
Slate 입력 전처리기에 이 기능의 명령 목록만 연결해 PIE 포커스에서도 단축키를 처리한다.
고해상도 캡처의 임시 뷰포트도 같은 클라이언트를 사용하므로 효과를 유지한다.
렌더 스레드 콜백은 UObject나 토글 상태를 읽지 않고 전달받은 렌더 입력만 사용한다.

Tonemap 콜백을 사용하되 FXAA/SMAA 모드에서는 해당 AA의 콜백을 사용한다.
SceneColor slice를 일반 2D 텍스처로 확보한 뒤 `max(R,max(G,B))`를 출력한다.
OverrideOutput이 있으면 반드시 존중하고, 없으면 별도 렌더 타깃을 만든다.
입력 알파를 유지하며 임의 감마 변환·노출·채도 조정을 추가하지 않는다.

## 3단계 표시 모드

`EViewportValueMode`는 Off → SceneOnly → SceneAndUI → Off 순환한다.
SceneOnly는 기존 뷰 확장을 사용한다. SceneAndUI는 PIE에서 뷰 확장을 끄고
SlateRenderer의 OnBackBufferReadyToPresent 콜백에서 장면·게임 UI 합성 결과를 변환한다.
편집 상태에서는 SceneAndUI도 기존 장면 확장을 사용한다.

OnPreTick에서 게임 SViewport가 포함된 SWindow와 창 내부 기준 픽셀 사각형을 계산한다.
좌표는 엔진 PixelStreaming의 창 기준 WidgetPath 방식을 사용해 DPI 배율을 반영한다.
게임 스레드는 잠금 아래 창 식별 주소·사각형만 게시하고 렌더 스레드는 복사본만 읽는다.
다른 창은 건너뛰며 대상 사각형을 실제 백버퍼 크기로 제한한다.
백버퍼를 별도 텍스처에 복사하고 게임 영역만 ELoad로 덮어써 툴바·Details를 보존한다.
최종 백버퍼 접근 상태는 Present로 복귀한다.
종료 시 Slate PreTick과 백버퍼 이벤트도 해제한다.
모드 변경, PIE 종료, 창 이동·크기 변경 시 대상 사각형을 갱신한다.

종료 시 모듈 이벤트·단축키·콘솔 등록을 해제한다. 렌더 명령 완료 후 확장을 해제한다.
글로벌 셰이더 모듈이므로 새 플러그인의 최초 로딩은 에디터 재시작으로 수행한다.

## 검증

1. TerGameEditor Development Win64 빌드.
2. 에디터 초기화 로그에서 셰이더 오류·ViewportValue 모듈 로딩 오류 확인.
3. Lit 뷰포트에서 키와 콘솔로 각각 ON/OFF 확인.
4. RGB 테스트 색의 max 결과, 다른 뷰포트 및 에디터 UI 미적용 확인.
5. TAA/TSR/FXAA/SMAA와 뷰포트 크기·Screen Percentage 변경 확인.
6. PIE HUD·메뉴의 원색 이미지로 SceneOnly/UI 포함/Off의 차이 확인.
7. 임베디드 PIE와 새 PIE 창에서 에디터 패널 색상 유지·DPI·창 크기 변경 확인.

헤더 선언·컴파일 통과는 픽셀 셰이더 실행이나 최종 영상 정확성을 증명하지 않는다.
