#include "GAS/DuckGameplayTags.h"

namespace DuckTags
{
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(State_Downed, "State.Downed");
	UE_DEFINE_GAMEPLAY_TAG(State_Invulnerable, "State.Invulnerable");
	UE_DEFINE_GAMEPLAY_TAG(State_Stunned, "State.Stunned");
	UE_DEFINE_GAMEPLAY_TAG(State_Chilled, "State.Chilled");
	UE_DEFINE_GAMEPLAY_TAG(State_Scorched, "State.Scorched");
	UE_DEFINE_GAMEPLAY_TAG(State_Charged, "State.Charged");
	UE_DEFINE_GAMEPLAY_TAG(State_Burning, "State.Burning");
	UE_DEFINE_GAMEPLAY_TAG(State_Dashing, "State.Dashing");
	UE_DEFINE_GAMEPLAY_TAG(State_BossShattered, "State.BossShattered");

	UE_DEFINE_GAMEPLAY_TAG(Ability_Primary, "Ability.Primary");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Secondary, "Ability.Secondary");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Utility, "Ability.Utility");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Special, "Ability.Special");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Signature, "Ability.Signature");

	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Primary, "Cooldown.Primary");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Secondary, "Cooldown.Secondary");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Utility, "Cooldown.Utility");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Special, "Cooldown.Special");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Signature, "Cooldown.Signature");

	UE_DEFINE_GAMEPLAY_TAG(Damage_Physical, "Damage.Physical");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Fire, "Damage.Fire");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Lightning, "Damage.Lightning");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Frost, "Damage.Frost");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Arcane, "Damage.Arcane");
	UE_DEFINE_GAMEPLAY_TAG(Damage_True, "Damage.True");
	UE_DEFINE_GAMEPLAY_TAG(Damage_Critical, "Damage.Critical");
	UE_DEFINE_GAMEPLAY_TAG(Damage_HeavyHit, "Damage.HeavyHit");

	UE_DEFINE_GAMEPLAY_TAG(Event_Combat_OnHit, "Event.Combat.OnHit");
	UE_DEFINE_GAMEPLAY_TAG(Event_Combat_OnCrit, "Event.Combat.OnCrit");
	UE_DEFINE_GAMEPLAY_TAG(Event_Combat_OnDamaged, "Event.Combat.OnDamaged");
	UE_DEFINE_GAMEPLAY_TAG(Event_Combat_OnKill, "Event.Combat.OnKill");
	UE_DEFINE_GAMEPLAY_TAG(Event_Combat_OnDodge, "Event.Combat.OnDodge");
	UE_DEFINE_GAMEPLAY_TAG(Event_Combat_OnAbilityUsed, "Event.Combat.OnAbilityUsed");
	UE_DEFINE_GAMEPLAY_TAG(Event_Combat_OnLand, "Event.Combat.OnLand");
	UE_DEFINE_GAMEPLAY_TAG(Event_Combat_OnChestOpened, "Event.Combat.OnChestOpened");
	UE_DEFINE_GAMEPLAY_TAG(Event_Combat_OnBarrierBreak, "Event.Combat.OnBarrierBreak");

	UE_DEFINE_GAMEPLAY_TAG(Data_Damage, "Data.Damage");
	UE_DEFINE_GAMEPLAY_TAG(Data_DamageScale, "Data.DamageScale");
	UE_DEFINE_GAMEPLAY_TAG(Data_ProcCoefficient, "Data.ProcCoefficient");
	UE_DEFINE_GAMEPLAY_TAG(Data_Heal, "Data.Heal");
	UE_DEFINE_GAMEPLAY_TAG(Data_Duration, "Data.Duration");
	UE_DEFINE_GAMEPLAY_TAG(Data_Cooldown, "Data.Cooldown");

	UE_DEFINE_GAMEPLAY_TAG(Elite_Blazing, "Elite.Blazing");
	UE_DEFINE_GAMEPLAY_TAG(Elite_Voltaic, "Elite.Voltaic");
	UE_DEFINE_GAMEPLAY_TAG(Elite_Glacial, "Elite.Glacial");
	UE_DEFINE_GAMEPLAY_TAG(Elite_Vampiric, "Elite.Vampiric");
}
