# 나르샤 반복 컴파일 방지

UE 5.8 공용 플러그인의 기존 바이너리를 Win64 Development 빌드에서 사용한다.
프로젝트의 NarshaMCP 기능은 유지하고 소스 컴파일·라이브러리 재생성을 제외하는 설정이다.

## 변경 위치

`C:/Program Files/Epic Games/UE_5.8/Engine/Plugins/Marketplace/NarshaADa670d888da08V2/Source/NarshaMCP/NarshaMCP.Build.cs`

- Win64 Development: `bUsePrecompiled` 활성화, `bPrecompile` 비활성화.
- 나머지 구성: 기존 소스 빌드 유지. 준비하지 않은 구성에서 manifest 누락 오류를 방지한다.
- 같은 UE 5.8 설치를 쓰는 프로젝트에 공통 적용된다.

## 백업과 유지보수

원본은 `Saved/NarshaPrecompiled_Backup_20261027/NarshaMCP.Build.cs.original`에 보존한다.
플러그인 업데이트나 해당 플러그인의 Intermediate 삭제 시 사전 컴파일 산출물이 바뀌거나 사라진다.
이 경우 원본 규칙으로 복원하거나 새 바이너리를 다시 준비해야 한다.
이번 UE 5.8 Editor 동적 모듈 빌드에서는 별도 .precompiled 파일은 생성되지 않았다.
기존 DLL/라이브러리와 빌드 메타데이터로 재사용되며, 실제 연속 빌드 결과로 검증한다.
다른 나르샤 경고를 숨기는 로그 필터는 추가하지 않는다.
