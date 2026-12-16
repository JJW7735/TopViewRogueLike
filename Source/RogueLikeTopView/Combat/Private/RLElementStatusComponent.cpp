#include "RLElementStatusComponent.h"
#include "RLCharacter.h"
#include "RLEnemyCharacter.h"
#include "RLHealthComponent.h"
#include "RLStatComponent.h"
#include "RLCombatFeedbackSubsystem.h"
#include "RLGameplayTags.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/World.h"

URLElementStatusComponent::URLElementStatusComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URLElementStatusComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearAllStatuses();
	Super::EndPlay(EndPlayReason);
}

ARLCharacter* URLElementStatusComponent::GetOwnerRLCharacter() const
{
	return Cast<ARLCharacter>(GetOwner());
}

void URLElementStatusComponent::ClearAllStatuses()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(BurnTickTimerHandle);
		TM.ClearTimer(BurnExpireTimerHandle);
		TM.ClearTimer(ChillExpireTimerHandle);
	}

	const bool bHadBurn = BurnStacks > 0;
	const bool bHadChill = ChillStacks > 0;

	BurnStacks = 0;
	LastFireDamageReference = 0.0f;
	LastFireCauser.Reset();

	ChillStacks = 0;
	LastIceCauser.Reset();
	ClearChillSlowEffect();

	if (bHadBurn)
	{
		OnElementStackChanged.Broadcast(RLGameplayTags::Skill_Element_Fire, 0, FireMaxStacks);
	}
	if (bHadChill)
	{
		OnElementStackChanged.Broadcast(RLGameplayTags::Skill_Element_Ice, 0, IceMaxStacks);
	}
}

void URLElementStatusComponent::ProcessElementalDamage(const FRLDamageData& DamageData, float FinalDamageAmount)
{
	// Element가 비어 있는 피해(일반 피해, 화상 틱, 화염 폭발, 번개 연쇄 등)는 무시 → 무한 루프 방지
	if (!DamageData.Element.IsValid() || FinalDamageAmount <= 0.0f)
	{
		return;
	}

	ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	if (!OwnerChar || (OwnerChar->GetHealthComponent() && OwnerChar->GetHealthComponent()->bIsDead))
	{
		return;
	}

	if (DamageData.Element == RLGameplayTags::Skill_Element_Fire)
	{
		HandleFireHit(DamageData, FinalDamageAmount);
	}
	else if (DamageData.Element == RLGameplayTags::Skill_Element_Ice)
	{
		HandleIceHit(DamageData, FinalDamageAmount);
	}
	else if (DamageData.Element == RLGameplayTags::Skill_Element_Lightning)
	{
		HandleLightningHit(DamageData, FinalDamageAmount);
	}
}

// ========================================================
// 화염 (Fire): 화상 스택 + 지속 피해 → 5스택 폭발 후 스택 0
// ========================================================
void URLElementStatusComponent::HandleFireHit(const FRLDamageData& DamageData, float FinalDamageAmount)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	BurnStacks++;
	LastFireDamageReference = FMath::Max(LastFireDamageReference, FinalDamageAmount);
	LastFireCauser = DamageData.DamageCauser;

	if (BurnStacks >= FireMaxStacks)
	{
		TriggerFireExplosion();
		return;
	}

	OnElementStackChanged.Broadcast(RLGameplayTags::Skill_Element_Fire, BurnStacks, FireMaxStacks);

	FTimerManager& TM = World->GetTimerManager();
	TM.SetTimer(BurnExpireTimerHandle, this, &URLElementStatusComponent::OnBurnExpired, BurnDuration, false);
	if (!TM.IsTimerActive(BurnTickTimerHandle))
	{
		TM.SetTimer(BurnTickTimerHandle, this, &URLElementStatusComponent::OnBurnTick, BurnTickInterval, true);
	}
}

