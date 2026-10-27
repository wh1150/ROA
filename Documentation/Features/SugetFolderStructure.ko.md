# 스겟 폴더 구조

스겟의 게임 코드와 기본 게임 에셋은 각각 아래 경로에서 관리한다.

| 구분 | 경로 |
|---|---|
| C++ 게임 코드 | `Source/TerGame/Suget/` |
| 기본 게임 에셋 | `/Game/Ter/Suget/` |
| 실제 사용하는 봇 BP | `/Game/Ter/Suget/BP_SugetBot` |

기존 `TerGame/Companion`, `TerGame/Character/Suget` 코드를 합쳤다.
클래스 이름과 모듈은 유지했으며, include 경로만 새 위치를 사용한다.
에셋의 `Ter/Companion`, `Ter/Character/Suget`도 `Ter/Suget`으로 이동했다.
`Face`, `Skeleton`, `Animation`, `StateTree`, `Scan`, `Customization`, `Prototype`,
`Tests` 등 기능별 하위 폴더는 유지한다.

`BP_Suget`은 삭제했다. 일반 맵과 Baked 맵에 있던 해당 BP의 참조는
바이저 메시와 얼굴 컴포넌트가 있는 `BP_SugetBot`으로 교체했다.
배치 액터의 위치, 회전, 스케일, 충돌 크기는 유지한다.

UI의 기존 `Ter/UI` 경로와 선택 기능인 `TerSugetCustomization` 플러그인의
모듈 경계는 유지한다. 이들이 참조하는 스겟 에셋과 헤더 경로는 함께 갱신했다.
Experience의 기능별 프리로드 목록도 새 경로 기준으로 다시 생성했다.

이전 경로의 리다이렉터는 참조를 갱신한 뒤 제거했다. 새 코드나 에셋에서
이전 경로를 사용하지 않는다. 변경 전 파일과 배치 설정, 검증 결과는
`Saved/SugetFolderMigration/`에 있다.
