# 설계와 변경 범위

요구사항: 사용자 스크린샷에서 표시한 스겟 링·플레이어 링·오브젝트 아웃라인과 위쪽
거리 표시만 깜빡이며 사라진다. 최초 넓은 적용 범위는 사용자 정정에 따라 축소했다.

## 구현

- `UTerScanComponent`: 공통 종료 시간·횟수를 BP 속성으로 제공한다. MID 획득 시
  `ScanExitBlink` 벡터 R=횟수, G=기간, B=시작 지연, A=플레이어 테두리 시작 지연을
  한 번 전달한다. 스겟·플레이어·오브젝트 설정은 별도 BP 카테고리에 둔다.
  머테리얼 입력은 RGBA 전체를 연결하며 프레임별 신규 MID 전송은 없다.
- `Shaders/Private/TerScanBlink.ush`: 보이는 상태로 시작하는 사각파 점멸. 시작 이전 1,
  진행 중 0 또는 1, 완료 이후 0이다. 기존 `/TerPaint` 셰이더 디렉터리 매핑을 재사용한다.
- `M_ScanOrbit`, `M_ScanAmbient`의 플레이어 띠(mode 0)만 공통 include를 사용한다.
  Ambient의 다른 장식 모드와 `M_ScanSurface` 및 얼굴은 기존 페이드로 복구했다.
- `UTerScanMarkerWidget`: RevealTarget에서 기간·횟수를 받아 엔트리에 보관한다.
  공통 `GetToggleBlink` 결과를 텍스트·마커에 적용하고, 전환 순간에만 해당 오브젝트의
  CustomDepth 복제 메시 가시성을 변경한다. 공유 MID는 불투명도를 1로 유지한다.
  타깃별 가시성으로 제어하므로 늦게 공개된 다른 타깃 때문에 종료 점멸이 동기화되지 않는다.
- `VisualizationEndTime`: 실제 생성된 연출의 종료 시각을 반영하여 긴 기간 설정에서도
  상위 스캔 정리가 블링크를 자르지 않게 한다. 메시 반환 후 기존 풀을 재사용한다.
  플레이어는 점과 테두리의 시작 시각 중 큰 값에 기간을 더하여 계산한다.

## 검증 기준

빌드와 머테리얼 컴파일, BP 기본값 상속, 종료 구간의 On/Off 반복과 최종 비표시,
재시작·게임 정지 및 긴 종료 기간을 확인한다. CPU/GPU 시간 개선을 측정한 작업은 아니다.

원본 머테리얼 백업과 변경 스크립트는 `Saved/Backups/ScanExitBlink`,
`Saved/ApplyScanExitBlink.py`에 보관한다. 스크립트는 원문 일치를 확인하는 일회성 이관용이다.

## 코드 정리

- 외부 API `PulseScan`, `IsScanActive`, `CollectRenderWarmup`, 완료/타깃 공개 델리게이트와
  직렬화되는 BP 속성 이름은 유지한다. BP 기본값 스냅샷을 변경 전후 비교한다.
- `Create/UpdateWaveVisualization`은 월드 표면만 담당하고, 스겟 링은
  `Create/UpdateOrbitVisualization`으로 분리한다. 기존 표면 패스 생성 성공 조건은 보존한다.
- 주변 장식의 긴 생성 람다는 `AddAmbientVisualization`으로 옮겼다. 위치·스케일·회전은
  하나의 FTransform으로 전달하며, 머테리얼 모드 숫자는 private EAmbientMode로 명명했다.
- 기존 머테리얼 파라미터 이름은 private FMaterialParameters 안에 고정 FName으로 둔다.
  이름 없는 네임스페이스나 별도 전역 관리 클래스를 도입하지 않는다.
- 마커는 엔트리 초기화, 스타일 공유, 복제 메시 생성, 점멸 가시성 갱신을 별도 함수로 나눈다.
  공유 MID 수명은 마지막 사용 엔트리 해제까지 유지하며 타깃별 점멸은 그대로 독립적이다.
- 워밍업과 시작 시 수집·정렬, 풀 수명, 월드 게임 시간 시계, 얼굴 완료 후 갱신 중단은 유지한다.

## 반복 비용 점검

- `UTerScanMarkerWidget::NativePaint`: 표시 타깃마다 만들던 선 배열을 Paint 호출당 하나로
  재사용한다. 꺼진 블링크 프레임에는 메시 bounds 조회·화면 투영·거리 문자열 생성을 생략한다.
- `UTerScanComponent::UpdateAmbientVisualization`: 플레이어 종료 시각 계산을 반복문 밖에서
  한 번 수행한다. 움직이는 위치·바닥 결과를 오래 보관하는 캐시는 추가하지 않는다.
- `CreateWaveVisualization`: StampOrigin을 시작 시 두 번 보내던 경로를 한 번으로 줄였다.
  MID 생성·동적 구성·풀 교체 정책은 바꾸지 않는다.
- 활성 배열은 알려진 최대 장식 수만큼 용량을 예약하고 기존 Reset 재사용을 유지한다.
  실측 CPU/GPU 시간이나 FPS 개선을 확인한 작업은 아니다.
