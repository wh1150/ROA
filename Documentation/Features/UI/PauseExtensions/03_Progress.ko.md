## 2026-11-15 01:17 KST · 메뉴 탭 상태 연출

기준 develop / 3af4e63d8 및 미커밋 변경. WBP_MenuTab 컴파일·저장, TerGameEditor 빌드 성공. PIE의 실제 옵션에서 비선택 배경·대괄호 투명도 0 및 흰 글자, 실제 버튼의 클릭 델리게이트로 탭과 제목 전환, 선택 배경의 파란색과 진한 파란 글자, 이전 탭 초기 상태 복귀를 확인했다. 실제 WBP Anim_Hover 정·역재생을 호출해 왼쪽 대괄호 -12→-0.39→0, 배경 알파 0→0.174→0.18 및 역재생 후 알파 0을 확인했다. 실제 마우스 포인터 입력 및 화면 외관은 미검증. 테스트 PIE 종료, 미저장 콘텐츠 없음. 기존 TerArmorGaugeTest의 C4457 경고 한 건이 있었다.

## 2026-11-15 00:55 KST · 옵션 첫 진입과 포커스 연출

기준 develop / 3af4e63d8 및 미커밋 변경. 완료: C++ 수정, 옵션 전용 머티리얼과 스타일 저장, 공용 행 3종과 실제 페이지 5개 컴파일 및 저장, TerGameEditor 빌드 성공. 최초 재현은 일시정지 메뉴에서 확인했으며 수정 후 메인 메뉴 PIE에서 첫 기본 행·화면 탭 6행·재진입 모두 RenderOpacity=1 확인. 키 포커스의 프레임 샘플에서 그리드 오프셋이 이동 후 0에 도달했고, 결정 입력으로 Selected/Invert=1 및 어두운 라벨, 탭 변경 시 선택 해제를 확인했다. 테스트 PIE는 종료했다.

호버와 물리 클릭의 화면 캡처 및 실제 점멸·글리터 외관 검사는 미실행이다. 테스트 환경의 Slate 프레임 간격 0.125초로 점멸의 모든 키를 관측하지 못했다. 빌드 로그에 기존 TerArmorGaugeTest의 C4457 경고 1건이 있었다. 이번 PIE 로그에서 옵션 머티리얼 컴파일 실패와 이전 월드 GC 오류는 관측되지 않았다.

## 2026-11-15 00:07 KST · 옵션 위젯 구조 분리

기준 develop / 3af4e63d8 및 미커밋 변경. 최종 TerGameEditor 빌드 성공. WBP 10개 추가, 기존 WBP_Options 갱신 및 저장. 옵션 23개를 슬라이더·선택형·체크박스 공용 행으로 이동했다. 에디터 컴파일 오류 0. 최종 빌드로 재시작한 뒤 저장된 WBP 11개가 BS_UP_TO_DATE이고 미저장 에셋이 없는 것을 확인했다.

PIE에서 메인 및 일시정지 메뉴 진입, 7개 탭 페이지와 제목, 실제 버튼 델리게이트, 조작설정 기기별 표시, 키 목록 14행, 슬라이더 표시값, 언어 팝업과 뒤로가기, 재진입을 확인했다. 메뉴에서 L_HUDTest로 맵 전환과 PIE 종료 후 이전 월드 GC 오류는 기록되지 않았다. 자동화 테스트 Ter.FrontEnd.AssetBindingsAndImmediateApply는 기존 시작맵 기대값(Matrix XI)과 실제 Ch1_P 불일치 1건으로 실패했으며, 그 외 옵션 단언 실패는 기록되지 않았다. 화면 전체 시각 비교 및 물리 패드 입력은 미검증이다.

## 2026-11-14 · 옵션 KeyHint 및 공통 탭

기준: develop / 3af4e63d8 + 사용자 이동/레이아웃 변경 및 미커밋 작업. 갱신: 2026-11-14 KST.

완료: Common/WBP_MenuTab 생성·저장, 옵션 7탭 교체와 Label 설정, 하단 KeyHint 3개 재배치/동작 직접 연결. 초기 빌드 성공 및 MenuTab/Options 재컴파일 오류0. 사용자 Common 확인창의 삭제된 Button 필수 바인딩을 추가로 확인하고 KeyHint 직접 클릭/포커스 경로로 수정했다.

완료: 최종 TerGameEditor 빌드 성공. 재시작 후 MenuTab/Options/ConfirmDialog 컴파일 오류0 및 저장. PIE 진입 차단 없음. 7개 내부 TabButton의 OnClicked를 호출해 예상 페이지와 한글 제목을 확인했다. ResetHint/ResetAllHint 클릭 경로가 모달을 열고 CancelHint로 닫힘을 확인했다. 취소 기본 포커스=true. BackHint로 옵션 닫기 및 시스템 메뉴에서 재진입=true. 재진입 후 7탭 바인딩 유지와 키 그림 Backspace/R/Enter/Esc 로드 확인. 실행 기록 Saved/Backups/PauseWidgets-20261114/verification.json. 자동 대화상자 닫기는 분류되지 않아 실행하지 않았고 이후 편집 연결 복구를 확인했다.

남은 한계: 물리 마우스/패드 입력 및 전체 시각 외관 미검증. capture_pie_window 출력이 UMG를 포함하지 않아 시각 검증 근거로 사용하지 않았다. 사용자 설정 초기화 확정은 실행하지 않았다. 기존 Ter.FrontEnd.AssetBindingsAndImmediateApply 1건 실패: 시작맵 기대값 Matrix XI vs 실제 Ch1_P(128행). 이 테스트의 메뉴 경로/탭 타입은 이동·교체에 맞춰 갱신했으나 무관한 시작맵 설정은 변경하지 않았다. 최종 미저장 패키지 없음, PIE 종료 후 에디터 유지.

# 진행도

- [x] 현재 코드·PC BP·Extension 데이터 확인.
- [x] 컨트롤러 LockOn/Pause 속성 및 락온 직접 생성 제거.
- [x] 요청 기반 Pause Extension 태그 및 UIManager 약한 참조 조회 구현.
- [x] C++ 빌드 성공(PauseExtension_Build.log, 47.82초).
- [x] Extension 데이터/PC BP 저장·컴파일 검증.
- [x] PIE 열기/닫기, 하위 메뉴 유지, 인벤토리 전환 검증.

PauseExtension_Migration.log: PAUSE_EXTENSION_MIGRATED. PC_Character/WBP_PauseMenu 컴파일 성공, 오류 0.
Commandlet 전체 종료코드 1은 기존 무관한 에셋 로드 오류이며, 지정한 저장·검증 작업은 성공했다.
Saved/TEST_PauseExtension.json: success=true, 12개 런타임 검사 통과.
MainExperience/HUDTestExperience 모두 DA_HUDTestExtensions 참조 확인. 종료 후 미저장 패키지 없음.
키 입력 자체를 자동 주입한 검증은 아니며 동일 TogglePauseMenu/ClosePauseMenu 및 버튼 핸들러 호출로 경로를 확인했다.
락온 Extension 에셋과 렌더링은 이번 변경에서 수정하지 않았으며 화면 외형 재검증은 하지 않았다.

## 공용 UI 뷰포트 배치

기준 develop / 479ccc1e6 · 2026-12-09 KST · 미커밋 변경 포함

싱글 로컬 플레이어 공용 UI의 뷰포트 배치를 소스에 반영했다. 엔진 API 및 변경 범위 diff 검사 완료. C++ 빌드, PIE, HUD 레이어 간 그리기 순서의 화면 검증은 미실행이다.
