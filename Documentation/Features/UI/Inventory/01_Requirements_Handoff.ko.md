# 인벤토리 메뉴 연결 안내

작성: 2026-10-13

## 동작

- `IA_Inventory` 입력으로 인벤토리를 연다.
- 열린 메뉴에서는 같은 액션에 매핑된 키 또는 Esc로 닫는다.
- 메뉴를 열면 게임을 일시정지하고, 닫으면 메뉴가 걸었던 일시정지만 해제한다.
- 화면 디자인은 기존 `WBP_InventoryScreen`을 사용한다.

## 입력 액션 연결

1. `/Game/GASP/Input/IA_Inventory`를 연다. Value Type은 Boolean이다.
2. `/Game/Ter/Input/IMC/IMC_PlayerDefault`에서 해당 액션의 키를 지정한다. 현재는 I다.
3. `/Game/Ter/Input/DA_InputConfig_PlayerDefault`의 Native Input Actions에서
   Input Action을 `IA_Inventory`, Input Tag를 `Ter.Player.Input.Inventory`로 지정한다.
4. `PC_Character`의 Input Config가 위 데이터 에셋을 참조하는지 확인한다.

컨트롤러가 Started 이벤트를 이미 연결한다. BP에 I 키 이벤트나 별도의
`IA_Inventory → Toggle Inventory` 연결을 중복 추가하지 않는다.
`IMC_Sandbox`에도 사용자가 지정한 I 매핑이 있다. 다른 키로 변경할 때는 현재 캐릭터가
활성화하는 두 IMC의 매핑을 확인한다. 메뉴의 닫기 키는 활성 매핑에서 조회한다.

## 화면 연결과 디자인 변경

1. `WBP_InventoryScreen`의 부모 클래스는 `TerInventoryScreen`이다.
2. Class Defaults에서 Is Focusable과 Is Back Handler를 켜고 Input Config는 Menu로 둔다.
3. `PC_Character → Class Defaults → Ter / UI / Inventory → Inventory Widget Class`에
   `WBP_InventoryScreen`을 지정한다.
4. 레이아웃·이미지·버튼은 기존 WBP Designer에서 편집한다.
5. 닫기 버튼이 필요하면 버튼 OnClicked에서 `Deactivate Widget`을 호출한다.
   컨트롤러의 종료 구독이 일시정지를 해제한다.

인벤토리는 TerUI의 `Ter.UI.Layer.Menu` 스택에 표시된다. HUD 상시 주입 목록에
같은 인벤토리를 넣으면 닫아도 다른 복사본이 남는다. 따라서 `DA_HUDTestExtensions`에서는
인벤토리 항목만 제거하고 PlayerState/Charging 항목은 유지했다.

## HUDTest에서 확인하기

`L_HUDTest`를 열고 PIE를 실행한다. I로 열고, I 또는 Esc로 닫는다.
열린 동안 캐릭터와 게임 진행은 멈춰야 한다.

이 맵은 `BP_HUDTestGameMode`를 사용한다. `TerGameMode` 기반으로 Experience를 실행하며,
기존 `GM_Character_Test`의 캐릭터·컨트롤러·PlayerState·HUD 클래스 설정을 복사했다.
World Settings의 기존 `B_HUDTestExperience`가 TerUI Policy와 RootLayout을 만든다.
`WBP_TerUIHUDScreen`의 Input Config는 Game으로 지정해 메뉴 종료 후 게임 입력을 복원한다.

## 검증 범위

TerGameEditor C++ 빌드 성공. HUDTest PIE에서 실제 I 입력 열기, I 닫기, 재열기,
Esc 닫기 및 각 단계의 일시정지 상태를 확인했다. 화면의 세부 디자인과 인벤토리
아이템 데이터 연동은 이번 작업에 포함하지 않는다.
