# VFX 환경 공유와 변경 관리 안내

환경 하나당 DA 파일 하나를 사용한다. 맵 담당자는 **환경 수정 → Capture → DA 저장 → Publish → DA 저장**, VFX 담당자는 **ID 입력 또는 DA 선택 → Fetch → DA 저장 → Apply → 테스트 맵 저장** 순서로 작업한다. 모든 작업은 PIE를 종료한 편집 상태에서 진행한다.

## 선택 캡처와 대표 키 라이트

**Environment Capture**의 Capture Sky / Capture Weather / Capture Local Post Process / Capture Key Light 체크로 저장·적용할 항목을 선택한다. 캡처하면 체크 상태가 DA의 **Apply Sections**에 저장되어 Publish·Fetch로 함께 전달된다. 체크하지 않은 항목은 Apply 시 기존 맵 상태를 유지하며, 꺼지는 것이 아니다. 기존 DA와 이전 시트 데이터는 Sky·Weather·PP 적용, Key Light 미적용으로 읽는다.

- 지하 PP+조명: Capture Sky / Capture Weather를 끄고, Capture Local Post Process / Capture Key Light를 켠다. 배치된 UDS·UDW 연결 없이 캡처할 수 있다. 다만 현재 전송 형식 검증을 위해 로컬 UDS·UDW 플러그인 에셋은 필요하다.
- Capture Key Light를 켰으면 **Key Light Source**에 Point·Spot·Rect 중 대표 조명 하나를 연결한다. 체크박스와 액터 필드는 각각 선택 여부와 원본 지정이다.
- PP 선택 + 연결 있음: 설정과 Enabled 상태 저장. PP 선택 + 연결 없음: 설정 초기화·비활성 저장. PP 미선택: 적용 대상 PP 유지.
- Key Light 선택 + 원본 Visibility 꺼짐: 해당 종류의 설정을 저장하고, Apply 시 연결된 테스트 조명을 모두 끈다. Key Light 미선택: 테스트 조명 유지. 원본의 아웃라이너 눈 아이콘은 캡처 활성 상태 기준이 아니다.

VFXTest에는 **Movable Point·Spot·Rect Light를 하나씩** 미리 배치하고 Preview의 **Key Light Targets → Point Light Target / Spot Light Target / Rect Light Target**에 연결한다. Affects World를 켜고 액터를 숨기지 않는다. 사용하지 않는 두 조명은 컴포넌트 Visibility를 꺼둔다. Apply는 DA 종류와 일치하는 조명에 설정을 적용하고 그 조명만 켜며, 나머지 연결된 두 조명은 끈다. 선택된 종류의 대상이 없거나 잘못 연결되면 PP 등 다른 항목도 바꾸기 전에 중단한다. 도구에 연결하지 않은 조명은 건드리지 않는다.

저장하는 조명 항목: 종류·활성 상태, Intensity·Intensity Units, Light Color·색온도, Attenuation Radius, Cast Shadows, Affect Translucent Lighting, Indirect Lighting Intensity, Volumetric Scattering Intensity, Specular/Diffuse Scale, Inverse Exposure Blend, Lighting Channels. Point/Spot은 역제곱 감쇠·Falloff Exponent·Source Radius/Soft Source Radius/Length, Spot은 Inner/Outer Cone Angle, Rect는 Source Width/Height·Barn Door Angle/Length를 추가 저장한다.

조명의 위치·회전·Mobility, 베이크된 조명, IES·Light Function·Rect Source Texture 및 기타 조명 고급 설정은 공유하지 않는다. 선택된 테스트 조명의 IES·Light Function·Rect Source Texture는 적용 시 비워 대표 조명 설정과 섞이지 않게 한다. 테스트 조명 위치·회전은 테스트 맵에서 직접 유지한다. 실제 맵의 여러 조명·차폐·간접광 전체 재현은 아니므로 최종 VFX 확인은 실제 전투 맵에서도 한다.

Google 전송 schema 1에 선택 항목과 조명 필드를 추가했으므로 **현재 Apps Script 재배포는 필요 없다.** 기존 데이터도 수신할 수 있다. 다만 팀원 모두 새 Unreal 코드를 받아 빌드한 뒤 새 프리셋을 사용해야 한다. 이전 클라이언트는 새 필드를 해석하지 못한다. 승인 수치표는 운영 기준이며 자동 제한은 이번에도 추가하지 않는다.

