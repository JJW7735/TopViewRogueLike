#include "RLRewardSubsystem.h"
#include "RLCharacter.h"
#include "RLStatComponent.h"
#include "RLHealthComponent.h"
#include "RLSkillComponent.h"
#include "RLAugmentData.h"
#include "RLGameplayTags.h"
#include "RogueLikeTopView.h"
#include "RLRewardDataAsset.h"
#include "RLItemPoolDataAsset.h"
#include "RLSynergyLibrary.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"

void URLRewardSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// ★ DataAsset 풀(DA_ItemPool)의 보상 카드가 있으면 그걸 쓰고, 없으면 하드코딩 풀을 폴백으로 사용
	if (const URLItemPoolDataAsset* PoolAsset = URLItemPoolDataAsset::LoadDefault())
	{
		URLItemPoolDataAsset::CollectRewards(PoolAsset->RewardCards, RewardPool);
	}
	if (RewardPool.Num() == 0)
	{
		BuildDefaultRewardPool();
	}
	EnsureDefaultElementRewards();

	LoadAugmentPoolFromAssets();
}

URLRewardSubsystem* URLRewardSubsystem::GetRewardSubsystem(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}

	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (!World)
	{
		return nullptr;
	}

	UGameInstance* GI = World->GetGameInstance();
	return GI ? GI->GetSubsystem<URLRewardSubsystem>() : nullptr;
}

void URLRewardSubsystem::RegisterRewardDataAsset(URLRewardDataAsset* DataAsset)
{
	if (!DataAsset)
	{
		return;
	}

	for (const FRLRewardData& NewReward : DataAsset->Rewards)
	{
		RewardPool.Add(NewReward);
	}
}

namespace
{
	// 가중치 랜덤 선택: Weights와 같은 길이의 후보 중 하나의 인덱스를 반환
	int32 PickWeightedIndex(const TArray<float>& Weights)
	{
		float TotalWeight = 0.0f;
		for (const float W : Weights)
		{
			TotalWeight += W;
		}

		float RandomWeight = FMath::FRandRange(0.0f, TotalWeight);
		for (int32 i = 0; i < Weights.Num(); ++i)
		{
			if (RandomWeight <= Weights[i])
			{
				return i;
			}
			RandomWeight -= Weights[i];
		}
		return Weights.Num() - 1;
	}
}

TArray<FRLRewardData> URLRewardSubsystem::RollRewards(int32 Count)
{
	return RollRewardsForCharacter(nullptr, Count);
}

TArray<FRLRewardData> URLRewardSubsystem::RollRewardsForCharacter(ARLCharacter* Character, int32 Count)
{
	TArray<FRLRewardData> SelectedRewards;

	if (RewardPool.Num() == 0)
	{
		BuildDefaultRewardPool();
		EnsureDefaultElementRewards();
	}

	if (RewardPool.Num() == 0)
	{
		return SelectedRewards;
	}

	// 가중치: 카드 기본 SelectionWeight × 고른 시너지 태그 개수 보정 (속성 스킬 보유 여부와는 무관)
	auto ComputeEffectiveWeight = [&](int32 PoolIndex) -> float
	{
		return FMath::Max(0.1f, RewardPool[PoolIndex].SelectionWeight) * GetSynergyWeightMultiplier(RewardPool[PoolIndex].SynergyTag);
	};

	const int32 DesiredCount = FMath::Min(Count, RewardPool.Num());
	TArray<int32> ChosenIndices;
	TSet<FGameplayTag> UsedSynergyTags;

	// 이번 추첨에서 아직 안 나온 시너지 태그인지 (태그 없는 카드는 항상 통과)
	auto IsSynergyTagFree = [&](int32 PoolIndex) -> bool
	{
		const FGameplayTag& Tag = RewardPool[PoolIndex].SynergyTag;
		return !Tag.IsValid() || !UsedSynergyTags.Contains(Tag);
	};

	for (int32 Slot = 0; Slot < DesiredCount; ++Slot)
	{
		// 1. 슬롯별 희귀도 주사위 (일반 55%, 희귀 28%, 영웅 13%, 전설 4%)
		const float RarityRoll = FMath::FRandRange(0.0f, 100.0f);
		ERLRewardRarity TargetRarity = ERLRewardRarity::Common;

		if (RarityRoll < 4.0f)
		{
			TargetRarity = ERLRewardRarity::Legendary;
		}
		else if (RarityRoll < 17.0f)
		{
			TargetRarity = ERLRewardRarity::Epic;
		}
		else if (RarityRoll < 45.0f)
		{
			TargetRarity = ERLRewardRarity::Rare;
		}
		else
		{
			TargetRarity = ERLRewardRarity::Common;
		}

		// 2. 후보 수집 (부족하면 조건을 단계적으로 완화)
		//    ① 해당 희귀도 + 아직 안 나온 태그 → ② 아무 희귀도 + 아직 안 나온 태그 → ③ 아직 안 뽑힌 아무 카드
		auto CollectCandidates = [&](bool bMatchRarity, bool bRequireFreeTag)
		{
			TArray<int32> Result;
			for (int32 i = 0; i < RewardPool.Num(); ++i)
			{
				if (ChosenIndices.Contains(i))
				{
					continue;
				}
				if (bMatchRarity && RewardPool[i].Rarity != TargetRarity)
				{
					continue;
				}
				if (bRequireFreeTag && !IsSynergyTagFree(i))
				{
					continue;
				}
				Result.Add(i);
			}
			return Result;
		};

		TArray<int32> Candidates = CollectCandidates(true, true);
		if (Candidates.Num() == 0)
		{
			Candidates = CollectCandidates(false, true);
		}
		if (Candidates.Num() == 0)
		{
			Candidates = CollectCandidates(false, false);
		}
		if (Candidates.Num() == 0)
		{
			break;
		}

		// 3. 가중치 랜덤 선택
		TArray<float> Weights;
		Weights.Reserve(Candidates.Num());
		for (const int32 CandidateIndex : Candidates)
		{
			Weights.Add(ComputeEffectiveWeight(CandidateIndex));
		}
		const int32 FinalChosenCandidate = Candidates[PickWeightedIndex(Weights)];

		ChosenIndices.Add(FinalChosenCandidate);
		if (RewardPool[FinalChosenCandidate].SynergyTag.IsValid())
		{
			UsedSynergyTags.Add(RewardPool[FinalChosenCandidate].SynergyTag);
		}
		SelectedRewards.Add(RewardPool[FinalChosenCandidate]);
	}

	return SelectedRewards;
}

void URLRewardSubsystem::RegisterAugmentData(URLAugmentData* Augment)
{
	if (Augment && !AugmentPool.Contains(Augment))
	{
		AugmentPool.Add(Augment);
	}
}

void URLRewardSubsystem::LoadAugmentPoolFromAssets()
{
	AugmentPool.Reset();

	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

	FARFilter Filter;
	Filter.PackagePaths.Add(FName(TEXT("/Game/DataAsset/Augment")));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(URLAugmentData::StaticClass()->GetClassPathName());
	Filter.bRecursiveClasses = true;

	TArray<FAssetData> FoundAssets;
	AssetRegistry.GetAssets(Filter, FoundAssets);

	for (const FAssetData& AssetData : FoundAssets)
	{
		if (URLAugmentData* LoadedAugment = Cast<URLAugmentData>(AssetData.GetAsset()))
		{
			AugmentPool.AddUnique(LoadedAugment);
		}
	}
}

namespace
{
	FString GetSkillSlotShortLabel(ESkillSlot Slot)
	{
		switch (Slot)
		{
		case ESkillSlot::Slot_LMB: return TEXT("평타");
		case ESkillSlot::Slot_Q:   return TEXT("Q");
		case ESkillSlot::Slot_W:   return TEXT("W");
		case ESkillSlot::Slot_E:   return TEXT("E");
		case ESkillSlot::Slot_R:   return TEXT("R");
		default:                   return TEXT("스킬");
		}
	}
}

TArray<FRLRewardData> URLRewardSubsystem::RollAugments(ARLCharacter* Character, int32 Count)
{
	TArray<FRLRewardData> SelectedCards;
	if (!Character || Count <= 0)
	{
		return SelectedCards;
	}

	URLSkillComponent* SkillComp = Character->GetSkillComponent();
	if (!SkillComp)
	{
		return SelectedCards;
	}

	if (AugmentPool.Num() == 0)
	{
		LoadAugmentPoolFromAssets();
	}
	if (AugmentPool.Num() == 0)
	{
		return SelectedCards;
	}

	// 이번 판에 이미 고른 증강 수집 (중복 등장 방지, SoftObjectPath 기준으로 세이브 복원 후에도 일치)
	TSet<FSoftObjectPath> AlreadyChosenAugments;
	for (const TPair<ESkillSlot, TObjectPtr<URLAugmentData>>& Pair : SkillComp->GetAppliedAugments())
	{
		if (Pair.Value)
		{
			AlreadyChosenAugments.Add(FSoftObjectPath(Pair.Value.Get()));
		}
	}
	for (const FRLAcquiredReward& Acquired : AcquiredRewards)
	{
		if (!Acquired.Reward.Augment.IsNull())
		{
			AlreadyChosenAugments.Add(Acquired.Reward.Augment.ToSoftObjectPath());
		}
	}

	// 증강이 아직 붙지 않은 장착 슬롯 목록
	TArray<ESkillSlot> AvailableSlots;
	for (const TPair<ESkillSlot, URLSkillData*>& Pair : SkillComp->GetEquippedSkills())
	{
		if (Pair.Value && !SkillComp->HasAugment(Pair.Key))
		{
			AvailableSlots.Add(Pair.Key);
		}
	}
	if (AvailableSlots.Num() == 0)
	{
		return SelectedCards;
	}

	// ★ 증강 단위로 후보를 묶어 SelectionWeight가 슬롯 개수에 의해 왜곡되지 않도록 함
	struct FAugmentCandidate
	{
		URLAugmentData* Augment = nullptr;
		TArray<ESkillSlot> ValidSlots;
		float EffectiveWeight = 1.0f;
	};

	TArray<FAugmentCandidate> Candidates;
	for (URLAugmentData* Augment : AugmentPool)
	{
		if (!Augment)
		{
			continue;
		}
		if (!Augment->CanAppearOnMultipleSlots() && AlreadyChosenAugments.Contains(FSoftObjectPath(Augment)))
		{
			continue;
		}

		FAugmentCandidate Candidate;
		Candidate.Augment = Augment;
		for (ESkillSlot Slot : AvailableSlots)
		{
			if (SkillComp->CanApplyAugment(Slot, Augment))
			{
				Candidate.ValidSlots.Add(Slot);
			}
		}

		if (Candidate.ValidSlots.Num() > 0)
		{
			// 가중치: 증강 기본 SelectionWeight × 고른 시너지 태그 개수 보정 (속성 스킬 보유 여부와는 무관)
			Candidate.EffectiveWeight = FMath::Max(0.01f, Augment->SelectionWeight) * GetSynergyWeightMultiplier(Augment->SynergyTag);
			Candidates.Add(MoveTemp(Candidate));
		}
	}

	const int32 DesiredCount = FMath::Min(Count, Candidates.Num());
	TSet<FGameplayTag> UsedSynergyTags;
	for (int32 PickIndex = 0; PickIndex < DesiredCount; ++PickIndex)
	{
		// 이번 추첨에서 아직 안 나온 시너지 태그의 증강만 후보로 (없으면 예외적으로 전체 허용)
		TArray<int32> PickableIndices;
		for (int32 i = 0; i < Candidates.Num(); ++i)
		{
			const FGameplayTag& Tag = Candidates[i].Augment->SynergyTag;
			if (!Tag.IsValid() || !UsedSynergyTags.Contains(Tag))
			{
				PickableIndices.Add(i);
			}
		}
		if (PickableIndices.Num() == 0)
		{
			for (int32 i = 0; i < Candidates.Num(); ++i)
			{
				PickableIndices.Add(i);
			}
		}

		TArray<float> Weights;
		Weights.Reserve(PickableIndices.Num());
		for (const int32 Index : PickableIndices)
		{
			Weights.Add(Candidates[Index].EffectiveWeight);
		}
		const int32 ChosenIdx = PickableIndices[PickWeightedIndex(Weights)];

		const FAugmentCandidate Chosen = Candidates[ChosenIdx];
		Candidates.RemoveAtSwap(ChosenIdx);
		if (Chosen.Augment->SynergyTag.IsValid())
		{
			UsedSynergyTags.Add(Chosen.Augment->SynergyTag);
		}

		const ESkillSlot ChosenSlot = Chosen.ValidSlots[FMath::RandRange(0, Chosen.ValidSlots.Num() - 1)];
		const URLSkillData* TargetSkill = SkillComp->GetOriginalSkill(ChosenSlot);

		FRLRewardData Card;
		Card.RewardID = !Chosen.Augment->AugmentID.IsNone() ? Chosen.Augment->AugmentID : Chosen.Augment->GetFName();
		const FString SlotLabel = GetSkillSlotShortLabel(ChosenSlot);
		const FText AugName = !Chosen.Augment->DisplayName.IsEmpty()
			? Chosen.Augment->DisplayName
			: FText::FromName(Card.RewardID);
		Card.RewardName = FText::FromString(FString::Printf(TEXT("[%s] %s"), *SlotLabel, *AugName.ToString()));
		Card.Description = Chosen.Augment->Description;
		Card.Rarity = ERLRewardRarity::Epic;
		Card.SelectionWeight = Chosen.Augment->SelectionWeight;
		Card.Augment = Chosen.Augment;
		Card.AugmentSlot = ChosenSlot;
		Card.SynergyTag = Chosen.Augment->SynergyTag;

		if (Chosen.Augment->Icon)
		{
			Card.Icon = Chosen.Augment->Icon.Get();
		}
		else if (TargetSkill && TargetSkill->SkillIcon)
		{
			Card.Icon = TargetSkill->SkillIcon;
		}

		SelectedCards.Add(MoveTemp(Card));
	}

	return SelectedCards;
}

bool URLRewardSubsystem::ApplyReward(ARLCharacter* TargetCharacter, const FRLRewardData& Reward, bool bShowPickupMessage)
{
	if (!TargetCharacter)
	{
		return false;
	}

	// ★ 스킬 증강 보상 처리
	if (Reward.IsAugmentReward())
	{
		URLSkillComponent* SkillComp = TargetCharacter->GetSkillComponent();
		URLAugmentData* LoadedAugment = Reward.Augment.LoadSynchronous();
		if (!SkillComp || !LoadedAugment || !SkillComp->ApplyAugment(Reward.AugmentSlot, LoadedAugment))
		{
			return false;
		}

		if (bShowPickupMessage && GEngine)
		{
			const FString Msg = FString::Printf(TEXT("⚡ [스킬 증강!] %s"), *Reward.RewardName.ToString());
			GEngine->AddOnScreenDebugMessage(-1, 3.5f, FRLRewardData::GetAugmentColor().ToFColor(true), Msg);
		}

		RecordAcquiredReward(Reward);
		OnRewardApplied.Broadcast(TargetCharacter, Reward);
		return true;
	}

	URLStatComponent* StatComp = TargetCharacter->GetStatComponent();
	URLHealthComponent* HealthComp = TargetCharacter->FindComponentByClass<URLHealthComponent>();

	float HealPercent = 0.0f;
	for (const FRLStatBonus& Bonus : Reward.StatBonuses)
	{
		// 전투 스탯 8종은 StatComp가 처리 (클램프/이동속도 반영 포함)
		if (StatComp && StatComp->AddStatBonus(Bonus.TargetStat, Bonus.Value))
		{
			continue;
		}

		switch (Bonus.TargetStat)
		{
		case ERLTargetStat::MaxHealth:
			if (HealthComp)
			{
				HealthComp->IncreaseMaxHealth(Bonus.Value, true);
			}
			break;

		case ERLTargetStat::HealPercent:
			HealPercent += Bonus.Value;
			break;

		default:
			break;
		}
	}

	if (StatComp)
	{
		StatComp->NotifyStatsChanged();
	}

	if (bShowPickupMessage && GEngine)
	{
		const FString Msg = FString::Printf(TEXT("✨ [보상 획득!] [%s] %s"),
			*Reward.GetRarityDisplayName().ToString(), *Reward.RewardName.ToString());
		GEngine->AddOnScreenDebugMessage(-1, 3.5f, Reward.GetRarityColor().ToFColor(true), Msg);
	}

	RecordAcquiredReward(Reward);

	// 회복은 기록 뒤에: 이 카드로 수호 시너지 최대 체력이 늘어도 늘어난 최대치 기준으로 회복되도록
	if (HealthComp && HealPercent > 0.0f)
	{
		HealthComp->Heal(HealthComp->MaxHealth * (HealPercent / 100.0f));
	}

	OnRewardApplied.Broadcast(TargetCharacter, Reward);
	return true;
}

