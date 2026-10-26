# 공격 화면 디스토션 Notify

몽타주의 원하는 시점에 `Ter Camera Distortion` Notify를 추가한다.
로컬 플레이어의 카메라에서만 재생하며, 공격 명중 여부와 관계없이 실행된다.

| Notify 설정 | 설명 |
|---|---|
| Material | Post Process 도메인의 머티리얼 또는 머티리얼 인스턴스 |
| Duration | 실제 시간 기준 지속 시간(초). 슬로모션 배율의 영향을 받지 않음 |
| Strength | 전체 강도 배율 |
| Strength Curve | 직접 지정하는 Curve Float. X는 진행도 0~1, Y는 강도 배율 |
| Strength Parameter Name | 머티리얼의 강도 Scalar Parameter 이름. 기본 `DistortionStrength` |

최종 강도는 `Strength × max(0, Strength Curve 값)`이다.
커브를 지정하지 않으면 지속 시간 동안 일정한 강도로 재생한다.
Duration이 지나면 해당 효과만 종료한다. 다시 실행하면 이전 디스토션을 새 설정으로 교체한다.
기존 카메라의 Post Process Blend Weight나 스캔 머티리얼은 수정하지 않는다.
기존 시네마틱 효과 차단이 활성화되면 디스토션도 종료한다.

## 시작 설정 예시

- Material: `/Game/Ter/Camera/Materials/M_AttackDistortion`
- Duration: `0.2`
- Strength: `1.0`
- Strength Curve: 직접 만든 Curve Float를 지정
- 커브 키 예시: `(0, 0) → (0.1, 1) → (1, 0)`

기본 머티리얼은 화면 UV를 사인파로 이동시킨다.
머티리얼 인스턴스를 만들면 `UVAmplitude`(기본 0.005), `WaveFrequency`(12),
`WaveCycles`(4)를 바꿔 왜곡 폭·밀도·진동 횟수를 조절할 수 있다.
`DistortionStrength`의 기본값은 0이므로 머티리얼 자체는 왜곡하지 않으며, Notify가 재생 중에 강도를 전달한다.
`DistortionProgress`에는 실제 시간 기준 진행도 0~1이 전달된다.

새 C++ Notify는 프로젝트를 빌드하고 에디터를 다시 연 뒤 사용할 수 있다.
이 변경에서는 프로젝트 빌드와 게임 실행 검증을 수행하지 않았다.

## 색수차

동일한 Notify의 `Chromatic Aberration`에서 `Enable Chromatic Aberration`을 켠다.
Intensity(0~5), Duration(실제 시간, 초), Curve Float를 지정할 수 있다.
커브 X는 진행도 0~1, Y는 강도 배율이며 최종 강도는 0~5로 제한된다.
커브를 지정하지 않으면 일정한 강도로 재생하고, 시간이 지나면 기존 화면 설정으로 돌아간다.
기본값은 비활성화다. Material을 비워두면 디스토션 없이 색수차만 사용할 수 있다.
새 색수차 요청은 이전 색수차를 교체하며, 시네마틱 차단 시 종료된다.
