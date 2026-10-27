# 진행도

- [x] develop 체크아웃과 기존 카메라/인벤토리/확장 연결 확인.
- [x] 에디터의 미저장 Refac 최신본 저장·백업.
- [x] 선택적 입장 시간/머테리얼 속성, 배경 완료 후 패널 재생, 종료 정리 구현.
- [x] 소유 카메라 modifier, 기존 몸체 스텐실 공유/없을 때 임시 마스크 구현.
- [x] 최종 요구 변경: 벽·바닥 월드 공간에 1m 간격 십자 그리드. 닷/셀 채움 제거.
- [x] 확산 요구: 진입 캐릭터 월드 중심 위치에서 3D 구형 파동. 화면 UV 원형 효과 제거.
- [x] 월드 구형 탈색·십자 그리드 머테리얼/MI 작성, 월드 형태 보존.
- [x] 최종 빌드 통과: InventoryWorldSphere-build.log, Succeeded 26.76초.
- [x] Refac BP 이벤트·확장 연결 및 컴파일 오류 0.
- [x] PIE 입장/종료/재진입, 임시 스텐실 복원 검증.
  Saved/TEST_InventoryEntry.py 및 JSON: 0.5초 전 내용 숨김, 약 0.59초 내용 표시,
  캐릭터 마스크 적용, 닫은 다음 원래 마스크 복원. TEST_INVENTORY_ENTRY_PASS.
- [x] 실제 Menu.Inventory 확장 경로가 Refac을 열고 처음 내용을 숨기는 것 확인.
  TEST_EXTENSION_REFAC_PASS.
- [x] PIE 화면에서 조종 캐릭터 원래 색/십자 제외, 주변 월드 탈색·1m 십자 표면 패턴 확인.
- [x] 이전 검증: MID의 WaveOriginWorld가 당시 카메라 월드 좌표, BodyStencil=1인 것 확인.
  이후 캐릭터 중심 요구로 변경됐으며 아래 최신 검증을 따른다.
- [ ] 모든 시퀀스 카메라 조합, 반투명 경계, 정지·시간 배율 변경 실측.

패키징 실행은 별도 미검증이다. 성능 시간 개선은 측정하지 않았다.

## 무기·스겟 제외 확장

- [x] Pawn 부착 액터와 활성 스겟/하위 액터의 표시 메시를 동일 마스크에 포함.
- [x] 공유 몸체 스텐실이 있을 때도 추가 대상을 수집하도록 수정.
- [x] 진입 시 1회 수집·액터 중복 제거, 기존 메시별 설정 복원 정책 유지.
- [x] 후속 빌드 Succeeded: InventoryWeaponSugetMask-build.log, 29.99초.
- [x] PIE에서 카타나·대검·칼집, 스겟 몸체·바이저 포함 16개 메시의 동일 스텐실 적용 확인.
  TEST_WEAPON_SUGET_MASK_PASS, 화면에서 무기/스겟 원래 색·십자 제외 확인.
- [x] 종료 시 16개 메시의 이전 CustomDepth/Stencil 값 복원 확인.
  Saved/TEST_InventoryWeaponSugetMask.py, TEST_WEAPON_SUGET_RESTORE_PASS.

## 탈색 완료 범위

- [x] 최종 반경에서 전체를 갑자기 켜던 탈색 분기 제거.
- [x] 기존 탈색 시간의 마지막 구간에 가장자리→중앙으로 물드는 비네팅형 마스크 적용.
- [x] SkyFadeDuration/Softness MI 파라미터 노출. 전체 진입 시간은 유지.
- [x] 캐릭터/무기/스겟 제외 및 십자 그리드의 표면·거리 제한 유지.
- [x] 수정 머테리얼 재컴파일·저장, PIE에서 하늘과 화면 가장자리 탈색 확인.
- [x] 비네팅 마무리 중간 단계 시각 검증. BP의 기존 탈색 시간 0.8초 유지,
  0.66초·0.74초 단계에서 가장자리부터 하늘 탈색 진행 확인.
- [x] 정상 재생에서 캐릭터·무기·스겟 색상 유지 및 16개 메시의 마스크 적용/복원 재검증.

## 인벤토리 종료 역재생

- [x] 동일 셰이더 타임라인을 현재 진행도부터 역재생. 종료 시 MID 시간 파라미터만 1회 전달.
- [x] 위젯 제거 이후 카메라 modifier가 효과를 유지하고 월드 타이머 완료 시 정리.
- [x] 재진입 시 이전 종료 효과·타이머·마스크 정리. 위젯 레이아웃 변경 없음.
- [x] TerGameEditor 모듈 빌드 성공 (InventoryExitReverse-build.log, 33.19초).
- [x] PIE 정상 종료·진입 도중 종료(0.121초)·종료 도중 재진입 검증.
  TEST_EARLY_CLOSE_AND_REOPEN_PASS / TEST_INVENTORY_EXIT_REVERSE_PASS.
- [x] 종료 역재생 후 카메라 modifier 제거 및 16개 메시의 원래 CustomDepth/Stencil 복원 확인.
  Saved/TEST_InventoryExitReverse.py / TEST_EXIT_RESTORE_PASS 16.

## 화면 전체 가로 스캔라인

- [x] 기존 PP에 화면 기준 가로줄 합성, MI 색상·간격(px)·두께(px)·강도 노출.
- [x] 진입/종료 타임라인 공유, 기존 월드/캐릭터 제외와 독립적으로 합성.
- [x] 별도 텍스처 샘플·패스·CPU 갱신 없이 픽셀 적분으로 얇은 선 처리.
- [x] 머테리얼 재컴파일·저장 및 실제 그래프 입력/기본값 확인.
- [x] HUDTest PIE에서 실제 MID 기본값(4px/1px/0.15) 및 월드·캐릭터·스겟 위 가로줄 표시 확인.
  기존 16개 메시의 탈색/월드 그리드 제외 마스크도 정상 확인.

## 캐릭터 중심 확산 변경

- BeginInventoryEntry의 WaveOriginWorld를 OwningPlayer Pawn.GetActorLocation()으로 변경.
- 진입 순간 한 번 설정하며 이후 카메라/캐릭터 이동을 따라 갱신하지 않음.
- 캐릭터가 없으면 효과를 시작하지 않고 기존 즉시 UI 진입 경로 사용.
- 기존 탈색/그리드/하늘/스캔라인/종료 역재생 타이밍과 마스크 유지.
- InventoryEntryCharacterOrigin_Build.log: TerGameEditor Win64 Development 빌드 성공.
- PIE 확인: Pawn=(0, 60.25, 87.65), Camera=(-400, 60.25, 177.65)에서 MID WaveOriginWorld가 Pawn 좌표와 일치.
- PIE 확인: 카메라 전환 이후 및 종료 역재생 시작 시 같은 중심 좌표 유지.
- 화면 외형의 모든 지형/카메라 조합은 별도 미검증.
