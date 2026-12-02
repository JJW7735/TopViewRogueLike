#include "RLAugmentAbility.h"
#include "RLCharacter.h"
#include "RLStatComponent.h"
#include "RLGameplayTags.h"
#include "AbilitySystemComponent.h"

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
