## 2026-11-14 23:19 KST · MarkerNameText_4 오류 해결

기준 develop / 3af4e63d8 및 미커밋 변경. 완료: WBP_ModuleInfo의 이전 Construct 색상 경로와 getter 5개 제거, WBP 컴파일 BS_UP_TO_DATE 및 저장. 확인: L_HUDTest 실제 PIE에서 인벤토리·엘리 진입, 두 정보 카드 생성과 MVVM View 존재, 닫기·재진입 후 카드 2개 존재, 해당 MarkerNameText 런타임 오류 0건. PIE 종료. C++ 변경 및 재빌드는 이번 범위에 없음. 독립적인 Crunch_AnimBlueprint의 Divide by zero 경고는 관측했으나 이번 범위에서 수정하지 않음. 현재 이 오류의 미완료 항목은 없음.

## 2026-11-14 · 관련 코드 정리 완료

기준 develop / 3af4e63d8 및 미커밋 변경. 효과 행의 문구색/아이콘색/표시 상태 갱신을 UpdateAppearance로 통합하고, 기존 카드 경로의 불필요한 분기와 현재 동적 카드에서 수행하던 이전 위젯 이름 조회를 정리했다. 소켓 종료 시 예약 연출 취소와 슬롯 FieldNotify 해제를 보강했다. PIE 종료 로그에서 Undo가 런타임 소켓 데이터로 이전 GameInstance를 유지하는 경로를 확인하여 관련 런타임 참조를 NonTransactional로 지정했다.

검증 완료. TerGameEditor 빌드 성공, 관련 WBP 6개 컴파일 성공, diff 공백 검사 통과. 최신 PIE의 실제 4개 소켓에서 선택·장착·빈 소켓 배경이 사용자가 편집한 BP 설정값과 일치하고 아이콘이 흰색인 것을 확인했다. 실제 세트 정보에서 활성 파랑, 미충족 단계 초록, 비활성 효과의 초록 아이콘/회색 텍스트, 단계 아이콘 숨김을 확인했다. 정리 후 PIE 종료·재실행 로그에 앞선 종료 오류가 재현되지 않았다. 기록은 Saved/InventorySocketCleanupVerification.json이다. 주황 특수효과가 있는 실제 아이템 조합은 미검증이며, 현재 사용자가 편집 중인 WBP_ModuleSocketEntry 색상은 에디터에서 미저장 상태다.

## 2026-11-14 · 새 레이아웃 연결 및 효과 스타일

기준 develop / 3af4e63d8 및 미커밋 변경. 새 소켓 이름 연결과 효과 행 재사용, ModuleInfoData/EffectLine View Binding 구성 완료. 앞선 PIE에서 35W가 WattInfo에 나타나고 이름에서 전력이 제거되며 효과 행 데이터가 양쪽 카드에 표시됨을 확인했다. 후속 요청의 일반/세트/특수 분류와 텍스트·아이콘 독립 색상, 특수효과명 UI 속성을 구현했다. 최신 검증 상태는 문서 최상단을 따른다. 과거 섹션은 작업 이력이다.

## 2026-11-14 · 분리 전력 위젯 연결

기준: develop / a15a9fbf3 + 미커밋 변경.

확인: 자식 전력 WBP에 복사 원본 TerItemEntryViewModel/아이템 스타일 이벤트가 남아 있고, 부모에 제거된 Power 텍스트 바인딩 5개가 남아 있었다. C++ 전용 위젯과 중첩 참조/동일 장비 VM 전달을 구현했고 TerGameEditor 빌드 성공. WBP 재부모화·노드·바인딩 반영과 PIE 검증 진행 중.

## 2026-11-13 · KeyHint 설명 문구 숨김 수정

기준: develop / d1ec829fa + 미커밋 변경.

