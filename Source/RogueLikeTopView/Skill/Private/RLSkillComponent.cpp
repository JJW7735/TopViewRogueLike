#include "RLSkillComponent.h"
#include "RLCharacter.h"
#include "RLStatComponent.h"
#include "RLPlayerController.h"
#include "RLDecalIndicator.h"
#include "RLGameplayAbility_Skill.h"
#include "RLSkillAbilities.h"
#include "RLAugmentData.h"
#include "RLAugmentAbility.h"
#include "RLGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"

URLSkillComponent::URLSkillComponent()
{
	// 쿨타임 UI 방송용 (스킬 진행 자체는 GA의 틱 태스크가 처리)
	PrimaryComponentTick.bCanEverTick = true;
}

void URLSkillComponent::BeginPlay()
{
	Super::BeginPlay();
	OwnerCharacter = Cast<ARLCharacter>(GetOwner());

	if (GetWorld())
	{
		FActorSpawnParameters Params;
		Params.Owner = OwnerCharacter;
		DecalIndicator = GetWorld()->SpawnActor<ARLDecalIndicator>(ARLDecalIndicator::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);

		if (DecalIndicator)
		{
			DecalIndicator->SetIndicatorVisibility(false);
		}
	}

	// ★ 캐릭터 BP 클래스 디폴트에서 EquippedSkills 맵에 바로 넣어둔 스킬도 GA를 부여합니다.
	// (BP_Player_Blade/Sorceress/Destroyer는 EquipSkill이 아니라 이 맵으로 스킬을 지정함)
	// ARLCharacter::BeginPlay가 Super 호출 전에 InitAbilityActorInfo를 끝내두므로 여기서 GiveAbility 가능.
	const TMap<ESkillSlot, URLSkillData*> PresetSkills = EquippedSkills;
	for (const TPair<ESkillSlot, URLSkillData*>& Pair : PresetSkills)
	{
		EquipSkill(Pair.Key, Pair.Value);
	}
}

void URLSkillComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// 쿨타임 UI 브로드캐스트 (BP_RLCharacter가 바인딩)
	const URLStatComponent* StatComp = OwnerCharacter ? OwnerCharacter->GetStatComponent() : nullptr;
	const float AttackSpeedRate = StatComp ? FMath::Max(StatComp->AttackSpeed, 0.1f) : 1.0f;
	const float CooldownRate = StatComp ? (1.0f - StatComp->GetCooldownReductionPercent() / 100.0f) : 1.0f;

	for (const auto& Pair : EquippedSkills)
	{
		if (const URLSkillData* Skill = Pair.Value)
		{
			const float MaxCooldown = (Pair.Key == ESkillSlot::Slot_LMB)
				? (Skill->Cooldown / AttackSpeedRate)
				: Skill->Cooldown * CooldownRate;
			OnSkillCooldownChanged.Broadcast(Pair.Key, GetRemainingCooldown(Pair.Key), MaxCooldown);
		}
	}
}

// ========================================================
// 장착: 스킬 데이터 → GA 부여
// ========================================================
void URLSkillComponent::EquipSkill(ESkillSlot Slot, URLSkillData* NewSkill)
{
	EquipSkillInternal(Slot, NewSkill, false);
}

void URLSkillComponent::EquipSkillInternal(ESkillSlot Slot, URLSkillData* NewSkill, bool bIsAugmentedCopy)
{
	if (!bIsAugmentedCopy)
	{
		// 원본 스킬을 새로 장착하면 이 슬롯의 기존 증강은 해제
		ClearAugmentAbility(Slot);
		AppliedAugments.Remove(Slot);

		if (NewSkill)
		{
			OriginalSkills.Add(Slot, NewSkill);
		}
		else
		{
			OriginalSkills.Remove(Slot);
		}
	}

	EquippedSkills.Add(Slot, NewSkill);

	UAbilitySystemComponent* ASC = GetASC();
	if (!ASC)
	{
		return;
	}

	// 같은 슬롯의 기존 스킬 GA 회수 (스킬 교체 / 세이브 복원 / 증강 복사본 장착)
	if (const FGameplayAbilitySpecHandle* OldHandle = SkillSpecHandles.Find(Slot))
	{
		ASC->ClearAbility(*OldHandle);
		SkillSpecHandles.Remove(Slot);
	}

	if (!NewSkill)
	{
		return;
	}

	if (const TSubclassOf<URLGameplayAbility_Skill> AbilityClass = NewSkill->GetAbilityClass())
	{
		// InputID = 슬롯, SourceObject = 스킬 데이터 (GA가 활성화 시 꺼내 씀)
		FGameplayAbilitySpec Spec(AbilityClass, 1, static_cast<int32>(Slot), NewSkill);
		SkillSpecHandles.Add(Slot, ASC->GiveAbility(Spec));
	}
}

