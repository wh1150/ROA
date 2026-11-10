# Ter Instant Replay 사용 설명서

PIE로 테스트하다가 단축키 한 번으로 **방금 전 30초 영상**을 저장하는 언리얼 에디터 플러그인입니다. 버그 재현 영상을 팀에 공유하거나, 방금 일어난 일을 다시 확인할 때 씁니다.

- 대상: Unreal Engine 5.8 에디터, Windows
- 녹화 대상: PIE 화면(HUD·UI 포함). 소리는 녹음되지 않습니다.
- 필요한 것: FFmpeg(무료 영상 도구). 각자 PC에 한 번 설치합니다.

---

## 1. 설치 (처음 한 번)

1. **FFmpeg 설치**: PowerShell에서 아래 명령을 실행합니다.

   ```powershell
   winget install Gyan.FFmpeg
   ```

2. **플러그인 받기**: 플러그인은 프로젝트 저장소의 `Plugins/TerInstantReplay`에 들어 있습니다. 평소처럼 프로젝트를 pull 받으면 됩니다. 따로 받을 저장소는 없습니다.

3. **빌드 후 에디터 실행**: 에디터를 닫은 상태에서, 평소처럼 IDE로 Editor 타깃(Development / Win64)을 빌드하고 에디터를 엽니다.
   - `.uproject`를 실행했을 때 "모듈을 다시 빌드할까요?"라는 창이 뜨면 **예**를 누르세요.
   - `.uproject`를 고칠 필요는 없습니다. 플러그인은 자동으로 켜집니다.

4. **확인**: 레벨 에디터의 Play 버튼 옆에 아이콘 3개가 보이면 설치가 끝난 것입니다.

<!-- 캡처 01: 레벨 에디터 상단, Play 버튼 옆의 Ter Instant Replay 아이콘 3개(Save Replay / Manual Recording / PIE Screenshot)가 보이게. 아이콘 위에 마우스를 올려 툴팁이 보이면 더 좋음 -->
![Play 버튼 옆의 Ter Instant Replay 버튼](Images/01-toolbar-buttons.png)

FFmpeg를 설치하지 않았으면 영상 기능이 동작하지 않고 안내 알림이 뜹니다. 스크린샷은 FFmpeg 없이도 됩니다.

---

## 2. 제공 기능

| 기능 | 기본 단축키 | 툴바 버튼 | 설명 |
|---|---|---|---|
| 최근 30초 저장 | Ctrl+Alt+F8 | Save Replay | PIE 중 계속 녹화하다가, 누른 순간 기준 최근 30초를 mp4로 저장 |
| 수동 녹화 | Ctrl+Alt+F9 | Manual Recording | 누를 때 시작, 다시 누르면 정지·저장. 30초보다 긴 장면용 |
| 스크린샷 | Ctrl+Alt+F10 | PIE Screenshot | PIE 화면을 원본 해상도 PNG로 저장 |
| GIF·WebM 변환 | — | 저장 알림의 버튼 | 저장한 영상을 메신저용 GIF나 가벼운 WebM으로 변환 |
| 상황 정보 기록 | 자동 | — | 영상마다 맵, git 커밋, 플레이어 위치 등을 담은 `.json` 파일을 함께 저장 |

단축키는 PIE에서 마우스가 게임 화면에 잡혀 있을 때도 동작합니다. 단축키는 바꿀 수 있습니다(5장).

---

## 3. 기본 사용법

### 3.1 최근 30초 저장

1. PIE를 시작합니다. 녹화는 자동으로 시작됩니다. 따로 켤 필요가 없습니다.
2. 저장하고 싶은 장면이 지나가면 **Ctrl+Alt+F8**을 누르거나, 툴바의 **Save Replay**를 누릅니다.
3. 오른쪽 아래에 저장 완료 알림이 뜹니다.

<!-- 캡처 02: 저장 완료 알림. "Open folder" 링크와 Copy path / GIF / WebM 버튼이 보이게 -->
![저장 완료 알림](Images/02-save-notification.png)

알림에서 할 수 있는 일:
- **Open folder**: 저장 폴더를 엽니다.
- **Copy path**: 파일 경로를 클립보드에 복사합니다. 메신저나 이슈에 붙일 때 씁니다.
- **GIF / WebM**: 이 영상을 변환합니다(3.4).

