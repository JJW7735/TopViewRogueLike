#include "RLSynergyComponent.h"
#include "RLSynergyLibrary.h"
#include "RLRewardSubsystem.h"
#include "RLCharacter.h"
#include "RLStatComponent.h"
#include "RLHealthComponent.h"
#include "RLGameplayTags.h"
#include "RogueLikeTopView.h"
#include "TimerManager.h"

URLSynergyComponent::URLSynergyComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ARLCharacter* URLSynergyComponent::GetOwnerRLCharacter() const
{
	return Cast<ARLCharacter>(GetOwner());
}

bool URLSynergyComponent::IsPlayerOwned() const
{
	const ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	return OwnerChar && OwnerChar->TeamID == ERLTeam::Player;
}

void URLSynergyComponent::BeginPlay()
{
	Super::BeginPlay();

	// 시너지 개수는 플레이어가 고른 카드 기준이므로 적에게 붙은 컴포넌트는 아무 것도 하지 않음
	if (!IsPlayerOwned())
	{
		return;
	}

	if (URLRewardSubsystem* RewardSys = URLRewardSubsystem::GetRewardSubsystem(this))
	{
		BoundRewardSubsystem = RewardSys;
		RewardSys->OnAcquiredRewardsChanged.AddUniqueDynamic(this, &URLSynergyComponent::HandleAcquiredRewardsChanged);
	}

	// 스테이지 이동(OpenLevel)으로 새로 스폰된 경우: GameInstance에 남아 있는 개수로 바로 적용
	// (이어하기 복원 / 새 런 초기화는 OnAcquiredRewardsChanged로 다시 계산됨)
	RecalculateSynergyEffects();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(GuardRegenTimerHandle, this, &URLSynergyComponent::TickGuardRegen, FMath::Max(0.1f, GuardRegenInterval), true);
	}
}

void URLSynergyComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (URLRewardSubsystem* RewardSys = BoundRewardSubsystem.Get())
	{
		RewardSys->OnAcquiredRewardsChanged.RemoveDynamic(this, &URLSynergyComponent::HandleAcquiredRewardsChanged);
	}
	BoundRewardSubsystem.Reset();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GuardRegenTimerHandle);
	}

	if (ARLCharacter* OwnerChar = GetOwnerRLCharacter())
	{
		if (URLStatComponent* StatComp = OwnerChar->GetStatComponent())
		{
			StatComp->RemoveStatBonusEffect(SynergyStatHandle);
		}
	}
	AppliedBonuses.Reset();

	Super::EndPlay(EndPlayReason);
}

void URLSynergyComponent::HandleAcquiredRewardsChanged()
{
	RecalculateSynergyEffects();
}

void URLSynergyComponent::RecalculateSynergyEffects()
{
	ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	URLStatComponent* StatComp = OwnerChar ? OwnerChar->GetStatComponent() : nullptr;
	if (!StatComp || !IsPlayerOwned())
	{
		return;
	}
	const URLHealthComponent* HealthComp = OwnerChar->GetHealthComponent();

	const int32 MightTier = URLSynergyLibrary::GetSynergyTier(this, RLGameplayTags::Synergy_Might);
	const int32 ArcaneTier = URLSynergyLibrary::GetSynergyTier(this, RLGameplayTags::Synergy_Arcane);
	const int32 GuardTier = URLSynergyLibrary::GetSynergyTier(this, RLGameplayTags::Synergy_Guard);

	TArray<FRLStatBonus> NewBonuses;

	// 무력: 1 공격력 +10% / 2 치명타 확률 +10%p / 3 치명타 피해 +50%
	if (MightTier >= 1)
	{
		NewBonuses.Add({ ERLTargetStat::AttackPower, StatComp->GetStatBase(ERLTargetStat::AttackPower) * MightAttackPowerRatio });
	}
	if (MightTier >= 2)
	{
		NewBonuses.Add({ ERLTargetStat::CritChance, MightCritChanceBonus });
	}
	if (MightTier >= 3)
	{
		NewBonuses.Add({ ERLTargetStat::CritDamageMultiplier, MightCritDamageBonus });
	}

	// 비전: 단계별 쿨타임 감소 10 / 20 / 30%
	if (ArcaneTier >= 1 && ArcaneCooldownReductionByTier.Num() > 0)
	{
		const int32 Index = FMath::Clamp(ArcaneTier - 1, 0, ArcaneCooldownReductionByTier.Num() - 1);
		NewBonuses.Add({ ERLTargetStat::CooldownReduction, ArcaneCooldownReductionByTier[Index] });
	}

	// 수호: 1 최대 체력 +15% / 2 받는 피해 -10%p / 3 재생(TickGuardRegen)
	if (GuardTier >= 1 && HealthComp)
	{
		NewBonuses.Add({ ERLTargetStat::MaxHealth, HealthComp->GetMaxHealthBase() * GuardMaxHealthRatio });
	}
	if (GuardTier >= 2)
	{
		NewBonuses.Add({ ERLTargetStat::DamageReduction, GuardDamageReductionBonus });
	}

	// 이미 같은 보너스가 걸려 있으면 다시 걸지 않음
	const bool bSameAsApplied = SynergyStatHandle.IsValid() == (NewBonuses.Num() > 0)
		&& AppliedBonuses.Num() == NewBonuses.Num()
		&& [&]()
		{
			for (int32 i = 0; i < NewBonuses.Num(); ++i)
			{
				if (AppliedBonuses[i].TargetStat != NewBonuses[i].TargetStat || !FMath::IsNearlyEqual(AppliedBonuses[i].Value, NewBonuses[i].Value))
				{
					return false;
				}
			}
			return true;
		}();
	if (bSameAsApplied)
	{
		return;
	}

	// ★ 새 보너스를 먼저 걸고 이전 것을 제거 → 최대 체력이 잠깐이라도 내려가지 않아 현재 체력이 깎이지 않음
	FActiveGameplayEffectHandle NewHandle;
	if (NewBonuses.Num() > 0)
	{
		NewHandle = StatComp->ApplyRemovableStatBonuses(NewBonuses);
	}
	StatComp->RemoveStatBonusEffect(SynergyStatHandle);
	SynergyStatHandle = NewHandle;
	AppliedBonuses = NewBonuses;
	StatComp->NotifyStatsChanged();

	UE_LOG(LogRogueLikeTopView, Log, TEXT("[Synergy] 스탯 효과 재계산: 무력 %d / 비전 %d / 수호 %d단계 (보너스 %d개)"),
		MightTier, ArcaneTier, GuardTier, NewBonuses.Num());
}

void URLSynergyComponent::TickGuardRegen()
{
	ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	URLHealthComponent* HealthComp = OwnerChar ? OwnerChar->GetHealthComponent() : nullptr;
	if (!HealthComp || HealthComp->bIsDead || HealthComp->CurrentHealth >= HealthComp->MaxHealth)
	{
		return;
	}

	// 수호 3단계: 초당 최대 체력 1% 재생
	if (URLSynergyLibrary::GetSynergyTier(this, RLGameplayTags::Synergy_Guard) >= 3)
	{
		HealthComp->Heal(HealthComp->MaxHealth * GuardRegenRatioPerTick);
	}
}
