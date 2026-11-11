#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerPhysicsAssetAuthoringLibrary.generated.h"

class UPhysicsAsset;
class USkeletalMesh;
class USkeletalMeshComponent;
class USkeleton;

// Python에서 Physics Asset의 바디/컨스트레인트/충돌 테이블을 직접 만든다. (SkeletalBodySetups와 ConstraintSetup은 Python에 노출되지 않는다.)
// Ellie 모듈 헤어(EllieRigLoop.py)가 꼬리 체인 + 몸통 충돌 캡슐을 매 실행마다 다시 만드는 데 쓴다.
UCLASS()
class UTerPhysicsAssetAuthoringLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// PackagePath/Name의 Physics Asset을 불러오고, 없으면 새로 만든다. Mesh가 있으면 프리뷰 메시와 메시의 Physics Asset으로 지정한다.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static UPhysicsAsset* LoadOrCreatePhysicsAsset(const FString& PackagePath, const FString& Name, USkeletalMesh* Mesh);

	// 같은 오브젝트를 유지한 채 바디, 컨스트레인트, 충돌 테이블을 비운다 (메시와 애님 블루프린트의 참조가 그대로 남는다).
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static void ResetPhysicsAsset(UPhysicsAsset* PhysicsAsset);

	// Mesh 레퍼런스 포즈 기준, 본의 컴포넌트 공간 위치. 본이 없으면 bFound=false.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static FVector GetRefPoseComponentLocation(USkeletalMesh* Mesh, FName BoneName, bool& bFound);

	// 컴포넌트 공간 선분 A-B와 반지름의 캡슐 바디를 본에 추가한다 (본 로컬로 변환). 실패하면 -1.
	// 그 본에 바디가 이미 있으면 캡슐을 하나 더 붙인다 (본 하나에 캡슐 여러 개).
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static int32 AddCapsuleBody(UPhysicsAsset* PhysicsAsset, USkeletalMesh* Mesh, FName BoneName, FVector A, FVector B,
		float Radius, bool bKinematic, float LinearDamping, float AngularDamping);

	// 컴포넌트 공간 점들의 볼록 껍질(convex) 바디를 본에 추가한다 (이미 바디가 있으면 껍질을 하나 더 붙인다). 실패하면 -1.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static int32 AddConvexBody(UPhysicsAsset* PhysicsAsset, USkeletalMesh* Mesh, FName BoneName, const TArray<FVector>& Points,
		bool bKinematic);

	// 본 바디의 선형/각 감쇠를 쓴다(볼록 껍질 바디는 AddConvexBody가 감쇠를 받지 않는다). 바디가 없으면 false.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static bool SetBodyDamping(UPhysicsAsset* PhysicsAsset, FName BoneName, float LinearDamping, float AngularDamping);

	// Child-Parent 컨스트레인트: 선형 잠금, 각도 제한(도), 레퍼런스 포즈로 향하는 SLERP 드라이브(Stiffness 0이면 끔). 실패하면 -1.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static int32 AddConstraint(UPhysicsAsset* PhysicsAsset, USkeletalMesh* Mesh, FName ChildBone, FName ParentBone,
		float Swing1, float Swing2, float Twist, float DriveStiffness, float DriveDamping);

	// 모든 바디 쌍의 충돌을 켜거나 끈다.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static void SetAllCollisions(UPhysicsAsset* PhysicsAsset, bool bEnable);

	// 두 바디(본 이름) 사이 충돌을 켜거나 끈다. 바디가 없으면 false.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static bool SetCollisionBetween(UPhysicsAsset* PhysicsAsset, FName BoneA, FName BoneB, bool bEnable);

	// RBAN 솔버 설정을 쓰고, 적용된 값을 문자열로 돌려준다. FixedTimeStep > 0이면 프레임마다 그 간격으로 서브스텝한다.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static FString SetSolverSettings(UPhysicsAsset* PhysicsAsset, int32 PositionIterations, int32 VelocityIterations,
		int32 ProjectionIterations, float CullDistance, float MaxDepenetrationVelocity, float FixedTimeStep);

	// 인덱스 맵/바운드 갱신 후 패키지를 더티로 표시한다. 바디 수를 돌려준다.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static int32 FinalizePhysicsAsset(UPhysicsAsset* PhysicsAsset);

	// 바디 요약: "bone kinematic|sim r=.. len=..", 컨스트레인트 "child->parent", 충돌이 켜진 쌍 수.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static FString DescribePhysicsAsset(UPhysicsAsset* PhysicsAsset);

	// 스켈레톤 레퍼런스 본의 부모 이름. 본이 없으면 bFound=false. 꼬리 변형의 본 접두사가 다른 부모로 이미 병합됐는지 확인할 때 쓴다.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static FName GetSkeletonBoneParent(USkeleton* Skeleton, FName BoneName, bool& bFound);

	// 에디터가 백그라운드일 때 CPU 절약(초당 약 3프레임)을 켜거나 끈다. 메모리에서만 바꾸고 저장하지 않는다. 이전 값을 돌려준다.
	// 자동 PIE 검증은 에디터 창이 앞에 없어도 실제 프레임레이트로 돌아야 물리 측정이 의미 있다.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static bool SetEditorThrottleWhenNotForeground(bool bThrottle);

	// PIE 검증: Hair의 (Stride 간격) 스킨드 정점마다, Body 표면(스킨드 정점 + 노멀)의 가장 가까운 K개 중
	// MaxDist 안에 있는 정점 기준으로 표면 아래 깊이(cm, 0 이상)의 최댓값과 그 정점의 주 본 이름을 돌려준다. 월드 공간.
	UFUNCTION(BlueprintCallable, Category="Ter|Physics", meta=(DevelopmentOnly))
	static int32 MeasureSurfacePenetration(USkeletalMeshComponent* Hair, USkeletalMeshComponent* Body, int32 HairStride,
		float MaxDist, int32 K, TArray<FName>& OutBones, TArray<float>& OutDepths, TArray<FVector>& OutPositions);
};
