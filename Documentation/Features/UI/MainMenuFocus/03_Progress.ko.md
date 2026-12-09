# 검증 진행도

- [x] develop/현재 소스 및 BP 속성 확인
- [x] MainMenu DesiredFocusWidget=StartButton
- [x] MenuRoot Visibility=Visible, 레이아웃 변경 없음
- [x] BP 컴파일 오류 0, template/generated root와 기본값 일치 확인
- [x] L_MainMenu PIE에서 메뉴 자체에 SetKeyboardFocus 요청 후
  메뉴 HasKeyboardFocus=false / 시작 버튼 HasKeyboardFocus=true 확인
- [x] 검사 후 PIE 종료, 수정 대상 BP만 저장

PIE 위젯의 캐시 geometry가 0으로 반환되어 좌표 기반 빈 화면 클릭은 신뢰할 수 있게 검증하지 못했다.
포커스 전달 호출과 BP 히트 테스트 설정은 확인했으며 실제 마우스 클릭 화면 검수는 별도다.
C++ 변경/빌드/에디터 재시작은 하지 않았다.

## 2026-11-18 현재 상태
기준: develop / 36ea4015bf61a184251668478a2fda10abf7b845. 2026-11-18 KST, 미커밋 변경 포함.
완료: UTerMainMenuWidget 활성화 시 시작 버튼 포커스, 메뉴 자체 포커스를 내부 버튼으로 전달. 이벤트에서만 수행하며 Tick/타이머/새 객체/로드 추가 없음.
미검증: C++ 빌드 및 PIE. 기존 문서의 과거 PIE 검증은 이번 C++ 변경의 실행 검증이 아니다.
다음: 빌드 후 메인 메뉴 첫 진입에서 클릭 없이 W/S 및 F/Enter 조작 확인.

## 보스 챌린지 버튼의 WBP 배치

기준 develop / 8ad8f587a · 2026-12-09 KST · 미커밋 변경 포함

WBP 버튼 배치, 슬롯 순서, 레이블 저장 및 WBP 컴파일 확인. C++ BindWidgetOptional과 클릭 연결을 반영했다. 새 네이티브 바이너리 빌드와 PIE는 미실행.