알아 두면 좋은 점:
- 저장되는 길이는 보통 30~31초입니다. PIE를 시작한 지 30초가 안 됐으면 녹화된 만큼만 저장합니다.
- PIE 시작 직후 1~2초 동안은 저장할 내용이 없습니다.
- 저장은 연달아 두 번까지 받습니다(저장 중 1개 + 대기 1개). 그보다 빨리 누르면 `Replay save queue is full` 안내가 나오고 무시됩니다.
- 저장하는 동안에도 녹화는 계속되고, 게임이 멈추지 않습니다.
- PIE를 끝내기 직전에 누른 저장도 끝까지 완료됩니다.

### 3.2 수동 녹화

30초보다 긴 장면이나, 시작과 끝을 정해서 찍고 싶을 때 씁니다.

1. PIE 중 **Ctrl+Alt+F9**를 누르거나, 툴바의 **Manual Recording**을 누릅니다.
2. 화면 위쪽에 빨간 글씨로 녹화 중 표시가 뜹니다. 툴바 버튼도 눌린 상태가 됩니다.
3. 다시 **Ctrl+Alt+F9**를 누르면 정지하고 저장합니다.


- 최대 길이(기본 5분)가 되거나 PIE를 끝내면 자동으로 정지하고 저장합니다.
- 녹화 준비에 잠깐 시간이 걸릴 수 있으니, 중요한 동작보다 조금 먼저 켜세요.
- 수동 녹화 중에도 최근 30초 저장(Ctrl+Alt+F8)은 따로 동작합니다.
- 자동 녹화를 꺼 두어도 수동 녹화는 쓸 수 있습니다.

### 3.3 스크린샷

PIE 중 **Ctrl+Alt+F10**을 누르거나, 툴바의 **PIE Screenshot**을 누릅니다. PIE 화면이 원본 해상도 PNG로 저장됩니다. FFmpeg가 없어도, 자동 녹화를 꺼 두어도 동작합니다.

### 3.4 GIF·WebM 변환

저장 완료 알림의 **GIF** 또는 **WebM** 버튼을 누릅니다. 변환된 파일은 원본 영상 옆에 생깁니다.

| 형식 | 내용 | 용도 |
|---|---|---|
| GIF | 마지막 10초, 가로 640px, 15fps | 메신저에 바로 붙여서 보여 줄 때 |
| WebM | 영상 전체, 용량을 줄인 버전 | 용량이 작은 영상이 필요할 때 |

알림을 놓쳤다면 콘솔 명령(3.5)으로 변환할 수 있습니다. 변환은 PIE를 끝낸 뒤에도 됩니다.

### 3.5 콘솔 명령

에디터 하단의 콘솔(Cmd)에 입력합니다.

| 명령 | 하는 일 |
|---|---|
| `TerInstantReplay.Save` | 최근 30초 저장 |
| `TerInstantReplay.Record` | 수동 녹화 시작/정지 |
| `TerInstantReplay.Screenshot` | 스크린샷 |
| `TerInstantReplay.Convert gif` | 마지막으로 저장한 영상을 GIF로 변환 |
| `TerInstantReplay.Convert webm` | 마지막으로 저장한 영상을 WebM으로 변환 |
| `TerInstantReplay.Convert webm "D:/Clips/파일.mp4"` | 지정한 mp4 파일을 변환 |
| `TerInstantReplay.Status` | 녹화 상태와 통계를 Output Log에 출력 |

### 3.6 크래시 복구

에디터가 크래시하거나 작업 관리자에서 강제 종료된 뒤 **다음 에디터 시작 때 자동으로** 이전 세션의 리플레이 버퍼를 확인합니다. 자동 녹화 설정을 꺼 두어도 확인하지만, 무인 실행·자동화 테스트 중에는 시작 복구를 수행하지 않습니다. 정상 PIE 종료나 정상 에디터 종료 뒤에는 복구하지 않습니다.