사용자가 수정한 InventoryModuleLeft/Right의 Label 이전/다음을 보존한다. UTerKeyHintWidget::ApplyIcon에서 KeyText가 없는 경우 KeyLabel을 키 이름 폴백으로 사용하면서 텍스처 로드 시 Collapsed로 숨기던 원인을 수정했다. Label이 있으면 KeyLabel은 설명 표시를 유지하고, Label이 비어 있을 때만 기존 폴백을 사용한다. WBP 레이아웃/문구/매핑은 변경하지 않는다. 새 로딩·Tick·객체 생성은 없다. 빌드 및 PIE 확인 진행 중.

## 2026-11-13 · 새 이전/다음 부위 KeyHint 연결

기준: develop / d1ec829fa + 미커밋 변경.

InventoryModuleLeft/Right를 BindWidgetOptional로 연결했다. 기존 InventoryPreviousModule/InventoryNextModule 사용자 키 매핑을 공유하여 기본 Q/E, 패드 L1/R1 및 사용자 재매핑을 표시한다. OnClicked는 기존 SelectPreviousModules/SelectNextModules에 연결하며 생성 시 중복 등록 방지, 종료 시 해제를 수행한다. 기존 ModuleTabRow의 버튼도 유지한다. WBP_InventoryWidget의 두 새 KeyHint에 이전 부위/다음 부위 문구와 TabPrevious/TabNext 유형을 도구로 저장했다. 공용 WBP_KeyHint 구조와 MVVM은 변경하지 않았다. 필수 수동 에디터 작업은 없다. WBP 컴파일 오류0 및 저장, TerGameEditor 빌드 성공. PIE에서 새 위젯의 이전 부위/다음 부위 문구, keyboard_q/keyboard_e 텍스처와 버튼 클릭 경로를 확인했다. 오른쪽 클릭으로 None→Character, 왼쪽 클릭으로 Character→Suget, 오른쪽으로 Suget→Character 전환을 확인했다. 실제 패드 입력 및 옵션 재매핑 조작은 이번에 실행하지 않았으며 기존 연결을 공유한다.

## 2026-11-13 · 동일 전력 복귀 프리뷰 수정

기준: develop / c35e48fa9 + 미커밋 변경.

실제 사용량과 목표 예상량이 같아져도 표시 예상량의 보간이 끝날 때까지 프리뷰를 유지한다. 실제 바는 UsedPower에 고정하고, PowerPreviewColor는 전력 차이가 0인 재목표에서 갱신하지 않아 기존 회색/초록색을 유지한다. 이동 종료 시 PreviewPercent=-1로 복귀한다. 기존 인벤토리 레이아웃과 MVVM 연결은 유지하며 새 Tick/로딩은 없다. 이전 렌더링 문제는 전용 머티리얼의 Size/Gap/Preview/DeltaColor 입력 누락을 확인하여 복구하고 저장했다. 이전 파라미터 수치 검증은 화면 렌더링 검증과 다르다. 빌드 성공. PIE 재현 프레임 기록(Saved/PowerPreviewReturnVerification.json)에서 실제 fill0.35 고정, preview0.7→0.35 중간값·단조감소·회색유지·종료시 비활성 5항목 통과했다. 화면 캡처 도구가 UMG를 포함하지 않아 렌더링 화면 확인은 미완료다. 카메라 연결 요청으로 작업을 전환했다.

## 2026-11-13 · 교체 예상 전력과 상태 색상

기준: develop / c35e48fa9 + 미커밋 변경.

검증(2026-11-13): TerGameEditor 최종 빌드 성공, WBP_InventoryWidget 컴파일 오류 0 및 저장. PIE에서 증가 0→35 회색, 이동 예상 70→35 초록색, 105/100 초과 전체 빨강 및 실제 장착 거부, 선택 해제 70 복귀, 79/80/100/101 경계 색상을 확인했다. 일시적으로 VM 사용량을 변경한 경계 테스트와 실제 장착/이동 테스트를 구분한다. 프레임 기록은 70→79→99→105 및 복귀 105→96→76→70으로 증가/감소 중간값과 단조 보간을 확인했다(Saved/PowerPreviewVerification.json). 테스트 PIE는 종료했다. 최종 빌드 후 후속 PIE에서 동일 아이템/동일 전력의 PreviewPercent=-1(프리뷰 비활성)을 확인했다. VM 최대치를 임시로 1000으로 설정하여 100칸·갭0을 확인하고 실제 최대치100으로 복구했다. View Binding: VM GetDisplayedPowerText→UsedPowerText.Text, GetPowerTextColor→UsedPowerText.ColorAndOpacity, GetPowerBudgetColor→MaxPowerText/PowerSeparatorText.ColorAndOpacity 모두 단방향이다. 기존 VM 생성/할당과 MaxPower 숫자 바인딩은 유지한다. 관련 에디터 설정은 도구로 반영했으므로 필수 수동 작업은 없다.

