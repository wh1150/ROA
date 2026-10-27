# 인벤토리 아이콘 색상·선택 해칭

2026-10-14

`/Game/Ter/UI/FrontEnd/Inventory/Materials/Icons`에 생성했다.

- M_Inventory_Icon: 공통 UI 머티리얼.
- MI_Inventory_Icon_SchoolGirl: 여성 전신 아이콘.
- MI_Inventory_Icon_SugetBot: 수게봇 아이콘.

위젯 Image의 Brush Image에 원본 텍스처 대신 해당 MI를 지정한다.
이번 작업에서는 WBP의 기존 Brush와 이벤트 그래프는 수정하지 않았다.

| 파라미터 | 기본값 | 동작 |
| --- | --- | --- |
| BaseColor | 흰색 | 기본 아이콘 색과 해칭 사이 색 |
| Selected | 0 | 0=해제, 1=선택 해칭 표시 |
| HatchColor | 노란 주황색 | 대각선 띠 색상 |
| HatchSpacingPixels | 64 | 해칭 한 주기 간격, 렌더링 픽셀 기준 |
| HatchFillRatio | 0.5 | 한 주기에서 해칭 색이 차지하는 비율 |
| HatchAngleDegrees | 35 | 띠 각도. 0은 수평, 양수는 오른쪽 위 방향 |
| IconTexture | 아이콘별 원본 | 투명 영역과 아이콘 모양의 알파 |

MI에서 Selected 왼쪽 체크는 파라미터 재정의 여부다. 효과를 켜려면 값도 1로 지정한다.
런타임 BP에서는 Image → Get Dynamic Material → Set Scalar Parameter Value를 사용한다.
Parameter Name은 Selected, Value는 선택됨일 때 1, 해제일 때 0이다.
리스트 Entry의 On Item Selection Changed에서 전달받은 bool을 1/0으로 바꿔 넘기면 된다.
BaseColor 변경은 같은 MID의 Set Vector Parameter Value로 처리한다.

머티리얼 인스턴스 미리보기에서 두 아이콘의 해칭을 확인했고, 기본 Selected=0으로 저장했다.
실제 리스트 선택 이벤트 연결과 PIE 검증은 수행하지 않았다.
