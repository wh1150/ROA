# 리베이스 후 UI IA/IMC 점검
기준 develop / 4763f7457f6861a9fcf23ff33f5ca86dc201dbbf. 2026-11-19 KST. 기존 스킬 UI 정리 미커밋 변경 유지. 이번 작업은 읽기 검토이며 구현/에셋 수정 없음.

## 확인된 현재 구조
TerInputConfig.UIMappings/UIInputActions, UI Navigate/Confirm/Back/Menu/Scroll/SkillLearn/OptionReset/InventoryModule 태그와 TerUIInput 조회 코드가 존재한다. DefaultGame.ini PlayerInputConfig는 DA_InputConfig_PlayerDefault를 가리킨다. UI키는 IA/IMC+사용자프로필을 조회해 Slate 메뉴 이벤트로 처리한다. UI IMC를 게임플레이 mapping stack에 올리고 Enhanced Input Trigger callback으로 모든 메뉴를 처리하는 구조는 아니다. SkillScreen/InventoryScreen 호출부도 공통 조회를 사용한다.

## 코드에서 확인한 불일치
1. 추가 보조 슬롯 리맵 판정: TerUIInput.cpp:42는 프로필 행 중 DefaultKey==IMC 기본키인 항목 하나만 읽는다. 옵션 CommitRebind(TerMainMenuWidget.cpp:1709)는 bCreateMatchingSlotIfNeeded=true로 새 슬롯을 만들 수 있다. IMC 원본 매핑에 없는 빈 보조 슬롯을 추가하면 DefaultKey가 원본키와 대응하지 않아 새 CurrentKey가 IsActionKey에서 누락될 수 있다. 기존 매핑 슬롯의 키 교체와 새 슬롯 추가는 구분해서 확인해야 한다.
2. 미할당 힌트: TerKeyHintWidget.cpp:470은 CurrentKey invalid일 때 DefaultKey로 되돌려 표시한다. 반면 TerUIInput.cpp는 그 invalid 값을 그대로 반환하여 실제 입력을 미할당 처리한다. 키 제거 시 안내만 기본키로 남을 수 있다.
3. 아이콘 설정 우회: TerKeyHintWidget.cpp:449가 하드코딩 경로를 먼저 return하여451의 KeyIconSettings 기반 FindKeyIcon 호출에 도달하지 않는다. 현재 같은 파일의 일반 Hint 경로는 설정 테이블을 사용하므로 액션기반/일반 힌트의 아이콘 설정 반영 경로가 다르다.
4. 비활성 UI IMC 힌트: TerKeyHintWidget.cpp:484의 InputAction 경로는 활성 stack QueryKeysMappedToAction만 읽고 TerInputConfig.UIMappings를 조회하지 않는다. UI IMC를 활성 stack에 추가하지 않는 현재 설계에서 InputAction만 지정된 힌트는 매핑을 못 찾을 수 있다. PlayerMappingName 경로와의 차이를 WBP 설정에서 확인해야 한다.

## 에셋 구성에 따라 확인이 필요한 경로
PlayerController BeginPlay(:102)와 Settings SyncKeyBindingRows(:754)의 사용자설정 등록은 DefaultMappings만 순회한다. UIMappings만 들어 있는 컨텍스트는 해당 두 경로로 등록되지 않는다. DefaultInput.ini는 InventoryNavigation만 별도 UserSettings 등록한다. IMC_UI가 UIMappings에만 있고 다른 등록도 없다면 옵션 목록/리맵에서 빠질 수 있다. 실제 DataAsset 배열과 mapping별 PlayerMappable 설정을 읽지 못했으므로 현재 에셋에서 재현된 문제로 단정하지 않는다.

## 범위와 검증 한계
Source/TerGame Player 입력, FrontEnd 입력/KeyHint/옵션/스킬 호출부, Plugins/TerUI 공통 입력 래퍼 및 프로젝트 Config를 읽었다. 모든 BP 그래프/전체 플러그인을 조사한 것은 아니다. 에디터 WebSocket 연결 거부로 현재 IA/IMC/DA 에셋과 활성 UserSettings를 직접 조회하지 못했다. 에디터 실행/빌드/PIE는 수행하지 않았다.
Narsha rust_indexer_cache는 IA_UI_Confirm Bool, F flow는 SkillLearn 등으로 보고했다. 인덱스 신선도와 현재 에셋 속성 대조가 안 되어 Confirm F가 유실되었다거나 IA의 mappable=false가 IMC 매핑에도 적용된다고 단정하지 않는다. 현재 IMC_UI 파일 SHA256은 D026A4791E2AC77BF5E755CD42DD7AF8EEB09088073416F84AE249CA5F2D6908이며 HEAD LFS oid와 일치한다(로컬 미저장/런타임 값은 별개).

## 다음 실제 확인
- DA의 UIInputActions 태그/IA 연결, UIMappings의 IMC_UI 및 InventoryNavigation 포함 여부.
- IMC_UI Confirm의 Enter/F/패드 키, Navigate WASD/방향키/패드, SkillLearn F와의 화면별 소비 우선순위.
- mapping별 PlayerMappable 이름/슬롯과 옵션 행 등록, 기존 키 변경/빈 보조 슬롯 추가/미할당 후 실제 입력과 KeyHint 표시 일치.
- 인벤 이전·다음 Q/E 및 L1/R1 매핑과 화면별 적용.


## 후속 수정 상태
2026-11-19 / develop 1affd3a2 기준 미커밋: 항목3 아이콘 설정 우회는 ResolveActionIcon 구형 선행return 제거로 해소했다. MakePath 프리로드 오류도 설정표 순회로 수정하고 누락2D아이콘을 등록했다. 수정 후 빌드/PIE 미실행. 그 외 입력/리맵 검토 항목은 별개다.
