# Ter Instant Replay

UE 5.8 / Win64 에디터용 PIE 녹화·공유 도구입니다. 기본 설정은 최근 실제 시간 30초, 1280×720, CFR 60fps, 12Mbps이며 HUD·UMG를 포함한 첫 로컬 PIE 뷰포트를 녹화합니다. 화면 비율은 검은 레터박스로 유지합니다. 오디오, HDR, 패키지 게임, 업로드는 지원하지 않습니다.

## 설치

이 플러그인은 프로젝트 저장소의 `Plugins/TerInstantReplay`에 소스로 포함되어 있습니다. 프로젝트를 pull 받은 뒤 각 PC에서 FFmpeg만 설치하면 됩니다.

```powershell
winget install Gyan.FFmpeg
```

에디터를 닫고 프로젝트의 Editor 타깃을 Development / Win64로 빌드한 뒤 다시 여세요. `.uproject` 수동 편집은 필요하지 않습니다. FFmpeg는 각 PC에서 설치하며 이 플러그인이 동봉하거나 자동 설치하지 않습니다.

플러그인 코드는 Ter 모듈에 의존하지 않으므로, 다른 프로젝트에서 쓰려면 이 폴더를 그 프로젝트의 `Plugins/`에 복사하면 됩니다. `BuildPlugin` 바이너리 배포는 팀원의 C++ 빌드 부담을 줄일 수 있으나 엔진 패치·커스텀 엔진 ABI 호환을 별도 확인해야 합니다.

## 사용

PIE 시작 시 자동 녹화가 시작됩니다. FFmpeg 탐지가 늦으면 탐지와 인코더 준비가 끝난 뒤부터 프레임이 남습니다. 준비 중 화면은 저장되지 않습니다.

| 작업 | 기본 단축키 | 콘솔 |
|---|---|---|
| 최근 리플레이 저장 | Ctrl+Alt+F8 | `TerInstantReplay.Save` |
| 수동 녹화 시작/정지 | Ctrl+Alt+F9 | `TerInstantReplay.Record` |
| 원본 해상도 PNG | Ctrl+Alt+F10 | `TerInstantReplay.Screenshot` |
| 상태·통계 출력 | — | `TerInstantReplay.Status` |
| 마지막 클립 GIF | — | `TerInstantReplay.Convert gif` |
| 마지막 클립 WebM | — | `TerInstantReplay.Convert webm` |
| 지정 MP4 변환 | — | `TerInstantReplay.Convert webm "D:/Clips/my clip.mp4"` |

Play 툴바에도 저장·수동 녹화·스크린샷 버튼이 있습니다. 단축키는 Editor Preferences의 Keyboard Shortcuts / Ter Instant Replay에서 바꿀 수 있습니다. OS나 다른 플러그인의 전역 키와 충돌하면 다른 조합을 지정하세요.

저장은 완료된 1초 세그먼트만 사용합니다. 요청보다 최대 약 1초 전까지 담기며 보통 30~31초입니다. 시작 후 30초가 안 됐다면 확보한 길이를 저장합니다. 첫 세그먼트가 끝나기 전에는 저장할 내용이 없습니다. 저장 중 1개, 대기 1개까지 허용하며 초과 요청은 안내 후 무시합니다. 오래 대기하여 요청 시점의 세그먼트가 링에서 사라지면 잘못된 영상 대신 실패를 알립니다.

수동 녹화는 같은 캡처 프레임을 별도 FFmpeg 프로세스에 공급합니다. 리플레이는 계속 동작하며, 기본 300초 제한이나 PIE 종료 시 자동 저장합니다. 시작 준비가 필요할 수 있으므로 중요한 동작 전에 녹화를 켜세요. 빨간 화면 메시지와 툴바 체크로 요청 상태를 표시합니다. 자동 녹화를 꺼도 수동 녹화와 PNG는 사용할 수 있습니다. PNG에는 FFmpeg가 필요하지 않습니다.

저장 완료 알림에서 폴더 열기·경로 복사·GIF·WebM 변환을 실행할 수 있습니다. GIF 기본값은 마지막 10초, 폭 640, 15fps, 팔레트 적용입니다. WebM은 전체 클립, VP9, 2Mbps realtime입니다. 변환은 PIE 밖에서도 실행할 수 있으며 기능이 빠진 FFmpeg 빌드는 실패 원인을 `.log`에 남깁니다.