void URLSkillComponent::ClearAugmentAbility(ESkillSlot Slot)
{
	if (const FGameplayAbilitySpecHandle* OldAugHandle = AugmentAbilityHandles.Find(Slot))
	{
		if (UAbilitySystemComponent* ASC = GetASC())
		{
			ASC->ClearAbility(*OldAugHandle);
		}
		AugmentAbilityHandles.Remove(Slot);
	}
}

URLSkillData* URLSkillComponent::GetOriginalSkill(ESkillSlot Slot) const
{
	if (const TObjectPtr<URLSkillData>* Orig = OriginalSkills.Find(Slot))
	{
		return Orig->Get();
	}
	return EquippedSkills.FindRef(Slot);
}

bool URLSkillComponent::CanApplyAugment(ESkillSlot Slot, const URLAugmentData* Augment) const
{
	if (!Augment || HasAugment(Slot))
	{
		return false;
	}

	const URLSkillData* BaseSkill = GetOriginalSkill(Slot);
	if (!BaseSkill)
	{
		return false;
	}

	return Augment->CanApplyToSkill(OwnerCharacter, Slot, BaseSkill);
}

bool URLSkillComponent::ApplyAugment(ESkillSlot Slot, URLAugmentData* Augment)
{
	if (!Augment || HasAugment(Slot))
	{
		return false;
	}

	URLSkillData* BaseSkill = GetOriginalSkill(Slot);
	if (!BaseSkill)
	{
		return false;
	}

	// 원본 스킬이 아직 기록되지 않았으면 먼저 캐싱
	if (!OriginalSkills.Contains(Slot))
	{
		OriginalSkills.Add(Slot, BaseSkill);
	}

	// ★ 1. 원본 스킬 DA를 DuplicateObject로 복사 (원본 에셋은 절대 수정하지 않음, Outer=this + EquippedSkills UPROPERTY로 GC 방지)
	URLSkillData* AugmentedCopy = DuplicateObject<URLSkillData>(BaseSkill, this);
	if (!AugmentedCopy)
	{
		return false;
	}

	// ★ 2. 복사본에 증강 값 덮어쓰기
	if (Augment->bOverrideCastType)
	{
		AugmentedCopy->CastType = Augment->CastTypeOverride;
	}

	AugmentedCopy->Cooldown = FMath::Max(0.0f, AugmentedCopy->Cooldown * Augment->CooldownMultiplier);
	AugmentedCopy->DamageData.BaseDamage = FMath::Max(0.0f, AugmentedCopy->DamageData.BaseDamage * Augment->DamageMultiplier);
	AugmentedCopy->ADScaling = FMath::Max(0.0f, AugmentedCopy->ADScaling + Augment->ADScalingDelta);
	AugmentedCopy->APScaling = FMath::Max(0.0f, AugmentedCopy->APScaling + Augment->APScalingDelta);

	if (Augment->ElementOverride.IsValid())
	{
		// 기존 속성 태그(Skill.Element.*)가 있다면 제거한 뒤 새 속성 태그로 교체
		const FGameplayTag ElementRoot = RLGameplayTags::Skill_Element;
		TArray<FGameplayTag> OldElementTags;
		for (const FGameplayTag& Tag : AugmentedCopy->SkillTags)
		{
			if (Tag.MatchesTag(ElementRoot))
			{
				OldElementTags.Add(Tag);
			}
		}
		for (const FGameplayTag& OldTag : OldElementTags)
		{
			AugmentedCopy->SkillTags.RemoveTag(OldTag);
		}

		AugmentedCopy->DamageData.Element = Augment->ElementOverride;
		AugmentedCopy->SkillTags.AddTag(Augment->ElementOverride);
	}

	if (Augment->bOverrideMinChargeTime)
	{
		AugmentedCopy->MinChargeTime = Augment->MinChargeTimeOverride;
	}

	if (Augment->bOverrideCastDuration)
	{
		AugmentedCopy->CastDuration = Augment->CastDurationOverride;
	}

	if (Augment->AddedSkillTags.Num() > 0)
	{
		AugmentedCopy->SkillTags.AppendTags(Augment->AddedSkillTags);
	}

	// ★ 3. 복사본 장착 (기존 스킬 GA가 그대로 새 수치를 읽음)
	EquipSkillInternal(Slot, AugmentedCopy, true);
	AppliedAugments.Add(Slot, Augment);

	// ★ 4. 추가 효과 어빌리티가 있으면 ASC에 부여하고 즉시 활성화 (자기 슬롯 스킬 이벤트만 수신)
	ClearAugmentAbility(Slot);
	if (Augment->EffectAbility)
	{
		if (UAbilitySystemComponent* ASC = GetASC())
		{
			FGameplayAbilitySpec AugSpec(Augment->EffectAbility, 1, static_cast<int32>(Slot), AugmentedCopy);
			const FGameplayAbilitySpecHandle AugHandle = ASC->GiveAbility(AugSpec);
			AugmentAbilityHandles.Add(Slot, AugHandle);
			ASC->TryActivateAbility(AugHandle);
		}
	}

	OnSkillAugmentApplied.Broadcast(Slot, Augment, AugmentedCopy);
	return true;
}

