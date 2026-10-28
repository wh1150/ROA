# 진행도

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