전력 프리뷰 VM/보간/색상 C++ 및 WBP·전용 머티리얼 연결 완료. 이전 칸 수 변경은 600전력/60칸과 폭360에서 갭2.0339를 PIE 확인했다. 후속 PIE에서 최대치1000/100칸/갭0 실측을 완료했다.

## 2026-11-13 · 전력 게이지 칸 수와 자동 갭

기준: develop / c35e48fa9 + 미커밋 변경.

10전력당 한 칸, 최대 100칸, 설정 갭과 최소 칸 너비에 따른 자동 갭 축소를 구현했다. 빌드 및 에디터 검증 결과는 아래 후속 기록을 참고한다.

# 진행도

## 2026-11-13 · 전력 게이지 채움 보간

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. 전력 표시 비율 보간과 시간·커브 설정을 구현했고 TerGameEditor 빌드 및 WBP 컴파일에 성공했다. 실제 PIE 인벤토리의 MID Percent가 35/600인 0.0583333임을 확인했다. 보간 중간 프레임 및 재목표 샘플링은 PIE가 종료되어 완료하지 못했다.

## 2026-11-13 · 일렉트로닉 게이지 교체

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다. C++ 빌드 성공, WBP 컴파일 오류 0 및 저장 확인. 기존 바인딩 다섯 개와 StepSlider 칸수 0·5·10·20을 확인했다. PIE는 미실행이다. 원본 WBP 백업은 `Saved/Backups/InventoryElectronic-20261113`에 있다.

## 2026-11-13 · 공용 KeyHint 방향 유형

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다.

- 완료. 공용 `WBP_KeyHint`의 한 버튼 구조에 방향 7종과 방향 클릭 이벤트를 추가했다.
- 완료. 인벤토리 푸터에 KeyHint를 직접 배치하고 이전 래퍼를 백업으로 이동했다. 새 Tick 및 동기 로딩은 추가하지 않았다.
- 확인. 기존 KeyHint 계층, 인벤토리 푸터 구성, 28개 텍스처 경로, 인벤토리 BP 컴파일 오류 0과 저장, Asset Registry의 이전 래퍼 참조 0.
- 사용자 빌드에서 C4458 발생. 지역 변수 이름 충돌을 수정했다. 수정 후 빌드와 PIE는 미실행이다. 빌드 후 방향 선택 드롭다운, 방향별 클릭 및 입력 장치 전환을 확인한다.

## 2026-11-13 · 인벤토리 레이아웃 변수 매핑

기준은 `develop` / `c35e48fa9`와 미커밋 변경이다.

- 완료. 변경된 WBP 위젯과 C++ 바인딩, 이전·다음 키 힌트 이벤트, 여섯 MVVM 목적지를 연결했다. WBP의 이름 10개를 정리하고 저장했다.
- 확인. 최종 Blueprint 컴파일 오류·경고 0. C++ 헤더의 BindWidgetOptional 41개를 저장된 WBP의 이름·타입과 대조했다. MVVM 목적지와 애니메이션 대상이 모두 존재한다.
- 미실행. 새 C++의 빌드와 PIE. 빌드 후 아이템 클릭, 전력, 정보 패널, 페이지 이동, Esc 복귀를 확인한다.
- 근거. `Saved/Backups/InventoryWidgetMapping-20261113`.

아래는 이전 구현의 진행 기록이다.

## 구현 완료