- FFmpeg로 완료된 세그먼트만 저장합니다. 복구할 길이는 **크래시 세션의 버퍼 길이와 현재 Buffer Length Seconds 설정 중 짧은 쪽**을 기준으로 합니다. 실제 길이는 세그먼트 경계나 남은 데이터에 따라 달라집니다.
- 현재 저장 폴더에 `<맵>_Crash_<세션 시작 시각>_<ID>.mp4`와 같은 이름의 `.json`을 만듭니다. 세션 시작 시각은 **UTC 기준**입니다(일반 저장 파일 이름은 PC의 현지 시각이라 한국에서는 9시간 차이가 납니다). JSON의 `crash_recovered` 값은 `true`입니다. 저장 폴더를 바꿨다면 이전 폴더의 버퍼는 확인하지 않습니다.
- 성공하면 영어 복구 알림이 뜹니다. **Open folder / Copy path / GIF / WebM**으로 폴더 열기, 경로 복사, 변환을 할 수 있습니다. 실패·보존 사유도 알림으로 안내합니다.
- FFmpeg를 찾지 못하거나 복구가 실패하면 버퍼를 남겨 다음 에디터 시작 때 다시 확인합니다. FFmpeg 없음·실행 중인 녹화 프로세스·종료 취소는 복구 시도 횟수를 소모하지 않습니다.
- **복구 시도 3회 이상 또는 세션 시작 후 7일 초과**가 보존 상한입니다. 다만 FFmpeg가 있고 아직 한 번도 시도하지 않은 버퍼는 7일이 지났어도 첫 복구를 시도합니다. 살아 있거나 신원을 확인할 수 없는 녹화 프로세스의 버퍼는 보호합니다. 상한에 도달한 버퍼는 다음 시작 확인에서 알림 후 플러그인 소유 파일만 정리합니다.
- **수동 녹화는 복구하지 않습니다.** 크래시로 남은 수동 MP4는 삭제하지 않지만, 파일 마무리 전이었다면 재생되지 않을 수 있습니다.

---

## 4. 저장 위치와 파일

기본 저장 폴더는 `<프로젝트>/Saved/TerInstantReplay/`입니다. 설정에서 바꿀 수 있습니다(5장).

| 파일 | 이름 예 | 내용 |
|---|---|---|
| 최근 30초 영상 | `<맵>_<날짜_시각>_<ID>.mp4` | 저장한 영상 |
| 수동 녹화 영상 | `<맵>_Manual_<날짜_시각>_<ID>.mp4` | 수동 녹화 영상 |
| 상황 정보 | 영상과 같은 이름의 `.json` | 맵, git 커밋, 저장 시각, PIE 경과 시간, 플레이어 위치·회전, 실제 fps 등 |
| 스크린샷 | `<맵>_<날짜_시각>_<ID>.png` | PNG |
| 변환 파일 | 원본 이름의 `.gif` / `.webm` | 변환 결과 |
| `Buffer/` 폴더 | — | 녹화 중 임시 파일(약 60MB). 플러그인이 알아서 관리하므로 건드리지 마세요. |

- **버그를 공유할 때는 mp4와 같은 이름의 json을 함께 올려 주세요.** json에 어느 커밋, 어느 맵, 어느 위치였는지가 남아 있어 재현에 도움이 됩니다.
- 저장한 영상과 스크린샷은 자동으로 지워지지 않습니다. 가끔 폴더를 정리해 주세요.

---

## 5. 사용자 설정

**Edit > Editor Preferences > General > Ter Instant Replay**에서 바꿉니다.
- 설정은 PC·프로젝트별로 저장되고, 다른 팀원에게는 영향을 주지 않습니다.
- 대부분 **다음 PIE부터 적용**됩니다. 이미 실행 중인 PIE에는 반영되지 않습니다.

<!-- 캡처 04: Editor Preferences > General > Ter Instant Replay 설정 화면 전체(Replay / Video / Manual Recording / Files / FFmpeg 항목이 모두 보이게) -->
![Ter Instant Replay 설정 화면](Images/04-settings.png)

| 항목 | 기본값 | 설명 |
|---|---|---|
| **Replay** | | |
| Automatically Record Replay | 켜짐 | PIE 중 자동 녹화. 끄면 최근 30초 저장은 동작하지 않습니다. 수동 녹화·스크린샷은 계속 쓸 수 있습니다. |
| Buffer Length Seconds | 30 | 저장할 길이(초). 늘리면 디스크 임시 공간도 늘어납니다. |
| Estimated Disk Usage (decimal MB) | 약 60 | 녹화 중 임시 파일이 차지할 예상 용량. 표시 전용입니다. |
| **Video** | | |
| Output Width / Output Height | 1280 / 720 | 영상 크기. 화면 비율이 다르면 위아래나 좌우에 검은 여백이 들어갑니다. 최소 1280×720입니다. |
| Frames Per Second | 60 | 영상 fps. 최소 60입니다. 게임이 이보다 느리면 직전 장면을 반복해서 채웁니다. |
| Bitrate (Mbps) | 12 | 화질과 용량. 높이면 화질과 용량이 함께 늘어납니다. |
| Use Hardware Encoder | 켜짐 | 그래픽카드의 영상 인코더를 먼저 씁니다. 끄면 CPU로 인코딩해서 PC 부담이 커집니다. 녹화가 계속 실패할 때만 끄세요. |
| **Manual Recording** | | |
| Manual Maximum Seconds | 300 | 수동 녹화 최대 길이(초, 1~3600). 이 시간이 되면 자동 정지·저장합니다. |
| **Files** | | |
| Save Directory | 비어 있음 = `<프로젝트>/Saved/TerInstantReplay` | 저장 폴더. 공유 드라이브 등으로 바꿀 수 있습니다. |
| **FFmpeg** | | |
| Ffmpeg Path | 비어 있음 = 자동 탐지 | FFmpeg를 못 찾을 때만 `ffmpeg.exe` 위치를 직접 지정합니다. 바꾸면 바로 다시 탐지합니다. |