## 설정과 출력

Editor Preferences > General > Ter Instant Replay에서 자동 녹화, 버퍼 길이, 해상도, fps, 비트레이트, 하드웨어 인코더 사용, 수동 최대 길이, 저장 폴더와 FFmpeg 경로를 설정합니다. 설정은 프로젝트별 사용자 설정이며 다음 PIE부터 적용됩니다. FFmpeg 경로 변경은 즉시 백그라운드 재탐지하지만 현재 녹화는 재시작하지 않습니다.

기본 출력은 `<project>/Saved/TerInstantReplay/`입니다. 링은 `Buffer/<session GUID>/`에 1초 TS 파일을 최대 `버퍼 길이 + 10`개 보관합니다. 예상 디스크 사용량은 `Mbps × (버퍼 초 + 10) / 8` decimal MB이며 기본 약 60MB입니다. 실제 가변 인코딩 크기의 byte hard cap은 아닙니다. 저장된 클립·PNG·변환 파일과 진단 로그는 자동 삭제하지 않습니다.

MP4와 같은 이름의 JSON에는 맵, git short commit(조회 실패 시 빈 값), UTC 저장 시각, PIE 경과 시간, 영상 길이, 인코더, 실제 캡처 fps, 반복·drop 수, 로컬 Pawn 위치·회전(있을 때), 엔진·플러그인 버전을 기록합니다. 파일명은 맵·로컬 날짜시각·GUID로 충돌을 피합니다.

PIE 종료는 캡처를 분리하고 워커에서 녹화 프로세스를 닫습니다. 접수된 저장·변환은 완료하며 에디터 종료에서는 취소합니다. 정상 종료 의도를 버퍼에 기록하므로 정리 실패로 남은 버퍼를 크래시로 복구하지 않습니다. 알 수 없는 파일이나 유효한 소유 표식이 없는 폴더는 보존합니다.

## 크래시 직전 영상 복구

크래시·강제 종료 뒤 다음 에디터 시작 때 FFmpeg 탐지가 끝나면, 워커가 저장 폴더의 `Buffer/<session GUID>`를 한 번 확인합니다. 자동 녹화를 꺼도 이 시작 시 확인은 실행됩니다. PID와 프로세스 시작 시각으로 이전 에디터·녹화 FFmpeg의 종료를 확인한 뒤, CSV에 기록된 완료 세그먼트 중 마지막 버퍼 길이만큼을 자동 저장합니다. 녹화 FFmpeg가 아직 살아 있으면 버퍼를 보존하고 다음 시작으로 미룹니다. 경로 설정 변경만으로 복구를 다시 실행하지 않습니다.

복구 파일은 `<맵>_Crash_<세션 시작 UTC 날짜시각>_<세션 GUID>.mp4`입니다. 같은 이름의 JSON에는 `crash_recovered: true`, 세션 ID, 맵, 세션 시작·저장 시각, 인코더, 영상 길이, 녹화 당시 엔진·플러그인 버전이 들어갑니다. 성공 알림에서 폴더 열기·경로 복사·GIF·WebM을 사용할 수 있습니다. 크래시 리포트·로그와 연결하지 않습니다.

녹화·정리·복구는 버퍼 경로별 Windows global named mutex로 배타 소유합니다. 복구 소유 PID·시작 시각은 `recovery.claim`에도 기록하며, 복구 에디터가 다시 죽어도 OS가 잠금을 해제합니다. 파일명과 완료 JSON은 세션별로 고정하여 재시작 시 이미 저장된 결과를 식별합니다. 다음 녹화 시작 정리는 미복구 v2 버퍼를 지우지 않습니다. R5 이전 v1 버퍼는 기존처럼 정리하며 복구하지 않습니다.

성공하거나 완료 세그먼트가 없으면 소유 파일을 정리합니다. FFmpeg 없음·복구 실패는 버퍼를 남깁니다. 실제 복구 실패 최대 3회 또는 세션 시작 후 7일을 넘기면 다음 시작 확인에서 안내 후 소유 파일만 정리합니다. FFmpeg 없음·살아 있는 녹화 프로세스·종료 취소는 실패 횟수를 소모하지 않습니다. 녹화 프로세스가 살아 있는 동안은 기간이 지나도 삭제하지 않습니다. 시작 표식의 녹화 프로세스 정보가 불완전하면서 완료 데이터가 있으면 안전을 확인할 수 없어 보존하고 안내합니다. 수동 녹화 중 크래시로 남은 MP4는 복구·삭제하지 않으며, faststart 마무리 전이면 재생되지 않을 수 있습니다.

