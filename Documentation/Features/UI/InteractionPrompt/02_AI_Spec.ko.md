# 요구사항과 구조

- 주변 모든 대상: ㄱ자 코너 동시 점멸 → 축소. 중앙의 실행 가능 대상 하나: 선 생성 → 키·문구 표시.
- 거리 이탈: 공통 GetToggleBlink로 표시된 상태를 점멸한 뒤 제거한다.
- 축소 시작 배율·기간·커브, 생성/소멸 점멸 시간·횟수, 코너·선 두께와 길이·색상은 BP 설정.
- 메시지 라우터 → ViewModel → BP MVVM 표시. 입력 재지정 및 게임패드 장치 전환 지원.
- C++은 알고리즘 그리기·데이터와 상태를 담당한다. 레이아웃 컨테이너는 BP에서만 만든다.

## 데이터

Interaction Component가 기존 탐색 쿼리에서 확인한 NearbyTargets를 PromptChanged에 함께 발행한다.
실행 가능 여부는 기존 GetInteractionOptions/CanExecute 결과를 따른다. UI는 판정을 재구현하지 않는다.
SourcePawn으로 로컬 소유자를 구분하고, 새 HUD의 스냅샷은 PromptRequest 라우터 메시지로 요청한다.
기존 Entries의 선택 창 및 SelectedIndex/WindowOffset은 보존한다.
선택 대상은 기존 0.1초 갱신에서 유효 옵션이 있는 주변 Actor를 화면에 투영하여 중앙 거리로 결정한다.
같은 Actor는 한 번 투영하고, 그 Actor의 기존 옵션 선택은 보존한다. 휠은 해당 Actor의 옵션만 순환한다.

Interaction ViewModel은 대상별 ViewModel을 재사용하며 목록 변경과 데이터 변경을 구분한다.
제거된 대상은 bNearby=false로 전환하며 위젯은 종료 점멸 완료까지 ViewModel을 보유한다.
같은 목록의 반복 발행으로 생성 연출을 재시작하지 않는다. Pawn 교체 때 이전 목록을 종료한다.

## 표시

HUD 위젯 BP의 Overlay DynamicEntryBox가 엔트리를 소유한다. 엔트리 BP의 PromptPanel은
키 힌트와 텍스트를 구성한다. 계산한 위치·알파는 BP 이벤트가 Render Transform/Opacity에 적용한다.
사용자 변경 레이아웃은 KeyIcon + 세로 2줄(InteractionHint/InteractionInfo)이다. 키 힌트 BP에
Manual InteractionTargetViewModel과 두 Text 프로퍼티의 OneWay 바인딩을 두고, 대상 엔트리는
BindWidget InteractionHint에 이 ViewModel을 주입한다. 부모 BP의 이전 Prompt→SetLabel 바인딩은 제거했다.
데이터는 Action.GetVerb / ScannableInfo.Description을 기존 PromptChanged에 포함한다.
Full은 입력 포커스·게임 입력 모드를 변경하지 않는다. 시간은 HUD 공통 월드 DeltaSeconds다.
bounds는 현재 보이는 메시에서 매 프레임 계산하며 뒤쪽·투영 불가 대상은 평소 숨긴다.
최종 외곽은 현재 bounds × BoxScale + BoxPadding이다. 등장 배율은 그 결과에 StartScale→1을 적용한다.
선택 변경은 리드라인만 재생하며 코너의 등장 시간을 초기화하지 않는다.

표시 제한은 Interaction Component의 기존 갱신에서 LockOnComponent.IsLockedOn과
PlayerController.IsInventoryOpen을 읽어 PromptMessage.bPresentationSuppressed로 발행한다.
ViewModel의 FieldNotify를 받은 HUD가 Collapsed로 전환한다. 숨김 중 자식 투영·그리기를 중단하며
상태 해제 시 기존 엔트리를 재사용한다. 별도 월드 탐색·Tick·타이머는 추가하지 않는다.

## 입력과 로딩

키 힌트에 InputAction이 지정된 경우 현재 장치에 맞는 실제 매핑을 조회한다.
ControlMappingsRebuilt 및 입력 장치 변경 때 갱신한다. 기본 문자/숫자 아이콘은 기존 UI Client 번들에
포함하고, 그 외 지원 아이콘은 비동기 로딩한다. 프레임마다 매핑 조회나 동기 로딩을 하지 않는다.
텍스처를 제공하지 않는 키도 실제 Key DisplayName으로 표시한다.
