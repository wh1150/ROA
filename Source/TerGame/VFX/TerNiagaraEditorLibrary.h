#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerNiagaraEditorLibrary.generated.h"

class UNiagaraScript;
class UNiagaraSystem;

/**
 * 에디터 전용 나이아가라 편집 도우미(사용자 2026-12-02). 에디터 Python에서 불러 이펙트를 조절한다.
 * - Stage: "EmitterSpawn" / "EmitterUpdate" / "ParticleSpawn" / "ParticleUpdate"
 * - EmitterName을 비우면 시스템의 모든 이미터에 적용한다.
 * - 결과는 문자열로 돌려준다("ok: ..." 또는 "error: ..."). 저장은 하지 않으므로 호출한 쪽에서 저장한다.
 */
UCLASS()
class TERGAME_API UTerNiagaraEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	/** Rebuild duplicated Niagara systems after renderer-only authoring changes. */
	UFUNCTION(BlueprintCallable, Category="Ter|Niagara|Editor")
	static bool RebuildNiagaraSystem(UNiagaraSystem* System);
	/** 이미터·단계별 모듈 순서, 모듈 입력의 덮어쓴 값·연결, 로컬 상수 값, 사용자 파라미터를 글로 정리한다. */
	UFUNCTION(BlueprintCallable, Category="Ter|Niagara|Editor")
	static FString DescribeNiagaraSystem(UNiagaraSystem* System);

	/** 사용자 파라미터 User.<Name>(float)을 만들거나 값을 바꾼다. */
	UFUNCTION(BlueprintCallable, Category="Ter|Niagara|Editor")
	static FString SetNiagaraUserFloat(UNiagaraSystem* System, FName Name, float Value);

	/** 사용자 파라미터 User.<Name>(vector)을 만들거나 값을 바꾼다. */
	UFUNCTION(BlueprintCallable, Category="Ter|Niagara|Editor")
	static FString SetNiagaraUserVector(UNiagaraSystem* System, FName Name, FVector Value);

	/** 모듈 스크립트를 단계의 맨 끝에 추가한다. 같은 모듈이 이미 있으면 추가하지 않는다. */
	UFUNCTION(BlueprintCallable, Category="Ter|Niagara|Editor")
	static FString AddNiagaraModule(UNiagaraSystem* System, const FString& EmitterName, const FString& Stage, UNiagaraScript* Module);

	/**
	 * 모듈(또는 다이내믹 입력, 예: Multiply_Float001) 입력을 파라미터(예: User.TrailWidthScale)에 연결한다.
	 * 입력에 이미 다른 값이 연결돼 있으면 바꾸지 않는다. ModuleName은 DescribeNiagaraSystem에 나오는 이름.
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|Niagara|Editor")
	static FString LinkNiagaraModuleInput(UNiagaraSystem* System, const FString& EmitterName, const FString& Stage, const FString& ModuleName,
		const FString& InputName, FName Parameter);

	/** 모듈(또는 다이내믹 입력)의 로컬 값(DescribeNiagaraSystem의 local values, float)을 바꾼다. */
	UFUNCTION(BlueprintCallable, Category="Ter|Niagara|Editor")
	static FString SetNiagaraLocalFloat(UNiagaraSystem* System, const FString& EmitterName, const FString& Stage, const FString& ModuleName,
		const FString& InputName, float Value);

	/**
	 * 로컬 값 입력(float, vector, vector2D, 예: InitializeParticle의 Mesh Scale)을 기본 곱셈 다이내믹 입력으로 감싸
	 * "지금 값 x Parameter(float, 예: User.SizeScale)"로 만든다. 입력에 이미 다른 값이 연결돼 있으면 바꾸지 않는다.
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|Niagara|Editor")
	static FString MultiplyNiagaraModuleInput(UNiagaraSystem* System, const FString& EmitterName, const FString& Stage, const FString& ModuleName,
		const FString& InputName, FName Parameter);
#endif
};
