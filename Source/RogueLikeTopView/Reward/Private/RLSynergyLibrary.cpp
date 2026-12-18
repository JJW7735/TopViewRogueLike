#include "RLSynergyLibrary.h"
#include "RLRewardSubsystem.h"
#include "RLCharacter.h"
#include "RLGameplayTags.h"

#define LOCTEXT_NAMESPACE "RLSynergy"

const TArray<int32>& URLSynergyLibrary::GetTierThresholdsRef()
{
	// ★ 시너지 단계 숫자는 여기 한 곳에서만 관리합니다.
	static const TArray<int32> SynergyTierThresholds = { 4, 8, 12 };
	return SynergyTierThresholds;
}

TArray<int32> URLSynergyLibrary::GetSynergyTierThresholds()
{
	return GetTierThresholdsRef();
}

int32 URLSynergyLibrary::GetSynergyMaxTier()
{
	return GetTierThresholdsRef().Num();
}

int32 URLSynergyLibrary::GetSynergyThresholdForTier(int32 Tier)
{
	const TArray<int32>& Thresholds = GetTierThresholdsRef();
	return Thresholds.IsValidIndex(Tier - 1) ? Thresholds[Tier - 1] : 0;
}

int32 URLSynergyLibrary::GetSynergyTierForCount(int32 Count)
{
	int32 Tier = 0;
	for (const int32 Threshold : GetTierThresholdsRef())
	{
		if (Count < Threshold)
		{
			break;
		}
		++Tier;
	}
	return Tier;
}

int32 URLSynergyLibrary::GetSynergyCount(const UObject* WorldContextObject, FGameplayTag SynergyTag)
{
	const URLRewardSubsystem* RewardSys = URLRewardSubsystem::GetRewardSubsystem(WorldContextObject);
	return RewardSys ? RewardSys->GetSynergyCount(SynergyTag) : 0;
}

int32 URLSynergyLibrary::GetSynergyTier(const UObject* WorldContextObject, FGameplayTag SynergyTag)
{
	return GetSynergyTierForCount(GetSynergyCount(WorldContextObject, SynergyTag));
}

int32 URLSynergyLibrary::GetSynergyTierForActor(const AActor* Actor, const FGameplayTag& SynergyTag)
{
	const ARLCharacter* Character = Cast<ARLCharacter>(Actor);
	if (!Character || Character->TeamID != ERLTeam::Player)
	{
		return 0;
	}
	return GetSynergyTier(Character, SynergyTag);
}

TArray<FGameplayTag> URLSynergyLibrary::GetAllSynergyTags()
{
	return {
		RLGameplayTags::Synergy_Fire,
		RLGameplayTags::Synergy_Ice,
		RLGameplayTags::Synergy_Lightning,
		RLGameplayTags::Synergy_Might,
		RLGameplayTags::Synergy_Arcane,
		RLGameplayTags::Synergy_Guard
	};
}

FText URLSynergyLibrary::GetSynergyDisplayName(FGameplayTag SynergyTag)
{
	if (SynergyTag == RLGameplayTags::Synergy_Fire) return LOCTEXT("Fire", "화염");
	if (SynergyTag == RLGameplayTags::Synergy_Ice) return LOCTEXT("Ice", "냉기");
	if (SynergyTag == RLGameplayTags::Synergy_Lightning) return LOCTEXT("Lightning", "번개");
	if (SynergyTag == RLGameplayTags::Synergy_Might) return LOCTEXT("Might", "무력");
	if (SynergyTag == RLGameplayTags::Synergy_Arcane) return LOCTEXT("Arcane", "비전");
	if (SynergyTag == RLGameplayTags::Synergy_Guard) return LOCTEXT("Guard", "수호");
	return FText::GetEmpty();
}

FText URLSynergyLibrary::GetSynergyTierDescription(FGameplayTag SynergyTag, int32 Tier)
{
	// 단계 효과 설명 (실제 효과: URLSynergyComponent / URLElementStatusComponent)
	if (SynergyTag == RLGameplayTags::Synergy_Fire)
	{
		switch (Tier)
		{
		case 1: return LOCTEXT("Fire1", "모든 공격 20% 확률로 화상");
		case 2: return LOCTEXT("Fire2", "화상·폭발 피해 +50%");
		case 3: return LOCTEXT("Fire3", "폭발 시 주변에 화상 전파");
		default: break;
		}
	}
	else if (SynergyTag == RLGameplayTags::Synergy_Ice)
	{
		switch (Tier)
		{
		case 1: return LOCTEXT("Ice1", "모든 공격 20% 확률로 둔화 + 약한 냉기 피해");
		case 2: return LOCTEXT("Ice2", "빙결 시간 +50%");
		case 3: return LOCTEXT("Ice3", "빙결된 적이 받는 피해 +30%");
		default: break;
		}
	}
	else if (SynergyTag == RLGameplayTags::Synergy_Lightning)
	{
		switch (Tier)
		{
		case 1: return LOCTEXT("Lightning1", "모든 공격 15% 확률로 연쇄");
		case 2: return LOCTEXT("Lightning2", "연쇄 대상 +1");
		case 3: return LOCTEXT("Lightning3", "연쇄 피해 2배");
		default: break;
		}
	}
	else if (SynergyTag == RLGameplayTags::Synergy_Might)
	{
		switch (Tier)
		{
		case 1: return LOCTEXT("Might1", "공격력 +10%");
		case 2: return LOCTEXT("Might2", "치명타 확률 +10%");
		case 3: return LOCTEXT("Might3", "치명타 피해 +50%");
		default: break;
		}
	}
	else if (SynergyTag == RLGameplayTags::Synergy_Arcane)
	{
		switch (Tier)
		{
		case 1: return LOCTEXT("Arcane1", "쿨타임 -10%");
		case 2: return LOCTEXT("Arcane2", "쿨타임 -20%");
		case 3: return LOCTEXT("Arcane3", "쿨타임 -30%");
		default: break;
		}
	}
	else if (SynergyTag == RLGameplayTags::Synergy_Guard)
	{
		switch (Tier)
		{
		case 1: return LOCTEXT("Guard1", "최대 체력 +15%");
		case 2: return LOCTEXT("Guard2", "받는 피해 -10%");
		case 3: return LOCTEXT("Guard3", "초당 최대 체력 1% 재생");
		default: break;
		}
	}
	return FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE
