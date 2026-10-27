# 진행도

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
