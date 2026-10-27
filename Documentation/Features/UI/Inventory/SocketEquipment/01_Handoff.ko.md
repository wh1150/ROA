# 인벤토리 소켓 선택·정보·장착

1. 전신샷 링크 모듈 선택 → 소켓 목록 포커스.
2. 소켓 클릭/확정 → EquipedSocketInfo 표시, 인벤토리 포커스로 이동.
3. 인벤 항목 클릭/확정 → SelectedSocketInfo 표시 및 실제 장착 요청.
4. 장착 완료 메시지 → EquipmentViewModel → 장착 정보 갱신.
5. 첫 Back → 인벤 선택 정보 숨김, 소켓 포커스 복귀. 다음 Back → 전신샷.

두 정보 패널은 BP 기본 Hidden이다. 포커스 이동만으로 선택 정보창을 열지 않는다.
빈 소켓을 확정한 경우에도 Module NULL / No Infomations와 기존 등장 연출을 표시한다.
현재 실제 장착은 사용자 확인에 따라 엘리의 Head/Torso/Arm/Leg만 연결한다.
무기·스겟은 표시용 상태를 유지한다.

## BP 연결

WBP_InventoryPlayerWidget_Refac의 ModuleSocketList, CommonListView_88을 사용한다.
EquipedSocketInfo / SelectedSocketInfo는 TerInventorySocketWidget 파생 BP를 배치한다.
사용자가 말한 EquipedModuleInfo / SelectedModuleInfo에 해당하는 현재 Designer 위젯 이름이다.
내부 WBP_InventoryModuleScanInfoWidget과 WGA_Selected 애니메이션을 재사용한다.
SocketName 헤더, 모듈 이름·설명·성능 텍스트는 ItemEntryViewModel 데이터로 갱신한다.
Empty Module Name / Empty Module Description은 TerEquipmentViewModel의 Equipment > Presentation에서 수정한다.
위젯 트리·SizeBox·ScaleBox·위젯 애니메이션 키는 BP가 소유한다.

## 입력 포커스

전신샷 링크 내부 PhaseButton, 모듈소켓 목록, 인벤토리 목록만 포커스 대상으로 사용한다.
화면 루트·정보 위젯·하단 전환/좌우 버튼·추가 소켓 목록은 포커스를 받지 않는다.
Overlay/VerticalBox에는 포커스를 지정하지 않는다.
열림 시 실제 Slate 대상 준비까지 일회 재시도하고, 진입 연출 완료 시 CommonUI 포커스를 갱신한다.
성공 후에는 재시도를 중단하여 사용자의 탐색 포커스를 계속 빼앗지 않는다.

## 검증 자동화

BP 컴파일과 에디터 설정 변경을 같은 Python 호출에 섞지 않는다.
Scripts/Editor/CompileInventoryWidgets.py를 별도 호출하고 설정 변경은 다른 호출로 분리한다.
오염된 Undo 참조는 저장 후 에디터 재시작으로 정리한다. 런타임 GC/Undo 초기화 코드는 추가하지 않는다.

## View Bindings 이관

장착/선택 정보는 부모 C++에서 직접 전달하지 않는다.
WBP_InventoryPlayerWidget_Refac의 View Bindings에서
GetEquippedModulePresentation / GetSelectedModulePresentation을 각 정보 패널의
ApplyModulePresentation으로 연결한다. 목록도 ItemEntryViewModel 항목을 공급한다.
자세한 설정은 ../ViewBindings/01_Handoff.ko.md 참조.

## 선택 후 장착 입력

인벤 항목의 첫 클릭은 SelectedModuleInfo의 미리보기만 갱신한다.
같은 항목을 다시 클릭하면 장착을 요청한다. 다른 항목을 클릭하면 선택만 옮긴다.
초록 선택과 파랑 장착 상태는 분리되며 파랑은 실제 장착 데이터로만 갱신한다.
Back/소켓 변경 시 기존 선택 초기화 경로를 유지한다.
빈 설명 행은 스캔 인포 BP의 OnDescriptionPresenceChanged 이벤트에서 Collapsed 처리한다.
설명이 있는 다른 아이템은 다시 HitTestInvisible로 표시한다. 배경 가로줄은 텍스트 구분선이 아니므로 유지한다.
