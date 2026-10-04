# Localization 파이프라인과 데이터 문구 저작

## 기본 입력 경로

| 문구 | 원본 | 스트링 테이블 관리 |
| --- | --- | --- |
| UI | 수동 String Table 또는 UI Text Migration | JSON 불필요. Unreal에서 직접 편집/저장 |
| Dialogue | Dialogue Editor의 대화 JSON → 컴파일된 Localization JSON | 기존 Dialogue 컴파일과 Build All이 동기화 |
| CSV/Google Sheets 데이터 | 저장된 DataTable의 FText | 테이블/Localization JSON/프로필 추가 생성 불필요 |
| 별도 데이터 문구 저작(선택) | 저장된 레코드 ID + Binding Profile별 원문 JSON | Data Text Authoring에서 문구 작성/동기화 |

모두 Unreal Gather → PO Export/Import → LocRes Compile로 연결됩니다. 수동 테이블은 설정의 String Table Asset Root 아래에서 하위 폴더까지 검색합니다. 원문 JSON/CSV는 Authoring Source Root에서 검색합니다. PO/LocRes는 `Content/Ter/Localization/Targets/<Target>/<Culture>/`에 저장됩니다. 폴더는 Project Settings > Game > NKM Localization에서 확인하세요.

JSON/CSV가 없어도 수동 String Table 또는 등록된 DataTable FText가 있으면 Build All을 사용할 수 있습니다. 수동 테이블과 DataTable은 동기화 대상에 넣지 않아 내용이 덮어써지지 않습니다. 현재 문구가 0개인 새 Target은 내보내기를 생략하고, 기존 번역 산출물이 있으면 경로 누락 여부를 확인하도록 중단합니다. 저장하지 않은 수동 테이블과 DataTable은 먼저 저장해야 합니다.

## CSV/Google Sheets → DataTable FText (권장)

1. 개발자는 Row의 표시용 열을 `FText`, ID/경로/내부 코드를 `FName`/`FString`으로 정의합니다.
2. 기획자는 `RowName`, 원문 열을 CSV/시트에서 관리합니다. 현재 아이템 파서는 `DisplayName`, `Description`, `HelpText`를 지원하며 기존 `RowName`, `MaxStackCount` 헤더는 유지합니다. 번역 키를 시트에 입력하지 않습니다.
3. CSV 기본 임포트 또는 GoogleSheetLoader로 갱신하고 DataTable을 저장합니다.
4. Project Settings > Game > NKM Localization > Paths > **Data Table Asset Roots**에 `/Game/...` 폴더를 등록합니다. 프로젝트 기본값은 `/Game/Ter/Item`입니다. 등록 범위는 Unreal Gather 및 Cook 설정에도 반영됩니다.
5. NKM Texts의 Refresh로 DataTable 문구를 확인합니다. 아래 읽기 전용 목록에서 원문, 식별자, 정확한 Row/필드 경로와 언어별 상태를 확인하고 경로 버튼으로 DataTable을 엽니다. 원문 수정은 시트/CSV에서 수행합니다.
6. Build All → PO 번역/Import → Build All 순서로 LocRes를 생성합니다. UI에는 Row의 FText를 그대로 전달하며 `ToString → FromString`으로 연결을 끊지 않습니다.

등록된 폴더에는 주로 DataTable을 두세요. Unreal package Gather는 폴더 안의 다른 에셋에 저장된 FText도 수집할 수 있습니다. `FString` 열은 자동 번역 대상이 아니며, 기존 프로필 JSON은 삭제/이전하지 않습니다. 같은 Row/필드를 양쪽에서 저작하면 경고를 확인하고 관리 주체를 명시적으로 선택하세요.

CSV 기본 임포트는 엔진의 결정적 키를 사용합니다. GoogleSheet 아이템 파서는 검증 완료 후보를 한 번에 적용하며 같은 Row ID의 직접/중첩 구조 FText의 기존 식별자를 보존합니다. 신규 문구에는 엔진 키 안정화를 적용하고 명시적 FText/String Table 참조를 임의로 재키잉하지 않습니다. 원문 변경 시 기존 번역은 재검토 대상입니다. 숫자·공백 등이 포함된 Unreal FText 키에는 NKM JSON의 ASCII segmented identifier 규칙을 적용하지 않습니다.

