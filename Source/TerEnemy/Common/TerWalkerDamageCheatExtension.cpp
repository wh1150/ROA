#include "Common/TerWalkerDamageCheatExtension.h"
#include "AbilitySystemComponent.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "Character/TerMeleeWalkerCharacter.h"
#include "Character/TerSniperRifleWalkerCharacter.h"
#include "Character/TerWalkerArmorACharacter.h"
#include "Character/TerWalkerArmorBCharacter.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerWalkerDamageCheatExtension)

namespace TerWalkerDamageCheat
{
	// 화면 표시용 고정 키. 갱신할 때 같은 줄을 덮어쓴다.
	constexpr uint64 DisplayKey = 0x7E4D0A11;

	const TCHAR* const CategoryNames[] = { TEXT("Sword"), TEXT("Spear"), TEXT("AR"), TEXT("Sniper"), TEXT("Armor A"), TEXT("Armor B") };
}

#if !UE_BUILD_SHIPPING
namespace TerWalkerDamageCheatPrivate
{
	UTerWalkerDamageCheatExtension* FindExtension(UWorld* World)
	{
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		UCheatManager* Manager = Controller ? Controller->CheatManager.Get() : nullptr;
		UTerWalkerDamageCheatExtension* Extension = Manager ? Manager->FindCheatManagerExtension<UTerWalkerDamageCheatExtension>() : nullptr;
		if (!Extension && Controller)
		{
			Controller->ClientMessage(TEXT("Ter.WalkerDamage: cheat extension unavailable. Enable cheats before running this command."));
		}
		return Extension;
	}

	FAutoConsoleCommandWithWorld ToggleCommand(
		TEXT("Ter.WalkerDamage"),
		TEXT("Toggle on-screen damage dealt to the player by each walker type. Counting restarts from 0 when turned on."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UTerWalkerDamageCheatExtension* Extension = FindExtension(World)) Extension->TerWalkerDamage();
		}), ECVF_Cheat);

	FAutoConsoleCommandWithWorld ResetCommand(
		TEXT("Ter.WalkerDamage.Reset"),
		TEXT("Reset the walker damage totals to 0."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UTerWalkerDamageCheatExtension* Extension = FindExtension(World)) Extension->TerWalkerDamageReset();
		}), ECVF_Cheat);
}
#endif

void UTerWalkerDamageCheatExtension::TerWalkerDamage()
{
	APlayerController* Controller = GetPlayerController();
	if (!Controller) return;

	if (bEnabled)
	{
		bEnabled = false;
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		UnbindFromPawn();
		ClearDisplay();
		return;
	}

	bEnabled = true;
	ResetStats();
	Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	BindToPawn(Controller->GetPawn());
	RefreshDisplay();
}

void UTerWalkerDamageCheatExtension::TerWalkerDamageReset()
{
	ResetStats();
	if (bEnabled) RefreshDisplay();
}

void UTerWalkerDamageCheatExtension::BeginDestroy()
{
	UnbindFromPawn();
	Super::BeginDestroy();
}

// 공격한 Walker의 분류. 장갑형은 무기와 상관없이 장갑 A/B로 나누고, 근접은 BP 이름으로 창과 칼을 나눈다.
bool UTerWalkerDamageCheatExtension::GetCategory(const AActor* Source, ECategory& OutCategory)
{
	if (Source->IsA<ATerWalkerArmorACharacter>()) OutCategory = ECategory::ArmorA;
	else if (Source->IsA<ATerWalkerArmorBCharacter>()) OutCategory = ECategory::ArmorB;
	else if (Source->IsA<ATerAssaultRifleWalkerCharacter>()) OutCategory = ECategory::AssaultRifle;
	else if (Source->IsA<ATerSniperRifleWalkerCharacter>()) OutCategory = ECategory::Sniper;
	else if (Source->IsA<ATerMeleeWalkerCharacter>())
	{
		OutCategory = Source->GetClass()->GetName().Contains(TEXT("Spear")) ? ECategory::Spear : ECategory::Sword;
	}
	else return false;

	return true;
}

