# 진행 상태

- 요구사항과 기존 Interaction 라우터·UI Extension·키 힌트 경로 확인 완료.
- 라우터의 주변 대상 및 SourcePawn·스냅샷 요청 구현.
- 대상별 ViewModel과 코너/선 생성·종료 상태 구현.
- 입력 액션 기반 키 힌트와 재매핑·장치 변경 연동 구현.
- BP 3개 생성·컴파일·저장 및 실제 MVVM Prompt→SetLabel 바인딩 완료.
- DA_HUDTestExtensions의 HUD.Full 연결 완료. 실제 IA_Interact 매핑 F / Gamepad_RightTrigger 확인.
- BP 축소 커브·기간·시작 배율 및 최종 BoxScale(0.8) 노출 완료.
- 화면 중앙의 실행 가능 대상 선택, 선택 대상만 선·문구 표시, 같은 대상 복수 옵션 휠 순환 구현.
- TerGameEditor Development 빌드 성공.
- 자동 테스트 Ter.UI.Interaction.RouterAndViewModel, Ter.Interaction.SortCache 성공.
- PIE에서 주변 Actor 2개→대상 VM 2개·엔트리 2개 생성과 CanExecute 변경→MVVM 문구 갱신 확인.
- 검증용 TEST 액터 제거. 테스트 맵은 저장하지 않았다.
- 남은 검증: 최종 중앙 선택 전환과 리드라인의 실제 표시·애니메이션은 사용자 화면에서 확인 필요.
- 성능 확인: 기존 탐색 쿼리 재사용, 메시지 중복 억제, 대상 VM/엔트리 재사용, 문구 위치/알파 변경 시만 BP 호출.
  매 프레임은 움직이는 대상 bounds 투영과 연출 진행만 수행한다. CPU/GPU 시간 개선은 측정하지 않았다.

## HUDTest 상시 테스트 배치

- 사용자 요청으로 L_HUDTest에 TEST 실행 가능 대상 2개·꺾쇠 전용 대상 1개와 큐브를 배치·저장했다.
- TEST 액션은 BP로 작성했으며 실제 Interaction Component→라우터→MVVM 경로를 사용한다.
- PIE에서 실행 가능/선택 상태, 선택 힌트 알파 1·나머지 0, 문구 바인딩과 F 실행 로그를 확인했다.
- 엔트리 내부 InteractionHint 인스턴스의 InputAction 누락도 IA_Interact로 연결하고 저장했다.
- Ch1 휴식 대상의 GUID 0으로 인한 실행 불가 원인은 확인만 했으며 사용자의 요청대로 맵은 유지했다.

## 락온·인벤토리 표시 제한

- 기존 후보 갱신에서 두 상태의 OR 결과를 Prompt 메시지→ViewModel→HUD에 전달한다.
- 전체 상호작용 안내를 Collapsed로 숨기며 상태 해제 시 기존 대상 엔트리를 복원한다.
- Development 에디터 빌드 성공. RouterAndViewModel·SortCache 자동 테스트 성공.
- 메시지 숨김·복원, 목록 유지·재생성 방지 회귀 확인. 실제 락온/인벤토리 화면 전환은 추가 수동 확인 대상.

## 사용자 두 줄 레이아웃 연결

- KeyLabel/KeyText 제거와 새 InteractionHint/InteractionInfo 계층을 유지했다.
- ActionText(행동명)·Description(기존 대상 설명)을 라우터와 ViewModel에 추가했다.
- 실제 MVVM 바인딩 2개를 키 힌트 BP에 연결하고 부모의 옛 SetLabel 바인딩·미사용 VM 컨텍스트를 제거했다.
- C++ 빌드·RouterAndViewModel·SortCache 테스트 및 두 BP 컴파일/저장 성공.
- PIE에서 행동명과 설명 문자열, 사용자 폰트 크기 18/9 유지, KeyLabel/KeyText 미생성을 확인했다.
- TEST A/B에 설명 문구를 넣어 HUDTest에서 두 줄 바인딩을 확인할 수 있도록 저장했다.