텍스트 헤더가 아예 없는 구형 시트는 기존 문구를 유지합니다. 존재하는 열의 빈 셀은 명시적 빈 원문으로 적용합니다. Row ID/필드명/테이블명 변경은 식별자 이전이 필요할 수 있습니다. 배열/Map/Set 내부 문구는 엔진의 위치 기반 키 정책에 영향을 받으므로 고정 Row 필드가 권장됩니다. GoogleSheetLoader가 로드된 에디터에서는 기본 CSV 임포트/재임포트 알림에도 기존 직접/중첩 구조 FText 키 보존을 연결합니다. 명시적인 다른 네임스페이스의 직렬화 FText 입력과 String Table 참조는 우선합니다. `CreateTableFromCSVString`을 임포터 알림 없이 직접 호출하는 커스텀 코드에는 엔진의 기본 키 안정화만 적용됩니다.

GoogleSheet 파싱 실패 시 운영 테이블은 변경하지 않습니다. 적용 후 Row 임포트 콜백 실패는 원래 행과 식별자로 되돌립니다. 이 경로는 자동 디스크 저장을 하지 않으며 성공 후 에디터에서 저장해야 합니다. 기존 저작 도구의 JSON/테이블 발행 롤백과 별개의 임포트 경계입니다.

커스텀 Target 경로를 패키지에 포함하기 위해 Setup 적용 시 `Ter/Localization/Targets/<Target>`을 UFS staging 폴더로 등록합니다. 현재는 폴더 전체를 포함하므로 PO/Archive 등도 함께 포함됩니다. LocRes만 포함하는 배포 필터는 별도 작업입니다. 현재 아이템 DataTable의 기존 숫자 데이터에 문구를 자동으로 채우지는 않습니다. 시트에 표시용 열을 추가해 재임포트하고 저장하세요.

## Data Text Authoring 사용 순서

1. GoogleSheetLoader에서 데이터를 갱신한 뒤 결과 DataTable을 저장합니다. 현재 프로젝트의 TerItemCommonSheetParser는 TargetTable에 RowName 기반 아이템 데이터를 저장합니다.
2. NKM Localization의 Data Text Authoring 버튼 또는 Tools 메뉴에서 도구를 엽니다.
3. New Profile에서 고유한 프로필명(예: ItemTexts), 저장된 DataTable, ID 필드를 선택합니다. 기본 ID는 RowName이며 FName/FString/정수 필드도 선택할 수 있습니다.
4. 문구 필드를 지정합니다. `DisplayName,Description?,HelpText?`에서 `?`는 선택 필드입니다. 생성할 JSON·테이블 경로와 키 예시를 확인하고 프로필을 만듭니다.
5. 프로필을 선택하고 왼쪽 ID를 클릭하여 오른쪽에 원문을 입력합니다. 키는 자동 생성되며 직접 편집하지 않습니다. ID 검색과 New / Needs text / Complete / Orphans 필터를 사용할 수 있습니다.
6. 미완성 작업은 Save Draft로 저장합니다. 초안은 `Saved/NKMLocalization/Drafts`에 보관하며 Gather 입력이 아닙니다. Restore Draft는 원본 JSON과 프로필이 달라졌으면 덮어쓰지 않고 거부합니다.
7. 필수 문구를 채운 뒤 Save JSON + Sync String Table을 실행합니다. 빈 선택 필드는 발행하지 않습니다. 기존 테이블이 편집 중이거나 읽기 전용이면 저장/체크아웃을 먼저 해야 합니다.
8. Build All Localization으로 PO를 만들고, 번역된 PO를 가져와 다시 Build All로 LocRes를 생성합니다.

### DataTable 원문 열 가져오기

프로필을 연 뒤 **Import Source Columns...**에서 각 번역 필드를 DataTable의 FString/FText 열에 연결합니다. 같은 이름의 열은 미리 선택하며 `(skip)`은 가져오지 않습니다. 열 연결은 이번 가져오기 창에서만 사용하고 프로필 설정을 변경하지 않습니다. FText는 현재 표시 언어가 아닌 원문을 가져옵니다.

**Fill empty text only...**는 기본 흐름으로 이미 입력한 문구를 보존합니다. **Replace existing text...**는 변경 개수를 확인한 뒤 명시적으로 덮어쓸 때 사용합니다. 두 방식 모두 비어 있는 원본 셀로 기존 문구를 삭제하지 않습니다. 레코드는 프로필의 ID 열(미지정 시 RowName)로 연결하며, 삭제된 레코드의 문구는 orphan으로 보존합니다.

