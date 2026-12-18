#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GameplayTagContainer.h"
#include "RLSynergyLibrary.generated.h"

/**
 * 시너지 단계 규칙을 한 곳에서 관리하는 함수 라이브러리.
 * - 단계 숫자(4 / 8 / 12)는 여기 SynergyTierThresholds 한 곳에만 둡니다. UI(BFL_Synergy)도 이 함수를 읽습니다.
 * - 개수는 이번 런에 고른 카드/증강만 셉니다 (상점 축복, 캐릭터 기본 스킬 속성 제외) → URLRewardSubsystem::GetSynergyCount
 */
UCLASS()
class ROGUELIKETOPVIEW_API URLSynergyLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 단계별 필요 개수 (오름차순). [0] = 1단계 */
	static const TArray<int32>& GetTierThresholdsRef();

	/** 단계별 필요 개수 목록 (예: [4, 8, 12]) */
	UFUNCTION(BlueprintPure, Category = "Synergy")
	static TArray<int32> GetSynergyTierThresholds();

	/** 최종 단계 번호 (단계 수) */
	UFUNCTION(BlueprintPure, Category = "Synergy")
	static int32 GetSynergyMaxTier();

	/** 해당 단계(1부터)에 필요한 개수. 범위 밖이면 0 */
	UFUNCTION(BlueprintPure, Category = "Synergy")
	static int32 GetSynergyThresholdForTier(int32 Tier);

	/** 개수 → 단계 (0 = 아직 1단계 미만) */
	UFUNCTION(BlueprintPure, Category = "Synergy")
	static int32 GetSynergyTierForCount(int32 Count);

	/** 이번 런에 고른 해당 태그 카드/증강 개수 */
	UFUNCTION(BlueprintPure, Category = "Synergy", meta = (WorldContext = "WorldContextObject", GameplayTagFilter = "Synergy"))
	static int32 GetSynergyCount(const UObject* WorldContextObject, FGameplayTag SynergyTag);

	/** 해당 태그의 현재 단계 (0 ~ GetSynergyMaxTier) */
	UFUNCTION(BlueprintPure, Category = "Synergy", meta = (WorldContext = "WorldContextObject", GameplayTagFilter = "Synergy"))
	static int32 GetSynergyTier(const UObject* WorldContextObject, FGameplayTag SynergyTag);

	/**
	 * 공격자(플레이어)의 시너지 단계. 플레이어 팀 ARLCharacter가 아니면 0.
	 * 적의 속성 상태이상 컴포넌트가 "때린 사람의 단계"를 조회할 때 사용합니다.
	 */
	static int32 GetSynergyTierForActor(const AActor* Actor, const FGameplayTag& SynergyTag);

	/** 시너지 태그 6종 (화염, 냉기, 번개, 무력, 비전, 수호 순) */
	UFUNCTION(BlueprintPure, Category = "Synergy")
	static TArray<FGameplayTag> GetAllSynergyTags();

	/** 태그 표시 이름 (예: 화염) */
	UFUNCTION(BlueprintPure, Category = "Synergy", meta = (GameplayTagFilter = "Synergy"))
	static FText GetSynergyDisplayName(FGameplayTag SynergyTag);

	/** 해당 태그 단계(1부터)의 효과 설명 (툴팁용). 범위 밖이면 빈 텍스트 */
	UFUNCTION(BlueprintPure, Category = "Synergy", meta = (GameplayTagFilter = "Synergy"))
	static FText GetSynergyTierDescription(FGameplayTag SynergyTag, int32 Tier);
};