화질·크기·fps를 기본값보다 올리면 녹화 중 PC 부담과 용량이 커집니다. 특별한 이유가 없으면 기본값을 권장합니다.

### 5.1 단축키 바꾸기

**Edit > Editor Preferences > General > Keyboard Shortcuts**에서 `Ter Instant Replay`를 검색해 바꿉니다. 다른 프로그램(화면 녹화·오버레이 도구 등)과 단축키가 겹쳐 동작하지 않을 때 바꾸세요. 바꾼 단축키는 수동 녹화 안내 문구에도 그대로 표시됩니다.

<!-- 캡처 05: Keyboard Shortcuts에서 "Ter Instant Replay"로 검색한 결과(Save Replay / Manual Recording / PIE Screenshot 3개 항목과 현재 키) -->
![단축키 설정](Images/05-keyboard-shortcuts.png)

---

## 6. 문제 해결

| 증상 (알림 문구) | 확인할 것 |
|---|---|
| `FFmpeg is unavailable` / `FFmpeg is not ready` | 1장의 FFmpeg 설치 후 **에디터를 재시작**하세요. 그래도 안 되면 설정의 **Ffmpeg Path**에 `ffmpeg.exe`를 직접 지정합니다. |
| `Replay buffer is not recording yet.` | PIE를 막 시작했거나 **Automatically Record Replay**가 꺼져 있습니다. |
| `Replay save queue is full` | 앞의 저장 2개가 처리 중입니다. 잠시 후 다시 누르세요. |
| `Replay recording has stopped.` | 녹화 도구가 중간에 멈췄습니다. PIE를 다시 시작하세요. 반복되면 저장 폴더의 `encoder_...log` 파일을 관리자에게 전달해 주세요. |
| `All FFmpeg encoders failed.` | 이 PC에서 녹화를 시작하지 못했습니다. 저장 폴더의 `encoder_...log` 파일을 관리자에게 전달해 주세요. |
| `Previous recording is still finishing.` | 이전 수동 녹화를 저장하는 중입니다. 저장 알림이 뜬 뒤 다시 시작하세요. |
| `Start PIE before ...` | PIE 중에만 쓸 수 있는 기능입니다. |
| 단축키가 안 먹음 | 다른 프로그램과 겹칠 수 있습니다. 5.1에서 다른 키로 바꾸거나 툴바 버튼을 쓰세요. |
| 저장된 영상이 30초보다 짧음 | PIE 시작 후 30초가 지나기 전에 저장한 경우입니다. 정상입니다. |
| 수동 녹화를 멈춘 직후 최근 30초 영상 일부가 정지 화면 | 수동 녹화 파일을 마무리하는 동안 생기는 알려진 제한입니다. 보통 몇 초입니다. |
| 다른 창을 보고 있을 때도 에디터가 계속 움직임 | 녹화 중에는 에디터가 백그라운드에서도 화면을 계속 그립니다(정상). 원하지 않으면 **Automatically Record Replay**를 끄세요. |

녹화 상태를 자세히 보려면 콘솔에 `TerInstantReplay.Status`를 입력하고 Output Log를 확인하세요.

---

## 7. 업데이트

1. 에디터를 닫습니다.
2. 프로젝트 저장소를 pull 받습니다. 플러그인도 함께 갱신됩니다.
3. Editor 타깃을 다시 빌드하고 에디터를 엽니다.

---

## 8. 알려진 제한

- 소리는 녹음되지 않습니다.
- 첫 번째 로컬 PIE 화면만 녹화합니다. 멀티 PIE 창 여러 개를 동시에 녹화하지는 않습니다.
- 에디터 PIE 전용입니다. 패키지된 게임에서는 동작하지 않습니다.
- Windows 전용입니다.
- HDR은 지원하지 않습니다.
