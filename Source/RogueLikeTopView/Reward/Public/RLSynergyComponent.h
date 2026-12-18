#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "RLRewardTypes.h"
#include "RLSynergyComponent.generated.h"

class ARLCharacter;
class URLRewardSubsystem;

/**
 * 시너지 단계의 스탯 효과(무력 / 비전 / 수호)를 플레이어에게 적용하는 컴포넌트.
 * ARLCharacter에 기본으로 붙지만 플레이어 팀일 때만 동작합니다.
 *
 * - 고른 카드/증강 기록이 바뀔 때(획득 / 이어하기 복원 / 새 런 초기화)마다 다시 계산합니다.
 * - 보너스는 ApplyRemovableStatBonuses(Infinite GE) 하나로 겁니다 → 세이브에 저장되지 않으므로 이어하기 때 두 번 걸리지 않습니다.
 * - 다시 걸 때는 새 보너스를 먼저 걸고 이전 것을 제거합니다 (최대 체력이 잠깐 내려가 현재 체력이 깎이는 것 방지).
 * - 퍼센트 보너스는 기본값(카드/메타 강화 포함, 아이템·버프 제외) 기준입니다.
 *
 * 속성(화염/냉기/번개) 단계 효과는 URLElementStatusComponent / ARLCharacter::ReceiveCustomDamage 쪽에서 처리합니다.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class ROGUELIKETOPVIEW_API URLSynergyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLSynergyComponent();

	// ==========================================
	// ★ 무력 (Might)
	// ==========================================
	/** 1단계: 공격력 증가율 (0.10 = 기본 공격력의 +10%) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Might")
	float MightAttackPowerRatio = 0.10f;

	/** 2단계: 치명타 확률 증가 (%p) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Might")
	float MightCritChanceBonus = 10.0f;

	/** 3단계: 치명타 피해 배율 증가 (0.5 = +50%) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Might")
	float MightCritDamageBonus = 0.5f;

	// ==========================================
	// ★ 비전 (Arcane)
	// ==========================================
	/** 단계별 쿨타임 감소율(%) (1/2/3단계, 누적 아님) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Arcane")
	TArray<float> ArcaneCooldownReductionByTier = { 10.0f, 20.0f, 30.0f };

	// ==========================================
	// ★ 수호 (Guard)
	// ==========================================
	/** 1단계: 최대 체력 증가율 (0.15 = 기본 최대 체력의 +15%) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Guard")
	float GuardMaxHealthRatio = 0.15f;

	/** 2단계: 받는 피해 감소율 증가 (%p) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Guard")
	float GuardDamageReductionBonus = 10.0f;

	/** 3단계: 재생 간격(초)마다 최대 체력의 이 비율만큼 회복 (0.01 = 1%) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Guard")
	float GuardRegenRatioPerTick = 0.01f;

	/** 3단계: 재생 간격(초) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Guard", meta = (ClampMin = "0.1"))
	float GuardRegenInterval = 1.0f;

	/** 시너지 스탯 보너스를 지금 다시 계산합니다 (보통 자동. 스탯 기본값이 크게 바뀐 직후 수동 호출용) */
	UFUNCTION(BlueprintCallable, Category = "Synergy")
	void RecalculateSynergyEffects();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleAcquiredRewardsChanged();

	void TickGuardRegen();

	ARLCharacter* GetOwnerRLCharacter() const;
	bool IsPlayerOwned() const;

	TWeakObjectPtr<URLRewardSubsystem> BoundRewardSubsystem;

	// 현재 걸려 있는 시너지 스탯 보너스 GE
	FActiveGameplayEffectHandle SynergyStatHandle;

	// 마지막으로 건 보너스 (값이 같으면 다시 걸지 않음)
	TArray<FRLStatBonus> AppliedBonuses;

	FTimerHandle GuardRegenTimerHandle;
};
