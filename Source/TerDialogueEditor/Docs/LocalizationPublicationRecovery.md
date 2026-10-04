# Localization 게시 잠금·중단 복구 — 2026-10-04

이번 구현은 확장 계획의 첫 단계입니다. Dialogue 런타임 Save/Load, Presentation 컨트롤러 및 실행형 그래프 미리보기는 포함하지 않습니다.

## 동작

- 프로젝트 절대 경로와 Localization Target 이름으로 OS 수준 잠금 키를 만듭니다. NKM 도구의 다른 프로세스가 같은 Target을 게시하려 하면 기다리며 UI를 멈추지 않고 오류로 거부합니다. 프로세스 종료 시 OS가 잠금을 해제합니다.
- 게임 스레드의 중첩 게시 작업은 같은 lease를 공유합니다. 기존 같은 프로세스의 중복 Build All 차단도 유지합니다.
- Build All, 독립 Gather/Export/Import/Compile, Setup, Dialogue 컴파일/동기화, String Table 동기화 및 저작/마이그레이션의 NKM 진입점에서 잠금을 사용합니다. 소스 저장·새 Dialogue·백업 복원도 동일 잠금을 확인합니다.
- 기존 publication transaction에 원본 바이트, BLAKE3 무결성 해시, 원래 존재 여부, 확인된 출력 바이트/존재 여부, 소유 PID, 자식 PID 및 완료 상태를 디스크에 기록합니다. 원본과 journal을 저장한 뒤에만 해당 파일을 변경할 수 있습니다.
- 저장된 String Table, Dialogue/Speaker 에셋, 번역 JSON 및 설정도 성공 직후 출력 상태를 기록합니다. journal/완료 기록 실패는 호출자에게 오류로 전달하고 다음 게시 단계를 진행하지 않습니다.
- 자식 단계는 부모 journal에 PID를 기록하고 준비 파일로 승인한 뒤 시작합니다. 부모가 먼저 종료되어 승인하지 않은 자식은 Target 파일을 쓰지 않습니다. 승인된 자식이 아직 실행 중이면 복구를 거부합니다.
- 다음 게시 작업은 중단된 journal을 검사합니다. 원본과 같으면 그대로 두고, 기록된 출력과 정확히 같으면 원본으로 복구합니다. 중첩 journal은 자식부터 복구합니다. 새로 생성된 확인된 출력은 제거합니다.
- 외부 수정 또는 기록되지 않은 부분 출력은 자동으로 덮어쓰지 않습니다. 원본 백업 위치와 명시적 복구 방법을 표시합니다. 정상 롤백에서 보존한 외부 수정은 별도의 완료 상태로 기록하므로 이후 작업을 불필요하게 차단하지 않습니다.

## 사용법

Overview의 **Recover Interrupted Run** 버튼은 안전하게 식별되는 중단 출력만 복구합니다. 다른 작업이 실행 중이면 먼저 완료될 때까지 기다립니다.

로드된 에셋은 디스크만 복구하면 메모리와 어긋나므로 에디터를 종료하고 헤드리스 Recover를 사용합니다. Config가 복구된 프로세스에서는 설정 재로드를 보장하도록 재시작을 요구합니다.

```powershell
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' C:/Ter/TerGame.uproject -run=NKMLocalization -Mode=Recover -unattended -NoCrashDialog -nop4 -NullRHI -nosound
```

외부 수정/미확인 부분 출력 때문에 복구가 거부되면 먼저 원본·현재 파일을 검토합니다. 원본을 수동으로 복원하고 다시 Recover해도 됩니다. 검토 후 모든 중단 파일을 원본으로 되돌리기로 결정했다면 다음 옵션을 명시적으로 사용합니다.

```powershell
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe' C:/Ter/TerGame.uproject -run=NKMLocalization -Mode=Recover -RestoreInterruptedFiles -unattended -NoCrashDialog -nop4 -NullRHI -nosound
```

이 옵션은 현재 번역/소스 파일도 원본으로 되돌릴 수 있으므로 자동 실행하지 않습니다. 복구 대상의 미확인 현재 파일은 `Conflicts/<GUID>/`에 먼저 보관합니다. 원본 백업이 손상되거나 경로가 프로젝트 밖이면 명시적 옵션에서도 복구를 거부합니다.

## 저장 위치

