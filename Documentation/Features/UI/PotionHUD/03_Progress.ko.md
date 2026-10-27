# 포션 HUD 진행도

- [x] 기존 포션/퀵슬롯 코드·메시지·BP 구조 확인.
- [x] DA_Elixir가 Rechargeable Fragment 사용함을 확인.
- [x] 소유자·남은 사용 횟수 및 초기 상태 요청 메시지 구현.
- [x] TerQuickBarViewModel의 라우터 구독·초기 요청·FieldNotify 구현.
- [x] BP Dynamic Entry Box의 수량 증감 기능 구현.
- [x] ViewModel 소유자/슬롯 필터·초기 요청·사용/소진/충전/해제 회귀 테스트 작성.
- [x] 데이터 경로 빌드: PotionQuickBar-build.log Succeeded(28.95초).
- [x] 엔트리 기능 빌드: PotionEntries-build.log Succeeded(19.56초).
- [x] Ter.UI.QuickBar.SnapshotAndOwner 자동화 Success(1개 실행/통과).
  Run ID b7235a06-2ed2-455a-b813-e1a5e051ac1d. ViewModel의 메시지 요청/수신 검증이며
  해당 자동화는 ViewModel 메시지 요청/수신 검증이다. 실제 UI 검증은 아래 PIE에서 수행했다.
- [x] 사용자 확정: 막대 하나당 포션 하나, BP 슬롯 선택 기본 0.
- [x] 포션 BP 엔트리 구조·View Binding·Construct/Destruct 구독 연결.
- [x] 두 포션 BP 후속 컴파일 오류 0 확인.
- [x] HUDTest PIE: 실제 DA_Elixir 슬롯0 Quantity 1 / RemainingUses 3 / VM 3 / 엔트리 3.
- [x] 실제 RequestAction Use 이후 RemainingUses 2 / 엔트리 2, 앞의 두 인스턴스 유지 확인.
- [x] 슬롯1 구독 시 0, 슬롯0 복귀 스냅샷 2, RefillCharges 이후 엔트리 3 확인.
- [x] 동일 개수 SetPotionCount 호출 시 엔트리 인스턴스 유지 확인.
- [ ] 패키징 실행 검증(미수행).

머테리얼·게임플레이 수치·기존 퀵슬롯 사용 규칙은 변경하지 않는다.

## 생성·소멸 블링크 후속 작업

- [x] 공통 GetToggleBlink 재사용, 생성/소멸 시간·횟수 BP 노출(기본 0.3초/3회).
- [x] 소멸 완료 후 제거, 재충전 시 제거 취소, 동일 수량 재시작 방지 구현.
- [x] 월드 타이머로 정지·시간 배율 반영, 완료/Destruct 시 정리 구현.
- [x] 후속 모듈 컴파일·DLL 링크 완료. UBA 결과 저장 경고로 전체 빌드 성공 종료는 확인하지 못함.
- [x] 새 DLL을 로드한 에디터에서 포션 BP 컴파일 오류 0.
- [x] PIE 프레임 샘플: 생성/소멸 각각 0.3초에 3회 점멸, 제거 지연·최종 알파 1 확인.
  Saved/TEST_PotionBlink.py, TEST_PotionBlink.json, TEST_POTION_BLINK_PASS.
- [x] 소멸 중 3→1→3 재요청 시 같은 엔트리 유지, 완료 후 3개/알파 1 확인.
- [ ] 패키징 실행·월드 정지 및 시간 배율 변경 실측(코드는 월드 타이머/월드 시간 사용).
