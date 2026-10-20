# 아머 칸 게이지 구현 명세

## 요구와 책임

float 현재/최대 아머를 100 단위 아이콘으로 표시한다. 마지막 부분 칸은 오른쪽을 단단하게 잘라 숨긴다. 게임플레이 아머 컴포넌트는 수정하지 않는다. C++은 MVVM 계산·기존 DynamicEntryBox의 개수·변경 이벤트를 제공하고 BP가 이미지 MID를 관리한다. 위젯 계층·크기·슬롯은 보존한다.

## 데이터 경로

기존 아머 상태 → UTerArmorInfoViewModel.SetArmorData → CurrentArmor/MaxArmor/Ratio/bDepleted 및 GaugeCellCount FieldNotify.
ArmorPerCell 기본 100, SetArmorPerCell으로 표시 단위만 변경한다. GetGaugeCellFillRatio(i) = clamp((CurrentArmor - i * ArmorPerCell) / ArmorPerCell, 0, 1). 범위를 벗어난 인덱스는 0이다. 부분 최대치는 마지막 칸의 부분 충전으로 표현한다.

런타임 검증 시 UI만 검사하지 말고 실제 보스 ArmorEntries.MaxArmor도 확인한다. L_HUDTest의 BP_BossCrunch에서 네 부위 MaxArmor=0 → VM CurrentArmor/MaxArmor=0 → GaugeCellCount=0 → 파괴 상태 Collapse를 직접 확인했다. UI에서 임의 기본 전투 수치를 주입하거나 0을 양수로 보정하지 않는다.

사용자 요청으로 feat/armor-system-change 원격 최신 0b3c8132와 develop 26569abb를 비교했다. Boss 폴더와 TargetInfo/Armor ViewModel의 커밋된 구현은 동일하다. BP_BossCrunch의 두 브랜치 LFS SHA256은 모두 4800ea7d5762b029fb06f5be9c90fd870fe68c87ba4d5d7091c5ee94ae9658ff이며 현재 파일 해시도 일치한다. 해당 브랜치에서 가져올 별도 아머 구조나 양수 최대치 데이터는 확인되지 않았다.

## 갱신/수명

- 칸 수 또는 기존 가로/세로 레이아웃 변경 때만 DynamicEntryBox 엔트리를 다시 연결한다. Entry Widget Class는 BP 설정을 따른다.
- CurrentArmor/ArmorPerCell 변경은 GaugeVisuals의 마지막 float와 비교해 바뀐 칸만 ApplyArmorGaugeCell BP 이벤트로 전달한다. 새로운 MID나 위젯을 매 Tick/피해마다 만들지 않는다.
- CurrentArmor 변경은 DisplayedArmor에서 새 목표까지 전체 게이지 수치를 보간한다. 재피격/회복은 현재 표시량에서 다시 시작한다. 각 칸 비율은 표시량에서 계산하므로 여러 칸 피해도 오른쪽에서 순서대로 사라진다. 초기 바인딩은 즉시 실제 수치를 표시한다. 가로/세로 전환 중에는 활성 보간을 유지한다.
- 보간 완료 시 GaugeTransitionElapsed=-1로 종료하고 Tick에서는 비교/setter를 반복하지 않는다. 변경된 칸만 BP에 전달한다. 월드 시간은 기존 HUD 시간 라이브러리를 따른다.
- Blueprint의 GetDynamicMaterial은 이미지에 부착된 MID를 재사용한다. 네이티브 게이지 경로는 UImage 브러시·색·MID 파라미터를 쓰지 않는다.
- 위젯 종료 시 기존 VM 구독과 칸 참조를 해제한다. 기존 Signal Loss와 월드 시간 정책은 유지한다.
- 현재 브랜치에서 이미 deprecated인 Shields 배열은 되살리지 않는다. 이번 변경으로 호출이 사라진 두 private 쉴드 생성 함수와 해당 배열 구독만 제거한다. 공개 BindShieldImage 등 기존 BP 호환 API는 유지한다.

## 머티리얼

아머 코너 라인 패딩은 UTerArmorInfoWidget.CornerLinePadding으로만 노출한다. 부모 HUD는 아머인 경우에만 별도 마커 View에 전달하고 일반 타겟에는 0을 전달한다. View는 실제 render bounds를 보존한 채 외부 코너용 bounds만 DPI로 환산해 확장/축소한다. 패딩에 MarkerExpansion을 곱해 비대칭 패딩도 원래 중앙에서 끝난다. 음수 여백으로 영역이 역전되면 코너만 건너뛰고 내부 점/배경은 기존 기준을 유지한다. 위젯 계층과 슬롯은 변경하지 않는다.
추가 CornerLineInsetRatio는 현재 ScreenBounds의 너비/높이를 기준으로 Min에는 더하고 Max에서는 뺀다. 픽셀 바깥 여백과 합산하며 DPI 환산을 다시 하지 않는다. 현재 렌더박스 자체가 축소되므로 비율 여백도 함께 축소된다. 타겟 HUD에는 0을 전달한다.

M_TileBlock의 원래 Opacity(텍스처 A)에 UV.x < saturate(FillRatio)의 0/1 결과를 곱한다. If의 equality threshold=0, 같은 값과 큰 값은 0, 작은 값은 1이다. 경계에 흐림이나 opacity 보간을 추가하지 않는다. 원래 RGB/BaseColor/Grid 연결은 변경하지 않는다.
Scripts/Editor/SetupArmorGaugeMaterial.py는 예상하는 원래 Opacity 입력을 검사하고 FillRatio가 있으면 중복 노드를 만들지 않는다.
후속 점검에서 현재 에셋에 FillRatio와 컷 노드가 없는 상태를 확인해 기존 색·격자 연결을 보존하며 다시 적용했다. MID에 없는 이름을 SetScalar로 기록해도 값 조회는 성공할 수 있으므로 테스트는 부모 머티리얼의 실제 파라미터 선언도 검사한다.

## 브랜치와 사용자 작업 보존

요청에 따라 feat/armor-system-change에서 develop으로 전환하고 origin/develop(26569abb)까지 fast-forward했다. 첫 갱신은 열린 에셋 교체 거부로 중단됐다. 작업 트리 전체 183개 경로를 Saved/ArmorGauge/BeforeDevelopUpdate/FullWorktree에 백업·해시 대조했다. 사용자 에셋 3개를 제외한 180개는 원격 갱신 내용과 일치함을 확인한 뒤 중단된 갱신만 복구하고 정상 fast-forward했다. 최초 사용자 위젯·머티리얼 편집은 보존했다. WBP_ArmorInfoWidget은 사용자 생성 에셋이며 이번 구현에서 새로 만들거나 레이아웃을 변경하지 않았다.
