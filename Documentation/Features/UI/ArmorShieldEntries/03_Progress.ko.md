# 진행도

## 2026-10-16

- 조사 완료: 기존 VM의 Shields 및 파괴·복구 FieldNotify 경로 확인, 기존 ViewModel 테스트 통과.
- 구현 완료: BP 생성 이벤트를 비공개 C++ 생성 함수로 교체.
- 구현 완료: WBP_ArmorInfoLayout의 생성 루프만 제거. Designer 및 Ver/Hor 연결 보존.
- 검증 완료: 변경 BP의 기존 엔진 상태에서 컴파일 오류 없음, 생성 루프 제거·저장 확인.
- 검증 완료: TerGameEditor Win64 Development 빌드 성공.
- 검증 완료: ArmorDocking/ArmorShields/ViewModel 자동화 테스트 3개 통과.
  실제 BP 엔트리 6개 생성, 종류 순서, 파괴 중 기존 이미지 유지, 디졸브 제거,
  복구 추가, 가로 패널 전환 후 아이콘 개수와 기존 레이아웃 보존 확인.
- 로그: Saved/Logs/ArmorShieldNativeEntries-build.log 및 ArmorShieldNativeEntries-tests.log.
- 참고: 에디터 저장 과정에서 사용자가 수정 중이던 Hor 위젯도 저장됨. 계층·배치는 수정하지 않음.
- 미검증: 실제 PIE 시각 연출.

## 아이콘 미표시 후속 수정

- PIE 내부 추적: ArmorVM 9개 쉴드 → DynamicEntryBox 9개, InfoPanel Visible/Opacity=1 확인.
- 원인 확인: BP ShieldImage는 MI_TileBlock, 런타임은 브러시 None/Hidden.
- 구현 완료: 텍스처 override가 없으면 BP 브러시 유지, 브러시 리소스 기준 표시.
- 검증 완료: ArmorShieldBrush 에디터 빌드 성공, 브러시 보존 검사 통과.
- 테스트 보정: 화면에 구성되지 않은 테스트 위젯에서 IsVisible은 false를 반환한다는 엔진 구현 확인.
  검사를 GetVisibility 비교로 수정했다. 이 테스트 수정 후 재빌드·재실행은 아직 하지 않았다.
- PIE 확인: Crunch 락온 시 양다리 각 10개·양팔 각 9개 생성, 모든 아이콘의 MI_TileBlock 유지,
  HitTestInvisible 및 Opacity=1 확인. 사용자 표시 정상 확인.
- 결합도 검토: ArmorName/ShieldEntries/ShieldImage 이름, 커스텀 머티리얼 파라미터 이름,
  Ver/Hor 두 패널 전환 및 ArmorIndex 배열 매칭이 남아 있다. 별도 구조 변경은 하지 않았다.