void UTerWalkerDamageCheatExtension::BindToPawn(APawn* Pawn)
{
	UnbindFromPawn();

	const ATerCharacter* Player = Cast<ATerCharacter>(Pawn);
	UTerDamageReceiverComponent* Receiver = Player ? Player->GetDamageReceiverComponent() : nullptr;
	if (!Receiver) return;

	BoundReceiver = Receiver;
	CombatResolvedHandle = Receiver->OnCombatResolved.AddUObject(this, &ThisClass::HandleCombatResolved);
}

void UTerWalkerDamageCheatExtension::UnbindFromPawn()
{
	if (UTerDamageReceiverComponent* Receiver = BoundReceiver.Get())
	{
		Receiver->OnCombatResolved.Remove(CombatResolvedHandle);
	}
	BoundReceiver.Reset();
	CombatResolvedHandle.Reset();
}

void UTerWalkerDamageCheatExtension::ResetStats()
{
	for (FDamageStats& Entry : Stats)
	{
		Entry = FDamageStats();
	}
}

// 플레이어가 다시 생성되어 폰이 바뀌면 새 폰의 피해 처리에 다시 연결한다. 누적값은 유지한다.
void UTerWalkerDamageCheatExtension::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (bEnabled) BindToPawn(NewPawn);
}

void UTerWalkerDamageCheatExtension::HandleCombatResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& HitData, const FTerDamageResolution& Resolution)
{
	if (!bEnabled || Resolution.bArmorOnly) return;

	// 회피·치트 모드 등으로 피해가 없으면 세지 않는다.
	if (Resolution.HealthDamage <= 0.f && Resolution.RegenerativeArmorDamage <= 0.f) return;

	const UAbilitySystemComponent* SourceASC = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
	const AActor* Source = SourceASC && SourceASC->GetAvatarActor() ? SourceASC->GetAvatarActor() : EffectContext.GetOriginalInstigator();
	ECategory Category;
	if (!IsValid(Source) || !GetCategory(Source, Category)) return;

	FDamageStats& Entry = Stats[static_cast<int32>(Category)];
	Entry.HealthDamage += Resolution.HealthDamage;
	Entry.ArmorDamage += Resolution.RegenerativeArmorDamage;
	++Entry.Hits;
	RefreshDisplay();
}

void UTerWalkerDamageCheatExtension::RefreshDisplay() const
{
	if (!GEngine) return;

	FDamageStats Total;
	FString Text = TEXT("[Walker Damage to Player]  Health / Armor (Hits)");
	for (int32 Index = 0; Index < static_cast<int32>(ECategory::Count); ++Index)
	{
		const FDamageStats& Entry = Stats[Index];
		Text += FString::Printf(TEXT("\n%-8s: %.1f / %.1f (%d)"), TerWalkerDamageCheat::CategoryNames[Index], Entry.HealthDamage, Entry.ArmorDamage, Entry.Hits);
		Total.HealthDamage += Entry.HealthDamage;
		Total.ArmorDamage += Entry.ArmorDamage;
		Total.Hits += Entry.Hits;
	}
	Text += FString::Printf(TEXT("\n%-8s: %.1f / %.1f (%d)"), TEXT("Total"), Total.HealthDamage, Total.ArmorDamage, Total.Hits);

	// 끌 때까지 유지되도록 표시 시간을 길게 둔다.
	GEngine->AddOnScreenDebugMessage(TerWalkerDamageCheat::DisplayKey, 1.0e6f, FColor::Orange, Text);
}

void UTerWalkerDamageCheatExtension::ClearDisplay() const
{
	if (GEngine) GEngine->RemoveOnScreenDebugMessage(TerWalkerDamageCheat::DisplayKey);
}