가져오기는 편집 중 문서에만 적용합니다. 내용을 검토하고 Save Draft 또는 Save JSON + Sync String Table로 저장하세요. DataTable 자체는 수정하지 않습니다. 저장하지 않은 DataTable, 중복 ID, 잘못된 열 타입은 문구를 변경하기 전에 거부합니다. 현재 열 가져오기는 저장된 DataTable에 한하며 CSV/외부 시트의 문구 직접 가져오기는 포함하지 않습니다.

새 위자드 프로필은 첫 발행 전까지 초안으로 취급하므로 다른 문구의 Build All을 막지 않습니다. 발행한 테이블의 원본 JSON이 사라지면 오류로 보호합니다. 저장 전 프로필, 원문 파일, 레코드 ID가 바뀌면 다시 열거나 Refresh IDs 후 변경을 검토하세요. Refresh IDs는 기존 문구를 보존하고 새 ID에는 빈 입력란을 만듭니다. 제거된 ID의 발행 문구는 orphan으로 남기며 자동 삭제하지 않습니다.

원문 JSON은 `Saved/NKMLocalization/Migrations/<ID>/`에 백업합니다. `Source.original`은 인코딩/BOM을 포함한 원본 바이트이며, 기존 에셋은 `Saved/NKMLocalization/AuthoringAssets/<ID>/`에 별도로 백업합니다. `Publish.txt`에 파일 위치와 Pending synchronization / Rolled back / Recovery required / Committed 상태를 기록하고, 성공 시 Assets.txt에도 에셋 백업 위치를 기록합니다. 백업은 자동 정리하지 않습니다.

감지 가능한 동기화 실패 시 JSON과 에셋 파일, 메모리의 문구·메타데이터를 함께 복구합니다. 첫 발행 실패라면 그 발행에서 새로 만든 JSON/테이블만 제거합니다. 입력한 문구는 편집 세션에 남으며, 복구가 성공하면 저장 문제를 해결한 뒤 같은 창에서 재시도할 수 있습니다. 복구 중 다른 프로그램이 JSON을 바꿨다면 그 변경은 덮어쓰지 않습니다.

복구 자체가 실패하면 Save JSON + Sync 버튼을 비활성화하며 초안 저장은 가능합니다. 오류에 표시된 백업과 Publish.txt를 확인하여 파일을 명시적으로 복구하고, 에디터에 남은 테이블도 백업 내용으로 되돌린 뒤 도구를 다시 여세요. 프로세스 강제 종료/전원 차단은 자동 롤백 범위가 아닙니다. 이 경우 Pending 기록과 백업으로 수동 복구해야 합니다.

## 기존 Binding Profile과 고급 공급자

Project Settings의 Text Binding Profiles에서 기존 프로필을 설정할 수 있습니다. Authoring Source File은 Authoring Source Root 기준의 상대 JSON 파일명입니다. Record DataTable / Record Id Property로 저장된 DataTable을 선택하거나, 기존 Record Source File + Record Id Column으로 CSV ID를 읽을 수 있습니다. 기존 UObject/TMap 공급자 설정도 유지합니다. Build All은 Google Sheets를 다운로드하거나 게임 데이터 자체를 수정하지 않습니다.

신규 위자드 프로필은 ID를 안전하게 인코딩합니다. 예를 들어 ID `1001`은 키 `ItemTexts.R_1001.DisplayName`에 매칭합니다. 비 ASCII/특수 문자 ID는 UTF-8 hex 세그먼트로 변환하며 손실 치환으로 인한 충돌을 방지합니다. UI에는 원래 ID를 전달하세요. 기존 프로필은 키 호환성을 위해 자동으로 인코딩을 켜지 않습니다. 이미 사용 중인 프로필의 키 패턴/인코딩을 바꾸려면 별도의 번역 키 이전이 필요합니다.

현재 위자드는 저장된 DataTable을 중심으로 합니다. 원문 열 가져오기는 사용자가 명시적으로 실행하며 시트 네트워크 갱신은 자동 수행하지 않습니다. 소유권 변경은 아래 전용 이전 도구에서 수행합니다.