void URLSkillComponent::RemoveAugment(ESkillSlot Slot)
{
	ClearAugmentAbility(Slot);
	AppliedAugments.Remove(Slot);

	if (URLSkillData* OrigSkill = GetOriginalSkill(Slot))
	{
		EquipSkillInternal(Slot, OrigSkill, false);
	}
}

// ========================================================
// 입력 처리
// ========================================================
void URLSkillComponent::OnSkillInputStarted(ESkillSlot Slot)
{
	if (OwnerCharacter && OwnerCharacter->IsDashing()) return;
	if (!EquippedSkills.FindRef(Slot)) return;

	UAbilitySystemComponent* ASC = GetASC();
	const FGameplayAbilitySpecHandle* Handle = SkillSpecHandles.Find(Slot);
	if (!ASC || !Handle)
	{
		return;
	}

	// 장판 조준 중에 다른(또는 같은) 스킬을 누르면 조준을 취소하고 새로 발동
	if (IsAiming())
	{
		CancelGroundCast();
	}

	// 쿨타임/시전 중 차단은 GA의 CheckCooldown·ActivationBlockedTags가 판단
	if (ASC->TryActivateAbility(*Handle))
	{
		CurrentActiveSlot = Slot;
	}
}

void URLSkillComponent::OnSkillInputTriggered(ESkillSlot Slot)
{
	// 누르고 있는 동안의 진행(차지 누적, 홀드 틱 데미지)은 GA의 틱 태스크가 처리합니다.
	// Enhanced Input 바인딩 호환을 위해 함수만 남겨둡니다.
}

void URLSkillComponent::OnSkillInputCompleted(ESkillSlot Slot)
{
	URLGameplayAbility_Skill* Ability = GetSkillAbility(Slot);
	if (Ability && Ability->IsActive())
	{
		Ability->OnSkillInputReleased();
	}
}

// ========================================================
// 장판 / 시전 제어
// ========================================================
void URLSkillComponent::ConfirmGroundCast()
{
	if (URLGA_Skill_GroundTarget* GroundAbility = Cast<URLGA_Skill_GroundTarget>(GetSkillAbility(CurrentActiveSlot)))
	{
		if (GroundAbility->IsActive() && GroundAbility->IsAiming())
		{
			GroundAbility->ConfirmTarget();
		}
	}
}

void URLSkillComponent::CancelGroundCast()
{
	if (!IsAiming())
	{
		return;
	}
	if (UAbilitySystemComponent* ASC = GetASC())
	{
		if (const FGameplayAbilitySpecHandle* Handle = SkillSpecHandles.Find(CurrentActiveSlot))
		{
			ASC->CancelAbilityHandle(*Handle);
		}
	}
}

void URLSkillComponent::InterruptCasting(const FString& Reason)
{
	URLGameplayAbility_Skill* Ability = GetSkillAbility(CurrentActiveSlot);
	if (!Ability || !Ability->IsActive() || !Ability->IsInterruptibleCasting())
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[Skill] 시전 취소: %s"), *Reason);
	if (UAbilitySystemComponent* ASC = GetASC())
	{
		ASC->CancelAbilityHandle(SkillSpecHandles.FindRef(CurrentActiveSlot));
	}
}

void URLSkillComponent::CancelActiveSkill(const FString& Reason)
{
	URLGameplayAbility_Skill* Ability = GetSkillAbility(CurrentActiveSlot);
	if (!Ability || !Ability->IsActive())
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[Skill] 활성 스킬 강제 취소: %s"), *Reason);
	if (UAbilitySystemComponent* ASC = GetASC())
	{
		ASC->CancelAbilityHandle(SkillSpecHandles.FindRef(CurrentActiveSlot));
	}
}