- 장착/선택 정보 Getter -> 정보 패널 ApplyModulePresentation BP View Bindings 2개.
- 기존 인벤 목록 바인딩 유지, 목록 데이터는 캐시된 ItemEntryViewModel로 전환.
- 항목 Manual 소스 주입/해제 및 DisplayName -> ApplyItemName View Binding.
- 부모의 수동 FieldNotify 구독/직접 정보 전달 제거.
- 중복된 항목 BP 데이터/SetText/복호화 노드 제거, 기존 스타일 노드 유지.
- 빈 소켓 문구 설정은 EquipmentViewModel의 Equipment > Presentation으로 이동.

## 검증 완료

- TerGameEditor Win64 Development 빌드 성공.
- 관련 BP 5개 컴파일 성공, 오류 0.
- 실제 BP 바인딩 경로와 중복 노드 제거 여부 재조회 확인.
- PIE MVVM 상세 검사 34개 통과: 20종 목록, Manual 소스 일치, 완료 원문,
  FieldNotify 이름 변경, 빈 소켓 문구, 실제 장착/라우터 정보 갱신, Back 숨김.
- 기존 포커스/선택/장착/등장 애니메이션/Back 회귀 검사 18개 통과.
- PIE 종료 GC 수행. World/TransBuffer 관련 GC 오류 0.
- ViewModel 목록은 재고/선택 변경 시 갱신하며 기존 인스턴스별 캐시를 재사용한다.
- 새 Tick/반복 조회/동기 에셋 로딩 경로 추가 없음. 성능 시간 개선은 측정하지 않음.
- 패키징 실행 파일 검증은 수행하지 않음.

## 모듈 정보 형식 정리 검증

- 변경 범위: TerEquipmentViewModel.cpp의 MakeModulePresentation만 수정.
- 빌드 성공: InventoryModuleInfoFormatting_Build.log.
- PIE 15개 검사 통과: 공격력 강화 모듈 (35W), 중복 설명 생략, 슬롯/전력 본문 생략,
  개별 효과와 세트 상위·단계 제목 보존, 원본 이름/설명/전체 InfoText 보존,
  실제 View Binding 제목 및 선택 연출 확인.
- 실제 아이템 에셋/장착 수치/BP 바인딩/위젯 계층은 변경하지 않음.

## 선택 후 장착 / 빈 설명 행

- 구현: 첫 클릭은 정보 선택, 같은 후보 재클릭은 기존 장착 API 호출. 후보 검사는 공통 함수로 통합.
- 빈 설명 행은 BP OnDescriptionPresenceChanged -> Description_1.Visibility=Collapsed 연결.
- 빌드: InventorySelectThenEquip_Build.log 성공. 관련 BP 컴파일 오류 0.
- PIE 입력: 첫 Enter 확정에서 SelectedInventoryItem 갱신, 장착 슬롯은 None 유지 확인.
- PIE: 실제 모듈의 빈 Description_1이 Collapsed임을 확인.
- 두 번째 확정 후 장착 완료와 설명 비어있음/있음 재전환 검사는 PIE 종료로 완료하지 못함.
- 텍스트로 만든 구분선은 없었다. 배경 가로줄은 변경하지 않음.


## 모듈 정보 줄바꿈

기준 `develop` / `55212454a`. 갱신 2026-12-08 KST. 미커밋 변경 포함.

모듈 정보 위젯 두 개에서 속성 6건 적용, WBP 컴파일 및 저장 결과를 확인했다. 저장 후 속성 조회로 본문·제목 Auto Wrap과 효과 행 Fill을 확인했다. C++ 빌드, PIE와 해상도별 시각 검증은 미실행이다.

## 모듈 이름 가로 스크롤

기준 `develop` / `55212454a`. 갱신 2026-12-08 KST. 미커밋 변경 포함.

공유 모듈 이름 위젯의 수평 스크롤 스타일 할당, 컴파일 및 저장과 속성 재조회를 확인했다. 줄바꿈 테스트 모듈의 표시 이름도 길게 변경했다. PIE에서의 화면 검증은 미실행이다.
