# Dialogue Presentation 사용법

`UTerDialogueRunner`는 흐름·Action·Sub-Dialogue와 Timed 대사의 시간을 관리합니다. `UTerDialoguePresentationController`는 표시 상태·타이핑·입력·선택지·선택적 음성을 관리합니다. 기존 Widget Blueprint는 자동 변경하지 않습니다.

## Blueprint 연결 순서

1. 같은 GameInstance/World 컨텍스트로 `Create Dialogue Runner`와 `Create Presentation Controller`를 호출하고 반환 객체를 변수에 보관합니다. Context/Provider도 기존 방식으로 준비합니다.
2. 컨트롤러의 `Bind Runner`에 Runner, Options를 전달합니다. 실패하면 Out Error를 표시합니다. `Graphemes Per Second`는 0이면 즉시 표시하고, 기본값은 초당 30글자입니다. `Play Voice`는 선택적 음성 재생입니다.
3. UI를 `TerDialoguePresentationWidget` 기반으로 만들고 `Set Presentation Controller`를 호출합니다. 기존 위젯은 명시적으로 부모를 변경하거나 `On Presentation Changed` 이벤트에 직접 바인딩해도 됩니다.
4. `Receive Presentation Changed`에서 Phase가 Line이면 `Visible Text`, Speaker ID, Emotion/Cue Tag를 표시합니다. Choices이면 `Choices.Choices`로 버튼을 만듭니다. None이면 이전 텍스트·선택지·넘김 버튼을 지웁니다. 루트 Presentation 태그와 노드 Presentation Data는 연출에 사용할 수 있습니다.
5. 현재 화면의 `Presentation ID`를 저장합니다. 넘김 버튼은 `Request Advance(ID)`, 선택지 버튼은 생성 당시 ID와 Choice ID로 `Choose Choice(ID, ChoiceId)`를 호출합니다. 클릭할 때 최신 ID를 다시 조회하면 오래된 버튼을 구분할 수 없으므로 그렇게 하지 않습니다.
6. Runner의 `Start Dialogue`를 호출합니다. 완료/실패는 Runner의 기존 이벤트를 처리합니다. 이미 실행 중인 Runner에 나중에 Bind해도 현재 대사/선택지가 표시됩니다.

UI 모양·CommonUI 입력 액션 등록·초점/선택지 내비게이션은 프로젝트의 Widget Blueprint에서 구성합니다. 컨트롤러는 새 입력 매핑이나 ASC를 만들지 않습니다. 버튼 중복 클릭을 막는 화면 정책은 UI에서 추가할 수 있습니다.

직접 `On Presentation Changed`에 바인딩하는 UI도 이벤트의 ID/Phase가 컨트롤러의 현재 표시와 일치하는지 확인하세요. 먼저 실행된 다른 리스너가 Stop/재시작하면 동일 브로드캐스트의 이전 표시 이벤트가 뒤늦게 전달될 수 있습니다. 기본 Presentation Widget은 이를 걸러냅니다.

## 진행 정책

- Manual/일반 텍스트: 첫 클릭은 남은 글자를 표시하고, 전체 표시 후 클릭은 다음 노드로 진행합니다. `bCanAdvance`는 전체 표시 후 true입니다.
- Timed: 전체 텍스트를 즉시 표시하고 클릭 진행을 거부합니다. Runner의 Minimum Display Seconds가 만료되면 진행합니다. 음성 로딩/길이가 이 시간을 변경하지 않습니다.
- `textFormat=RichText`: 마크업을 자르지 않도록 전체 표시합니다. UI는 해당 메타데이터에 따라 RichTextBlock을 선택할 수 있습니다.
- Unicode: 결합 문자와 emoji 조합 등 문자 경계 단위로 표시합니다. 전체 표시 시 원래의 지역화된 FText를 유지합니다.

Manual의 첫 클릭 펼치기를 제공하려면 입력 버튼을 타이핑 중에도 활성화해야 합니다. `bCanAdvance`만으로 버튼을 비활성화하지 말고 Line의 Advance Policy가 Manual인지 확인하세요. `bCanAdvance`는 실제 다음 노드 진행 가능 표시용입니다.

## 음성과 수명

Line의 Voice Asset이 SoundBase 계열이면 비동기 로드한 뒤 2D 음성으로 재생합니다. 이전 표시의 음성은 대사/선택지 전환, Action/로드 진입, Stop, Detach 시 취소·정지합니다. 늦은 로드 결과는 표시 ID와 컨트롤러 세대로 거부합니다. 로드 실패는 `On Voice Failed(ID, Error)`를 발생시키지만 Dialogue를 실패시키지 않습니다. 오디오 디바이스가 없는 실행 환경에서는 음성이 재생되지 않을 수 있습니다.

`Detach`는 표시만 정리하며 Runner를 중지하지 않습니다. 위젯의 Destruct는 해당 위젯의 이벤트 구독만 해제하며 공유 컨트롤러/Runner를 종료하지 않습니다. 화면을 완전히 종료하려면 게임 측에서 Runner.StopDialogue와 Controller.Detach를 명시적으로 호출합니다.

[Save/Load](DialogueRuntimeSaveLoad.md)로 복원하면 새 표시 ID가 발급되며 활성 스크립트의 Presentation 정보를 다시 전달합니다. 타이핑 진행량·음성 재생 위치는 저장되지 않아 복원 시 표시를 다시 시작합니다. 음성 소프트 참조 에셋의 실제 Cook 포함과 오디오 재생은 패키징/디바이스 테스트가 별도로 필요합니다.
