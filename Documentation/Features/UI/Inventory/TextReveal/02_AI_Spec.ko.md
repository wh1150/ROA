# AI 상세 기획: 인벤토리 텍스트 복호화

목표: 기존 인벤토리 BP 레이아웃과 데이터 연결을 유지하며 제목/라벨/항목명/정보 헤더에 복호화 추가.
공통 계산은 TerUIEffectLibrary의 PrepareTextDecode / EvaluateTextDecode / 생성·완료 점멸을 재사용한다.
TerUITextRevealExtension은 UserWidgetExtension으로 텍스트별 재생 상태만 관리한다.
위젯 생성/부모 변경/SizeBox/ScaleBox 설정은 하지 않는다.

원문과 원래 RenderOpacity, 문자 경계/복원순서 캐시는 시작할 때만 수집한다.
ShuffleInterval마다 표시 문자열을 계산하고 바뀐 문자열만 SetText한다.
완료 전환 시 원문을 한 번 적용하고 완료 점멸까지 마치면 활성 배열에서 제거한다.
빈 배열은 Tick 요구를 해제한다. 다른 이유로 Host가 계속 Tick하더라도 즉시 반환한다.
약한 대상 참조와 Host 수명 안의 값 캐시를 사용하며 Destruct에서 원문/알파를 복원하고 비운다.
같은 대상 재시작 시 현재 문자열이 이전 출력이면 기존 원문, 외부가 변경했으면 새 원문을 사용한다.
메뉴이므로 기존 스캔 인포처럼 Slate 위젯 DeltaTime을 사용한다.

제목 대상 이름은 BP 설정이며 일회 재생 때만 조회한다. 전체 트리를 Tick에서 순회하지 않는다.
소켓 라벨은 Optional BindWidget(SocketLabel)이다. BP 데이터 설정 후 Open에서 재생한다.
장착/선택 헤더는 기존 ModuleNameText 바인딩/SocketName 호환 경로를 사용한다.
아이템 목록은 기존 OnListItemObjectSet -> 실제 이름 SetText 뒤 BP 공통 함수 호출을 추가한다.
ModuleScanInfo 자체 복호화는 기존 소유자가 유지하며 중복 제어하지 않는다.

BP authoring과 compile은 서로 다른 Python 호출로 분리한다.
ConfigureInventoryTextReveal.py는 BP 백업 후 연결하고, compile은 별도 호출한다.
