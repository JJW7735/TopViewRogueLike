#include "RLGameplayTags.h"

namespace RLGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "State.Dead", "사망 상태. 피해/스킬 사용 불가");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Invulnerable, "State.Invulnerable", "무적. ReceiveCustomDamage/TakeDamage에서 피해 무시 (기존 bIsInvulnerable 대체)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_SuperArmor, "State.SuperArmor", "경직 면역 (기존 CanBeStaggered() == false 대체)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Stunned, "State.Stunned", "기절. 이동/스킬 사용 불가");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Casting, "State.Casting", "시전 중");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_IgnoreDefense, "State.IgnoreDefense", "받는 피해에 방어력/피해감소 미적용 (보스 대경직 등)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Skill_Aiming, "State.Skill.Aiming", "장판 스킬 조준 중");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Skill_Charging, "State.Skill.Charging", "차지 스킬 힘 모으는 중");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Skill_Holding, "State.Skill.Holding", "홀드 스킬 유지 중");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Skill_LMB, "InputTag.Skill.LMB", "기본 공격 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Skill_Q, "InputTag.Skill.Q", "Q 스킬 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Skill_W, "InputTag.Skill.W", "W 스킬 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Skill_E, "InputTag.Skill.E", "E 스킬 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Skill_R, "InputTag.Skill.R", "R 스킬 입력");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Dodge, "InputTag.Dodge", "회피 입력");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage, "Data.Damage", "SetByCaller: 피해량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Heal, "Data.Heal", "SetByCaller: 회복량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_TrueDamage, "Data.TrueDamage", "SetByCaller: 1이면 방어력/피해감소 무시 (고정 피해)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Cooldown, "Data.Cooldown", "SetByCaller: 스킬 쿨타임(초)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Duration, "Data.Duration", "SetByCaller: 지속 시간 GE의 지속 시간(초)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_MaxHealth, "Data.Stat.MaxHealth", "SetByCaller: 최대 체력 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_AttackPower, "Data.Stat.AttackPower", "SetByCaller: 공격력 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_AbilityPower, "Data.Stat.AbilityPower", "SetByCaller: 주문력 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_CritChance, "Data.Stat.CritChance", "SetByCaller: 치명타 확률 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_CritDamageMultiplier, "Data.Stat.CritDamageMultiplier", "SetByCaller: 치명타 피해 배율 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_MoveSpeed, "Data.Stat.MoveSpeed", "SetByCaller: 이동 속도 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_AttackSpeed, "Data.Stat.AttackSpeed", "SetByCaller: 공격 속도 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_Defense, "Data.Stat.Defense", "SetByCaller: 방어력 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_DamageReduction, "Data.Stat.DamageReduction", "SetByCaller: 피해 감소율 증감량(덮어쓰기 GE에서는 고정값)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_FireDamageBonus, "Data.Stat.FireDamageBonus", "SetByCaller: 화염 피해 증가(%) 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_IceDamageBonus, "Data.Stat.IceDamageBonus", "SetByCaller: 냉기 피해 증가(%) 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_LightningDamageBonus, "Data.Stat.LightningDamageBonus", "SetByCaller: 번개 피해 증가(%) 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_FireEnhancement, "Data.Stat.FireEnhancement", "SetByCaller: 화염 속성 강화(%) 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_IceEnhancement, "Data.Stat.IceEnhancement", "SetByCaller: 냉기 속성 강화(%) 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_LightningEnhancement, "Data.Stat.LightningEnhancement", "SetByCaller: 번개 속성 강화(연쇄 단계) 증감량");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Stat_CooldownReduction, "Data.Stat.CooldownReduction", "SetByCaller: 스킬 쿨타임 감소율(%) 증감량");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Skill_Release, "GameplayCue.Skill.Release", "스킬 발동 이펙트 (1회, 스킬 데이터의 ReleaseVFX)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Skill_Charge, "GameplayCue.Skill.Charge", "캐스팅/차지 중 이펙트 (지속, 스킬 데이터의 ChargeVFX)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(GameplayCue_Skill_Buff, "GameplayCue.Skill.Buff", "버프 지속 이펙트 (URLGE_SkillBuff가 살아 있는 동안)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Type_Instant, "Skill.Type.Instant", "즉발형 스킬 (CastType::Instant 자동 부여)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Type_Cast, "Skill.Type.Cast", "시전형 스킬 (CastType::Cast 자동 부여)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Type_Charge, "Skill.Type.Charge", "차지형 스킬 (CastType::Charge 자동 부여)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Type_Hold, "Skill.Type.Hold", "홀드형 스킬 (CastType::Hold 자동 부여)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Type_GroundTarget, "Skill.Type.GroundTarget", "장판 지정형 스킬 (CastType::GroundTarget 자동 부여)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Type_Projectile, "Skill.Type.Projectile", "투사체형 스킬 (CastType::Projectile 자동 부여)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Type_Dash, "Skill.Type.Dash", "돌진형 스킬 (CastType::Dash 자동 부여)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Type_Buff, "Skill.Type.Buff", "버프형 스킬 (CastType::Buff 자동 부여)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Type_ChargeDash, "Skill.Type.ChargeDash", "차지 돌진형 스킬 (CastType::ChargeDash 자동 부여)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Slot_LMB, "Skill.Slot.LMB", "기본 공격(LMB) 슬롯");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Slot_Q, "Skill.Slot.Q", "Q 스킬 슬롯");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Slot_W, "Skill.Slot.W", "W 스킬 슬롯");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Slot_E, "Skill.Slot.E", "E 스킬 슬롯");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Slot_R, "Skill.Slot.R", "R 스킬 슬롯");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Element, "Skill.Element", "스킬/피해 속성 상위 태그");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Element_Fire, "Skill.Element.Fire", "화염 속성 (화상 스택/폭발)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Element_Ice, "Skill.Element.Ice", "냉기 속성 (둔화 스택/빙결)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Element_Lightning, "Skill.Element.Lightning", "번개 속성 (연쇄 피해)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Synergy, "Synergy", "보상 카드/증강 시너지 상위 태그");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Synergy_Fire, "Synergy.Fire", "시너지: 화염");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Synergy_Ice, "Synergy.Ice", "시너지: 냉기");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Synergy_Lightning, "Synergy.Lightning", "시너지: 번개");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Synergy_Might, "Synergy.Might", "시너지: 무력 (공격력/치명타/공격 속도)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Synergy_Arcane, "Synergy.Arcane", "시너지: 비전 (주문력/쿨타임)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Synergy_Guard, "Synergy.Guard", "시너지: 수호 (체력/방어/회복/피해 감소)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Event_Cast, "Skill.Event.Cast", "스킬 이벤트: 시전 시작");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Event_Hit, "Skill.Event.Hit", "스킬 이벤트: 적중");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Event_DashEnd, "Skill.Event.DashEnd", "스킬 이벤트: 돌진 종료");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Skill_Event_ProjectileHit, "Skill.Event.ProjectileHit", "스킬 이벤트: 투사체 적중");
}
