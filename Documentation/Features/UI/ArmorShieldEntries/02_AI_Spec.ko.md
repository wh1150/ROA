# 구현 계약

사용자 최종 요청: ListView 대신 Dynamic Entry Box, 아이콘 생성·관리는 C++.
BP의 Designer 책임은 유지한다. 아머별 숫자 속성은 요청 취소되어 추가하지 않는다.

기존 데이터 흐름: BossArmorComponent → TargetInfoViewModel → ArmorInfoViewModel.Shields.
ArmorInfoWidget은 기존 FieldNotify 구독으로 목록과 아이콘 변경을 받는다.
RebuildShieldImages가 구독을 해제한 뒤 현재 목록의 종류별 BP 색상을 적용하고,
네이티브 RebuildShieldWidgets가 Entries.Reset/CreateEntry로 BP의 Entry Widget Class를 사용한다.
각 엔트리의 ShieldImage를 BindShieldImage에 연결하여 기존 머티리얼·디졸브 처리를 재사용한다.
잘못된 엔트리 클래스에 ShieldImage가 없으면 진단하고 해당 엔트리를 제거한다.

BP 이벤트 RebuildShieldWidgets는 제거하고 같은 이름의 비공개 C++ 함수로 옮긴다.
WBP_ArmorInfoLayout의 해당 이벤트·Reset·ForEach·CreateEntry·Cast·BindImage 노드만 제거한다.
InitializeArmorLayouts와 Ver/Hor 연결, 모든 위젯 트리·슬롯·크기·간격은 유지한다.
BP 원본 백업: Saved/Backups/ArmorShieldNativeEntries.

파괴 시에는 기존 아이콘 인스턴스를 유지하여 디졸브한다. 목록 증감 시에는 DynamicEntryBox 풀을
재사용하여 목록을 다시 연결한다. 레이아웃 전환 시 새 표시 대상에 목록을 재연결한다.
테스트는 기존 ArmorDocking에 실제 BP 아이콘의 종류·개수·파괴·복구·레이아웃 전환 검증을 추가한다.

## BP 브러시 보존 수정

실제 PIE에서 모델/아이콘 9개가 생성됐지만 IntactShieldImage/BrokenShieldImage/ShieldMaterial은
비어 있었다. 기존 RefreshShieldImage가 SetBrushFromTexture(nullptr)로 BP의 MI_TileBlock을
삭제하고 Hidden 처리한 것이 미표시 원인이었다. 텍스처 override가 있을 때만 브러시를 교체하고,
최종 브러시 ResourceObject 존재 여부로 표시를 판단한다. 커스텀 머티리얼 경로는 풀 재사용 시
남은 페이드 불투명도를 1로 초기화한다. BP 브러시 유지·Visible 검증을 기존 테스트에 추가한다.