2026-11-04 대표 조명 확장 검증: 정식 DLL 빌드·에디터 재시작 후 Capture / KeyLight / Codec 테스트 3개 통과(오류·경고 0), 실제 UE 스냅샷으로 Apps Script 로컬 계약 검사 18개 통과. UDS·UDW 없는 실제 Capture 버튼 경로, 조명 종류 전환·꺼짐·미적용, 위치·회전 보존, 잘못된 대상의 변경 전 거부, 구형 스냅샷 읽기, 확장된 DA 한 파일 저장·재로드를 확인했다. 이번 확장의 Google 실제 서버 Publish/Fetch는 별도로 재실행하지 않았다. L_VFXTest에는 VFX/KeyLightTargets의 Movable 세 조명을 배치·연결하고 모두 비활성 상태로 저장했으며 재로드 후 연결·꺼짐 상태를 확인했다.

대상: [Ter 환경 시트](https://docs.google.com/spreadsheets/d/1Y1DVQX1qVgXntGCWQ1jFNpdLb1UwiDezpP6CltzHLjA/edit).

## Google 계정에서 한 번 설정

시트 관리자가 한 번 배포하며, 이미 배포된 웹 앱은 팀이 함께 사용한다. 각 사용자가 새 Apps Script를 배포할 필요는 없다.

1. 시트에서 **확장 프로그램 → Apps Script**를 연다.
2. 기본 코드를 이 폴더의 `Code.gs` 내용으로 교체하고 저장한다.
3. 상단 함수 목록에서 **setupEnvironmentSync**를 선택해 실행한다. Google이 요청하는 시트 접근 권한을 승인한다.
4. 시트에 **EnvironmentProfiles** 탭이 생성됐는지 확인한다. 열과 데이터는 자동 관리하므로 수동 편집하지 않는다.
5. Apps Script의 **프로젝트 설정 → 스크립트 속성**에서 `ACCESS_TOKEN` 값을 복사한다. 이 값은 채팅이나 Git에 올리지 않는다.
6. **배포 → 새 배포 → 유형: 웹 앱**을 선택한다. 실행 사용자는 **나**, 액세스 사용자는 **모든 사용자**로 설정하고 배포한다. 이 공개 엔드포인트는 요청 본문의 ACCESS_TOKEN을 검사한다. 시트 자체를 공개할 필요는 없다. 조직 정책상 모든 사용자 배포가 불가능하다면 다른 인증 방식이 필요하다.
7. 배포된 **웹 앱 URL(`/exec`로 끝나는 주소)**을 복사한다. `/dev` 테스트 URL은 사용하지 않는다.

## Unreal 설정

1. **Editor Preferences → Plugins → VFX Environment Sheets**에서 Web App URL과 Access Token을 입력한다.
2. 이 값은 사용자별 `Saved/Config`에 저장된다. DA나 프로젝트 기본 Config에는 넣지 않는다.
3. `L_VFXTest`의 **VFX_EnvironmentPreview**를 선택한다.
4. Profile을 선택하고 다음 버튼을 사용한다.

| 버튼 | 동작 |
|---|---|
| Capture Actors To Profile | 지정한 맵 액터의 환경을 DA로 캡처. Profile이 비어 있으면 New Profile ID로 새 DA 생성 |
| Publish Profile To Sheet | 선택한 DA와 실제 UDS·UDW Configuration 값을 새 버전으로 등록 |
| Fetch Profile From Sheet | 선택한 DA를 최신화. Profile이 비어 있으면 New Profile ID로 기존 DA를 찾거나 새 DA 생성. 맵에는 아직 적용하지 않음 |
| Apply Selected Profile | 선택한 로컬 DA를 맵 환경에 적용 |

Profile ID 예시는 `CH1.BossRoom`, `CH1.SubwayInterior`, `CH1.Surface`다. 서로 다른 PC에서도 같은 ID와 같은 UDS 버전을 사용한다.

파일 이름과 ID를 구분한다. `DA_Test`의 Sheet Profile ID가 `Test`라면 Fetch할 때 `Test`를 입력한다. Profile이 선택되어 있으면 그 DA의 ID를 사용하고 New Profile ID는 사용하지 않는다. 다른 환경을 새로 받거나 캡처할 때는 Profile을 먼저 비운다.

환경 하나당 **프로필 DA 파일 하나**를 사용한다. UDS·UDW 설정은 프로필 안의 SkyConfiguration/WeatherConfiguration 내부 객체로 저장되고, PP도 프로필에 포함된다. 예를 들어 `DA_CH1_Surface.uasset` 하나만 생성·저장·공유하면 된다. 별도 Sky/Weather DA나 Captured/Downloaded 폴더는 만들지 않는다. 캡처와 받아오기는 이 내부 설정을 갱신한다. 다른 PC/브랜치에서도 동일한 프로필 경로와 이름을 사용한다. 같은 파일을 양쪽 브랜치에서 수정하면 일반적인 바이너리 에셋 충돌은 발생할 수 있다.

2026-11-04 단일 파일 검증: 정식 빌드 후 캡처/코덱 테스트 2개(오류·경고 0), Apps Script 검증 18개 통과. 캡처 → 수신 → 재캡처 시 내부 객체를 재사용하며 외부 Sky/Weather 에셋을 만들지 않는다. 실제 .uasset 하나를 Saved에 저장하고 디스크에서 재로드해 모든 Sky/Weather/PP 값과 버전·시각을 확인했다. DA 복제 시 내부 설정도 독립적으로 복제되며, 내장 설정을 참조하는 UDS 액터가 있는 맵의 저장도 검증했다. 이 검증 당시 Profiles 폴더를 수동 테스트용으로 비웠으며, 이후 첫 Fetch 검증으로 DA를 다시 생성했다.

받아오기는 프로필의 로컬 설정을 시트의 값으로 교체한다. 보관해야 하는 미등록 변경은 받기 전에 게시하거나 별도로 백업한다. 받은 뒤 프로필 DA 하나를 저장한다. 머티리얼·텍스처 등 참조 에셋의 실제 파일은 Git 등으로 미리 받아야 한다.

## 맵 담당자: 현재 맵 환경 캡처와 등록

CH1 지상은 `Ch1_P`의 **VFX/EnvironmentCapture → VFX_EnvironmentCapture_Surface**에 UDS/UDW가 연결되어 있다. 기존 환경은 Profile에 해당 DA를 선택해 갱신한다. 새 환경은 Profile을 비운 상태에서 New Profile ID를 입력하고 캡처한다. 시트의 기존 등록 기록은 유지되므로 같은 ID를 재등록하면 다음 버전으로 기록된다.

초기화 당시 정식 빌드, 캡처/코덱 테스트 2개(오류·경고 0), Apps Script 검증 18개를 통과했고 Profiles의 DA 파일/레지스트리 에셋 0개를 확인했다. 현재 파일 개수를 의미하지 않는 과거 검증 기록이다. 백업은 `Saved/VFXEnvironmentSheets/Backups/ProfileReset_20261104_101254`에 있다.

1. 실제 맵을 열고 **Ter VFX Environment Preview** 액터를 배치한다. 구역별로 하나씩 두고 지상/지하철/보스방 등으로 이름을 붙이면 연결을 유지할 수 있다.
2. **Environment Capture**에서 **Capture Sky Actor**에 해당 맵의 UDS, **Capture Weather Actor**에 UDW를 지정한다. 캡처 연결은 소프트 참조라 서로 다른 서브레벨의 액터를 지정할 수 있다. 캡처할 때 해당 서브레벨이 로드되어 있어야 한다.
3. **Capture Post Process Volume**에는 저장할 PP 볼륨 하나를 지정한다. 지상처럼 별도 로컬 PP가 없으면 비워둔다. Environment Targets는 테스트 맵에 적용할 대상이며 캡처 입력과 별개다.
4. 기존 환경을 갱신하려면 **Profile**에 대상 DA를 지정한다. 새 환경이면 Profile을 비우고 **New Profile ID**에 `CH1.Rooftop`처럼 고유 ID를 입력한다. 영문/숫자/점/밑줄/하이픈만 사용하며 최대 80자다.
5. **Capture Actors To Profile**을 누른다. 새 DA는 `/Game/Ter/VFX/Environment/Profiles/DA_<ID>`에 생성되며, 파일 이름의 점과 하이픈은 밑줄로 바뀐다. 같은 이름이 이미 있으면 암묵적으로 덮어쓰지 않으므로 기존 Profile을 직접 선택한다.
6. **Status**의 캡처 성공을 확인하고, 프로필 DA 하나를 저장한다. 내부 Sky/Weather와 PP도 함께 저장된다. 액터 연결을 유지하려면 캡처 액터가 있는 맵도 저장한다.
7. **Publish Profile To Sheet**를 누르고 **Sheet Status**에서 등록 버전을 확인한다. 등록 후 프로필 DA를 저장한다.

캡처 기준은 **선택한 항목에 명시적으로 지정한 UDS·UDW·PP·대표 조명 액터**다. 캡처 액터의 위치로 PP를 자동 선택하거나 여러 PP를 합산하지 않는다. PP의 설정·override·활성 여부·우선순위·가중치를 저장하며 볼륨의 공간 경계는 저장하지 않는다. PP 캡처를 선택한 상태의 미지정 PP는 이전 PP 설정까지 지우고 비활성화한다. UDS·UDW가 관리하는 태양광/스카이라이트 설정 및 선택한 대표 조명 설정은 포함하고, 다른 개별 조명·맵 구조·카메라별 PP는 포함하지 않는다.

캡처는 원본 UDS·UDW·PP를 변경하지 않고 프로필 내부 Sky/Weather 설정을 생성/갱신한다. 새 캡처는 아직 게시된 상태가 아니므로 로컬 Revision/UpdatedAt을 지운다. 시트 등록·맵 적용은 각각 별도 버튼이며 캡처가 자동으로 실행하지 않는다. PIE 중이거나 시트 요청 중이면 캡처를 거부한다.

## VFX 담당자: 최신 환경 받아오기

1. `L_VFXTest`의 **VFX_EnvironmentPreview**를 선택한다.
2. 이미 DA가 있으면 **Profile**에 선택한다. DA가 없으면 **Profile을 비우고 New Profile ID**에 관리자가 등록한 ID를 입력한다. 캡처용 UDS/UDW/PP 연결은 Fetch에 필요하지 않다.
3. **Fetch Profile From Sheet** → 성공 상태와 Revision 확인 → 프로필 DA 하나 저장.
4. **Apply Selected Profile**로 테스트 맵에 적용한다. 상태를 유지하려면 테스트 맵도 저장한다.

Apply 전에 **Environment Targets**를 확인한다. **Sky Actor**에는 테스트 맵의 UDS, **Weather Actor**에는 UDW, **Local Post Process Volume**에는 미리보기 PP 볼륨을 연결한다. DA의 Apply Sections에서 선택한 항목만 대상 연결이 필요하다. PP 적용을 선택했고 비활성으로 저장된 프리셋은 연결된 테스트 PP를 비활성화한다. 테스트 PP는 Unbound로 적용된다. Capture로 시작하는 입력은 원본에서 읽을 대상이며 Environment Targets와 별개다.

첫 Fetch도 시트에서 DA를 생성할 수 있으므로 프로필 .uasset을 먼저 전달받을 필요는 없다. 새 DA는 `/Game/Ter/VFX/Environment/Profiles/DA_<ID>`에 생성되어 Profile에 자동 연결되며, 같은 ID의 기존 DA가 있으면 재사용한다. 점/하이픈을 밑줄로 바꾼 파일 이름이 다른 ID와 충돌하면 덮어쓰지 않고 거부한다. 서버 오류나 버전/클래스/배열 구조/참조 검증 실패 시 새 DA를 만들지 않는다.

2026-11-04 첫 Fetch 검증: 실제 VFXTest에서 Profile 및 캡처용 액터 연결 없이 `CH1.Surface` ID만 입력해 시트 버전 3을 수신했다. 단일 DA 자동 생성·Profile 자동 연결·반복 수신 시 기존 DA 재사용을 확인하고 저장했다. 사용자가 만든 `DA_Test`는 보존했다. 정식 DLL 빌드 및 재시작 후 캡처/코덱 테스트 2개(오류 0), Apps Script 검증 18개가 통과했다. 최종 캡처 테스트 실행 중 에디터의 별도 Google 연결 검사 타임아웃 경고 1건이 수집됐다. 잘못된 JSON/UDS 버전/클래스/배열 구조는 새 패키지 생성 전에 거부하고 파일 이름 충돌 시 기존 설정과 버전을 유지한다.

프로젝트의 UDS/UDW와 머티리얼·텍스처 등 참조 에셋은 로컬에 있어야 한다. 최초 수신은 로컬 UDS 클래스 기본값과 설치 버전 정보로 스키마를 검증한다. 프로필 설정은 첫 수신부터 시트로 공유할 수 있지만 참조하는 실제 에셋 파일은 Git 등으로 별도 공유한다.

## DA 포함 항목과 제외 항목

| 구분 | 범위 |
|---|---|
| 포함: 식별 정보 | 환경 ID, 마지막 등록·수신 버전, 해당 버전의 UTC 등록 시각 |
| 포함: UDS | 시간대·하늘·대기·구름, UDS가 관리하는 높이·볼륨 안개와 태양·달·스카이라이트 관련 구성 |
| 포함: UDW | 날씨·비·눈·바람·번개·젖음 등 UDW 구성과 관련 에셋 참조 |
| 포함: 지정한 PP 하나 | 노출·블룸·색보정·PP 색수차 등 설정과 Override 체크, 활성 여부·Priority·Blend Weight·Blendable 참조 |
| 포함: 대표 키 라이트 | 선택한 Point/Spot/Rect 하나의 위에 명시한 설정과 종류·활성 상태 |
| 제외: 별도 환경 액터 | 대표 키 라이트 외 개별 조명, 별도 Exponential Height Fog·Local Fog Volume·안개 Niagara·볼륨 머티리얼 액터의 배치와 상태 |
| 제외: 공간과 합성 결과 | 지형·건물·라이트맵, PP 위치·크기·Blend Radius·경계, 여러 PP·카메라가 합쳐진 최종 화면 |
| 제외: 런타임과 UI | HUD 블러·색수차·AA, 카메라 자체 PP, 대시·피격 화면 효과, 현재 재생 중인 입자·날씨의 프레임 상태 |
| 제외: 외부 설정과 파일 | 별도로 변경한 MPC/MID 파라미터 상태, 프로젝트 렌더링·콘솔 변수·품질 설정, 머티리얼·텍스처·커브 파일 자체와 편집 내용 |

지정한 PP의 색수차는 포함하고 HUD·카메라의 별도 색수차는 제외한다. 제외된 효과가 실제 플레이에서 꺼지는 것은 아니다. PP는 DA에 설정과 Override가 저장되고, 시트에는 활성 Override 값과 Blendable 정보가 전달된다.

UDS·UDW가 생성한 HeightFog나 조명 컴포넌트를 직접 수정하기보다 UDS·UDW의 노출된 설정을 수정한다. 생성 컴포넌트에 직접 바꾼 값까지 캡처된다고 가정하지 않는다.

## VFX 환경 변경 운영 기준 제안

아래는 **Ter 팀의 초기 합의안**이다. Unreal 공식 상한이나 모든 VFX에 안전한 수치가 아니다. 맵과 VFX 담당자가 대표 효과를 확인한 뒤 승인한 DA 버전을 구역별 **기준값 B0**로 기록한다. 새로운 구역은 B0 승인 전까지 아래 범위가 자동 승인되는 것이 아니다.

**B0 대비 허용 범위 안에서만 단독 수정하고, 범위를 넘거나 고정 항목을 바꾸려면 VFX 확인 후 정식 환경에 등록한다.** 범위는 직전 값이 아닌 승인 버전 대비 누적 변화다. B0가 0이거나 꺼져 있으면 신규 활성화 변경으로 검토한다. 범위 안이어도 전투 효과의 시인성·색 의미가 무너지면 승인하지 않는다.

| 항목 | 단독 수정 허용 범위 제안 | 함께 고정할 조건 |
|---|---|---|
| 노출 보정 | B0 대비 ±0.25 EV | UDS/PP/카메라 각각을 따로 허용하지 않고 최종 기여를 확인. 구역별 노출 관리 주체를 정함 |
| 노출 방식·적응 | Metering Mode, EV100 Min/Max, 보정 커브·마스크, 적응 속도, Local Exposure 고정 | 자동/수동 전환·Exposure Override 추가는 공동 검토 |
| Bloom Intensity | 0.8 × B0 ~ 1.2 × B0 | 방식·Threshold·Dirt Mask·관련 커브 고정 |
| Global Saturation / Contrast / Gamma / Gain | 활성 각 성분을 0.95 × B0 ~ 1.05 × B0 | 색 채널별 극단적 보정 금지. Offset·LUT 에셋·강도 고정 |
| White Balance | Temperature는 B0 ±250 K, Tint는 B0 ±0.01 | 방식·활성 상태 고정 |
| UDS Base Fog Density | 0.8 × B0 ~ 1.2 × B0 | Scale Fog Density·소광·날씨/실내 배율·높이 분포·색·시작 거리 고정. 안개 계수를 동시에 올리지 않음 |
| Volumetric Fog | 활성 상태·방식·Extinction·Scattering·View Distance 고정 | 안개 방식 전환·추가·겹침도 공동 검토 |
| UDS Sun / Sky Light Intensity | 각각 0.9 × B0 ~ 1.1 × B0 | 색·색온도·각도·시간대·물리 단위 모드 고정. 개별 조명은 별도 검토 |
| 시간대·날씨 | 승인된 시작 상태·변화 범위 고정 | 다른 시간대·폭우·폭설·짙은 안개는 별도 ID로 승인. 동적 환경은 전체 변화 범위를 검증 |
| 필름·렌더링 방식 | Film Slope/Toe/Shoulder/Clip, GI·반사 방식, 주요 품질 설정 고정 | 프로젝트 공통 룩 변경으로 취급 |
| 맵 PP 색수차·모션블러·DOF | 신규 전투 환경은 0/Off로 시작. 기존 환경은 B0 고정 | 일시적인 전투·HUD 효과는 각각의 담당 시스템에서 관리 |
| PP 구성 | Enable·Override·Priority·Blend Weight·Unbound와 추가 PP 구성 고정 | 같은 숫자라도 구성 변경으로 최종 적용 결과가 달라질 수 있음 |

**이 운영 범위는 현재 도구가 자동 차단하지 않는다.** 데이터 형식·참조 검증과 비주얼 승인 기준은 별개다. 실험은 `.Review` 같은 별도 ID에 Publish하고 확인 후 정식 환경에 반영한다. 디자인상 큰 변화가 필요하면 공동 검토로 새 B0를 승인한다.

### CH1 저장 UDS 설정에서 확인한 수치

2026-11-04 `Ch1_External` UDS 액터에서 읽은 작성값이다. 최종 카메라 합성값이나 승인 완료된 B0를 의미하지 않는다. 생성 컴포넌트의 결과값은 날씨·시간대 등에 따라 다를 수 있다.

| UDS 설정 | 확인 값 | 이 값을 B0로 승인할 경우의 예시 |
|---|---|---|
| Base Fog Density | 0.03744 | 0.029952 ~ 0.044928 |
| Scale Fog Density | 0.812003 | 고정 |
| Volumetric Fog Extinction | 0.96 | 고정 |
| Fog Density Daytime / Nighttime Multiplier | 각각 1.0 | 고정 |
| Fog Density Multiplier in Interior | 1.0 | 고정 |
| Exposure Bias Day / Dawn/Dusk / Night / Cloudy / Foggy / Interior | 각각 0.0 | 관리 주체를 정한 뒤 총 보정 기준으로 ±0.25 EV 검토 |
| Sun Light Intensity | 5.0 | 4.5 ~ 5.5. UDS 설정값이며 lux 환산값이 아님 |
| Sky Light Intensity | 0.1 | 0.09 ~ 0.11 |

현재 UDS는 Histogram 노출·보정 커브 사용·Exposure Brightness Range -10 ~ 20으로 저장되어 있다. 이 넓은 범위를 VFX의 허용 범위로 승인한 것은 아니다. 구역 PP·카메라와 함께 실제 자동 노출을 확인하고 B0를 정한다. 색 비교 안정성이 우선인 새 구역은 고정 노출 또는 구역별 자동 노출 범위 폭 2 EV 이내로 시작해볼 수 있으나, 실내·실외 이동의 가독성을 검증한 뒤 확정한다. 기존 맵 값을 일괄 변경하지 않는다.

### 승인과 변경 기록

1. 구역별 대표 카메라와 근거리·주 전투 거리·최대 교전 거리를 정하고 해상도·품질·노출 조건을 맞춘다. 에디터 고정 EV 오버라이드 화면을 자동 노출 플레이 화면과 직접 비교하지 않는다.
2. 빨강·초록·파랑 기준 효과, 밝은 폭발/펀치, 낮은 밝기의 증기·연기, 공격 예고·피격 효과를 확인한다. 백색 번짐·핵심 색 구분·바닥 분리·안개 뒤 실루엣을 본다.
3. 우선 HUD·대시·피격 화면 효과를 배제해 환경을 비교하고, 실제 플레이에서는 그 효과를 포함해 확인한다. 노출 적응 전후와 승인된 날씨·시간 변화의 극단값도 확인한다.
4. 노출 → 안개 → 색보정 → 블룸 순서로 한 범주씩 바꾼다. 안개를 과하게 올린 뒤 VFX 밝기나 노출을 올려 보상하지 않는다.
5. 승인한 환경 ID·버전을 B0로 기록한다. Baseline 정보는 현재 DA의 자동 필드가 아니므로 아래 기록표로 관리한다.

| 환경 ID | 기준 버전 B0 | 변경 항목과 이전/이후 값 | 판정 | 대표 효과 확인 | 확인자·날짜 |
|---|---|---|---|---|---|
| CH1.Surface | 승인 시 기록 | 예: Fog Density 0.03744 → 0.041 | 범위 내 / 공동 검토 필요 | 예고·피격·폭발·증기 | 기록 |

지형·개별 조명·카메라·품질이 다르면 같은 DA라도 완전히 같은 화면을 보장하지 않는다. 최종 확인은 실제 전투 맵에서도 진행한다.

### 팀 전달 문구

> VFX 제작에 사용하는 환경은 구역별 승인 DA 버전을 기준으로 관리합니다. 승인 후에는 노출·블룸·안개·색보정을 허용 범위 안에서만 수정하고, 범위를 넘는 변경이나 PP·톤매퍼·안개 방식 변경은 VFX 확인 후 정식 환경에 반영해주세요. 기준은 직전 값이 아니라 승인 버전 대비 누적 변화입니다. 범위 안이어도 핵심 전투 효과의 시인성이 떨어지면 함께 조정합니다. 환경 수정 후에는 Capture와 Publish를 진행하고 환경 ID·버전을 공유해주세요.

### 기술적 근거

- 노출 보정은 EV 단위의 로그 변화다. +0.25 EV는 톤매핑 전 노출 배율 약 1.19배, +0.5 EV는 약 1.41배다. 최종 화면이 같은 비율로 변한다는 뜻은 아니다. [Epic Auto Exposure](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine)
- 안개는 밀도·소광·산란·거리·빛이 함께 작용해 모든 맵에 통하는 단일 밀도 상한을 정하기 어렵다. [Epic Volumetric Fog](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-fog-in-unreal-engine)
- 밝은 Emissive는 톤매핑을 거치며 백색에 가까워질 수 있다. Epic은 Film 설정을 장면마다 바꾸기보다 프로젝트 공통 룩으로 유지하도록 권고한다. 위 팀 수치표는 별도의 운영 제안이다. [Epic Color Grading and Filmic Tonemapper](https://dev.epicgames.com/documentation/en-us/unreal-engine/color-grading-and-the-filmic-tonemapper-in-unreal-engine)
- PP는 우선순위·가중치·공간 경계와 카메라가 합쳐져 적용된다. [Epic Post Process Effects](https://dev.epicgames.com/documentation/en-us/unreal-engine/post-process-effects-in-unreal-engine)

## 전송 방식과 검증

- 자동 폴링·Tick 동기화는 없으며 버튼 요청만 실행한다.
- 계정 인증은 Apps Script가 시트 소유자로 실행하는 방식이고, Unreal은 별도 요청 토큰을 사용한다.
- 시트에는 Profile ID·버전·UTC 시각·UDS 버전과 설정 스냅샷이 저장된다. 스냅샷은 긴 셀·유니코드·수식 오해석 문제를 피하기 위해 Base64 조각으로 저장한다.
- 원본 DA는 Unreal에서 편집한다. 시트는 게시/전달 저장소다.
- 클래스·스키마·UDS 버전·필드·참조 에셋·PP·키 라이트 값을 검증한 다음에만 로컬 에셋을 변경한다. 조명은 지정한 대표 하나의 설정만 전송하며 맵 구조와 배치는 전송하지 않는다.
- 선택적 플러그인의 `/Script/...` 소프트 클래스 참조는 미로드 상태도 보존한다. 예를 들어 UDS의 기본 Water 클래스 목록 때문에 Water 플러그인을 활성화할 필요는 없다.
- Apps Script 코드 수정 후에는 **배포 관리 → 수정 → 새 버전**으로 배포해야 실행 코드에 반영된다.

로컬 검증 명령:

```text
Automation RunTests Ter.VFX.EnvironmentSheets.Codec
Automation RunTests Ter.VFX.EnvironmentSheets.Capture
node Tools/VFXEnvironmentSheets/test-script.cjs Saved/VFXEnvironmentSheets/codec-fixture.json
```

로컬 검증은 Google 실제 통신 성공을 의미하지 않는다. 배포 후 Publish → 로컬 DA 수치 변경 → Fetch → Apply 순서로 최종 확인한다.

2026-11-03 실제 통신 검증: `CH1.Surface` 버전 1을 등록하고 다시 받아왔다. 임시 변경한 PP Priority가 서버 값으로 복원됐고, 수신한 Sky/Weather Configuration의 전송 대상 필드가 각각 원본 24개 필드와 모두 일치했다. 받은 프로필은 L_VFXTest에 적용했다. CH1 지상에는 별도 로컬 PP가 없어 이 프로필은 로컬 PP를 비활성화한다. 수정본 정식 DLL 빌드 후 에디터를 재시작해 같은 프로필 수신에 다시 성공했고, UE 코덱 테스트(오류·경고 0)와 Apps Script 로컬 검증 18개도 통과했다.

UE Curl이 Apps Script 응답 리다이렉트에 POST의 Content-Length를 유지해 HTTP 400을 반환할 경우, Google의 응답 전용 URL을 새 GET으로 읽는다. 등록 POST를 반복하지 않으므로 이 복구 과정이 중복 버전을 만들지 않는다. 토큰이나 요청 본문은 응답용 GET에 전달하지 않는다.

2026-11-03 캡처 기능 검증: 정식 DLL 빌드 후 Capture/Codec 자동화 테스트 2개가 통과했다. Capture 실행 중 에디터의 별도 `google.com/generate_204` 연결 검사 타임아웃 경고 1건이 수집됐으며 테스트 오류는 0이다. CH1 실제 UDS/UDW를 캡처해 `CH1.Surface` 버전 3으로 등록했고, VFXTest에서 받아온 Sky/Weather 필드 각각 24개가 캡처본과 일치했다. 서브레벨 간 소프트 참조를 포함한 Ch1_P 저장과 L_VFXTest 적용/저장을 확인했다. 새 DA 생성, 반복 캡처 시 배열 비누적/에셋 재사용, PP 미지정 시 초기화, 미로드 PP 및 잘못된 입력 거부도 자동화 테스트로 확인했다.

2026-11-03 검증: 정식 DLL 빌드 및 재시작 후 UE 코덱 테스트 통과(오류·경고 0). 실제 지하철 스냅샷의 설정·소수점·고정 배열 왕복, 잘못된 스키마/UDS 버전/필드 거부, 수신 DA 생성·재사용, 공유 원본 보존을 확인했다. 같은 UE 스냅샷을 사용한 Apps Script 로컬 계약 검증 18개도 통과했다.
