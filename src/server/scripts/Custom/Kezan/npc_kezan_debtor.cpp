// Quest 14070 - Kezan debtors (34835/34876/34877/34878).
// Pure C++ implementation (ScriptedAI, no SmartAI). creature_template.ScriptName
// = "npc_kezan_debtor" takes precedence over AIName, so all behaviour lives here:
// combat spell casts, aggro/surrender speech, quest kill credit at 20% HP,
// faction 35 + 386 immunity, kneel (StandState 8 + EmoteState 68) held for 10s,
// then full recovery. Damage is clamped at 20% so a burst cannot kill the NPC
// before surrender triggers.
#include "ScriptMgr.h"
#include "ScriptedCreature.h"
#include "CreatureTextMgr.h"
#include "DB2Stores.h"
#include "Player.h"

enum
{
    NPC_BRUNO_FLAMERETARDANT    = 34835,
    NPC_DEBTOR_34876            = 34876,
    NPC_DEBTOR_34877            = 34877,
    NPC_DEBTOR_34878            = 34878,

    FACTION_SURRENDER           = 35,
    SURRENDER_DURATION          = 10000,

    // UNIT_FLAG_NON_ATTACKABLE | UNIT_FLAG_NOT_ATTACKABLE_1 | UNIT_FLAG_IMMUNE_TO_PC
    SURRENDER_UNIT_FLAGS        = 0x2 | 0x80 | 0x100,

    TEXT_AGGRO                  = 0,
    TEXT_SURRENDER              = 1,

    SPELL_THROW_GEARS           = 75775,
    SPELL_KNOCKBACK             = 28405,
    SPELL_ACIDIC_SWEAT          = 76136,
    SPELL_FROSTBOLT             = 9672,
    SPELL_BUBBLE_BLAST          = 75761,

    EVENT_CAST_THROW_GEARS      = 1,
    EVENT_CAST_KNOCKBACK        = 2,
    EVENT_CAST_ACIDIC_SWEAT     = 3,
    EVENT_CAST_BOLT_FAST        = 4,
    EVENT_CAST_BUBBLE_BLAST     = 5,
    EVENT_CAST_FROSTBOLT        = 6,
};

static float const SURRENDER_HP_PCT = 20.0f;

// EMOTE_STATE_KNEEL (68) / EMOTE_STATE_STAND (26) are Emotes.db2 animation
// IDs, while UNIT_FIELD_EMOTE_STATE and SMSG_EMOTE carry EmotesText.db2 IDs.
// Resolve the matching EmotesText ID at runtime from the loaded store.
static uint32 ResolveEmotesTextId(uint16 emoteId)
{
    for (EmotesTextEntry const* entry : sEmotesTextStore)
        if (entry && entry->EmoteID == emoteId)
            return entry->ID;
    return 0;
}

class npc_kezan_debtor : public CreatureScript
{
    public:
        npc_kezan_debtor() : CreatureScript("npc_kezan_debtor") { }

        struct npc_kezan_debtorAI : public ScriptedAI
        {
            npc_kezan_debtorAI(Creature* creature) : ScriptedAI(creature)
            {
                _originalFaction = creature->GetCreatureTemplate()->faction;
                _kneelEmoteTextId = ResolveEmotesTextId(EMOTE_STATE_KNEEL);
                _standEmoteTextId = ResolveEmotesTextId(EMOTE_STATE_STAND);
            }

            EventMap _events;
            bool _surrendering = false;
            bool _returningHome = false;
            bool _combatSpellsArmed = false;
            bool _hasSurrendered = false;
            uint32 _surrenderTimer = 0;
            uint32 _kneelPulseTimer = 0;
            uint32 _originalFaction = 7;
            uint32 _kneelEmoteTextId = 0;
            uint32 _standEmoteTextId = 0;

