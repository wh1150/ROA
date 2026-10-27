# AI 공유: 나르샤 사전 컴파일 설정

## 요구사항과 범위

사용자가 반복되는 UnrealEditor-NarshaMCP.lib/.exp 생성 메시지를 없애도록 요청했고,
엔진 설치 폴더 공용 Build.cs 변경 및 다른 프로젝트에도 적용되는 점을 설명한 뒤 승인받았다.
원인은 일반 로그 문구 자체가 아니라 플러그인이 실제 빌드 대상에 포함되는 경로다.
기존 규칙은 bUsePrecompiled=false와 bPrecompile=false를 명시한다.
빌드 로그에서는 NarshaMCP unity 소스 7개와 DLL 링크 작업이 실제 실행되었다.

## 적용 절차

1. 원본 Build.cs를 프로젝트 Saved 아래에 백업한다.
2. 임시로 bUsePrecompiled=false, bPrecompile=true를 설정한다.
3. TerGameEditor Win64 Development -Module=NarshaMCP -Precompile로 최신 산출물을 준비한다.
4. Win64 Development에서만 bUsePrecompiled=true가 되도록 바꾸고 bPrecompile=false로 복귀한다.
5. 일반 프로젝트 빌드를 연속 실행해 NarshaMCP 컴파일·링크 작업이 없는지 확인한다.

기존 DLL이 존재한다는 이유로 precompiled manifest까지 있다고 가정하지 않는다.
처음 조사에서는 해당 플러그인 Intermediate 아래에 .precompiled 파일이 없었다.
실제 준비 빌드 후에도 별도 .precompiled 파일은 없었으나, 이 Editor 동적 모듈은
bUsePrecompiled=true 전환 후 일반 프로젝트 빌드를 정상 통과했다.
따라서 이 구성에서 manifest 파일이 반드시 생성되어야 한다고 단정하지 않는다.
엔진 설치 디렉터리 쓰기는 승인된 범위에서 수행한다.
프로젝트 C++/BP/에셋, 외부 플러그인의 다른 기능 및 의존성 선언은 수정하지 않는다.
소스·플러그인 업데이트 후에는 산출물과 규칙의 일치를 다시 검증해야 한다.