void URLElementStatusComponent::OnBurnTick()
{
	ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	if (!OwnerChar || BurnStacks <= 0 || (OwnerChar->GetHealthComponent() && OwnerChar->GetHealthComponent()->bIsDead))
	{
		OnBurnExpired();
		return;
	}

	float FireEnhancementMultiplier = 1.0f;
	if (const ARLCharacter* CauserChar = Cast<ARLCharacter>(LastFireCauser.Get()))
	{
		if (const URLStatComponent* CauserStat = CauserChar->GetStatComponent())
		{
			FireEnhancementMultiplier += FMath::Max(0.0f, CauserStat->FireEnhancement) / 100.0f;
		}
	}

	const float DamagePerStack = FMath::Max(BurnMinTickDamagePerStack, LastFireDamageReference * BurnTickDamageRatioPerStack) * FireEnhancementMultiplier;

	FRLDamageData BurnTickDamage;
	BurnTickDamage.BaseDamage = DamagePerStack * BurnStacks;
	BurnTickDamage.KnockbackForce = 0.0f;
	BurnTickDamage.HitStopDuration = 0.0f;
	BurnTickDamage.DamageCauser = LastFireCauser.Get();
	// 2차 피해: Element는 비워 재발동 방지, DoT 틱에서는 역경직/카메라 쉐이크 억제 (데미지 숫자는 정상 표시)
	BurnTickDamage.Element = FGameplayTag();

	URLCombatFeedbackSubsystem* FeedbackSub = URLCombatFeedbackSubsystem::Get(OwnerChar);
	if (FeedbackSub)
	{
		FeedbackSub->BeginSuppressFeedback();
	}
	OwnerChar->ReceiveCustomDamageAtLocation(BurnTickDamage, OwnerChar->GetActorLocation());
	if (FeedbackSub)
	{
		FeedbackSub->EndSuppressFeedback();
	}
}

void URLElementStatusComponent::OnBurnExpired()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(BurnTickTimerHandle);
		TM.ClearTimer(BurnExpireTimerHandle);
	}

	const bool bHadBurn = BurnStacks > 0;
	BurnStacks = 0;
	LastFireDamageReference = 0.0f;
	LastFireCauser.Reset();

	if (bHadBurn)
	{
		OnElementStackChanged.Broadcast(RLGameplayTags::Skill_Element_Fire, 0, FireMaxStacks);
	}
}

void URLElementStatusComponent::TriggerFireExplosion()
{
	ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	UWorld* World = GetWorld();

	// 폭발 피해 전달 전에 스택과 타이머를 먼저 비워 재진입/무한 루프 차단
	AActor* Causer = LastFireCauser.Get();
	float FireEnhancementPercent = 0.0f;
	if (const ARLCharacter* CauserChar = Cast<ARLCharacter>(Causer))
	{
		if (const URLStatComponent* CauserStat = CauserChar->GetStatComponent())
		{
			FireEnhancementPercent = FMath::Max(0.0f, CauserStat->FireEnhancement);
		}
	}
	const float FireDamageScale = 1.0f + (FireEnhancementPercent / 100.0f);
	const float EffectiveExplosionRadius = FireExplosionRadius * FMath::Clamp(1.0f + (FireEnhancementPercent / 200.0f), 1.0f, 2.0f);
	const float ExplosionDamageAmount = FMath::Max(BurnMinTickDamagePerStack * FireMaxStacks, LastFireDamageReference * FireExplosionDamageMultiplier) * FireDamageScale;

	OnBurnExpired();

	if (!OwnerChar || !World)
	{
		return;
	}

	const FVector ExplosionOrigin = OwnerChar->GetActorLocation();
	const ERLTeam VictimTeam = OwnerChar->TeamID;

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Orange,
			FString::Printf(TEXT("🔥 [화염 폭발!] [%s] 주변 %.0fcm에 %.1f 광역 피해"), *OwnerChar->GetName(), EffectiveExplosionRadius, ExplosionDamageAmount));
	}

	OnElementReactionTriggered.Broadcast(RLGameplayTags::Skill_Element_Fire, ExplosionOrigin);

	// 대상 스냅샷 수집 후 피해 전달 (피해 중 사망/파괴로 이터레이터 깨짐 방지)
	TArray<ARLCharacter*> Targets;
	const float RadiusSq = EffectiveExplosionRadius * EffectiveExplosionRadius;
	for (TActorIterator<ARLCharacter> It(World); It; ++It)
	{
		ARLCharacter* Candidate = *It;
		if (!Candidate || Candidate->TeamID != VictimTeam)
		{
			continue;
		}
		if (Candidate->GetHealthComponent() && Candidate->GetHealthComponent()->bIsDead)
		{
			continue;
		}
		if (FVector::DistSquared(ExplosionOrigin, Candidate->GetActorLocation()) <= RadiusSq)
		{
			Targets.Add(Candidate);
		}
	}

	FRLDamageData ExplosionDamage;
	ExplosionDamage.BaseDamage = ExplosionDamageAmount;
	ExplosionDamage.KnockbackForce = 0.0f;
	ExplosionDamage.HitStopDuration = 0.0f;
	ExplosionDamage.DamageCauser = Causer;
	// 2차 피해: Element를 비워서 폭발이 화상 스택을 다시 쌓지 않도록 함
	ExplosionDamage.Element = FGameplayTag();

	// 2차 피해: 직전 스킬의 치명타 컨텍스트가 오적용되지 않도록 비치명타 컨텍스트를 명시적으로 푸시
	URLCombatFeedbackSubsystem* FeedbackSub = URLCombatFeedbackSubsystem::Get(this);
	for (ARLCharacter* Target : Targets)
	{
		if (IsValid(Target) && (!Target->GetHealthComponent() || !Target->GetHealthComponent()->bIsDead))
		{
			if (FeedbackSub)
			{
				FeedbackSub->PushDamageContext(Causer, ExplosionDamage, nullptr);
			}
			Target->ReceiveCustomDamageAtLocation(ExplosionDamage, ExplosionOrigin);
		}
	}
}