            void ApplyKneel()
            {
                me->SetStandState(UNIT_STAND_STATE_KNEEL);
                if (_kneelEmoteTextId)
                {
                    me->SetUInt32Value(UNIT_FIELD_EMOTE_STATE, _kneelEmoteTextId);
                    // 7.3.5 client plays the NPC kneel animation from SMSG_EMOTE
                    // as well as the EmoteState update field.
                    me->HandleEmoteCommand(_kneelEmoteTextId);
                }
            }

            void ApplyStand()
            {
                me->SetStandState(UNIT_STAND_STATE_STAND);
                if (_standEmoteTextId)
                {
                    me->SetUInt32Value(UNIT_FIELD_EMOTE_STATE, _standEmoteTextId);
                    me->HandleEmoteCommand(_standEmoteTextId);
                }
            }

            void Reset() override
            {
                if (_surrendering)
                    EndSurrender();

                _events.Reset();
                _surrendering = false;
                _returningHome = false;
                _combatSpellsArmed = false;
                _hasSurrendered = false;
                _surrenderTimer = 0;
                _kneelPulseTimer = 0;
                _originalFaction = me->GetCreatureTemplate()->faction;
                me->RemoveFlag(UNIT_FIELD_FLAGS, SURRENDER_UNIT_FLAGS);
                me->SetReactState(REACT_AGGRESSIVE);

                // OOC self-buff (SAI id=12 on 34877)
                if (me->GetEntry() == NPC_DEBTOR_34877)
                    _events.ScheduleEvent(EVENT_CAST_ACIDIC_SWEAT, urand(500, 1000));
            }

            void ArmCombatSpells()
            {
                if (_combatSpellsArmed)
                    return;

                _combatSpellsArmed = true;
                switch (me->GetEntry())
                {
                    case NPC_DEBTOR_34876:
                        _events.ScheduleEvent(EVENT_CAST_THROW_GEARS, urand(2000, 3000));
                        break;
                    case NPC_DEBTOR_34877:
                        _events.ScheduleEvent(EVENT_CAST_KNOCKBACK, urand(5000, 7700));
                        break;
                    case NPC_DEBTOR_34878:
                        _events.ScheduleEvent(EVENT_CAST_BOLT_FAST, 0);
                        _events.ScheduleEvent(EVENT_CAST_FROSTBOLT, urand(500, 1500));
                        _events.ScheduleEvent(EVENT_CAST_BUBBLE_BLAST, urand(9800, 11000));
                        break;
                    default:
                        break;
                }
            }

            void EnterCombat(Unit* who) override
            {
                if (_surrendering || _returningHome)
                    return;

                _originalFaction = me->getFaction();
                if (!_hasSurrendered)
                    sCreatureTextMgr->SendChat(me, TEXT_AGGRO, who->GetGUID());
                ArmCombatSpells();
            }

            void EnterEvadeMode() override
            {
                // Keep the kneel emote alive during the friendly phase, and keep
                // the neutral walk-home spline from being restarted by evade.
                if (_surrendering || _returningHome)
                    return;

                ScriptedAI::EnterEvadeMode();
            }

            void AttackStart(Unit* who) override
            {
                // Once friendly, the debtors must not re-engage the player.
                if (_surrendering || _returningHome)
                    return;

                ScriptedAI::AttackStart(who);
            }

            void DamageTaken(Unit* doneBy, uint32& damage, DamageEffectType /*dmgType*/) override
            {
                // Friendly kneel and neutral walk-home are both combat-free:
                // the debtor takes no damage and never retaliates.
                if (_surrendering || _returningHome)
                {
                    damage = 0;
                    if (doneBy)
                        doneBy->AttackStop();
                    return;
                }

                // Surrender happens only once per life; after the friendly phase
                // a second fight must not re-enter the 20% lock.
                if (!_hasSurrendered)
                {
                    // Clamp the hit that crosses 20% HP so the surrender triggers
                    // reliably even against a large burst, instead of dying first.
                    uint32 const surrenderHp = std::max<uint32>(1u, uint32(me->GetMaxHealth() * (SURRENDER_HP_PCT / 100.0f)));
                    if (damage && me->GetHealth() <= uint64(damage) + surrenderHp)
                    {
                        damage = me->GetHealth() > surrenderHp ? uint32(me->GetHealth() - surrenderHp) : 0;
                        EnterSurrender(doneBy);
                        return;
                    }

                    if (me->GetHealthPct() <= SURRENDER_HP_PCT)
                    {
                        damage = 0;
                        EnterSurrender(doneBy);
                        return;
                    }
                }
            }

