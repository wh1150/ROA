# 플레이어 쉴드 포스트 프로세스 전환

플레이어 쉴드가 완전히 파괴되면 역방향, 파괴 후 최대치까지 복원되면 정방향 삼각형 전환을 실행한다. 최초 전체 쉴드 스냅샷·일반 피격·부분 재생은 실행하지 않는다.

## 설정

플레이어 BP의 ShieldVFXComponent → Shield VFX → Transition에서 Transition Material에 MI_TerShield_TransitionPP를 지정한다. Restore Transition Duration / Break Transition Duration은 각 방향의 진행 시간, Restore Fade Out Duration / Break Fade Out Duration은 각 이벤트의 진행 완료 뒤 페이드 시간(초)이다. 비우면 PP만 생략한다.

MI 경로: /Game/Ter/VFX/Combat/Shield/Materials/MI_TerShield_TransitionPP.
- Grid: 삼각형 밀도. 원본 TransitionFX 마스크를 사용한다.
- Smoothness: 삼각형 채움 경계 폭.
- DistortionPixels: 경계 왜곡 거리(픽셀).
- CenterClearRadius: 중앙에서 왜곡을 생략하는 반경(화면 반폭 기준).
- EdgeFullRadius: 왜곡이 최대가 되는 반경.
- EdgePower: 중앙에서 가장자리로 증가하는 정도.
- FilledDistortion: 이미 채워진 부분의 약한 잔여 왜곡 비율. 완료 후 페이드가 이 잔여 왜곡도 제거한다.

Runtime 그룹은 C++이 이벤트마다 설정한다. 월드 일시정지·시간 배율을 따르며 HUD 위젯 자체를 왜곡하지 않는다. 소유 플레이어 최종 카메라에 적용하므로 시퀀스 카메라 교체에도 유지된다.

## 시각 강도 보정

실제 최종 카메라에서 임시 흑백 마스크 출력 및 왜곡 출력으로 합성 경로를 확인했다. 기본 MI를 DistortionPixels=28, Smoothness=0.12, FilledDistortion=0.3으로 보정했다. 생성 완료·파괴에서만 실행하므로 일반 피격·부분 재생에서는 보이지 않는다.

## 푸른빛

MI_TerShield_TransitionPP → Tint 그룹: TintColor로 색상, TintStrength로 밝기를 조절한다. 기본 색상은 (0.04, 0.35, 1), 강도는 0.08이며 0이면 색상만 끈다. 왜곡 경계/채움 마스크·비네팅·페이드를 공유해 중앙은 유지되고 효과 종료 시 함께 사라진다. 기존 사용자 왜곡 설정은 유지했다.

## 생성·파괴 독립 조절

ShieldVFXComponent → Shield VFX → Transition → Restore / Break에서 각 진행 시간과 페이드 시간을 조절한다. Restore Fade Out Duration의 내부 C++ 속성명은 기존 BP 저장값 보존을 위해 TransitionFadeOutDuration을 유지했다.

MI_TerShield_TransitionPP → Tint: TintColor/TintStrength는 생성 색상/밝기, BreakTintColor/BreakTintStrength는 파괴 색상/밝기다. TargetProgress 1/0으로 방향을 선택하므로 C++의 매 프레임 색상 setter는 없다. 실제 MI에 저장한 사용자 색상과 강도를 우선한다.

## 파괴 색상 밝기

파괴 런타임의 TargetProgress=0 및 사용자 BreakTintColor 전달을 확인했다. 색상 미선택이 아니라 공용의 약한 가산 밝기로 구분이 어려운 상태였다. BreakTintStrength(기본 0.3)를 분리했으며 기존 TintStrength는 생성 밝기다. 어두운 파괴색을 사용하면 BreakTintStrength를 높여 조절한다. 사용자 BreakTintColor와 기존 왜곡·시간 값은 유지한다.

## 파괴 진행 커브
ShieldVFXComponent → Shield VFX → Transition → Break → Break Progress Curve에 Curve Float를 연결한다. X축은 정규화 시간(0~1), Y축은 파괴 완료율(0~1)이며 (0,0), (1,1)을 기준으로 편집한다. 실제 마스크는 1→0으로 줄어든다. 비우면 기존 선형 진행이며 생성 및 페이드에는 영향을 주지 않는다. 총 시간은 Break Transition Duration을 사용한다.

## 생성 진행 커브
ShieldVFXComponent → Shield VFX → Transition → Restore → Restore Progress Curve에 생성용 Curve Float를 지정한다. X=정규화 시간 0~1, Y=생성 완료율 0~1이며 (0,0)~(1,1)로 작성한다. Break Progress Curve와 독립적으로 선택하며, 비워둔 방향만 선형 진행한다. 생성 시간은 Restore Transition Duration, 페이드는 Restore Fade Out Duration으로 조절한다.

방향별 BP 속성은 진행 시간 → 진행 커브 → 페이드 시간 순으로 정리했다. 필드 이름과 기존 저장값은 유지한다. 반대 이벤트가 진행 도중 발생하면 현재 표시량에서 이어가며, 실제 진행 시간은 남은 진행량에 비례한다.