// ========================================================
// 냉기 (Ice): 둔화 스택 (-10%/스택) → 5스택 빙결 1.5초 (보스 면역)
// ========================================================
void URLElementStatusComponent::HandleIceHit(const FRLDamageData& DamageData, float FinalDamageAmount)
{
	ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	UWorld* World = GetWorld();
	if (!OwnerChar || !World)
	{
		return;
	}

	const ARLEnemyCharacter* EnemyChar = Cast<ARLEnemyCharacter>(OwnerChar);
	const bool bIsBoss = EnemyChar && EnemyChar->IsBossEnemy();
	const bool bCanFreeze = !bIsBoss && OwnerChar->CanBeStaggered();

	ChillStacks = FMath::Min(ChillStacks + 1, IceMaxStacks);
	LastIceCauser = DamageData.DamageCauser;

	if (ChillStacks >= IceMaxStacks && bCanFreeze)
	{
		float IceEnhancementScale = 1.0f;
		if (const ARLCharacter* CauserChar = Cast<ARLCharacter>(DamageData.DamageCauser))
		{
			if (const URLStatComponent* CauserStat = CauserChar->GetStatComponent())
			{
				IceEnhancementScale += FMath::Max(0.0f, CauserStat->IceEnhancement) / 100.0f;
			}
		}
		const float EffectiveFreezeDuration = FreezeDuration * IceEnhancementScale;

		// 일반/비보스 대상: 5스택 도달 → 빙결(기존 스턴 경로 재사용) + 스택 초기화
		OnChillExpired();

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Cyan,
				FString::Printf(TEXT("❄️ [빙결!] [%s] %.1f초 동안 빙결"), *OwnerChar->GetName(), EffectiveFreezeDuration));
		}

		OnElementReactionTriggered.Broadcast(RLGameplayTags::Skill_Element_Ice, OwnerChar->GetActorLocation());
		OwnerChar->ApplyStun(EffectiveFreezeDuration);
		return;
	}

	// 둔화 적용 (보스는 5스택에서도 빙결 없이 최대 둔화만 유지)
	RefreshChillSlowEffect();
	OnElementStackChanged.Broadcast(RLGameplayTags::Skill_Element_Ice, ChillStacks, IceMaxStacks);

	World->GetTimerManager().SetTimer(ChillExpireTimerHandle, this, &URLElementStatusComponent::OnChillExpired, ChillDuration, false);
}

void URLElementStatusComponent::RefreshChillSlowEffect()
{
	ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	URLStatComponent* StatComp = OwnerChar ? OwnerChar->GetStatComponent() : nullptr;
	if (!StatComp)
	{
		return;
	}

	// 기존 둔화 GE를 먼저 해제해야 현재 이동속도(버프/아이템 포함, 둔화 제외) 기준으로 정확히 -10%/스택 계산 가능
	StatComp->RemoveStatBonusEffect(ChillSlowEffectHandle);

	if (ChillStacks <= 0)
	{
		return;
	}

	float IceEnhancementScale = 1.0f;
	if (const ARLCharacter* CauserChar = Cast<ARLCharacter>(LastIceCauser.Get()))
	{
		if (const URLStatComponent* CauserStat = CauserChar->GetStatComponent())
		{
			IceEnhancementScale += FMath::Max(0.0f, CauserStat->IceEnhancement) / 100.0f;
		}
	}

	const float UnslowedMoveSpeed = FMath::Max(StatComp->GetStatValue(ERLTargetStat::MoveSpeed), 0.0f);
	const float SlowRatio = FMath::Clamp(ChillSlowRatioPerStack * IceEnhancementScale * ChillStacks, 0.0f, 0.80f);

	FRLStatBonus SlowBonus;
	SlowBonus.TargetStat = ERLTargetStat::MoveSpeed;
	SlowBonus.Value = -UnslowedMoveSpeed * SlowRatio;

	TArray<FRLStatBonus> Bonuses;
	Bonuses.Add(SlowBonus);
	ChillSlowEffectHandle = StatComp->ApplyRemovableStatBonuses(Bonuses);
}