            void EnterSurrender(Unit* doneBy)
            {
                if (_surrendering)
                    return;

                _surrendering = true;
                _returningHome = false;
                _hasSurrendered = true;
                _combatSpellsArmed = false;
                _surrenderTimer = SURRENDER_DURATION;
                _kneelPulseTimer = 0;
                _events.Reset();

                // Leave combat first so the client is not still playing the
                // combat animation when the kneel emote arrives.
                me->AttackStop();
                me->SetReactState(REACT_PASSIVE);
                me->CombatStop(true);
                me->ClearUnitState(UNIT_STATE_EVADE);
                me->GetMotionMaster()->MoveIdle();
                me->SetControlled(true, UNIT_STATE_ROOT);
                me->setFaction(FACTION_SURRENDER);
                me->SetFlag(UNIT_FIELD_FLAGS, SURRENDER_UNIT_FLAGS);

                uint32 const surrenderHp = uint32(me->GetMaxHealth() * (SURRENDER_HP_PCT / 100.0f));
                me->SetHealth(surrenderHp);

                // Quest 14070 kill credit at 20% HP (SAI action 33, target invoker).
                if (doneBy)
                    if (Player* player = doneBy->GetCharmerOrOwnerPlayerOrPlayerItself())
                        player->KilledMonsterCredit(me->GetEntry(), me->GetGUID());

                sCreatureTextMgr->SendChat(me, TEXT_SURRENDER, ObjectGuid::Empty);

                ApplyKneel();
            }

            void EndSurrender()
            {
                // Set this first so any evade callback triggered while dropping
                // combat cannot restart the home spline or clear the stand emote.
                _surrendering = false;
                _returningHome = true;
                _surrenderTimer = 0;
                _combatSpellsArmed = false;
                _events.Reset();

                // Friendly phase is over: restore the default (neutral to the
                // player) faction, but keep the attack-immunity flags during the
                // walk home so the player cannot hit or pull the debtor back into
                // combat. Threat is cleared so it cannot strike back either.
                me->SetFlag(UNIT_FIELD_FLAGS, SURRENDER_UNIT_FLAGS);
                me->setFaction(_originalFaction);
                me->DeleteThreatList();
                me->ClearSaveThreatTarget();
                me->CombatStop(true);
                me->ClearUnitState(UNIT_STATE_EVADE);
                me->SetReactState(REACT_PASSIVE);

                ApplyStand();
                me->SetControlled(false, UNIT_STATE_ROOT);

                // Walk back to the exact spawn/home position from
                // world_legion.creature, staying neutral and non-aggressive.
                me->GetMotionMaster()->MoveTargetedHome();
            }

            void FinishReturnHome()
            {
                if (!_returningHome)
                    return;

                // Reached home: stand up (SAI id=10 Reach Home - Stand Up) and
                // drop the walk-home immunity so the debtor can be engaged again
                // like a normal creature. HomeMovementGenerator::DoFinalize()
                // only calls JustReachedHome(), never MovementInform().
                _returningHome = false;
                _combatSpellsArmed = false;
                _events.Reset();
                me->RemoveFlag(UNIT_FIELD_FLAGS, SURRENDER_UNIT_FLAGS);
                me->SetReactState(REACT_AGGRESSIVE);
                ApplyStand();
                TC_LOG_INFO("scripts", "npc_kezan_debtor: entry %u reached home, attack immunity removed", me->GetEntry());
            }

            void JustReachedHome() override
            {
                FinishReturnHome();
            }

            void MovementInform(uint32 type, uint32 /*id*/) override
            {
                if (type == HOME_MOTION_TYPE)
                    FinishReturnHome();
            }

