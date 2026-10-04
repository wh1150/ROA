# Localization / Dialogue 2차 안정성 보완 — 2026-10-03

현재 검토에서 확인한 8개 문제를 보완했습니다. 검증은 코드, 빌드 및 헤드리스 Unreal Commandlet/Automation으로 수행합니다. Computer-Use, 데스크톱 조작, 화면 캡처는 사용하지 않습니다.

## 수정 범위

1. **공유 String Table 게시**: 단일 JSON/CSV 동기화도 등록된 다른 소스를 프로필 컨텍스트와 함께 병합합니다. 기존 소유 소스 누락, 대소문자가 다른 동일 Alias, 메모리에만 존재하거나 저장되지 않은 대상 에셋은 게시 전에 검사합니다. SyncSource의 downstream 실패도 원본/테이블을 복구합니다.
2. **비동기 설정 일관성**: 실행 시점 설정 서명과 단계별 불변 INI 복사본을 사용합니다. 실행 중 설정 변경을 감지하면 다음 게시를 중단하고 복구합니다. 같은 프로세스에서 중복 Build All과 충돌하는 저작/동기화 게시를 차단합니다.
3. **PO 동시 편집 보호**: Export는 Saved의 임시 폴더에서 수행합니다. 실제 PO의 내용과 존재 여부를 다시 확인하고 잠근 파일 핸들로 게시합니다. 복구 시 예상 출력과 다른 외부 변경은 덮어쓰지 않으며 원본 백업 위치를 오류에 표시합니다. 단계별 정확한 게시 내용을 상위 트랜잭션에 전달합니다.
4. **의도적인 Dialogue 삭제**: Delete JSON에서 선택한 소스만 경로 inventory에서 제외합니다. 다른 원본 보호는 유지하며, 삭제 실패 시 inventory를 복구합니다. 복원 후 다시 등록하면 이후 우발적인 누락을 검출합니다.
5. **포맷 타입/문화 검증**: plural/ordinal/gender/hpp와 인자 타입을 검사합니다. 문화별 필수 복수형 누락은 오류, 불필요한 형태는 경고로 처리합니다. 타입 정보를 String Table 메타데이터에 보존하고 잘못된 PO 번역은 Invalid로 표시하여 게시를 차단합니다. Dialogue 런타임도 실제 인자 타입으로 검사합니다. `{Name}`/`{name}`의 별도 타입은 JSON 배열 메타데이터로 보존합니다.
6. **Alias 대소문자 충돌**: 별도 소스의 `Ter.UI`/`Ter.ui`를 같은 테이블의 안전한 별칭으로 취급하지 않고 거부합니다.
7. **새 언어 초기화**: 기존 언어만 먼저 Import/Compile하고 이후 전체 언어 Gather/Export/Import/Compile을 수행합니다. 새 언어의 PO/LocRes를 생성하면서 기존 번역은 보존합니다. 이전에 게시된 언어의 파일 누락은 새 언어로 간주하지 않습니다.
8. **화자 이름 초기 수집**: 규칙의 기존 관례 `{SpeakerId}.DisplayName`에 해당하는 화자 텍스트를 번역 소스에 한 번 초기화합니다. 이후 저작한 이름과 다른 Dialogue가 공유하는 이름을 재컴파일에서 보존합니다.

## 적용 및 복구

- 생성 Dialogue 컴파일러 버전은 **7**입니다. 기존 생성 에셋은 원본 JSON에서 다시 컴파일해야 합니다.
- 화자 이름 초기 원문은 SpeakerId입니다. Localization의 Texts에서 실제 표시 이름으로 변경할 수 있습니다. 사용자 정의 DisplayName 키를 자동으로 변경하지 않습니다.
- 작업 전 설정/Localization 백업: `Saved/NKMLocalization/SecondAuditBaseline_20261003_195000`.
- 외부 파일 수정과 충돌한 경우 원본 복구 사본: `Saved/NKMLocalization/Recovery/<GUID>/`.
- 임시 Export PO: `Saved/NKMLocalization/StageConfigs/<GUID>/ExportedPOs/`. 실제 PO는 설정된 Target 폴더에 게시됩니다.
- 기존 사용자 변경을 보존했고 커밋하지 않았습니다.

## 실행한 검증

- UE 5.8.3 Editor 전체/수정 모듈 빌드 및 `TerGame Win64 Development` 빌드 성공.
- `Saved/NKMLocalization/SecondAuditFullTests/index.json`: **57개 성공, 실패 0, 미실행 0**. 50개는 경고 없이, 7개는 테스트 fixture의 누락 에셋/삭제·롤백 레지스트리 경고를 포함하여 성공했습니다.
- 회귀 시나리오: 프로필 CSV의 공유 테이블 병합, unsaved in-memory table 거부, Alias casing 충돌, 외부 PO 수정 보호, 중복 Build All 및 설정 변경 거부, 문화별 복수형과 타입 검사, 대소문자별 인자 메타데이터 왕복, 새로운 fr PO/LocRes 생성 및 기존 영어 번역 보존, Export 자식 실행 중 번역 수정 보존, Dialogue 삭제/복원 inventory, 화자 이름 초기 수집 및 저작 이름 보존.
- `Saved/NKMLocalization/SecondAuditDialogueCompile.log`: 실제 등록된 Dialogue 2개를 버전 7로 컴파일하고 화자 번역 원문을 초기 생성했습니다. exit 0.
- `Saved/NKMLocalization/SecondAuditBuildAll.json`: 실제 Build All 성공. 원본 2개, 텍스트 9개, String Table 3개. Import/Compile/Gather/Export/Import/Compile 6개 단계 모두 exit 0, diagnostics 없음.
- `Saved/NKMLocalization/SecondAuditRuntimeGame/index.json`: 게임 실행 환경에서 1개 성공, 실패/경고/미실행 0. 실제 ko/en 전환, 테이블 비동기 로드, compiled text 또는 원문 fallback을 확인했습니다. 새 패키지를 Cook한 결과는 아닙니다.
- 실제 `DT_Item_Common.uasset` SHA256: `452F1EC75E46467256FC92C25840380911A6FA6086F733D0AFCFB6372FCB2158`. 변경 전 검증과 동일합니다.
- 기존 `Config/DefaultEngine.ini:319`의 EOF 빈 줄 경고는 이번 변경과 무관하여 유지했습니다.

## 검증 범위의 한계

- 동시 실행 게이트는 같은 프로세스에 적용됩니다. 별도 Unreal Editor/Commandlet 프로세스 간 Target 단위 배타 잠금은 아직 없습니다.
- journal은 정상 실패/취소의 복구용이며 프로세스 강제 종료나 전원 장애 후 자동 재개를 위한 영구 journal은 아닙니다.
- PO 게시 파일 핸들 및 실행 검증은 Win64에서 수행합니다. 다른 플랫폼은 재검증이 필요합니다.
- 임의의 UI `FormatText` 호출 전체에 런타임 타입 검증을 강제하지 않습니다. Dialogue 포맷 및 Localization 게시 검증이 이번 범위입니다.
- UI 실제 클릭/레이아웃, 새 패키징 실행 검증은 이번 턴의 검증 범위에 포함하지 않습니다.
- 런타임 저장/재개 등 필수 확장은 이번 안정성 수정에 포함하지 않습니다.
