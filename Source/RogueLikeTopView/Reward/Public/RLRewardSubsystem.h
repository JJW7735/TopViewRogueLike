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
	 * 캐릭터의 보유 속성을 반영해 무작위 N개의 보상 카드를 추첨합니다 (레벨업/일반 상자용).
	 * - 보유하지 않은 속성 전용 카드는 제외해 낭비 카드를 막습니다.
	 * - 보유 중인 속성의 피해 증가/속성 강화 카드는 ElementSynergyWeightBonusPerSkill 배율로 가중치가 상승합니다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Reward")
	TArray<FRLRewardData> RollRewardsForCharacter(ARLCharacter* Character, int32 Count = 3);

	/**
	 * ★ 증강 3지선다 추첨:
	 * (증강이 아직 없는 슬롯 × 조건을 통과하는 증강) 중 서로 다른 증강을
	 * 증강 DA의 SelectionWeight + 보유 속성 시너지 보정 가중치로 최대 Count개 뽑아 FRLRewardData 카드 배열로 반환합니다.
	 * 붙일 수 있는 증강/슬롯이 없으면 빈 배열을 반환합니다 (호출 측에서 일반 카드로 폴백).
	 */
	UFUNCTION(BlueprintCallable, Category = "Reward|Augment")
	TArray<FRLRewardData> RollAugments(ARLCharacter* Character, int32 Count = 3);

	/** 보유한 같은 속성 스킬 1개당 해당 속성 증강의 추첨 가중치 추가 배율 (1.5 = 1개 보유 시 2.5배, 2개 보유 시 4.0배) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reward|Augment", meta = (ClampMin = "0.0"))
	float ElementSynergyWeightBonusPerSkill = 1.5f;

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

	/** 태그별 고른 개수를 로그로 남깁니다 (시너지 확인용). */
	void LogSynergyCounts(const TCHAR* Context) const;

	/** 기본 제공 보상 풀 구축 (DataAsset이 없어도 즉시 동작하도록 16+종의 풍부한 보상 탑재) */
	void BuildDefaultRewardPool();

	/** DA_ItemPool에 속성 피해 증가/속성 강화 카드가 아직 없으면 기본 속성 보상 카드를 보충합니다. */
	void EnsureDefaultElementRewards();
};