bool URLRewardSubsystem::IsPersistentReward(const FRLRewardData& Reward)
{
	// 시너지 태그가 있으면 회복만 주는 카드(응급 치료)도 개수에 포함해야 하므로 기록한다.
	if (Reward.IsAugmentReward() || Reward.SynergyTag.IsValid())
	{
		return true;
	}

	// HealPercent(체력 회복)는 받는 순간 끝나는 효과라, 그것만 있는 보상은 "빌드"에 남지 않는다.
	for (const FRLStatBonus& Bonus : Reward.StatBonuses)
	{
		if (Bonus.TargetStat != ERLTargetStat::HealPercent)
		{
			return true;
		}
	}
	return false;
}

void URLRewardSubsystem::RecordAcquiredReward(const FRLRewardData& Reward)
{
	if (!IsPersistentReward(Reward))
	{
		return;
	}

	// RewardID가 없는 보상(옛 데이터 등)은 이름으로 같은 보상인지 판단
	// 증강 보상은 같은 증강이라도 슬롯([Q], [W] 등)이 다르면 별도 항목으로 기록
	FRLAcquiredReward* Existing = AcquiredRewards.FindByPredicate([&Reward](const FRLAcquiredReward& Entry)
	{
		if (Reward.IsAugmentReward() || Entry.Reward.IsAugmentReward())
		{
			if (!Reward.IsAugmentReward() || !Entry.Reward.IsAugmentReward())
			{
				return false;
			}
			if (Entry.Reward.AugmentSlot != Reward.AugmentSlot)
			{
				return false;
			}
		}

		if (!Reward.RewardID.IsNone())
		{
			return Entry.Reward.RewardID == Reward.RewardID;
		}
		return Entry.Reward.RewardID.IsNone() && Entry.Reward.RewardName.EqualTo(Reward.RewardName);
	});

	if (Existing)
	{
		++Existing->Count;
	}
	else
	{
		FRLAcquiredReward& NewEntry = AcquiredRewards.AddDefaulted_GetRef();
		NewEntry.Reward = Reward;
		NewEntry.Count = 1;
	}

	LogSynergyCounts(TEXT("획득"));
	// 효과 재계산(OnAcquiredRewardsChanged)을 먼저 끝낸 뒤 단계 변화 알림
	OnAcquiredRewardsChanged.Broadcast();
	RefreshSynergyTiers(/*bBroadcast=*/true);
}

int32 URLRewardSubsystem::GetSynergyTier(FGameplayTag SynergyTag) const
{
	return URLSynergyLibrary::GetSynergyTierForCount(GetSynergyCount(SynergyTag));
}

float URLRewardSubsystem::GetSynergyWeightMultiplier(FGameplayTag SynergyTag) const
{
	if (!SynergyTag.IsValid())
	{
		return 1.0f;
	}

	// 최종 단계를 찍은 태그는 보정 없이 기본 확률의 절반
	if (GetSynergyTier(SynergyTag) >= URLSynergyLibrary::GetSynergyMaxTier())
	{
		return FMath::Max(0.0f, MaxTierWeightMultiplier);
	}

	// 고른 태그 1장당 +25%, 최대 2배
	const float Multiplier = 1.0f + FMath::Max(0.0f, SynergyWeightBonusPerCard) * static_cast<float>(GetSynergyCount(SynergyTag));
	return FMath::Min(Multiplier, FMath::Max(1.0f, SynergyWeightMaxMultiplier));
}

namespace
{
	// 테스트 명령으로 더한 카드의 RewardID 접두어 (실제 카드와 구분해 초기화할 때 사용)
	const TCHAR* DebugSynergyRewardPrefix = TEXT("Debug_Synergy_");

	FName MakeDebugSynergyRewardID(const FGameplayTag& Tag)
	{
		return FName(*FString::Printf(TEXT("%s%s"), DebugSynergyRewardPrefix, *Tag.ToString()));
	}

	bool IsDebugSynergyReward(const FRLAcquiredReward& Entry)
	{
		return Entry.Reward.RewardID.ToString().StartsWith(DebugSynergyRewardPrefix);
	}
}

FGameplayTag URLRewardSubsystem::FindSynergyTagByName(const FString& Name)
{
	const FString Trimmed = Name.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return FGameplayTag();
	}

	for (const FGameplayTag& Tag : URLSynergyLibrary::GetAllSynergyTags())
	{
		const FString TagName = Tag.ToString();                 // Synergy.Fire
		FString Leaf;
		TagName.Split(TEXT("."), nullptr, &Leaf, ESearchCase::IgnoreCase, ESearchDir::FromEnd); // Fire
		if (Trimmed.Equals(TagName, ESearchCase::IgnoreCase)
			|| Trimmed.Equals(Leaf, ESearchCase::IgnoreCase)
			|| Trimmed.Equals(URLSynergyLibrary::GetSynergyDisplayName(Tag).ToString()))
		{
			return Tag;
		}
	}
	return FGameplayTag();
}

void URLRewardSubsystem::DebugAddSynergyCount(FGameplayTag SynergyTag, int32 Count)
{
	if (!URLSynergyLibrary::GetAllSynergyTags().Contains(SynergyTag) || Count <= 0)
	{
		UE_LOG(LogRogueLikeTopView, Warning, TEXT("[Synergy] 테스트 추가 실패: 태그 '%s', 개수 %d"), *SynergyTag.ToString(), Count);
		return;
	}

	const FName DebugID = MakeDebugSynergyRewardID(SynergyTag);
	FRLAcquiredReward* Existing = AcquiredRewards.FindByPredicate([&DebugID](const FRLAcquiredReward& Entry)
	{
		return Entry.Reward.RewardID == DebugID;
	});

	if (Existing)
	{
		Existing->Count += Count;
	}
	else
	{
		FRLAcquiredReward& NewEntry = AcquiredRewards.AddDefaulted_GetRef();
		NewEntry.Reward.RewardID = DebugID;
		NewEntry.Reward.RewardName = FText::Format(NSLOCTEXT("RLSynergy", "DebugCardName", "[테스트] {0} 시너지"),
			URLSynergyLibrary::GetSynergyDisplayName(SynergyTag));
		NewEntry.Reward.Description = NSLOCTEXT("RLSynergy", "DebugCardDesc", "테스트 명령으로 더한 시너지 개수 (스탯 효과 없음)");
		NewEntry.Reward.SynergyTag = SynergyTag;
		NewEntry.Reward.SelectionWeight = 0.0f;
		NewEntry.Count = Count;
	}

	LogSynergyCounts(TEXT("테스트 추가"));
	// 실제 획득(RecordAcquiredReward)과 같은 순서: 효과 재계산 → 단계 변화 알림
	OnAcquiredRewardsChanged.Broadcast();
	RefreshSynergyTiers(/*bBroadcast=*/true);
}

