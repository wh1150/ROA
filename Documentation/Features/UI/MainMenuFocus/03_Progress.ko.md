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
