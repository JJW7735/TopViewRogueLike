#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayTagContainer.h"
#include "RLSkillData.h"
#include "RLTypes.h"
#include "RLGroundAreaEffect.h"
#include "RLAugmentAbility.generated.h"

class ARLCharacter;
class UFXSystemAsset;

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

	/** 파생 BP/C++에서 구현할 스킬 이벤트 콜백 (자기 슬롯 스킬 이벤트에만 호출됨) */
	UFUNCTION(BlueprintNativeEvent, Category = "Augment")
	void OnSkillEvent(FGameplayTag EventTag, FVector Location, AActor* Target);
	virtual void OnSkillEvent_Implementation(FGameplayTag EventTag, FVector Location, AActor* Target) {}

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

/**
 * 작열 돌진(URLGA_Aug_DashFireField)이 스폰하는 전용 화염 장판 액터 (ARLGroundAreaEffect 상속).
 * 진짜 화염 이펙트(NS_Free_Spells_Aura_Fire / P_ky_fireStorm)를 재생하고 Duration 동안
 * TickInterval마다 범위 내 적에게 화염 피해를 입힌 뒤 자동 소멸합니다.
 */
UCLASS(Blueprintable)
class ROGUELIKETOPVIEW_API ARLAugmentFireField : public ARLGroundAreaEffect
{
	GENERATED_BODY()

public:
	ARLAugmentFireField();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Augment|FireField", meta = (ClampMin = "50.0"))
	float FieldRadius = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Augment|FireField", meta = (ClampMin = "0.5"))
	float Duration = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Augment|FireField", meta = (ClampMin = "0.1"))
	float TickInterval = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Augment|FireField")
	TObjectPtr<UFXSystemAsset> FieldVFX = nullptr;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void OnFieldTick();

	FTimerHandle TickTimerHandle;
};

/**
 * 돌진 종료(Skill.Event.DashEnd) 위치에 화염 장판(ARLGroundAreaEffect)을 생성하는 증강 어빌리티 베이스.
 * Content/Blueprint/Augment/GA_Aug_DashFireField 의 C++ 부모 클래스.
 */
UCLASS(Blueprintable)
class ROGUELIKETOPVIEW_API URLGA_Aug_DashFireField : public URLAugmentAbility
{
	GENERATED_BODY()

public:
	URLGA_Aug_DashFireField();

	/** 스폰할 장판 액터 클래스 (비워두면 ARLAugmentFireField 사용) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|DashFireField")
	TSubclassOf<AActor> FireFieldClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|DashFireField", meta = (ClampMin = "0.0"))
	float FieldBaseDamage = 18.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|DashFireField")
	float FieldADScaling = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|DashFireField")
	float FieldAPScaling = 0.45f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|DashFireField", meta = (ClampMin = "50.0"))
	float FieldRadius = 250.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|DashFireField", meta = (ClampMin = "0.5"))
	float FieldDuration = 3.5f;

	virtual void OnSkillEvent_Implementation(FGameplayTag EventTag, FVector Location, AActor* Target) override;
};

/**
 * 투사체 적중(Skill.Event.ProjectileHit) 지점에 광역 폭발 피해 + 폭발 이펙트를 주는 증강 어빌리티 베이스.
 * Content/Blueprint/Augment/GA_Aug_ProjectileBurst 의 C++ 부모 클래스.
 */
UCLASS(Blueprintable)
class ROGUELIKETOPVIEW_API URLGA_Aug_ProjectileBurst : public URLAugmentAbility
{
	GENERATED_BODY()

public:
	URLGA_Aug_ProjectileBurst();

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|ProjectileBurst", meta = (ClampMin = "50.0"))
	float BurstRadius = 260.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|ProjectileBurst", meta = (ClampMin = "0.0"))
	float BurstBaseDamage = 25.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|ProjectileBurst")
	float BurstADScaling = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|ProjectileBurst")
	float BurstAPScaling = 0.45f;

	/** 폭발 시 재생할 VFX (비워두면 NS_Free_Spells_Explosion 자동 로드) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Augment|ProjectileBurst")
	TObjectPtr<UFXSystemAsset> BurstVFX = nullptr;

	virtual void OnSkillEvent_Implementation(FGameplayTag EventTag, FVector Location, AActor* Target) override;
};