void URLElementStatusComponent::ClearChillSlowEffect()
{
	ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	if (URLStatComponent* StatComp = OwnerChar ? OwnerChar->GetStatComponent() : nullptr)
	{
		StatComp->RemoveStatBonusEffect(ChillSlowEffectHandle);
	}
	else
	{
		ChillSlowEffectHandle.Invalidate();
	}
}

void URLElementStatusComponent::OnChillExpired()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChillExpireTimerHandle);
	}

	const bool bHadChill = ChillStacks > 0;
	ChillStacks = 0;
	LastIceCauser.Reset();
	ClearChillSlowEffect();

	if (bHadChill)
	{
		OnElementStackChanged.Broadcast(RLGameplayTags::Skill_Element_Ice, 0, IceMaxStacks);
	}
}

// ========================================================
// 번개 (Lightning): 근처 적 2명에게 50% 연쇄 피해 (재연쇄 없음)
// ========================================================
void URLElementStatusComponent::HandleLightningHit(const FRLDamageData& DamageData, float FinalDamageAmount)
{
	ARLCharacter* OwnerChar = GetOwnerRLCharacter();
	UWorld* World = GetWorld();
	if (!OwnerChar || !World || LightningChainMaxTargets <= 0)
	{
		return;
	}

	const FVector Origin = OwnerChar->GetActorLocation();
	const ERLTeam VictimTeam = OwnerChar->TeamID;
	const float RadiusSq = LightningChainRadius * LightningChainRadius;

	struct FChainCandidate
	{
		ARLCharacter* Target = nullptr;
		float DistSq = 0.0f;
	};

	TArray<FChainCandidate> Candidates;
	for (TActorIterator<ARLCharacter> It(World); It; ++It)
	{
		ARLCharacter* Candidate = *It;
		if (!Candidate || Candidate == OwnerChar || Candidate->TeamID != VictimTeam)
		{
			continue;
		}
		if (Candidate->GetHealthComponent() && Candidate->GetHealthComponent()->bIsDead)
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Origin, Candidate->GetActorLocation());
		if (DistSq <= RadiusSq)
		{
			Candidates.Add({ Candidate, DistSq });
		}
	}

	if (Candidates.Num() == 0)
	{
		return;
	}

	Candidates.Sort([](const FChainCandidate& A, const FChainCandidate& B)
	{
		return A.DistSq < B.DistSq;
	});

	float LightningEnhancementLevel = 0.0f;
	if (const ARLCharacter* CauserChar = Cast<ARLCharacter>(DamageData.DamageCauser))
	{
		if (const URLStatComponent* CauserStat = CauserChar->GetStatComponent())
		{
			LightningEnhancementLevel = FMath::Max(0.0f, CauserStat->LightningEnhancement);
		}
	}
	const int32 EffectiveMaxTargets = LightningChainMaxTargets + FMath::FloorToInt(LightningEnhancementLevel);
	const float EffectiveChainRatio = LightningChainDamageRatio + (0.10f * LightningEnhancementLevel);

	const int32 NumToChain = FMath::Min(EffectiveMaxTargets, Candidates.Num());
	const float ChainDamageAmount = FinalDamageAmount * EffectiveChainRatio;

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 1.8f, FColor::Yellow,
			FString::Printf(TEXT("⚡ [번개 연쇄!] 주변 %d명에게 %.1f 피해"), NumToChain, ChainDamageAmount));
	}

	OnElementReactionTriggered.Broadcast(RLGameplayTags::Skill_Element_Lightning, Origin);

	FRLDamageData ChainDamage;
	ChainDamage.BaseDamage = ChainDamageAmount;
	ChainDamage.KnockbackForce = 0.0f;
	ChainDamage.HitStopDuration = 0.0f;
	ChainDamage.DamageCauser = DamageData.DamageCauser;
	// 2차 피해: Element를 비워서 재연쇄(무한 루프) 방지
	ChainDamage.Element = FGameplayTag();

	// 2차 피해: 직전 스킬의 치명타 컨텍스트가 오적용되지 않도록 비치명타 컨텍스트를 명시적으로 푸시
	URLCombatFeedbackSubsystem* FeedbackSub = URLCombatFeedbackSubsystem::Get(this);
	for (int32 i = 0; i < NumToChain; ++i)
	{
		ARLCharacter* Target = Candidates[i].Target;
		if (IsValid(Target) && (!Target->GetHealthComponent() || !Target->GetHealthComponent()->bIsDead))
		{
			if (FeedbackSub)
			{
				FeedbackSub->PushDamageContext(DamageData.DamageCauser, ChainDamage, nullptr);
			}
			Target->ReceiveCustomDamageAtLocation(ChainDamage, Origin);
		}
	}
}
