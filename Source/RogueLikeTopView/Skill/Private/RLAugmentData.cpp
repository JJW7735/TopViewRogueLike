#include "RLAugmentData.h"
#include "RLCharacter.h"
#include "RLGameplayTags.h"

bool URLAugmentData::CanApplyToSkill(const ARLCharacter* Character, ESkillSlot Slot, const URLSkillData* Skill) const
{
	if (!Skill)
	{
		return false;
	}

	// 1. 허용 캐릭터 제한 확인
	if (AllowedCharacters.Num() > 0)
	{
		if (!Character)
		{
			return false;
		}

		bool bCharacterAllowed = false;
		const UClass* CharClass = Character->GetClass();
		for (const TSoftClassPtr<ARLCharacter>& AllowedClassPtr : AllowedCharacters)
		{
			if (const UClass* AllowedClass = AllowedClassPtr.Get())
			{
				if (CharClass->IsChildOf(AllowedClass))
				{
					bCharacterAllowed = true;
					break;
				}
			}
			else if (AllowedClassPtr.ToString() == CharClass->GetPathName())
			{
				bCharacterAllowed = true;
				break;
			}
		}

		if (!bCharacterAllowed)
		{
			return false;
		}
	}

	// 2. 유효 스킬 태그 (수동 SkillTags + CastType 자동 Skill.Type.* + DamageData.Element + Skill.Slot.*)
	const FGameplayTagContainer EffectiveTags = Skill->GetEffectiveSkillTagsWithSlot(Slot);

	if (RequiredSkillTags.Num() > 0 && !EffectiveTags.HasAll(RequiredSkillTags))
	{
		return false;
	}

	if (BlockedSkillTags.Num() > 0 && EffectiveTags.HasAny(BlockedSkillTags))
	{
		return false;
	}

	// 3. 이미 동일한 속성을 가진 스킬에는 같은 속성 부여 증강을 제외
	if (ElementOverride.IsValid() && Skill->GetElementTag() == ElementOverride)
	{
		return false;
	}

	return true;
}

FGameplayTag URLAugmentData::GetElementTag() const
{
	if (ElementOverride.IsValid())
	{
		return ElementOverride;
	}

	const FGameplayTag ElementRoot = RLGameplayTags::Skill_Element;
	for (const FGameplayTag& Tag : AddedSkillTags)
	{
		if (Tag.MatchesTag(ElementRoot) && Tag != ElementRoot)
		{
			return Tag;
		}
	}

	for (const FGameplayTag& Tag : RequiredSkillTags)
	{
		if (Tag.MatchesTag(ElementRoot) && Tag != ElementRoot)
		{
			return Tag;
		}
	}

	return FGameplayTag();
}
