/*
 * Sister Goldskimmer (34692) -- ported from bfa_world smart_scripts to C++.
 *
 * Original bfa_world behaviour (smart_scripts entry 34692 + actionlist 3469200):
 *   - OOC LOS (event 10, condition: player lacks spell 74973 aura) -> START_ACTIONLIST 3469200
 *       actionlist 3469200:
 *         id0: FACE invoker (SMART_ACTION_SET_ORIENTATION, target invoker)
 *         id1: after 700ms, CAST 74973 (Power Word: Fortitude) on invoker
 *         id2: TALK group 0 (one of 3 creature_text lines)
 *         id3: after 3000ms, FACE home (SMART_ACTION_SET_ORIENTATION, target self)
 *   - GOSSIP_HELLO (event 64): RANDOM_EMOTE(1,3,5,6) + CAST 74973 on invoker
 *
 * The buff condition (bfa_world.conditions, SourceType 22/SMART_EVENT) is a
 * CONDITION_AURA check on spell 74973 with NegativeCondition=1 (only when the
 * player does NOT have the aura). This is re-implemented by Target->HasAura(74973).
 *
 * All three text lines are stored in creature_text group 0 (bfa_world rows) and
 * are played via sCreatureTextMgr->SendChat(), the same path SAI TALK uses.
 *
 * MOUNTING:
 *   - creature_template.ScriptName = 'npc_sister_goldskimmer' for entry 34692
 *   - AIName left as SmartAI (ScriptName takes precedence in selectAI, but the
 *     SAI rows for 34692 are deleted so no AI logic is double-applied).
 */

#include "ScriptMgr.h"
#include "ScriptedCreature.h"
#include "Creature.h"
#include "CreatureAI.h"
#include "Player.h"
#include "Unit.h"
#include "CreatureTextMgr.h"
#include "TaskScheduler.h"

enum SisterGoldskimmerData
{
    SPELL_POWER_WORD_FORTITUDE = 74973,
    TEXT_GROUP_GREETING        = 0,

    // Original actionlist timings (ms) from bfa_world 3469200
    TIMER_CAST_DELAY           = 700,
    TIMER_FACE_HOME_DELAY      = 3000,

    // OOC LOS internal cooldown (event 10 param3/param4 = 5000/5000)
    LOS_RECHECK_MIN            = 5000,
    LOS_RECHECK_MAX            = 5000,
};

class npc_sister_goldskimmer : public CreatureScript
{
public:
    npc_sister_goldskimmer() : CreatureScript("npc_sister_goldskimmer") { }

    bool OnGossipHello(Player* player, Creature* creature) override
    {
        // bfa 34692 id2: RANDOM_EMOTE(1,3,5,6); id3: CAST 74973 on invoker
        uint32 emotes[] = { 1, 3, 5, 6 };
        creature->HandleEmoteCommand(emotes[urand(0, 3)]);

        if (!player->HasAura(SPELL_POWER_WORD_FORTITUDE))
            creature->CastSpell(player, SPELL_POWER_WORD_FORTITUDE, false);

        return true; // SAI gossip also sends the gossip menu; no menu -> consume
    }

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_sister_goldskimmerAI(creature);
    }

    struct npc_sister_goldskimmerAI : ScriptedAI
    {
        npc_sister_goldskimmerAI(Creature* creature) : ScriptedAI(creature)
        {
            scheduler.SetValidator([this]
            {
                return !me->isDead();
            });
        }

        TaskScheduler scheduler;

        void Reset() override
        {
            scheduler.CancelAll();
            losCooldown = 0;
        }

        void UpdateAI(uint32 diff) override
        {
            if (losCooldown > diff)
                losCooldown -= diff;
            else
                losCooldown = 0;

            scheduler.Update(diff);

            if (!UpdateVictim())
                return;

            DoMeleeAttackIfReady();
        }

        void MoveInLineOfSight(Unit* who) override
        {
            if (losCooldown)
                return;

            Player* player = who->ToPlayer();
            if (!player || !player->IsInWorld() || player->isGameMaster())
                return;

            // Mirror bfa condition: only buff when the player lacks Fortitude
            if (player->HasAura(SPELL_POWER_WORD_FORTITUDE))
                return;

            // bfa event 10: OOC LOS, NoHostile range ~8y, and out of combat
            if (me->isInCombat() || player->isInCombat())
                return;
            if (!me->IsWithinDistInMap(player, 8.0f))
                return;
            if (!me->IsWithinLOSInMap(player))
                return;

            losCooldown = urand(LOS_RECHECK_MIN, LOS_RECHECK_MAX);
            pendingGuid = player->GetGUID();

            // actionlist 3469200
            me->SetFacingTo(player);

            scheduler.Schedule(Milliseconds(TIMER_CAST_DELAY), [this](TaskContext /*context*/)
            {
                if (Player* target = ObjectAccessor::GetPlayer(*me, pendingGuid))
                {
                    if (!target->HasAura(SPELL_POWER_WORD_FORTITUDE))
                    {
                        me->CastSpell(target, SPELL_POWER_WORD_FORTITUDE, false);
                        sCreatureTextMgr->SendChat(me, TEXT_GROUP_GREETING, target->GetGUID());
                    }
                }
            });

            scheduler.Schedule(Milliseconds(TIMER_FACE_HOME_DELAY), [this](TaskContext /*context*/)
            {
                me->SetFacingTo(me->GetHomePosition().GetOrientation());
            });
        }

    private:
        uint32 losCooldown = 0;
        ObjectGuid pendingGuid;
    };
};

void AddSC_npc_sister_goldskimmer()
{
    new npc_sister_goldskimmer();
}