확인 순서: PIE 40초 이상 녹화 → 콘솔 `debug crash` 또는 작업 관리자 강제 종료 → 재시작 후 알림·영상 확인. 정상 PIE 종료·정상 에디터 종료 후 재시작에는 복구 알림이 없어야 합니다. FFmpeg를 탐지할 수 없는 상태로 재시작하면 버퍼가 남고, FFmpeg를 복원한 뒤 다시 시작하면 복구됩니다. 설정 경로를 비우는 것만으로는 PATH·WinGet에서 다시 탐지할 수 있습니다.

## 문제 해결

- **FFmpeg를 못 찾음:** 설정의 실행 파일 경로 → PATH → WinGet Links/Packages 및 일반 경로 순으로 탐지합니다. 설치 후 에디터를 재시작하거나 `ffmpeg.exe`를 직접 지정하세요. 자동 녹화는 시작하지 않지만 PNG는 가능합니다.
- **인코더 실패:** 세션마다 NVENC → AMF → QSV → MF → libx264 순으로 실제 초기화를 시험합니다. 하드웨어 옵션을 끄면 libx264만 사용합니다. 저장 폴더의 `encoder_<session>_<encoder>.log`를 확인하세요. 녹화 중 프로세스가 죽으면 녹화를 정지하고 안내합니다.
- **AMF 링이 안 만들어짐:** `forced_idr`·`header_spacing`이 필요한 경로입니다. 해당 옵션을 지원하는 FFmpeg와 AMD 드라이버가 필요합니다. 실패하면 다음 후보로 넘어갑니다.
- **저장 실패:** 쓰기 권한·디스크 공간·FFmpeg `.log`를 확인하세요. 너무 빠른 첫 저장이나 긴 저장 대기로 세그먼트가 부족한 경우도 실패합니다. 부분 출력은 정리합니다.
- **화면·DPI·성능:** 내장/새 창, 창 이동·크기 변경·125%/150% DPI, HUD, 낮은 fps·pause·최소화는 실제 PIE 확인이 필요합니다. 녹화 전후 `stat unit`을 비교하세요. GT/RT 추가 1ms 이하 목표는 아직 실측하지 않았습니다. 창 Present가 멈추면 직전 프레임을 CFR로 반복합니다.
- **업데이트:** 에디터를 닫고 프로젝트를 pull 받은 다음 Editor 타깃을 다시 빌드하세요. 실행 중 DLL 교체·동적 모듈 리로드는 지원하지 않습니다.

## 다른 프로젝트 확인과 패키징

이 플러그인 폴더는 Ter 코드·에셋·설정을 포함하지 않습니다. 빈 UE 5.8 C++ 프로젝트의 `Plugins/TerInstantReplay`에 소스를 복사하고 `<ProjectName>Editor Win64 Development`를 빌드하세요. 에디터 재시작 후 플러그인·설정·내장/새 창 PIE·저장·PNG·수동 녹화·변환을 순서대로 확인합니다. 다른 프로젝트에서의 실제 빌드·PIE는 검증하지 않았습니다.

배포 패키지 생성 예시는 다음과 같습니다. 프로젝트·엔진 버전에 맞는 경로와 새 출력 폴더를 지정하세요.

```powershell
& "D:/Unreal_Project/UE_5.8/Engine/Build/BatchFiles/RunUAT.bat" BuildPlugin `
  -Plugin="D:/Source/TerInstantReplay/TerInstantReplay.uplugin" `
  -Package="D:/Builds/TerInstantReplay-UE58" -TargetPlatforms=Win64 -Rocket
```

배포물의 `EngineVersion`과 실제 팀 엔진을 확인하세요. 패치 버전 간 바이너리 호환과 커스텀 엔진은 별도 빌드·로드 검증 대상입니다. 패키지 게임을 위한 Runtime 모듈은 제공하지 않습니다.