// ========================================================
// 애니메이션 노티파이 (ABP_RLCharacter / wizard_ABP_RLCharacter)
// ========================================================
void URLSkillComponent::TriggerActiveSkillHit()
{
	if (URLGameplayAbility_Skill* Ability = GetSkillAbility(CurrentActiveSlot))
	{
		Ability->HandleAnimHitNotify();
	}
}

void URLSkillComponent::TriggerActiveSkillDash()
{
	if (URLGameplayAbility_Skill* Ability = GetSkillAbility(CurrentActiveSlot))
	{
		Ability->HandleAnimDashNotify();
	}
}

// ========================================================
// 상태 조회
// ========================================================
bool URLSkillComponent::IsOnCooldown(ESkillSlot Slot) const
{
	return GetRemainingCooldown(Slot) > 0.0f;
}

float URLSkillComponent::GetRemainingCooldown(ESkillSlot Slot) const
{
	const URLGameplayAbility_Skill* Ability = GetSkillAbility(Slot);
	return Ability ? Ability->GetCooldownRemaining() : 0.0f;
}

bool URLSkillComponent::IsAiming() const   { return HasStateTag(RLGameplayTags::State_Skill_Aiming); }
bool URLSkillComponent::IsCasting() const  { return HasStateTag(RLGameplayTags::State_Casting); }
bool URLSkillComponent::IsCharging() const { return HasStateTag(RLGameplayTags::State_Skill_Charging); }
bool URLSkillComponent::IsHolding() const  { return HasStateTag(RLGameplayTags::State_Skill_Holding); }

EPlayerSkillState URLSkillComponent::GetSkillState() const
{
	if (IsAiming())   return EPlayerSkillState::Aiming;
	if (IsCasting())  return EPlayerSkillState::Casting;
	if (IsCharging()) return EPlayerSkillState::Charging;
	if (IsHolding())  return EPlayerSkillState::Holding;
	return EPlayerSkillState::Idle;
}

// ========================================================
// 내부 헬퍼
// ========================================================
UAbilitySystemComponent* URLSkillComponent::GetASC() const
{
	return UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
}

URLGameplayAbility_Skill* URLSkillComponent::GetSkillAbility(ESkillSlot Slot) const
{
	UAbilitySystemComponent* ASC = GetASC();
	const FGameplayAbilitySpecHandle* Handle = SkillSpecHandles.Find(Slot);
	if (!ASC || !Handle)
	{
		return nullptr;
	}

	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(*Handle);
	return Spec ? Cast<URLGameplayAbility_Skill>(Spec->GetPrimaryInstance()) : nullptr;
}

bool URLSkillComponent::HasStateTag(const FGameplayTag& Tag) const
{
	const UAbilitySystemComponent* ASC = GetASC();
	return ASC && ASC->HasMatchingGameplayTag(Tag);
}

void URLSkillComponent::StopPlayerMovement()
{
	if (!OwnerCharacter) return;
	if (OwnerCharacter->GetCharacterMovement()) OwnerCharacter->GetCharacterMovement()->StopMovementImmediately();
	if (APlayerController* PC = Cast<APlayerController>(OwnerCharacter->GetController())) PC->StopMovement();
}

void URLSkillComponent::RotateOwnerToMouseCursor()
{
	if (!OwnerCharacter) return;
	if (ARLPlayerController* PC = Cast<ARLPlayerController>(OwnerCharacter->GetController()))
	{
		FHitResult Hit;
		if (PC->GetGroundHitUnderCursor(Hit))
		{
			const FVector LookDir = (Hit.ImpactPoint - OwnerCharacter->GetActorLocation()).GetSafeNormal2D();
			if (!LookDir.IsNearlyZero())
			{
				OwnerCharacter->SetActorRotation(FRotator(0.f, LookDir.Rotation().Yaw, 0.f));
			}
		}
	}
}

FVector URLSkillComponent::GetMouseGroundLocation() const
{
	if (!OwnerCharacter) return FVector::ZeroVector;
	if (ARLPlayerController* PC = Cast<ARLPlayerController>(OwnerCharacter->GetController()))
	{
		FHitResult Hit;
		if (PC->GetGroundHitUnderCursor(Hit)) return Hit.ImpactPoint;
	}
	return OwnerCharacter->GetActorLocation();
}
