# 진행도

## 2026-10-29 하늘 방향 수정

- 요청: 정면이 마지막에 채워지는 비네팅 대신 아래→위 진행.
- 구현: 종횡비/방사 거리 계산 제거, Viewport UV.y 기준 하늘 지연 적용.
- 유지: SkyFadeStartProgress, SkyFadeSoftness, 기존 색상·Opacity·마스킹. 사용자 MI/프로필 값 변경 없음.
- 검증: 같은 HLSL의 64×64 GPU 출력에서 중간 진행 시 아래→중앙→위 순서의 색상 혼합 확인.
- 완료 시 세 높이의 색상이 동일하고, Opacity 0 및 제외 마스크는 원본 유지. 페이드 검사 통과.
- 결과: Saved/TEST_DodgeWorldScanSky_BottomUp_Result.json, Saved/Logs/DodgeSkyBottomUp.log.
- 부모 M만 저장, 기존 MI 오버라이드는 전후 동일함을 검사. 사용자 미저장 MI는 저장하지 않았다.
- 별도 실행 종료 코드는 기존 맵 에셋 로드 오류 때문에 1이지만 수정/셰이더 GPU 검사는 모두 성공 로그 확인.

## 2026-10-29 하늘 색상 보완 완료

- 원인 확인: validSurface/월드 반경 조건으로 하늘의 색상 합성도 생략되고 있었다.
- 수정: 기존 M에 후반 비네팅 하늘/원거리 처리, MI에 Sky 그룹 2개 속성 노출. 기존 값 보존.
- 검증: 실제 PP 셰이더 컴파일·컴파일된 통계 조회 성공.
- GPU 검사: 같은 HLSL을 임시 TEST 머티리얼에 연결한 64×64 렌더타깃 검사 성공.
  시작·시작 전 원본 유지, 중간 가장자리 먼저 변색, 완료 시 중앙/가장자리 동일 청색,
  Opacity 페이드/0 복원, 스텐실 제외 원본 유지 확인.
- 결과: Saved/TEST_DodgeWorldScanSky_Result.json. 검사용 머티리얼/RT는 저장하지 않았다.
- 백업: Saved/Backups/DodgeWorldScanSky. C++/맵/인벤토리 효과/기존 사용자 MI 값은 수정하지 않았다.
- 미검증: 실제 전투의 하늘 지평선·투명 오브젝트 경계 시각 검수. C++ 빌드 불필요(머티리얼 변경만).

## P1 기획/조사 완료
기존 레이더 대체 / 중심 발동 순간 고정 / 확산→유지→페이드 확정. 인벤토리 Custom Depth 마스크와 표면 투영 셰이더 확인. 기존 메시지 라우터 재사용.

## P2 구현 완료
새 Settings/Modifier/타이밍 및 Runtime 테스트 작성. CameraManager 라우팅·수명 정리 교체, MovementProfile 새 설정 노출. 이전 레이더 데이터 보존/Details 숨김. 신규 M/MI 생성 및 셰이더 재컴파일/통계 조회 완료. 사용자 기존 머테리얼·BP·레이아웃 변경 없음.

## P3 검증 진행 중
최초 빌드에서 Custom Depth uint8 비트필드의 bool 축소 변환 오류 확인 후 명시적 비교로 수정. 재빌드 진행 중. 성공 후 에디터 재시작, DA_PlayerMovmentProfile에 신규 MI 연결, 자동 테스트/화면 검증 진행 예정.
사용자 L_VFXTest 저장/재시작 승인 후 확인 시 에디터가 먼저 종료되어 추가 맵 저장을 실행하지 못했다. 기존 디스크 맵은 변경하지 않았다.

## P4 남은 검증
실제 게임 화면의 그리드/그라데이션/제외 대상 확인. 시간 배율·일시정지·시네마틱 전환 및 마스크 외부 소유권 경합의 시각 검수.


## 최종 검증 (2026-10-28)
- DodgeWorldScan_VerifyBuild.log: Result Succeeded. 새 클래스/설정의 전체 빌드 완료.
- 새 MI를 DA_PlayerMovmentProfile.DodgeWorldScan.Material에 연결하고 저장. 기존 값 변경 전 Saved/DodgeWorldScan/Backup에 백업. 기본 반경20m/확산0.4s/유지0.35s/소멸0.3s.
- Runtime/Timing 최종 모두 Success: Saved/Logs/TerGame.log 2026.10.28-06.41.47 UTC. 타이밍의 float 비교 허용오차 보정 후 Live Coding 성공 및 재검증.
- 플레이어/부착 무기/스겟/재생 중 생성된 실제 보스, 중심 고정, MID 재사용, 마스크 복원/외부 소유권 보존/delegate 해제 확인. 보스/Walker 모두 ITerLockOnTarget 구현 확인.
- 머테리얼 생성/재컴파일, Custom 입력 연결, MI/설정 연결 확인. 실제 전투 화면의 아트/깊이 경계/시간배율 시각 검수는 미완료. 성능 시간 개선은 측정하지 않았다.
- 마지막 소스 변경은 100자 줄 정리이며 동작 변경 없음. 사용자 기존 Niagara/맵/다른 설정은 수정하지 않았다. L_VFXTest는 에디터가 먼저 종료되어 추가 저장을 수행하지 않았고 기존 디스크 저장본으로 재오픈했다.


## 미사일 인디케이터 및 태그 편의 기능
- 기존 인디케이터가 Decal인 것을 확인. 사용자 승인으로 메시형 전환.
- 태그 기반 Actor/Component 제외 및 공통 MaskMesh 경로 구현. 최초 수집/생성 이벤트만 처리.
- BP_Crunch_Missile에 ImpactMarkerMesh 구성, 두 Component Tags/Plane/투명 Surface MI 연결. 기존 M은 보존. 초기 BP 컴파일 오류0.
- 반투명 원/링의 모양·색 유지, Surface CustomDepth 쓰기/Clip0.001 및 PP 앞쪽 깊이 판정 적용.
- L_VFXTest 현재값은 앞서 받은 저장/재시작 승인에 따라 저장 성공 후 Dirty 없음 확인. 에디터 종료/빌드 진행 중.
- 실제 BP 미사일과 일반 태그 메시 회귀 테스트 작성. 빌드/재시작 후 최종 검증 예정.
- 최종 검증 완료: DodgeWorldScan_ExclusionTags_VerifyBuild.log Succeeded. 에디터 재시작 후 BP_Crunch_Missile 컴파일 오류0, 태그/Plane/Surface MI/CustomDepth 쓰기/Clip0.001 재로드 확인. Ter.Boss.MissileActor.Flight / Ter.Camera.DodgeWorldScan.Runtime / Timing 모두 Success (2026.10.28-07.36.14 UTC). 일반 Actor/Component 태그, 비태그 형제 독립성, 기존·새 생성 대상, 실제 미사일의 위치 고정/반경/노멀/마스크/종료를 검증했다. 실제 게임 화면의 경사면/투명 가장자리 아트 검수는 별도.

## 다층 경고 연결 검증 (2026-10-28)
- Text Render 포함 마스크 확장과 실제 미사일의 별도 Indicator Actor 연결 완료.
- MissileIndicator_Build.log Succeeded. Timeline/Flight/WorldScan Runtime/Timing 모두 Success.
- 실제 미사일 BP의 ground 및 두 TextRender stencil 적용을 Runtime 테스트에서 확인.
- 기존 Crunch AnimBP Divide by zero 경고는 별도 이슈로 유지. 최종 화면 아트 검수 미완료.