            void CastOnVictim(uint32 spellId)
            {
                // Unit::getVictim() is m_attacking (set by AttackStart), while
                // GetTargetUnit() reads UNIT_FIELD_TARGET which can be cleared.
                // Use both so spell casts never silently fail on a null target.
                Unit* victim = me->getVictim();
                if (!victim)
                    victim = me->GetTargetUnit();
                if (!victim)
                    return;

                me->CastSpell(victim, spellId, false);
            }

            void UpdateAI(uint32 diff) override
            {
                if (_surrendering)
                {
                    // Friendly phase: kneel for the full 10s. Re-assert the
                    // stand state / emote if any movement spline cleared it.
                    if (me->getStandState() != UNIT_STAND_STATE_KNEEL ||
                        (_kneelEmoteTextId && me->GetUInt32Value(UNIT_FIELD_EMOTE_STATE) != _kneelEmoteTextId))
                        ApplyKneel();

                    // Re-broadcast SMSG_EMOTE a few times while combat animation
                    // and packets settle so the 7.3.5 client cannot miss kneel.
                    if (_kneelPulseTimer < 1500)
                    {
                        _kneelPulseTimer += diff;
                        if (_kneelPulseTimer >= 500)
                            ApplyKneel();
                    }

                    if (_surrenderTimer <= diff)
                        EndSurrender();
                    else
                        _surrenderTimer -= diff;
                    return;
                }

                if (_returningHome)
                {
                    // Neutral phase: walk home only. Do not run UpdateVictim()
                    // or DoMeleeAttackIfReady(), which would re-engage the
                    // player and cancel the MoveTargetedHome() spline.
                    if (me->getStandState() != UNIT_STAND_STATE_STAND ||
                        (_standEmoteTextId && me->GetUInt32Value(UNIT_FIELD_EMOTE_STATE) != _standEmoteTextId))
                        ApplyStand();
                    return;
                }

                // Combat phase: resolve the victim before firing spell events
                // so CastOnVictim always has a valid target. Also arm combat
                // spells here as a fallback in case EnterCombat was missed.
                ScriptedAI::UpdateAI(diff);
                if (me->isInCombat())
                    ArmCombatSpells();

                _events.Update(diff);
                while (uint32 eventId = _events.ExecuteEvent())
                {
                    switch (eventId)
                    {
                        case EVENT_CAST_THROW_GEARS:
                            CastOnVictim(SPELL_THROW_GEARS);
                            _events.ScheduleEvent(EVENT_CAST_THROW_GEARS, urand(7000, 9000));
                            break;
                        case EVENT_CAST_KNOCKBACK:
                            CastOnVictim(SPELL_KNOCKBACK);
                            _events.ScheduleEvent(EVENT_CAST_KNOCKBACK, urand(12300, 16700));
                            break;
                        case EVENT_CAST_ACIDIC_SWEAT:
                            me->CastSpell(me, SPELL_ACIDIC_SWEAT, false);
                            _events.ScheduleEvent(EVENT_CAST_ACIDIC_SWEAT, 1000);
                            break;
                        case EVENT_CAST_BOLT_FAST:
                            CastOnVictim(SPELL_FROSTBOLT);
                            _events.ScheduleEvent(EVENT_CAST_BOLT_FAST, urand(3400, 4700));
                            break;
                        case EVENT_CAST_BUBBLE_BLAST:
                            CastOnVictim(SPELL_BUBBLE_BLAST);
                            _events.ScheduleEvent(EVENT_CAST_BUBBLE_BLAST, urand(17600, 25400));
                            break;
                        case EVENT_CAST_FROSTBOLT:
                            CastOnVictim(SPELL_FROSTBOLT);
                            _events.ScheduleEvent(EVENT_CAST_FROSTBOLT, urand(4000, 5000));
                            break;
                        default:
                            break;
                    }
                }
            }
        };

        CreatureAI* GetAI(Creature* creature) const override
        {
            return new npc_kezan_debtorAI(creature);
        }
};

void AddSC_npc_kezan_debtor()
{
    new npc_kezan_debtor();
}