## 소유권 및 Binding Profile 키 이전

Data Text Authoring에서 **Ownership / Binding Key Migration...**을 엽니다. 운영 데이터는 자동 이전하지 않습니다. 대상 파일을 저장/체크아웃하고 **Preview → 변경 목록 확인 → Apply Migration** 순서로 실행하세요. 완료 후 저작 도구를 다시 열고 Overview를 새로 고친 뒤 Build All Localization으로 PO/LocRes를 재생성합니다.

- **Standalone → JSON-owned**: 기존 테이블을 선택하고 Authoring Source Root 기준의 새 JSON 파일명을 입력합니다. 테이블 경로·네임스페이스·키·원문·메타데이터를 유지하면서 JSON과 SourceFiles 소유권을 등록합니다. 기존 파일을 덮어쓰지 않습니다. 프로필이 연결되어 있다면 테이블의 BindingProfile/RecordId/Field 메타데이터와 필수 키가 일치해야 합니다.
- **JSON-owned → standalone**: 선택한 테이블을 소유하는 모든 구조화 JSON에서 해당 테이블만 분리합니다. 다른 테이블은 유지하고, 마지막 테이블이 제거된 JSON은 백업 후 삭제합니다. 연결된 프로필의 Authoring Source File은 비우되 런타임 키 규칙은 유지합니다. 테이블·키·PO 번역은 삭제하지 않습니다. JSON과 테이블이 동기화되지 않은 상태에서는 거부합니다.
- **Binding key migration**: 발행한 JSON 기반 프로필을 선택하고 새 `{Id}`/`{Field}` 패턴과 ID 인코딩 여부를 지정합니다. 현재 메타데이터로 식별되는 키를 이전하고 PO·Archive·Manifest에 원문이 일치하는 번역을 복사합니다. 원래 키는 기존 직접 바인딩을 보호하는 호환용 문구 사본으로 남습니다. 이 사본은 새 문구 편집을 자동 추종하는 런타임 리다이렉트가 아닙니다. 프로필 기반 조회는 새 키를 사용하며, 직접 옛 키를 참조하는 UI는 추후 명시적으로 교체하세요.

새 키 충돌, 읽기 전용 파일, 미리보기 이후 변경, 잘못된 바인딩 메타데이터는 거부합니다. 이 도구는 구조화된 Localization JSON과 유효한 현재 키를 대상으로 하며 CSV/임의 JSON 스키마 변환, 테이블 경로·네임스페이스 변경, Widget/Dialogue 에셋의 직접 참조 재작성은 하지 않습니다. JSON으로 전환할 수 없는 비 ASCII/공백 키는 먼저 별도 키 정리가 필요합니다. Dialogue 컴파일러 같은 외부 원문 생성기는 이 도구가 재설정하지 않으므로, 그런 테이블의 관리 주체를 바꾸려면 생성기 설정도 별도로 맞춰야 합니다.

`Saved/NKMLocalization/TableMigrations/<ID>/`에 원본 테이블, 원본 파일 바이트와 번호별 경로 목록, Migration.txt 상태를 기록합니다. 감지 가능한 동기화 실패 시 디스크와 메모리의 테이블·메타데이터, JSON·설정·번역 파일을 되돌립니다. 동기화 중 외부에서 바뀐 텍스트 파일은 덮어쓰지 않고 Recovery required로 보고합니다. 복구 실패/프로세스 강제 종료/전원 차단 시 백업과 상태 기록으로 명시적으로 복구한 뒤 재검사하세요.

## 런타임 UI 바인딩

기존 Resolve Bound Text / Make Bound Text Reference에 프로필명, 원래 레코드 ID, 필드명을 전달합니다. 직접 키 문자열을 조립하지 마세요. 예: `ItemTexts`, `1001`, `DisplayName`.

선택 문구는 Try Resolve Bound Text의 반환값으로 도움말/팝업 표시 여부를 결정할 수 있습니다. 테이블이 미리 로드되어 있고 키와 비어 있지 않은 원문이 있으면 true이며, 해당 언어가 미번역이면 Unreal의 원문 fallback을 사용합니다. false는 선택 문구 부재 또는 테이블 미로드 등을 뜻하며 미번역 판정 용도가 아닙니다. 기존 NKMLocalizationSubsystem의 비동기 테이블 로드 완료 후 호출하세요.
