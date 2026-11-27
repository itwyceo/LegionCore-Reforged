-- Copy Weapon: 41054 and 69893 are APPLY_AURA 67 (MOD_DISARM) in 7.3.5, not 226 (PERIODIC_DUMMY).
-- spell_gen_clone_weapon_aura only hooks 226, so those two failed the effect check and the
-- main hand copy never happened. spell_gen_clone_weapon_aura_disarm hooks 67 instead.
DELETE FROM `spell_script_names` WHERE `spell_id` IN (41054, 69893) AND `ScriptName` IN ('spell_gen_clone_weapon_aura', 'spell_gen_clone_weapon_aura_disarm');
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(41054,'spell_gen_clone_weapon_aura_disarm'),
(69893,'spell_gen_clone_weapon_aura_disarm');
