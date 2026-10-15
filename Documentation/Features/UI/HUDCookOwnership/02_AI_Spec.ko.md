# 설계와 복구 범위

2026-10-15 패키징 문제의 최소 복구다. C++·위젯 계층·레이아웃은 변경하지 않는다.

`UTerExperienceDefinition::Actions`는 Instanced 배열이다. Blueprint 클래스의 런타임
기본 설정을 구성하는 액션은 해당 GeneratedClass CDO의 하위 객체여야 한다.
Blueprint 에셋 자체를 Outer로 사용한 `ActivateGameplayUI`는 Cook에서 누락되고,
배열 원소가 None으로 직렬화되어 UI 활성화 경로가 조용히 생략됐다.

수정 전 백업은 Saved/Backups/HUDCookActionOwnership에 둔다.
기존 액션을 CDO로 Rename하여 참조·PolicyClass·InitialWidgets·ExtensionDataAssets·
FontPreloadSets를 보존한다. 컴파일 후 최신 CDO에서 Outer 및 설정 동일성을 검사하고 저장한다.
다른 Experience 및 사용자가 변경한 설정은 수정하지 않는다.

검증은 BP 컴파일/저장뿐 아니라 새 프로세스에서 읽은 Cook 및 별도 패키징본의
Actions 원소를 확인해야 한다. 에디터에서 정상 표시되는 것만으로 검증 완료로 보지 않는다.
검증 출력은 Saved/Logs/HUDCookOwnership-package.log 및 별도 패키징 진단 로그로 남긴다.
