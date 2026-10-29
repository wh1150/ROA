# 저스트 회피 월드 스캔 사용법

저스트 회피 성공 시 발동 순간 캐릭터 위치에 고정된 구형 영역이 퍼지고, 잠깐 유지한 뒤 전체가 페이드 아웃된다. 월드 벽/바닥에는 인벤토리와 같은 월드 공간 십자 그리드가 붙는다. 확산 경계는 흰색, 중심에 가까울수록 진한 청색이며 배경 채도를 낮춘다. 하늘/반경 밖 표면에는 그리드를 그리지 않는다.

## 연결과 설정
- DA_PlayerMovmentProfile → Just Dodge World Scan → Dodge World Scan.
- Enable World Scan: 전체 On/Off. 이벤트 시 읽으며 기본 true.
- Material: /Game/Ter/VFX/Movement/JustDodgeWorldScan/Materials/MI_TerDodgeWorldScanPP.
- Radius Meters: 최대 반경. 기본20m.
- Timing: Expand Duration0.4초 / Hold Duration0.35초 / Fade Out Duration0.3초. 월드 정지·시간 배율을 따른다.
- Expand Curve: X시간0..1, Y반경0..1. 미지정 시 SmoothStep.
- Fade Out Curve: X소멸시간0..1, Y불투명도1..0. 미지정 시 부드러운 페이드. 종료는 항상0.
- Color: Center Color(진청색), Front Color(흰색). 런타임에는 이 값이 MI의 동명 파라미터보다 우선한다.

MI의 Grid 그룹에서 GridSpacingWorld(100cm=1m), CrossArmLengthWorld(십자 반길이), CrossLineWidthWorld(굵기), GridOpacity를 조절한다. Wave 그룹의 WaveSoftnessWorld는 외곽 페더, FrontWidthWorld는 흰 경계 폭, FrontStrength는 흰색 혼합 강도다. Color 그룹 GradientExponent는 청색에서 흰색으로 넘어가는 분포, DesaturationStrength/TintStrength는 탈색/청색 혼합 강도다. Runtime 그룹은 C++ 전달값이므로 기본 프리뷰용이다.

## 하늘·원거리 색상 (2026-10-29)

확산 후반에 화면 아래에서 위로 하늘 색상이 번진다. 정면이 마지막에 채워지는 비네팅은 사용하지 않는다.
확산 완료 시 하늘과 반경 밖 배경도 전부 덮고 기존 전체 Opacity와 함께 소멸한다.
하늘에는 십자 그리드·월드 경계선을 그리지 않으며 캐릭터/적/무기/스겟의 기존 제외 마스크도 유지한다.

`MI_TerDodgeWorldScanPP → Sky`에서 조절한다.
- `SkyFadeStartProgress`: 하늘 색상 시작 확산 진행률. 기본 0.375. 낮추면 일찍, 높이면 늦게 시작한다.
- `SkyFadeSoftness`: 아래→위 진행 경계의 부드러움. 기본 0.6, 범위 0.01~1.

SkyFadeStartProgress는 초 단위가 아니라 Expand Curve를 거친 반경 진행률 기준이다.
하늘 색상도 기존 Front Color(등장 초기)에서 Center Color(완료)로 변하며, 탈색/색상 강도는
기존 DesaturationStrength/TintStrength를 공유한다. 추가 C++ 타이머나 효과 기간 연장은 없다.

## 마스크와 수명
플레이어, 부착 무기, 스겟, 모든 락온 인터페이스 적 Pawn을 제외한다. 획득 가능 여부로 필터링하지 않으므로 죽거나 락온 불가 상태인 적도 포함한다. 효과 중 생성된 관련 Actor도 다음 카메라 갱신에서 처리한다. 대상의 메인 패스 Mesh에 임시 Custom Depth 스텐실을 배정하고 종료 시 기존 플래그/번호/쓰기 마스크를 복원한다. 다른 효과가 이후 번호를 바꾼 경우 강제로 복원하지 않는다. Custom Depth 쓰기를 지원하지 않는 투명 재질은 별도 재질 지원이 필요하다.

r.CustomDepth=3 프로젝트 설정을 사용한다. 이미 사용 중인 번호와 스겟 스캔의255를 피하며 남은 번호가 없으면 안전하게 효과를 생략한다. 발동 중 인벤토리/시퀀스가 카메라 효과를 차단하거나 Pawn이 바뀌면 즉시 정리한다. 재회피는 MID와 마스크를 재사용하고 새 발동 위치/시간으로 시작한다.

이전 바닥 레이더 호출은 새 효과로 교체했다. 예전 DodgeRadar 데이터는 직렬화 상태로 보존하지만 Details/메시지 호출에서는 사용하지 않는다. 대쉬 타원 블러·색수차, 기존 저스트 회피 FOV/슬로모션은 유지한다. UI 레이아웃은 변경하지 않는다.


## BP에서 제외 대상 추가
Static/Skeletal Mesh와 Text Render 대상은 Actor Tags 또는 Component Tags에 `DodgeWorldScan.Exclude`를 추가한다. 기본 자동 제외 대상(플레이어/스겟/적) 외의 일반 Actor에서는 Actor Tags가 해당 Actor와 부착 Actor의 메시/문구를 제외하고, Component Tags는 해당 렌더 컴포넌트만 제외한다. 클래스 기본값에 넣으면 새 인스턴스에 자동 적용된다. 설정은 효과 초기 시작/Actor 생성 때 읽으므로 재생 도중 기존 대상에 태그를 추가하는 실시간 갱신 API는 아니다.
불투명/Masked 메시에는 그대로 적용된다. Translucent 머테리얼은 Allow Custom Depth Writes가 필요하며, Opacity Mask Clip Value가 표시할 알파보다 높으면 해당 부분은 마스크에 기록되지 않는다. Decal/Niagara는 이 메시 태그 경로의 대상이 아니다.

## 보스 미사일 착탄 표시
현재 BP_Crunch_Missile의 Impact Indicator Class가 별도 BP_MissileImpactIndicator를 지정한다.
바닥/십자 그리드/경고 띠/공중 링/레이저/문구는 해당 BP에서 조립한다.
Actor Tags의 DodgeWorldScan.Exclude로 메시와 Text Render를 함께 제외한다.
착탄 이후 블링크 수명은 미사일과 분리한다. 기존 단일 메시 material과 native fallback은 유지한다.
자세한 설정은 ../MissileImpactIndicator/01_Handoff.ko.md를 참조한다.
