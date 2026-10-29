# 미사일 착탄 경고 Niagara 포팅

## 에셋과 연결

- 폴더: `/Game/Ter/VFX/Boss_Crunch/Missile/Indicator`
- 시스템: `NS_Crunch_MissileIndicator`
- 연결 BP: `BP_MissileIndicator_Niagara` (Niagara 컴포넌트 1개)
- `BP_Crunch_Missile.ImpactIndicatorClass`가 새 BP를 사용한다.
- 기존 `/Game/Ter/Boss/Crunch/Projectile/Indicator/BP_MissileImpactIndicator`와 원본 MI는 보관한다. 해당 클래스로 되돌리면 기존 메시/텍스트 액터 방식으로 복귀한다.

Ground / WarningBand / AirLower / AirUpper / Laser / Danger / Detail 이미터가 각각 메시 파티클 하나를 표시한다. 원래 원·띠의 수식과 MI 설정을 복제했으며, 문구는 같은 Roboto 폰트의 알파 마스크 텍스처로 옮겼다. 새 폴더의 MI에서 색과 선 굵기 등을 조절한다.

## User Parameters

| 파라미터 | 기본값 | 역할 |
|---|---:|---|
| Duration | 1.6초 | 등장 진행도의 기준 시간. 실제 발사에서는 미사일 FlightDuration을 전달한다. |
| Radius | 200cm | 수평 크기의 기준 반경. 실제 발사에서는 피해 반경을 전달한다. 높이는 확대하지 않는다. |
| RevealTimeScale | 1 | 전체 등장 시간 배율. 낮출수록 빨리 나타난다. |
| TextRevealStart | 0.45 | 문구가 나타나는 정규화 진행도. |
| RotationSpeed | 25도/초 | 공중 링과 경고 띠의 회전. 0 정지, 음수 역회전. |
| BlinkDuration | 0.24초 | 실제 착탄 후 종료 깜빡임 길이. |
| BlinkCount | 3 | 종료 깜빡임 횟수. 정수 값 사용. |
| ImpactTime | -1 | 발사 후 실제 착탄 시각. -1이면 착탄 전이며 종료하지 않는다. |
| GroundRotation | 0,0,0 | 지면 법선에 따른 Euler 각도. 발사 시 전달하며 바닥 원에만 적용. |

각 MI의 `RevealStart`, `RevealWidth`로 요소별 등장 구간도 조절한다. `Duration`과 `Radius`를 바꾸어도 실제 미사일의 피해·비행 설정을 역으로 수정하지 않는다.

## 타이밍 전달

액터는 발사 시 반경·비행 시간·지면 각도를 한 번 전달하고 Niagara를 활성화한다. 착탄 시 `ImpactTime`을 한 번 전달하고, `BlinkDuration` 후 액터를 정리한다. 비행 취소/미사일 제거 시 기존 소유 관계대로 경고도 제거한다.

Niagara 경로에서는 액터 Tick과 매 프레임 MID 갱신을 사용하지 않는다. 파티클 Age와 Dynamic Material Parameter로 등장·회전·깜빡임을 계산한다. 기존 액터 경로는 원복용으로 유지한다.

- Dynamic Parameter 0 RGBA: Age / Duration / ImpactTime / BlinkDuration
- Dynamic Parameter 1 RGBA: RotationSpeed / TextRevealStart / BlinkCount / RevealTimeScale

## 검증

- Niagara 7개 이미터, 16개 스크립트 컴파일 오류 없음.
- 시뮬레이션에서 반경 150cm → XY 배율 0.75, 공중 링 높이 230/430cm, 문구 위치 -165/95cm·-165/70cm 확인.
- 두 Dynamic Parameter 채널의 시간·설정 전달 확인.
- TerGameEditor Development 빌드 성공.
- `Ter.Boss.MissileIndicator.Timeline`, `Ter.Boss.MissileIndicator.Niagara` 테스트 모두 통과.
- L_VFXTest PIE에서 실제 보스 경고 80개와 수동 발사 1개 관찰: 보스 경고는 새 Niagara에 반경 150cm·비행 시간 1.6초 전달, 모두 액터 Tick 비활성. 관찰 구간 안에서 75개의 실제 착탄 종료 신호와 0.24초 정리 타이머를 확인했다. 수동 발사 1개는 BP 기본 반경 200cm로 확인했다.
- 엔진 제공 MakeQuatFromEuler 에셋의 빈 엔진 버전 경고 1건이 있으나 Niagara 컴파일 오류는 없다.
