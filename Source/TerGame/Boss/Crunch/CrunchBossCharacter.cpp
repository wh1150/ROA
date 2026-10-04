#include "Boss/Crunch/CrunchBossCharacter.h"

#include "AI/Combat/AIHurtboxComponent.h"
#include "Components/SkeletalMeshComponent.h"

ACrunchBossCharacter::ACrunchBossCharacter()
{
	// 애니메이션을 따르는 부착만 사용한다. 적중 부위는 뼈 조회 없이 박스의 Region으로 반환한다.
	auto AddHurtbox = [this](FName Name, EAIHitRegion Region, FName Socket,
		const FVector& Extent, const FVector& Offset)
	{
		UAIHurtboxComponent* Box = CreateDefaultSubobject<UAIHurtboxComponent>(Name);
		Box->Region = Region;
		Box->SetupAttachment(GetMesh(), Socket);
		Box->SetBoxExtent(Extent, false);
		Box->SetRelativeLocation(Offset);
		Hurtboxes.Add(Box);
	};
	AddHurtbox(TEXT("Hurtbox_Body"), EAIHitRegion::Body, TEXT("spine_03"), FVector(62, 42, 42), FVector(-10, 8, 0));
	AddHurtbox(TEXT("Hurtbox_Head"), EAIHitRegion::Head, TEXT("head"), FVector(22, 22, 22), FVector(12, 0, 0));
	AddHurtbox(TEXT("Hurtbox_UpperArm_L"), EAIHitRegion::LeftArm, TEXT("upperarm_l"), FVector(30, 25, 25), FVector(25, 0, 0));
	AddHurtbox(TEXT("Hurtbox_UpperArm_R"), EAIHitRegion::RightArm, TEXT("upperarm_r"), FVector(30, 25, 25), FVector(-25, 0, 0));
	AddHurtbox(TEXT("Hurtbox_Forearm_L"), EAIHitRegion::LeftArm, TEXT("lowerarm_l"), FVector(48, 31, 31), FVector(40, 0, 0));
	AddHurtbox(TEXT("Hurtbox_Forearm_R"), EAIHitRegion::RightArm, TEXT("lowerarm_r"), FVector(48, 31, 31), FVector(-40, 0, 0));
	AddHurtbox(TEXT("Hurtbox_Leg_L"), EAIHitRegion::LeftLeg, TEXT("thigh_l"), FVector(62, 24, 24), FVector(-55, 0, 0));
	AddHurtbox(TEXT("Hurtbox_Leg_R"), EAIHitRegion::RightLeg, TEXT("thigh_r"), FVector(62, 24, 24), FVector(55, 0, 0));
}