void URLRewardSubsystem::DebugResetSynergyCounts(FGameplayTag SynergyTag)
{
	const int32 Removed = AcquiredRewards.RemoveAll([&SynergyTag](const FRLAcquiredReward& Entry)
	{
		return IsDebugSynergyReward(Entry) && (!SynergyTag.IsValid() || Entry.Reward.SynergyTag == SynergyTag);
	});

	if (Removed > 0)
	{
		LogSynergyCounts(TEXT("테스트 초기화"));
		OnAcquiredRewardsChanged.Broadcast();
	}
	RefreshSynergyTiers(/*bBroadcast=*/false);
}

void URLRewardSubsystem::RefreshSynergyTiers(bool bBroadcast)
{
	for (const FGameplayTag& Tag : URLSynergyLibrary::GetAllSynergyTags())
	{
		const int32 NewTier = GetSynergyTier(Tag);
		int32& CachedTier = CachedSynergyTiers.FindOrAdd(Tag);
		if (CachedTier == NewTier)
		{
			continue;
		}

		const int32 OldTier = CachedTier;
		CachedTier = NewTier;

		UE_LOG(LogRogueLikeTopView, Log, TEXT("[Synergy] %s 단계 %d → %d%s"), *Tag.ToString(), OldTier, NewTier,
			bBroadcast ? TEXT("") : TEXT(" (복원/초기화, 알림 없음)"));

		if (bBroadcast)
		{
			OnSynergyTierChanged.Broadcast(Tag, NewTier, OldTier);
		}
	}
}

int32 URLRewardSubsystem::GetSynergyCount(FGameplayTag SynergyTag) const
{
	if (!SynergyTag.IsValid())
	{
		return 0;
	}

	int32 Total = 0;
	for (const FRLAcquiredReward& Entry : AcquiredRewards)
	{
		if (Entry.Reward.SynergyTag == SynergyTag)
		{
			Total += Entry.Count;
		}
	}
	return Total;
}

void URLRewardSubsystem::FillMissingSynergyTag(FRLRewardData& Reward) const
{
	if (Reward.SynergyTag.IsValid())
	{
		return;
	}

	if (Reward.IsAugmentReward())
	{
		if (const URLAugmentData* LoadedAugment = Reward.Augment.LoadSynchronous())
		{
			Reward.SynergyTag = LoadedAugment->SynergyTag;
		}
		return;
	}

	if (Reward.RewardID.IsNone())
	{
		return;
	}

	const FRLRewardData* PoolCard = RewardPool.FindByPredicate([&Reward](const FRLRewardData& Card)
	{
		return Card.RewardID == Reward.RewardID;
	});
	if (PoolCard)
	{
		Reward.SynergyTag = PoolCard->SynergyTag;
	}
}

void URLRewardSubsystem::LogSynergyCounts(const TCHAR* Context) const
{
	UE_LOG(LogRogueLikeTopView, Log, TEXT("[Synergy] %s: 화염 %d / 냉기 %d / 번개 %d / 무력 %d / 비전 %d / 수호 %d"), Context,
		GetSynergyCount(RLGameplayTags::Synergy_Fire),
		GetSynergyCount(RLGameplayTags::Synergy_Ice),
		GetSynergyCount(RLGameplayTags::Synergy_Lightning),
		GetSynergyCount(RLGameplayTags::Synergy_Might),
		GetSynergyCount(RLGameplayTags::Synergy_Arcane),
		GetSynergyCount(RLGameplayTags::Synergy_Guard));
}

void URLRewardSubsystem::ResetAcquiredRewards()
{
	if (AcquiredRewards.Num() == 0)
	{
		RefreshSynergyTiers(/*bBroadcast=*/false);
		return;
	}

	AcquiredRewards.Reset();
	OnAcquiredRewardsChanged.Broadcast();
	RefreshSynergyTiers(/*bBroadcast=*/false);
}

void URLRewardSubsystem::RestoreAcquiredRewards(const TArray<FRLAcquiredReward>& InRewards)
{
	AcquiredRewards = InRewards;
	for (FRLAcquiredReward& Entry : AcquiredRewards)
	{
		FillMissingSynergyTag(Entry.Reward);
	}

	LogSynergyCounts(TEXT("복원"));
	OnAcquiredRewardsChanged.Broadcast();
	RefreshSynergyTiers(/*bBroadcast=*/false);
}

