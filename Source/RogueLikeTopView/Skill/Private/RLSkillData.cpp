#include "RLSkillData.h"
#include "RLGameplayAbility_Skill.h"
#include "RLGameplayTags.h"

TSubclassOf<URLGameplayAbility_Skill> URLSkillData::GetAbilityClass() const
{
	return AbilityClassOverride ? AbilityClassOverride : URLGameplayAbility_Skill::GetDefaultAbilityClass(CastType);
}

FGameplayTag URLSkillData::GetCastTypeTag(ESkillCastType InCastType)
{
	switch (InCastType)
	{
	case ESkillCastType::Instant:      return RLGameplayTags::Skill_Type_Instant;
	case ESkillCastType::Cast:         return RLGameplayTags::Skill_Type_Cast;
	case ESkillCastType::Charge:       return RLGameplayTags::Skill_Type_Charge;
	case ESkillCastType::Hold:         return RLGameplayTags::Skill_Type_Hold;
	case ESkillCastType::GroundTarget: return RLGameplayTags::Skill_Type_GroundTarget;
	case ESkillCastType::Projectile:   return RLGameplayTags::Skill_Type_Projectile;
	case ESkillCastType::Dash:         return RLGameplayTags::Skill_Type_Dash;
	case ESkillCastType::Buff:         return RLGameplayTags::Skill_Type_Buff;
	case ESkillCastType::ChargeDash:   return RLGameplayTags::Skill_Type_ChargeDash;
	default:                           return FGameplayTag();
	}
}

FGameplayTag URLSkillData::GetSlotTag(ESkillSlot InSlot)
{
	switch (InSlot)
	{
	case ESkillSlot::Slot_LMB: return RLGameplayTags::Skill_Slot_LMB;
	case ESkillSlot::Slot_Q:   return RLGameplayTags::Skill_Slot_Q;
	case ESkillSlot::Slot_W:   return RLGameplayTags::Skill_Slot_W;
	case ESkillSlot::Slot_E:   return RLGameplayTags::Skill_Slot_E;
	case ESkillSlot::Slot_R:   return RLGameplayTags::Skill_Slot_R;
	default:                   return FGameplayTag();
	}
}

FGameplayTag URLSkillData::GetElementTag() const
{
	if (DamageData.Element.IsValid())
	{
		return DamageData.Element;
	}

	const FGameplayTag ElementRoot = RLGameplayTags::Skill_Element;
	for (const FGameplayTag& Tag : SkillTags)
	{
		if (Tag.MatchesTag(ElementRoot) && Tag != ElementRoot)
		{
			return Tag;
		}
	}

	return FGameplayTag();
}

FGameplayTagContainer URLSkillData::GetEffectiveSkillTags() const
{
	FGameplayTagContainer EffectiveTags = SkillTags;

	const FGameplayTag TypeTag = GetCastTypeTag(CastType);
	if (TypeTag.IsValid())
	{
		EffectiveTags.AddTag(TypeTag);
	}

	if (DamageData.Element.IsValid())
	{
		EffectiveTags.AddTag(DamageData.Element);
	}

	return EffectiveTags;
}

FGameplayTagContainer URLSkillData::GetEffectiveSkillTagsWithSlot(ESkillSlot InSlot) const
{
	FGameplayTagContainer EffectiveTags = GetEffectiveSkillTags();

	const FGameplayTag SlotTag = GetSlotTag(InSlot);
	if (SlotTag.IsValid())
	{
		EffectiveTags.AddTag(SlotTag);
	}

	return EffectiveTags;
}
