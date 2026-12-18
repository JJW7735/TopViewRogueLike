#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RLRewardTypes.h"
#include "RLRewardSubsystem.generated.h"

class ARLCharacter;
class URLRewardDataAsset;
class URLAugmentData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRewardAppliedSignature, ARLCharacter*, TargetCharacter, const FRLRewardData&, Reward);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAcquiredRewardsChangedSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnSynergyTierChangedSignature, FGameplayTag, SynergyTag, int32, NewTier, int32, OldTier);

/**
 * 로그라이크 보상 풀 관리, 무작위 3지선다 카드 추첨, 보상 효과 적용을 총괄하는 서브시스템
 */
UCLASS()
class ROGUELIKETOPVIEW_API URLRewardSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 외부 DataAsset에 정의된 보상들을 풀에 추가합니다. */
	UFUNCTION(BlueprintCallable, Category = "Reward")
	void RegisterRewardDataAsset(URLRewardDataAsset* DataAsset);

	/**
	 * 보상 풀에서 무작위로 중복 없는 N개(기본 3개)의 보상 카드를 추첨합니다.
	 * 희귀도 확률 가중치(일반 55%, 희귀 28%, 영웅 13%, 전설 4%)가 적용됩니다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Reward")
	TArray<FRLRewardData> RollRewards(int32 Count = 3);

	/**
	 * 무작위 N개의 보상 카드를 추첨합니다 (레벨업/일반 상자용).
	 * - 속성 카드도 속성 스킬 보유와 관계없이 누구나 나옵니다.
	 * - 가중치: SelectionWeight × GetSynergyWeightMultiplier(카드 시너지 태그)
	 * - 한 번에 뽑는 카드끼리 같은 시너지 태그는 최대 1장 (후보가 부족하면 예외 허용)
	 */
	UFUNCTION(BlueprintCallable, Category = "Reward")
	TArray<FRLRewardData> RollRewardsForCharacter(ARLCharacter* Character, int32 Count = 3);

	/**
	 * ★ 증강 3지선다 추첨:
	 * (증강이 아직 없는 슬롯 × 조건을 통과하는 증강) 중 서로 다른 증강을
	 * 증강 DA의 SelectionWeight × GetSynergyWeightMultiplier 가중치로 최대 Count개 뽑아 FRLRewardData 카드 배열로 반환합니다.
	 * 일반 카드와 같이 한 번에 같은 시너지 태그는 최대 1장 (후보가 부족하면 예외 허용).
	 * 붙일 수 있는 증강/슬롯이 없으면 빈 배열을 반환합니다 (호출 측에서 일반 카드로 폴백).
	 */
	UFUNCTION(BlueprintCallable, Category = "Reward|Augment")
	TArray<FRLRewardData> RollAugments(ARLCharacter* Character, int32 Count = 3);

	/** 이미 고른 같은 시너지 태그 1장당 추첨 가중치 증가량 (0.25 = +25%/장) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reward|Synergy", meta = (ClampMin = "0.0"))
	float SynergyWeightBonusPerCard = 0.25f;

	/** 시너지 가중치 상한 배율 (2.0 = 최대 2배) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reward|Synergy", meta = (ClampMin = "1.0"))
	float SynergyWeightMaxMultiplier = 2.0f;

	/** 최종 단계를 찍은 태그의 추첨 가중치 배율 (0.5 = 기본 확률의 절반, 보정 없음) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reward|Synergy", meta = (ClampMin = "0.0"))
	float MaxTierWeightMultiplier = 0.5f;

	/** 해당 시너지 태그 카드/증강의 추첨 가중치 배율 (태그 없음 = 1.0) */
	UFUNCTION(BlueprintPure, Category = "Reward|Synergy", meta = (GameplayTagFilter = "Synergy"))
	float GetSynergyWeightMultiplier(FGameplayTag SynergyTag) const;

	/** 외부 증강 DataAsset을 풀에 수동 등록합니다 (기본은 /Game/DataAsset/Augment/ 자동 스캔). */
	UFUNCTION(BlueprintCallable, Category = "Reward|Augment")
	void RegisterAugmentData(URLAugmentData* Augment);

	/** 증강 풀을 /Game/DataAsset/Augment/에서 다시 로드합니다. */
	UFUNCTION(BlueprintCallable, Category = "Reward|Augment")
	void LoadAugmentPoolFromAssets();

	/**
	 * 보상 카드/상점 축복의 스탯/회복 효과를 대상 캐릭터에 즉시 적용합니다. (스탯 보너스 적용 경로는 여기 하나)
	 * 영구 효과가 있는 보상이면 이번 판 획득 기록(AcquiredRewards)에도 남깁니다.
	 * @param bShowPickupMessage 화면 디버그 메시지 출력 여부 (상점처럼 호출 측이 따로 메시지를 띄우면 false)
	 */
	UFUNCTION(BlueprintCallable, Category = "Reward")
	bool ApplyReward(ARLCharacter* TargetCharacter, const FRLRewardData& Reward, bool bShowPickupMessage = true);

	/** 보상이 적용되었을 때 방송되는 델리게이트 */
	UPROPERTY(BlueprintAssignable, Category = "Reward")
	FOnRewardAppliedSignature OnRewardApplied;

	/** 이번 판에 획득한 영구 버프 목록 (획득 순서, 같은 RewardID는 Count로 합산) */
	UFUNCTION(BlueprintPure, Category = "Reward|History")
	const TArray<FRLAcquiredReward>& GetAcquiredRewards() const { return AcquiredRewards; }

	/** 획득 기록을 비웁니다. 새 런 시작 시 ARLCharacter::BeginPlay에서 호출됩니다. */
	UFUNCTION(BlueprintCallable, Category = "Reward|History")
	void ResetAcquiredRewards();

	/** 세이브에서 읽은 획득 기록으로 교체합니다. (이어하기/스테이지 이동 시 URLSaveSubsystem이 호출) */
	void RestoreAcquiredRewards(const TArray<FRLAcquiredReward>& InRewards);

	/**
	 * 이번 런에 고른 카드/증강 중 해당 시너지 태그의 개수 (같은 카드를 여러 번 고르면 그만큼 모두 셈).
	 * 상점 축복(태그 없음)과 캐릭터 기본 스킬 속성은 세지 않습니다.
	 */
	UFUNCTION(BlueprintPure, Category = "Reward|Synergy", meta = (GameplayTagFilter = "Synergy"))
	int32 GetSynergyCount(FGameplayTag SynergyTag) const;

	/** 해당 시너지 태그의 현재 단계 (0 = 1단계 미만, 단계 숫자는 URLSynergyLibrary) */
	UFUNCTION(BlueprintPure, Category = "Reward|Synergy", meta = (GameplayTagFilter = "Synergy"))
	int32 GetSynergyTier(FGameplayTag SynergyTag) const;

	/**
	 * [테스트] 해당 태그 카드를 Count장 고른 것처럼 획득 기록에 더합니다. (스탯 효과 없는 테스트용 카드)
	 * 실제 획득과 같이 OnAcquiredRewardsChanged → 효과 재계산, OnSynergyTierChanged → 단계 알림이 나갑니다.
	 * 획득 기록에 남으므로 스테이지 이동/저장에도 유지됩니다. 콘솔: ARLCharacter::TestAddSynergy
	 */
	UFUNCTION(BlueprintCallable, Category = "Cheat|Synergy", meta = (GameplayTagFilter = "Synergy"))
	void DebugAddSynergyCount(FGameplayTag SynergyTag, int32 Count);

	/** [테스트] DebugAddSynergyCount로 더한 개수만 지웁니다. (실제로 고른 카드는 유지, 단계 알림 없음) Tag가 비면 전체 */
	UFUNCTION(BlueprintCallable, Category = "Cheat|Synergy", meta = (GameplayTagFilter = "Synergy"))
	void DebugResetSynergyCounts(FGameplayTag SynergyTag);

	/** "Fire" / "화염" / "Synergy.Fire" 같은 입력을 시너지 태그로 바꿉니다. 못 찾으면 빈 태그 */
	static FGameplayTag FindSynergyTagByName(const FString& Name);

	/**
	 * 카드/증강을 골라서 시너지 단계가 바뀌었을 때 방송 (예: "화염 시너지 1단계!" 알림).
	 * 이어하기 복원 / 새 런 초기화로 바뀐 경우에는 방송하지 않습니다. (효과 재계산은 OnAcquiredRewardsChanged 사용)
	 */
	UPROPERTY(BlueprintAssignable, Category = "Reward|Synergy")
	FOnSynergyTierChangedSignature OnSynergyTierChanged;

	/**
	 * 시너지 태그가 생기기 전 세이브의 카드처럼 태그가 빈 보상에 태그를 채웁니다.
	 * 증강은 증강 DA에서, 일반 카드는 보상 풀의 같은 RewardID에서 가져옵니다. (상점 축복은 풀에 없어 빈 채로 유지)
	 */
	void FillMissingSynergyTag(FRLRewardData& Reward) const;

	/** 획득 기록에 남길 보상인지 (시너지 태그가 없고 체력 회복처럼 일회성 효과만 있는 보상은 false) */
	UFUNCTION(BlueprintPure, Category = "Reward|History")
	static bool IsPersistentReward(const FRLRewardData& Reward);

	/** 획득 기록이 바뀌었을 때(추가/초기화) 방송. 인벤토리 버프 탭이 여기에 연결해 목록을 갱신합니다. */
	UPROPERTY(BlueprintAssignable, Category = "Reward|History")
	FOnAcquiredRewardsChangedSignature OnAcquiredRewardsChanged;

	/** 월드 컨텍스트 객체로부터 서브시스템을 쉽게 가져오는 정적 헬퍼 함수 */
	UFUNCTION(BlueprintPure, Category = "Reward", meta = (WorldContext = "WorldContextObject"))
	static URLRewardSubsystem* GetRewardSubsystem(const UObject* WorldContextObject);

	/** 현재 등록된 전체 보상 풀 조회 */
	UFUNCTION(BlueprintPure, Category = "Reward")
	const TArray<FRLRewardData>& GetRewardPool() const { return RewardPool; }