void URLRewardSubsystem::BuildDefaultRewardPool()
{
	RewardPool.Reset();

	// ----------------------------------------------------
	// 1. 일반 등급 (Common)
	// ----------------------------------------------------
	{
		FRLRewardData R;
		R.RewardID = FName("SharpBlade");
		R.RewardName = NSLOCTEXT("RLReward", "SharpBlade", "날카로운 칼날");
		R.Description = NSLOCTEXT("RLReward", "SharpBlade_Desc", "공격력이 5 증가합니다.");
		R.Rarity = ERLRewardRarity::Common;
		R.SynergyTag = RLGameplayTags::Synergy_Might;
		R.StatBonuses.Add({ ERLTargetStat::AttackPower, 5.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_DeepCut.T_DeepCut")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("MagicSpark");
		R.RewardName = NSLOCTEXT("RLReward", "MagicSpark", "마력의 불꽃");
		R.Description = NSLOCTEXT("RLReward", "MagicSpark_Desc", "주문력이 5 증가합니다.");
		R.Rarity = ERLRewardRarity::Common;
		R.SynergyTag = RLGameplayTags::Synergy_Arcane;
		R.StatBonuses.Add({ ERLTargetStat::AbilityPower, 5.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_StormAttack.T_StormAttack")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("PreciseAim");
		R.RewardName = NSLOCTEXT("RLReward", "PreciseAim", "정밀한 조준");
		R.Description = NSLOCTEXT("RLReward", "PreciseAim_Desc", "치명타 확률이 5% 증가합니다.");
		R.Rarity = ERLRewardRarity::Common;
		R.SynergyTag = RLGameplayTags::Synergy_Might;
		R.StatBonuses.Add({ ERLTargetStat::CritChance, 5.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_PiercingAttack.T_PiercingAttack")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("ToughHide");
		R.RewardName = NSLOCTEXT("RLReward", "ToughHide", "단단한 가죽");
		R.Description = NSLOCTEXT("RLReward", "ToughHide_Desc", "방어력이 5 증가합니다.");
		R.Rarity = ERLRewardRarity::Common;
		R.SynergyTag = RLGameplayTags::Synergy_Guard;
		R.StatBonuses.Add({ ERLTargetStat::Defense, 5.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_EnergyRecharge.T_EnergyRecharge")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("FirstAid");
		R.RewardName = NSLOCTEXT("RLReward", "FirstAid", "응급 치료");
		R.Description = NSLOCTEXT("RLReward", "FirstAid_Desc", "최대 체력의 30%를 즉시 회복합니다.");
		R.Rarity = ERLRewardRarity::Common;
		R.SynergyTag = RLGameplayTags::Synergy_Guard;
		R.StatBonuses.Add({ ERLTargetStat::HealPercent, 30.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_Regeneration.T_Regeneration")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("LightSteps");
		R.RewardName = NSLOCTEXT("RLReward", "LightSteps", "가벼운 발걸음");
		R.Description = NSLOCTEXT("RLReward", "LightSteps_Desc", "이동 속도가 40 증가합니다.");
		R.Rarity = ERLRewardRarity::Common;
		R.SynergyTag = RLGameplayTags::Synergy_Arcane;
		R.StatBonuses.Add({ ERLTargetStat::MoveSpeed, 40.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_Evade.T_Evade")));
		RewardPool.Add(R);
	}

	// ----------------------------------------------------
	// 2. 희귀 등급 (Rare)
	// ----------------------------------------------------
	{
		FRLRewardData R;
		R.RewardID = FName("GiantsMight");
		R.RewardName = NSLOCTEXT("RLReward", "GiantsMight", "거인의 완력");
		R.Description = NSLOCTEXT("RLReward", "GiantsMight_Desc", "공격력이 15 증가합니다.");
		R.Rarity = ERLRewardRarity::Rare;
		R.SynergyTag = RLGameplayTags::Synergy_Might;
		R.StatBonuses.Add({ ERLTargetStat::AttackPower, 15.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_FuryAttack.T_FuryAttack")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("ArcaneWisdom");
		R.RewardName = NSLOCTEXT("RLReward", "ArcaneWisdom", "비전 지혜");
		R.Description = NSLOCTEXT("RLReward", "ArcaneWisdom_Desc", "주문력이 15 증가합니다.");
		R.Rarity = ERLRewardRarity::Rare;
		R.SynergyTag = RLGameplayTags::Synergy_Arcane;
		R.StatBonuses.Add({ ERLTargetStat::AbilityPower, 15.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_StormAttack.T_StormAttack")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("DeadlyStrike");
		R.RewardName = NSLOCTEXT("RLReward", "DeadlyStrike", "치명적인 일격");
		R.Description = NSLOCTEXT("RLReward", "DeadlyStrike_Desc", "치명타 피해가 25% 증가합니다.");
		R.Rarity = ERLRewardRarity::Rare;
		R.SynergyTag = RLGameplayTags::Synergy_Might;
		R.StatBonuses.Add({ ERLTargetStat::CritDamageMultiplier, 0.25f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_CursedCut.T_CursedCut")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("IronPlate");
		R.RewardName = NSLOCTEXT("RLReward", "IronPlate", "강철 갑주");
		R.Description = NSLOCTEXT("RLReward", "IronPlate_Desc", "방어력이 15 증가합니다.");
		R.Rarity = ERLRewardRarity::Rare;
		R.SynergyTag = RLGameplayTags::Synergy_Guard;
		R.StatBonuses.Add({ ERLTargetStat::Defense, 15.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_EnergyRecharge.T_EnergyRecharge")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("VitalityElixir");
		R.RewardName = NSLOCTEXT("RLReward", "VitalityElixir", "활력의 비약");
		R.Description = NSLOCTEXT("RLReward", "VitalityElixir_Desc", "최대 체력이 40 증가하고 즉시 회복됩니다.");
		R.Rarity = ERLRewardRarity::Rare;
		R.SynergyTag = RLGameplayTags::Synergy_Guard;
		R.StatBonuses.Add({ ERLTargetStat::MaxHealth, 40.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_Regeneration.T_Regeneration")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("BerserkerRage");
		R.RewardName = NSLOCTEXT("RLReward", "BerserkerRage", "광전사의 분노");
		R.Description = NSLOCTEXT("RLReward", "BerserkerRage_Desc", "공격 속도가 20% 증가합니다.");
		R.Rarity = ERLRewardRarity::Rare;
		R.SynergyTag = RLGameplayTags::Synergy_Might;
		R.StatBonuses.Add({ ERLTargetStat::AttackSpeed, 0.20f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_Berserk.T_Berserk")));
		RewardPool.Add(R);
	}

	// ----------------------------------------------------
	// 3. 영웅 등급 (Epic)
	// ----------------------------------------------------
	{
		FRLRewardData R;
		R.RewardID = FName("EssenceOfValor");
		R.RewardName = NSLOCTEXT("RLReward", "EssenceOfValor", "용기의 정수");
		R.Description = NSLOCTEXT("RLReward", "EssenceOfValor_Desc", "공격력 +25, 치명타 확률 +10%가 증가합니다.");
		R.Rarity = ERLRewardRarity::Epic;
		R.SynergyTag = RLGameplayTags::Synergy_Might;
		R.StatBonuses.Add({ ERLTargetStat::AttackPower, 25.0f });
		R.StatBonuses.Add({ ERLTargetStat::CritChance, 10.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_UltimatePower.T_UltimatePower")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("SwordmasterSecret");
		R.RewardName = NSLOCTEXT("RLReward", "SwordmasterSecret", "검성의 비기");
		R.Description = NSLOCTEXT("RLReward", "SwordmasterSecret_Desc", "공격력 +30, 공격 속도 +15%가 증가합니다.");
		R.Rarity = ERLRewardRarity::Epic;
		R.SynergyTag = RLGameplayTags::Synergy_Might;
		R.StatBonuses.Add({ ERLTargetStat::AttackPower, 30.0f });
		R.StatBonuses.Add({ ERLTargetStat::AttackSpeed, 0.15f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_FuryAttack.T_FuryAttack")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("PinnacleOfSorcery");
		R.RewardName = NSLOCTEXT("RLReward", "PinnacleOfSorcery", "마도학의 극의");
		R.Description = NSLOCTEXT("RLReward", "PinnacleOfSorcery_Desc", "주문력 +30, 공격 속도 +15%가 증가합니다.");
		R.Rarity = ERLRewardRarity::Epic;
		R.SynergyTag = RLGameplayTags::Synergy_Arcane;
		R.StatBonuses.Add({ ERLTargetStat::AbilityPower, 30.0f });
		R.StatBonuses.Add({ ERLTargetStat::AttackSpeed, 0.15f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_StormAttack.T_StormAttack")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("ArcaneGrimoire");
		R.RewardName = NSLOCTEXT("RLReward", "ArcaneGrimoire", "비전 학자의 비전서");
		R.Description = NSLOCTEXT("RLReward", "ArcaneGrimoire_Desc", "주문력 +28, 치명타 확률 +10%가 증가합니다.");
		R.Rarity = ERLRewardRarity::Epic;
		R.SynergyTag = RLGameplayTags::Synergy_Arcane;
		R.StatBonuses.Add({ ERLTargetStat::AbilityPower, 28.0f });
		R.StatBonuses.Add({ ERLTargetStat::CritChance, 10.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_CursedFury.T_CursedFury")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("IndomitableWill");
		R.RewardName = NSLOCTEXT("RLReward", "IndomitableWill", "불굴의 의지");
		R.Description = NSLOCTEXT("RLReward", "IndomitableWill_Desc", "방어력 +20, 피해 감소율 +6%가 증가합니다.");
		R.Rarity = ERLRewardRarity::Epic;
		R.SynergyTag = RLGameplayTags::Synergy_Guard;
		R.StatBonuses.Add({ ERLTargetStat::Defense, 20.0f });
		R.StatBonuses.Add({ ERLTargetStat::DamageReduction, 6.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_EnergyRecharge.T_EnergyRecharge")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("ColossusHeart");
		R.RewardName = NSLOCTEXT("RLReward", "ColossusHeart", "거신의 심장");
		R.Description = NSLOCTEXT("RLReward", "ColossusHeart_Desc", "최대 체력이 80 증가하고 완전 회복됩니다.");
		R.Rarity = ERLRewardRarity::Epic;
		R.SynergyTag = RLGameplayTags::Synergy_Guard;
		R.StatBonuses.Add({ ERLTargetStat::MaxHealth, 80.0f });
		R.StatBonuses.Add({ ERLTargetStat::HealPercent, 100.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_Regeneration.T_Regeneration")));
		RewardPool.Add(R);
	}

	// ----------------------------------------------------
	// 4. 전설 등급 (Legendary)
	// ----------------------------------------------------
	{
		FRLRewardData R;
		R.RewardID = FName("GodslayerBlade");
		R.RewardName = NSLOCTEXT("RLReward", "GodslayerBlade", "신살자의 검");
		R.Description = NSLOCTEXT("RLReward", "GodslayerBlade_Desc", "공격력 +50, 치명타 확률 +15%, 치명타 피해 +50%가 대폭 증가합니다!");
		R.Rarity = ERLRewardRarity::Legendary;
		R.SynergyTag = RLGameplayTags::Synergy_Might;
		R.StatBonuses.Add({ ERLTargetStat::AttackPower, 50.0f });
		R.StatBonuses.Add({ ERLTargetStat::CritChance, 15.0f });
		R.StatBonuses.Add({ ERLTargetStat::CritDamageMultiplier, 0.50f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_UltimatePower.T_UltimatePower")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("AkashicRecords");
		R.RewardName = NSLOCTEXT("RLReward", "AkashicRecords", "아카식 레코드");
		R.Description = NSLOCTEXT("RLReward", "AkashicRecords_Desc", "주문력 +50, 치명타 확률 +15%, 치명타 피해 +50%가 대폭 증가합니다!");
		R.Rarity = ERLRewardRarity::Legendary;
		R.SynergyTag = RLGameplayTags::Synergy_Arcane;
		R.StatBonuses.Add({ ERLTargetStat::AbilityPower, 50.0f });
		R.StatBonuses.Add({ ERLTargetStat::CritChance, 15.0f });
		R.StatBonuses.Add({ ERLTargetStat::CritDamageMultiplier, 0.50f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_UltimatePower.T_UltimatePower")));
		RewardPool.Add(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("PhoenixFeather");
		R.RewardName = NSLOCTEXT("RLReward", "PhoenixFeather", "불사조의 깃털");
		R.Description = NSLOCTEXT("RLReward", "PhoenixFeather_Desc", "최대 체력 +120, 완전 회복, 피해 감소율 +12%의 궁극의 가호를 받습니다!");
		R.Rarity = ERLRewardRarity::Legendary;
		R.SynergyTag = RLGameplayTags::Synergy_Guard;
		R.StatBonuses.Add({ ERLTargetStat::MaxHealth, 120.0f });
		R.StatBonuses.Add({ ERLTargetStat::HealPercent, 100.0f });
		R.StatBonuses.Add({ ERLTargetStat::DamageReduction, 12.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_Regeneration.T_Regeneration")));
		RewardPool.Add(R);
	}
}

void URLRewardSubsystem::EnsureDefaultElementRewards()
{
	auto AddIfMissing = [this](const FRLRewardData& Candidate)
	{
		const bool bExists = RewardPool.ContainsByPredicate([&Candidate](const FRLRewardData& Existing)
		{
			return !Candidate.RewardID.IsNone() && Existing.RewardID == Candidate.RewardID;
		});
		if (!bExists)
		{
			RewardPool.Add(Candidate);
		}
	};

	// ----------------------------------------------------
	// 속성별 피해 증가 (희귀 등급 - Rare)
	// ----------------------------------------------------
	{
		FRLRewardData R;
		R.RewardID = FName("Element_FireDamage");
		R.RewardName = NSLOCTEXT("RLReward", "Element_FireDamage", "화염의 축복");
		R.Description = NSLOCTEXT("RLReward", "Element_FireDamage_Desc", "화염 속성 피해가 15% 증가합니다.");
		R.Rarity = ERLRewardRarity::Rare;
		R.SynergyTag = RLGameplayTags::Synergy_Fire;
		R.StatBonuses.Add({ ERLTargetStat::FireDamageBonus, 15.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_StrokeOfAnger.T_StrokeOfAnger")));
		AddIfMissing(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("Element_IceDamage");
		R.RewardName = NSLOCTEXT("RLReward", "Element_IceDamage", "서리의 축복");
		R.Description = NSLOCTEXT("RLReward", "Element_IceDamage_Desc", "냉기 속성 피해가 15% 증가합니다.");
		R.Rarity = ERLRewardRarity::Rare;
		R.SynergyTag = RLGameplayTags::Synergy_Ice;
		R.StatBonuses.Add({ ERLTargetStat::IceDamageBonus, 15.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_EnergyRecharge.T_EnergyRecharge")));
		AddIfMissing(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("Element_LightningDamage");
		R.RewardName = NSLOCTEXT("RLReward", "Element_LightningDamage", "뇌전의 축복");
		R.Description = NSLOCTEXT("RLReward", "Element_LightningDamage_Desc", "번개 속성 피해가 15% 증가합니다.");
		R.Rarity = ERLRewardRarity::Rare;
		R.SynergyTag = RLGameplayTags::Synergy_Lightning;
		R.StatBonuses.Add({ ERLTargetStat::LightningDamageBonus, 15.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_StormAttack.T_StormAttack")));
		AddIfMissing(R);
	}

	// ----------------------------------------------------
	// 속성 강화 (영웅 등급 - Epic)
	// ----------------------------------------------------
	{
		FRLRewardData R;
		R.RewardID = FName("Element_FireEnhance");
		R.RewardName = NSLOCTEXT("RLReward", "Element_FireEnhance", "업화의 각성");
		R.Description = NSLOCTEXT("RLReward", "Element_FireEnhance_Desc", "화염 피해 +10%, 화상 및 화염 폭발 효과가 25% 강화됩니다.");
		R.Rarity = ERLRewardRarity::Epic;
		R.SynergyTag = RLGameplayTags::Synergy_Fire;
		R.StatBonuses.Add({ ERLTargetStat::FireDamageBonus, 10.0f });
		R.StatBonuses.Add({ ERLTargetStat::FireEnhancement, 25.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_VindictiveFury.T_VindictiveFury")));
		AddIfMissing(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("Element_IceEnhance");
		R.RewardName = NSLOCTEXT("RLReward", "Element_IceEnhance", "혹한의 각성");
		R.Description = NSLOCTEXT("RLReward", "Element_IceEnhance_Desc", "냉기 피해 +10%, 둔화 및 빙결 지속시간이 25% 강화됩니다.");
		R.Rarity = ERLRewardRarity::Epic;
		R.SynergyTag = RLGameplayTags::Synergy_Ice;
		R.StatBonuses.Add({ ERLTargetStat::IceDamageBonus, 10.0f });
		R.StatBonuses.Add({ ERLTargetStat::IceEnhancement, 25.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_CursedCut.T_CursedCut")));
		AddIfMissing(R);
	}
	{
		FRLRewardData R;
		R.RewardID = FName("Element_LightningEnhance");
		R.RewardName = NSLOCTEXT("RLReward", "Element_LightningEnhance", "천둥의 각성");
		R.Description = NSLOCTEXT("RLReward", "Element_LightningEnhance_Desc", "번개 피해 +10%, 번개 연쇄 대상 +1명 및 연쇄 피해 +10% 증가합니다.");
		R.Rarity = ERLRewardRarity::Epic;
		R.SynergyTag = RLGameplayTags::Synergy_Lightning;
		R.StatBonuses.Add({ ERLTargetStat::LightningDamageBonus, 10.0f });
		R.StatBonuses.Add({ ERLTargetStat::LightningEnhancement, 1.0f });
		R.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/KiroshoSkIconsPk0/Textures/T_UltimatePower.T_UltimatePower")));
		AddIfMissing(R);
	}
}
