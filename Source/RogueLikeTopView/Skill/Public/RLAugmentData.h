#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "RLSkillData.h"
#include "RLAugmentData.generated.h"

class ARLCharacter;
class URLAugmentAbility;
class UTexture2D;

/**
 * 스킬 증강 데이터 애셋 (증강 1개 = DA 1개 + 선택적 효과 BP 1개).
 *
 * - 조건: RequiredSkillTags / BlockedSkillTags / AllowedCharacters 로 대상 스킬을 태그 기반 판정.
 * - 값 덮어쓰기: URLSkillComponent::ApplyAugment가 원본 스킬 DA를 DuplicateObject로 복사한 뒤
 *   이 애셋의 수치/속성/시전방식을 복사본에 덮어씁니다 (원본 DA는 절대 수정하지 않음).
 * - 추가 효과: EffectAbility(URLAugmentAbility 파생 BP)가 지정되어 있으면 시전자 ASC에 부여되어
 *   해당 슬롯 스킬의 이벤트(Cast/Hit/DashEnd/ProjectileHit)에 반응합니다.
 */
UCLASS(BlueprintType)
class ROGUELIKETOPVIEW_API URLAugmentData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// ==========================================
	// 기본 표시 정보 (보상 카드 / 인벤토리 UI)
	// ==========================================
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Basic")
	FName AugmentID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Basic")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Basic", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Basic")
	TObjectPtr<UTexture2D> Icon = nullptr;

	/** 뽑기 가중치 (스킬 태그 수와 무관하게 이 값만 사용) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Basic", meta = (ClampMin = "0.01"))
	float SelectionWeight = 1.0f;

	/** 시너지 태그 (Synergy.*). 카드로 뽑힐 때 FRLRewardData::SynergyTag로 복사되어 개수에 포함됩니다. (스킬 피해 속성인 ElementOverride와는 별개) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Basic", meta = (Categories = "Synergy"))
	FGameplayTag SynergyTag;

	/**
	 * 다른 스킬 슬롯에도 같은 증강이 다시 등장할 수 있는지 여부.
	 * true이거나 ElementOverride가 설정된 속성 부여 증강은 이미 고른 뒤에도 다른 빈 슬롯 후보로 다시 등장합니다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Basic")
	bool bAllowMultipleSlots = false;

	// ==========================================
	// 장착 대상 조건 (태그 기반 판정)
	// ==========================================
	/** 대상 스킬이 반드시 모두 가지고 있어야 하는 태그 (예: Skill.Type.Dash, Skill.Type.Charge) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Condition")
	FGameplayTagContainer RequiredSkillTags;

	/** 대상 스킬이 하나라도 가지고 있으면 장착 불가인 태그 (예: Skill.Slot.LMB → 평타 제외) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Condition")
	FGameplayTagContainer BlockedSkillTags;

	/** 허용 캐릭터 클래스 목록 (비어 있으면 모든 캐릭터 허용) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Condition")
	TArray<TSoftClassPtr<ARLCharacter>> AllowedCharacters;

	// ==========================================
	// 스킬 복사본 값 덮어쓰기 (값 변경형 증강)
	// ==========================================
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override")
	bool bOverrideCastType = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override", meta = (EditCondition = "bOverrideCastType"))
	ESkillCastType CastTypeOverride = ESkillCastType::Instant;

	/** 쿨타임 배율 (예: 0.7 = 쿨타임 30% 감소) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override", meta = (ClampMin = "0.1"))
	float CooldownMultiplier = 1.0f;

	/** 기본 피해 배율 (예: 0.85 = 피해 15% 감소) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override", meta = (ClampMin = "0.1"))
	float DamageMultiplier = 1.0f;

	/** 물리(AD) 계수 증감 (예: -0.4) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override")
	float ADScalingDelta = 0.0f;

	/** 마법(AP) 계수 증감 (예: +0.6) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override")
	float APScalingDelta = 0.0f;

	/** 스킬에 부여할 속성 태그 (비워두면 기존 속성 유지) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override", meta = (Categories = "Skill.Element"))
	FGameplayTag ElementOverride;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override")
	bool bOverrideMinChargeTime = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override", meta = (EditCondition = "bOverrideMinChargeTime", ClampMin = "0.0"))
	float MinChargeTimeOverride = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override")
	bool bOverrideCastDuration = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override", meta = (EditCondition = "bOverrideCastDuration", ClampMin = "0.0"))
	float CastDurationOverride = 0.0f;

	/** 스킬 복사본에 추가로 붙일 태그 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Override")
	FGameplayTagContainer AddedSkillTags;

	// ==========================================
	// 추가 효과 어빌리티 (추가 효과형 증강, 선택)
	// ==========================================
	/** URLAugmentAbility 파생 BP (예: GA_Aug_DashFireField, GA_Aug_ProjectileBurst) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment|Effect")
	TSubclassOf<URLAugmentAbility> EffectAbility;

	// ==========================================
	// 유틸리티
	// ==========================================
	/** 이 증강을 해당 캐릭터의 특정 슬롯 스킬에 붙일 수 있는지 판정합니다. */
	UFUNCTION(BlueprintPure, Category = "Augment")
	bool CanApplyToSkill(const ARLCharacter* Character, ESkillSlot Slot, const URLSkillData* Skill) const;

	/** 이 증강이 다른 슬롯에도 재등장 가능한지 (bAllowMultipleSlots 또는 속성 부여 증강) */
	UFUNCTION(BlueprintPure, Category = "Augment")
	bool CanAppearOnMultipleSlots() const { return bAllowMultipleSlots || ElementOverride.IsValid(); }

	/** 이 증강의 대표 속성 태그 반환 (ElementOverride → AddedSkillTags → RequiredSkillTags 순으로 Skill.Element.* 조회) */
	UFUNCTION(BlueprintPure, Category = "Augment")
	FGameplayTag GetElementTag() const;
};
