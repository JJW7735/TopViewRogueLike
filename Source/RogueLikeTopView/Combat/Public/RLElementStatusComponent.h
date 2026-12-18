#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "GameplayEffectTypes.h"
#include "RLTypes.h"
#include "RLElementStatusComponent.generated.h"

class ARLCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnElementStackChangedSignature, FGameplayTag, ElementTag, int32, CurrentStacks, int32, MaxStacks);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnElementReactionTriggeredSignature, FGameplayTag, ElementTag, FVector, Location);

/**
 * 화염 / 냉기 / 번개 속성 상태이상을 처리하는 컴포넌트.
 * ARLCharacter에 부착되며, ARLCharacter::ReceiveCustomDamage에서 Element 태그가 유효한 피해를
 * 받았을 때 ProcessElementalDamage()가 호출됩니다.
 *
 * - 화염 (Skill.Element.Fire): 화상 스택 누적 + 지속 피해(갱신). 5스택 도달 시 주변 폭발 후 스택 0.
 * - 냉기 (Skill.Element.Ice): 둔화 스택 누적(이속 -10%/스택, ApplyRemovableStatBonuses). 5스택 도달 시 빙결 1.5초. 보스는 빙결 면역(둔화만 유지).
 * - 번개 (Skill.Element.Lightning): 근처 적 2명에게 50% 연쇄 피해.
 *
 * ※ 화상 틱 / 화염 폭발 / 번개 연쇄 등 2차 피해는 반드시 Element 태그를 비워서 보내 무한 루프를 방지합니다.
 *
 * ★ 시너지 단계 효과 (때린 사람 = 플레이어의 단계를 URLSynergyLibrary::GetSynergyTierForActor로 조회)
 * - 1단계 확률 발동 (TrySynergyProcs): 화염 20% 화상 1스택 / 냉기 20% 둔화 1스택 + 약한 냉기 피해 / 번개 15% 연쇄
 *   SourceSkill이 있는 타격만, 같은 속성 타격은 건너뜀, 대상별·속성별 내부 쿨, 재진입 방지
 * - 2단계: 화상·폭발 피해 ×1.5 / 빙결 시간 ×1.5 / 연쇄 대상 +1
 * - 3단계: 폭발 시 주변 적에게 화상 1스택 전파(전파로는 폭발하지 않음) / 빙결된 적이 받는 피해 ×1.3 / 연쇄 피해 ×2
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class ROGUELIKETOPVIEW_API URLElementStatusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URLElementStatusComponent();

	// ==========================================
	// ★ 델리게이트 (UI / VFX 훅)
	// ==========================================
	UPROPERTY(BlueprintAssignable, Category = "Element")
	FOnElementStackChangedSignature OnElementStackChanged;

	UPROPERTY(BlueprintAssignable, Category = "Element")
	FOnElementReactionTriggeredSignature OnElementReactionTriggered;

	// ==========================================
	// ★ 화염 (Burn / Explosion) 설정
	// ==========================================
	/** 폭발이 발동하는 화상 최대 스택 수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Fire", meta = (ClampMin = "1"))
	int32 FireMaxStacks = 5;

	/** 화상 지속 시간(초). 재적중 시 갱신 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Fire", meta = (ClampMin = "0.5"))
	float BurnDuration = 4.0f;

	/** 화상 지속 피해 틱 간격(초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Fire", meta = (ClampMin = "0.1"))
	float BurnTickInterval = 0.5f;

	/** 화상 1스택당 틱 피해 비율 (최근 화염 피해량 대비) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Fire", meta = (ClampMin = "0.01"))
	float BurnTickDamageRatioPerStack = 0.08f;

	/** 화상 1스택당 최소 틱 피해 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Fire", meta = (ClampMin = "0.0"))
	float BurnMinTickDamagePerStack = 2.0f;

	/** 5스택 화염 폭발 반경(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Fire", meta = (ClampMin = "50.0"))
	float FireExplosionRadius = 350.0f;

	/** 5스택 화염 폭발 피해 배율 (최근 화염 피해량 대비) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Fire", meta = (ClampMin = "0.1"))
	float FireExplosionDamageMultiplier = 1.5f;

	// ==========================================
	// ★ 냉기 (Chill / Freeze) 설정
	// ==========================================
	/** 빙결이 발동하는 냉기 최대 스택 수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Ice", meta = (ClampMin = "1"))
	int32 IceMaxStacks = 5;

	/** 냉기 둔화 지속 시간(초). 재적중 시 갱신 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Ice", meta = (ClampMin = "0.5"))
	float ChillDuration = 4.0f;

	/** 냉기 1스택당 이동속도 감소 비율 (0.1 = -10%/스택) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Ice", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float ChillSlowRatioPerStack = 0.10f;

	/** 5스택 도달 시 빙결(스턴) 지속 시간(초). 보스는 면역 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Ice", meta = (ClampMin = "0.1"))
	float FreezeDuration = 1.5f;

	// ==========================================
	// ★ 번개 (Chain Lightning) 설정
	// ==========================================
	/** 연쇄 피해가 튈 주변 최대 적 수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Lightning", meta = (ClampMin = "1"))
	int32 LightningChainMaxTargets = 2;

	/** 연쇄 피해 비율 (0.5 = 원래 적용 피해의 50%) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Lightning", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float LightningChainDamageRatio = 0.5f;

	/** 연쇄 탐색 반경(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Lightning", meta = (ClampMin = "50.0"))
	float LightningChainRadius = 550.0f;

	// ==========================================
	// ★ 시너지 단계 효과 설정 (피격자 쪽에서 처리, 단계는 공격자 기준)
	// ==========================================
	/** 화염 1단계: 공격 시 화상 1스택 확률 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SynergyFireProcChance = 0.20f;

	/** 냉기 1단계: 공격 시 둔화 1스택 + 약한 냉기 피해 확률 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SynergyIceProcChance = 0.20f;

	/** 냉기 1단계: 약한 냉기 피해 비율 (원래 타격 피해 대비, 냉기 피해% 추가 적용) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "0.0"))
	float SynergyIceProcDamageRatio = 0.15f;

	/** 번개 1단계: 공격 시 연쇄 확률 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SynergyLightningProcChance = 0.15f;

	/** 확률 발동 내부 쿨타임(초). 대상별·속성별 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "0.0"))
	float SynergyProcInternalCooldown = 0.5f;

	/** 화염 2단계: 화상 틱·폭발 피해 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "1.0"))
	float SynergyBurnDamageMultiplier = 1.5f;

	/** 냉기 2단계: 빙결 시간 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "1.0"))
	float SynergyFreezeDurationMultiplier = 1.5f;

	/** 냉기 3단계: 빙결 중 받는 피해 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "1.0"))
	float SynergyFrozenDamageTakenMultiplier = 1.3f;

	/** 번개 2단계: 연쇄 대상 추가 수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "0"))
	int32 SynergyLightningBonusTargets = 1;

	/** 번개 3단계: 연쇄 피해 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Element|Synergy", meta = (ClampMin = "1.0"))
	float SynergyLightningChainDamageMultiplier = 2.0f;

	// ==========================================
	// ★ 런타임 API
	// ==========================================
	/** ARLCharacter::ReceiveCustomDamage에서 호출. Element가 비어 있으면 아무 것도 하지 않습니다. */
	void ProcessElementalDamage(const FRLDamageData& DamageData, float FinalDamageAmount);

	/**
	 * 시너지 1단계 확률 발동 (ARLCharacter::ReceiveCustomDamage에서 속성 처리 뒤 호출).
	 * SourceSkill이 있는 타격만, 같은 속성 타격은 건너뜀, 대상별·속성별 내부 쿨, 재진입 방지.
	 */
	void TrySynergyProcs(const FRLDamageData& DamageData, float FinalDamageAmount);

	/** 지금 빙결 중인지 (냉기 3단계 받는 피해 증가 판정용) */
	UFUNCTION(BlueprintPure, Category = "Element")
	bool IsFrozen() const;

	/** 이 공격자에게 받는 피해 배율 (냉기 3단계: 빙결 중 ×1.3, 그 외 1.0) */
	float GetSynergyDamageTakenMultiplier(const AActor* DamageCauser) const;

	/** 사망 / 초기화 시 모든 속성 상태이상과 타이머/GE를 정리합니다. */
	UFUNCTION(BlueprintCallable, Category = "Element")
	void ClearAllStatuses();

	UFUNCTION(BlueprintPure, Category = "Element")
	int32 GetBurnStacks() const { return BurnStacks; }

	UFUNCTION(BlueprintPure, Category = "Element")
	int32 GetChillStacks() const { return ChillStacks; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleFireHit(const FRLDamageData& DamageData, float FinalDamageAmount);
	void HandleIceHit(const FRLDamageData& DamageData, float FinalDamageAmount);
	void HandleLightningHit(const FRLDamageData& DamageData, float FinalDamageAmount);

	void OnBurnTick();
	void OnBurnExpired();
	void TriggerFireExplosion();

	void RefreshChillSlowEffect();
	void ClearChillSlowEffect();
	void OnChillExpired();

	ARLCharacter* GetOwnerRLCharacter() const;

	/** 화염 3단계 전파: 화상 1스택 추가 (최대 스택 직전까지만 쌓여 전파로는 폭발하지 않음 → 연쇄 폭발 방지) */
	void AddSpreadBurnStack(AActor* Causer, float ReferenceDamage);

	/** 공격자의 해당 속성 시너지 단계 */
	static int32 GetCauserElementTier(const AActor* Causer, const FGameplayTag& ElementTag);

	// 시너지 확률 발동 마지막 시각 (속성 태그별, 내부 쿨 판정)
	TMap<FGameplayTag, double> LastSynergyProcTime;

	// 빙결이 끝나는 월드 시간 (냉기 3단계 판정)
	double FrozenUntilTime = 0.0;

	// 화염 런타임 상태
	int32 BurnStacks = 0;
	float LastFireDamageReference = 0.0f;
	TWeakObjectPtr<AActor> LastFireCauser;
	FTimerHandle BurnTickTimerHandle;
	FTimerHandle BurnExpireTimerHandle;

	// 냉기 런타임 상태
	int32 ChillStacks = 0;
	TWeakObjectPtr<AActor> LastIceCauser;
	FActiveGameplayEffectHandle ChillSlowEffectHandle;
	FTimerHandle ChillExpireTimerHandle;
};
