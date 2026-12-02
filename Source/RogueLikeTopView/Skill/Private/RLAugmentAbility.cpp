#include "RLAugmentAbility.h"
#include "RLCharacter.h"
#include "RLStatComponent.h"
#include "RLGroundAreaEffect.h"
#include "RLGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"

URLAugmentAbility::URLAugmentAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
}

void URLAugmentAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	BoundSkillData = Spec ? Cast<URLSkillData>(Spec->SourceObject.Get()) : nullptr;
	OwnerCharacter = ActorInfo ? Cast<ARLCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	if (Spec)
	{
		BoundSlot = static_cast<ESkillSlot>(Spec->InputID);
	}

	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC || !BoundSkillData || !OwnerCharacter)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	SubscribedEventTags.Reset();
	SubscribedEventTags.AddTag(RLGameplayTags::Skill_Event_Cast);
	SubscribedEventTags.AddTag(RLGameplayTags::Skill_Event_Hit);
	SubscribedEventTags.AddTag(RLGameplayTags::Skill_Event_DashEnd);
	SubscribedEventTags.AddTag(RLGameplayTags::Skill_Event_ProjectileHit);

	EventDelegateHandle = ASC->AddGameplayEventTagContainerDelegate(
		SubscribedEventTags,
		FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(this, &URLAugmentAbility::HandleSkillGameplayEvent));
}

void URLAugmentAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (EventDelegateHandle.IsValid())
		{
			ASC->RemoveGameplayEventTagContainerDelegate(SubscribedEventTags, EventDelegateHandle);
			EventDelegateHandle.Reset();
		}
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void URLAugmentAbility::HandleSkillGameplayEvent(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
	if (!Payload || !BoundSkillData || !OwnerCharacter)
	{
		return;
	}

	// ★ 시전자의 모든 스킬 이벤트가 들어오므로, 반드시 자기 슬롯의 스킬 DA 복사본인지 확인합니다.
	if (Payload->OptionalObject.Get() != BoundSkillData.Get())
	{
		return;
	}

	AActor* TargetActor = const_cast<AActor*>(Payload->Target.Get());
	FVector EventLocation = OwnerCharacter->GetActorLocation();

	if (Payload->TargetData.Num() > 0)
	{
		if (const FHitResult* HitResult = Payload->TargetData.Get(0)->GetHitResult())
		{
			if (!HitResult->ImpactPoint.IsZero())
			{
				EventLocation = HitResult->ImpactPoint;
			}
			else if (!HitResult->Location.IsZero())
			{
				EventLocation = HitResult->Location;
			}
		}
	}
	else if (TargetActor)
	{
		EventLocation = TargetActor->GetActorLocation();
	}

	OnSkillEvent(EventTag, EventLocation, TargetActor);
}

FRLDamageData URLAugmentAbility::MakeAugmentDamageData(float BaseDamage, float ADScaling, float APScaling, FGameplayTag Element) const
{
	FRLDamageData DamageData;
	DamageData.BaseDamage = BaseDamage;
	DamageData.KnockbackForce = 0.0f;
	DamageData.HitStopDuration = 0.0f;
	DamageData.Element = Element;
	DamageData.DamageCauser = OwnerCharacter;

	if (const URLStatComponent* Stat = OwnerCharacter ? OwnerCharacter->GetStatComponent() : nullptr)
	{
		const float BonusDamage = (Stat->AttackPower * ADScaling) + (Stat->AbilityPower * APScaling);
		DamageData.BaseDamage = Stat->EvaluateDamage(BaseDamage + BonusDamage, DamageData.bIsCritical);
	}

	return DamageData;
}

// ========================================================
// URLGA_Aug_DashFireField: 돌진 끝 위치에 화염 장판 생성
// ========================================================
URLGA_Aug_DashFireField::URLGA_Aug_DashFireField()
{
}

void URLGA_Aug_DashFireField::OnSkillEvent_Implementation(FGameplayTag EventTag, FVector Location, AActor* Target)
{
	if (EventTag != RLGameplayTags::Skill_Event_DashEnd || !OwnerCharacter)
	{
		return;
	}

	UWorld* World = OwnerCharacter->GetWorld();
	if (!World)
	{
		return;
	}

	const FRLDamageData FieldDamage = MakeAugmentDamageData(
		FieldBaseDamage, FieldADScaling, FieldAPScaling, RLGameplayTags::Skill_Element_Fire);

	TSubclassOf<AActor> TargetClass = FireFieldClass;
	if (!TargetClass)
	{
		TargetClass = LoadClass<AActor>(nullptr, TEXT("/Game/DataAsset/Sorceress/BluePrint/BP_Sorceress_W_Field.BP_Sorceress_W_Field_C"));
	}

	if (TargetClass)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = OwnerCharacter;
		SpawnParams.Instigator = OwnerCharacter;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (AActor* Spawned = World->SpawnActor<AActor>(TargetClass, Location, FRotator::ZeroRotator, SpawnParams))
		{
			if (ARLGroundAreaEffect* GroundEffect = Cast<ARLGroundAreaEffect>(Spawned))
			{
				GroundEffect->DamageData = FieldDamage;
				// SourceSkill은 비워두어 장판 틱이 스킬 이벤트를 무한 재발동하지 않도록 함
				GroundEffect->SourceSkill = nullptr;
			}
			return;
		}
	}

	// 장판 BP를 찾지 못한 경우 즉발 광역 화염 피해 폴백
	OwnerCharacter->CreateLocationHitbox(Location, FallbackRadius, FieldDamage, false);
}

// ========================================================
// URLGA_Aug_ProjectileBurst: 투사체 적중 지점 폭발
// ========================================================
URLGA_Aug_ProjectileBurst::URLGA_Aug_ProjectileBurst()
{
}

void URLGA_Aug_ProjectileBurst::OnSkillEvent_Implementation(FGameplayTag EventTag, FVector Location, AActor* Target)
{
	if (EventTag != RLGameplayTags::Skill_Event_ProjectileHit || !OwnerCharacter)
	{
		return;
	}

	// 폭발 피해는 Element를 비워 2차 연쇄/무한 루프 방지
	const FRLDamageData BurstDamage = MakeAugmentDamageData(
		BurstBaseDamage, BurstADScaling, BurstAPScaling, FGameplayTag());

	OwnerCharacter->CreateLocationHitbox(Location, BurstRadius, BurstDamage, false);
}