protected:
	UPROPERTY()
	TArray<FRLRewardData> RewardPool;

	/** Content/DataAsset/Augment/에서 자동 수집된 전체 증강 DA 풀 */
	UPROPERTY()
	TArray<TObjectPtr<URLAugmentData>> AugmentPool;

	// 이번 판 획득 기록. GameInstance 서브시스템이라 스테이지 이동(OpenLevel)에도 유지된다.
	// 이어하기용으로 FRLRunSaveData::AcquiredRewards에도 저장된다.
	UPROPERTY()
	TArray<FRLAcquiredReward> AcquiredRewards;

	void RecordAcquiredReward(const FRLRewardData& Reward);

	// 마지막으로 확인한 태그별 시너지 단계 (단계 변화 감지용)
	TMap<FGameplayTag, int32> CachedSynergyTiers;

	/** 태그별 단계를 다시 계산해 캐시를 갱신합니다. bBroadcast면 바뀐 태그마다 OnSynergyTierChanged 방송 */
	void RefreshSynergyTiers(bool bBroadcast);

	/** 태그별 고른 개수를 로그로 남깁니다 (시너지 확인용). */
	void LogSynergyCounts(const TCHAR* Context) const;

	/** 기본 제공 보상 풀 구축 (DataAsset이 없어도 즉시 동작하도록 16+종의 풍부한 보상 탑재) */
	void BuildDefaultRewardPool();

	/** DA_ItemPool에 속성 피해 증가/속성 강화 카드가 아직 없으면 기본 속성 보상 카드를 보충합니다. */
	void EnsureDefaultElementRewards();
};