- journal/원본/확인된 출력: `Saved/NKMLocalization/Transactions/<ProjectTargetHash>/<RunGUID>/`
- 미확인 현재 파일 보존: 해당 Run 폴더의 `Conflicts/<GUID>/`
- 완료 상태: `Committed`, `RolledBack`, `ExternalChangesRetained`, `Recovered`
- 복구 필요 상태: `Pending`, `RecoveryRequired`
- 실제 프로젝트 검증 전 백업: `Saved/NKMLocalization/PublicationBaseline_20261004/`

완료된 journal도 진단/복구 근거로 유지합니다. 자동 보관기간 정리는 구현하지 않았으므로 저장 공간은 늘어날 수 있습니다. 확인 전 `Transactions` 폴더를 지우지 마세요.

## 검증 범위와 한계

- 수정 Editor 모듈의 Win64 Development 빌드 성공.
- `Saved/NKMLocalization/PublicationFullTests2/index.json`: 전체 회귀 **61개 성공, 실패 0, 미실행 0** (51개 경고 없음, 10개 경고 포함). 프로세스 잠금·중첩 중단 복구·백업 무결성·부분 출력·외부 수정·자식 생존 검사를 포함합니다. 경고는 fixture 에셋 삭제/복구 레지스트리 및 네트워크 연결 검사 등입니다.
- `Saved/NKMLocalization/PublicationRepairTests2/index.json`: Gather 및 기존 수동 롤백과의 중첩 회귀 수정 후 **8개 성공, 실패 0**. Gather 내부 Commandlet을 strong reference로 유지해 가비지 컬렉션 중 수명 손실을 방지합니다.
- 최종 UI 보완 후 재빌드 성공. `Saved/NKMLocalization/PublicationFinalChecks/index.json`: 부분 출력/백업 무결성과 삭제 실패 시 inventory 롤백 추가 검사 **1개 성공, 실패/경고 0**.
- `Saved/NKMLocalization/PublicationProjectRecover.log`: 실제 TerText Target 안전 Recover **exit 0**.
- `Saved/NKMLocalization/PublicationFinalDialogueChecks/index.json`: 최종 DLL의 경로 이동/해석·게시 실패 복구 **3개 성공, 실패 0** (1개 fixture 레지스트리 경고 포함).
- `Saved/NKMLocalization/PublicationProjectDialogueCompile.log`: 실제 등록 Dialogue **2개 up-to-date**, 번역 소스/String Table 동기화 포함 **exit 0**.
- `Saved/NKMLocalization/PublicationProjectBuildAll.json`: 실제 Build All **성공/exit 0**, 원본 2개·텍스트 9개·String Table 3개. Import/Compile/Gather/Export/Import/Compile의 6단계 exit 0, diagnostics 없음.
- 검증 후 TerText에 `Pending`/`RecoveryRequired` journal이 없고 에디터/테스트 자식은 종료했습니다. 실제 `DT_Item_Common.uasset` SHA256은 `452F1EC75E46467256FC92C25840380911A6FA6086F733D0AFCFB6372FCB2158`로 변경 전과 동일합니다.
- 실제 사용자 에디터나 다른 사용자의 프로세스를 강제 종료하지 않았습니다. 강제 종료 시험은 GUID 격리 fixture의 테스트 자식만 대상으로 합니다.
- 이 잠금은 같은 컴퓨터에서 NKM 도구를 사용하는 프로세스 간 잠금입니다. 네트워크 공유 경로를 여러 컴퓨터에서 사용하는 분산 잠금이 아니며, 잠금 프로토콜을 사용하지 않는 기본 Unreal Localization Dashboard·외부 스크립트까지 차단하지 않습니다.
- 프로세스 중단은 검증하지만 전원 장애/디스크 자체의 손상까지 원자적 다중 파일 복구를 보장하지 않습니다. 부분 쓰기·손상·외부 편집은 추측하지 않고 복구 필요 상태로 남깁니다.
- Target별로 서로 다른 작업을 실행하더라도 프로젝트 공용 설정 파일을 동시에 수동 변경하면 안 됩니다. 이 기능은 임의의 외부 파일 편집이나 여러 컴퓨터 사이의 설정 편집 잠금이 아닙니다.
- 자동 복구는 이 publication journal에 등록된 파일만 대상으로 합니다. 일반 JSON 저장/새 파일 작성과 UI Blueprint 마이그레이션 등 잠금만 사용하는 작업의 기존 수동 백업은 Recover 명령으로 자동 복원하지 않습니다.
- 중단된 단계를 이어 실행하는 기능이 아니라, 원본 복구 후 Build All을 다시 실행하는 기능입니다.
- UI 실제 클릭/레이아웃 및 다른 OS는 검증하지 않습니다. Computer-Use는 사용하지 않았고 커밋하지 않았습니다.
