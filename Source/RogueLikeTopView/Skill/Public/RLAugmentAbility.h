#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayTagContainer.h"
#include "RLSkillData.h"
#include "RLTypes.h"
#include "RLAugmentAbility.generated.h"

class ARLCharacter;

/**
 * 추가 효과형 증강 BP의 C++ 부모 클래스 (예: GA_Aug_DashFireField, GA_Aug_ProjectileBurst).
 *
 * - URLSkillComponent::ApplyAugment가 SourceObject = 증강 스킬 DA 복사본, InputID = 대상 슬롯으로
 *   이 어빌리티를 부여하고 즉시 활성화합니다.
 * - 시전자 ASC의 스킬 이벤트(Skill.Event.Cast / Hit / DashEnd / ProjectileHit)를 구독하되,
 *   Payload.OptionalObject == BoundSkillData 인 이벤트(자기 슬롯 스킬)에만 반응합니다.
 * - 파생 BP는 Event OnSkillEvent(EventTag, Location, Target) 만 구현하면 됩니다.
 */
UCLASS(Abstract, Blueprintable)
class ROGUELIKETOPVIEW_API URLAugmentAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	URLAugmentAbility();

	/** 파생 BP에서 구현할 스킬 이벤트 콜백 (자기 슬롯 스킬 이벤트에만 호출됨) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Augment")
	void OnSkillEvent(FGameplayTag EventTag, FVector Location, AActor* Target);

	UFUNCTION(BlueprintPure, Category = "Augment")
	ESkillSlot GetBoundSlot() const { return BoundSlot; }

	UFUNCTION(BlueprintPure, Category = "Augment")
	URLSkillData* GetBoundSkillData() const { return BoundSkillData; }

	UFUNCTION(BlueprintPure, Category = "Augment")
	ARLCharacter* GetOwnerRLCharacter() const { return OwnerCharacter; }

	/**
	 * 증강 추가 효과(장판/폭발 등)용 FRLDamageData를 시전자 스탯(AD/AP/치명타)을 반영해 생성하는 편의 함수.
	 * Element를 비우면 무속성, 지정하면 해당 속성으로 피해가 들어갑니다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Augment")
	FRLDamageData MakeAugmentDamageData(float BaseDamage, float ADScaling = 0.0f, float APScaling = 0.0f, FGameplayTag Element = FGameplayTag()) const;

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(BlueprintReadOnly, Category = "Augment")
	ESkillSlot BoundSlot = ESkillSlot::Slot_Q;

	UPROPERTY(BlueprintReadOnly, Category = "Augment")
	TObjectPtr<URLSkillData> BoundSkillData = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Augment")
	TObjectPtr<ARLCharacter> OwnerCharacter = nullptr;

private:
	void HandleSkillGameplayEvent(FGameplayTag EventTag, const FGameplayEventData* Payload);

	FGameplayTagContainer SubscribedEventTags;
	FDelegateHandle EventDelegateHandle;
};
