/*
 * Mechachicken scene -- Hobart Grapplehammer (48494), Assistant Greely (48496)
 * and Micro Mechachicken (48519), ported from bfa_world smart_scripts to C++.
 *
 * WHY C++ AND NOT SmartAI
 * -----------------------
 * The original BfA scene is a timed, multi-NPC sequence driven by SMART_EVENT_UPDATE
 * plus SAI phases. On this 7.3.5 core the grow/shrink chain (CROSS_CAST 104494 dummy
 * aura -> HAS_AURA -> CAST 89125 -> SET_DATA remove) proved unreliable: SAI phases
 * and event flags do not line up the same way across cores, so the visual "grow then
 * fly away and shrink" only half worked.
 *
 * This script re-implements the CORE of that scene in C++ with a TaskScheduler,
 * driving the spells directly. It deliberately inherits SmartAI (not ScriptedAI)
 * so the idle TALK lines and all other SAI events on these NPCs KEEP WORKING:
 * CreatureAISelector::selectAI() returns the CreatureScript AI first, so a plain
 * ScriptedAI would have disabled SmartAI entirely. By deriving from SmartAI and
 * calling SmartAI::UpdateAI(diff) first, both layers run.
 *
 * Only the grow/shrink/visual sequence is handled here; the periodic idle speech
 * and gossip emotes stay in smart_scripts (source_type = 0) untouched.
 *
 * MOUNTING
 * --------
 * Set creature_template.ScriptName = 'npc_mechachicken_scene' for entry 48494
 * (Hobart). Leave AIName = 'SmartAI'. The base object is Hobart; Greely and the
 * chickens are located by entry via the creature list.
 *
 * TIMELINE -- ALIGNED TO HOBART'S SPOKEN LINES
 * --------------------------------------------
 * This scene drives ONLY the single static spawn of 48519 in world_legion.creature
 * (guid 146942837). There is deliberately no scripted summoning: that spawn's
 * respawn time is 300s, so despawning it would leave a 5-minute gap.
 *
 * The chicken's visual changes are pinned to the exact moments Hobart SPEAKS
 * the matching lines. Those lines are SMART_EVENT_UPDATE (event 60) entries in
 * bfa_world smart_scripts for 48494, with their own initial delay and repeat:
 *
 *   group 12 "The micro mechachicken begins to grow..."  -> 140s, repeat 495s
 *   group 17 "...quickly shrinks back to normal."        -> 200s, repeat 555s
 *   group 20 "The micro mechachicken explodes."          -> 235s, repeat 590s
 *
 *   t+140s    GROW:   cast 89125 (MOD_SCALE +120%, permanent) on the chicken
 *   t+200s    SHRINK: remove 89125 / 104494 / 91390 from the chicken
 *   t+235s    FLY:    cast 91390 (fly up / explode), then despawn 5s later so
 *                     the chicken AND its nameplate both vanish (bfa id6/7)
 *
 * Each task uses the SAME initial delay and repeat period as its spoken line,
 * so every grow/shrink/fly stays locked to the dialogue forever (no drift).
 * GROW clears the previous FLY state first. Spell ids and timings are verbatim
 * from bfa_world. The forced respawn is 30s (not the spawn's default 300s) so
 * the next GROW always finds a chicken despite the drifting repeat periods.
 */

#include "ScriptMgr.h"
#include "ScriptedCreature.h"
#include "Creature.h"
#include "CreatureAI.h"
#include "SmartAI.h"
#include "Unit.h"
#include "Log.h"

enum MechachickenScene
{
    NPC_HOBART_GRAPPLEHAMMER = 48494,
    NPC_ASSISTANT_GREELY     = 48496,
    NPC_MICRO_MECHACHICKEN   = 48519,

    // Visual / scaling spells, verbatim from bfa_world.smart_scripts
    SPELL_SCALE_GROW         = 89125, // MOD_SCALE +120%, permanent grow aura
    SPELL_DUMMY_GROW_TRIGGER = 104494, // dummy aura the BfA chain used as trigger
    SPELL_FLY_EXPLODE        = 91390, // "fly up and explode" custom state
    SPELL_ELECTRIC_VISUAL    = 71423, // electric/lightning visual - applied by C++ at
                                      // GROW and removed at FLY (was a permanent addon
                                      // aura; now timed so initial spawn has no lightning)

    // Hobart's "Flipping the override switch now!" (48494 creature_text id16)
    TEXT_OVERRIDE_SWITCH     = 16,

    // Timeline (ms) -- initial delay + repeat period of Hobart's spoken lines
    // (48494 smart_scripts event 60: group 12 / 17 / 20).
    TIMER_GROW               = 140000,  // group12 "begins to grow"  initial
    REPEAT_GROW              = 495000,  // same line's repeat period
    TIMER_SHRINK             = 200000,  // group17 "shrinks back"    initial
    REPEAT_SHRINK            = 555000,  // same line's repeat period
    TIMER_FLY                = 235000,  // group20 "explodes"        initial
    REPEAT_FLY               = 590000,  // same line's repeat period
};

// Greely's sneak-away destination (BFA 4849600 id7 MOVE_TO). Must be
// constexpr float, not enum members (floating point is not an integral constant).
constexpr float GREELY_AWAY_X = -8405.3f;
constexpr float GREELY_AWAY_Y = 1360.25f;
constexpr float GREELY_AWAY_Z = 104.02f;

class npc_mechachicken_scene : public CreatureScript
{
public:
    npc_mechachicken_scene() : CreatureScript("npc_mechachicken_scene") { }

    struct npc_mechachicken_sceneAI : public SmartAI
    {
        explicit npc_mechachicken_sceneAI(Creature* creature) : SmartAI(creature) { }

        TaskScheduler scheduler;

        void Reset() override
        {
            SmartAI::Reset();
            scheduler.CancelAll();
            // Each task is locked to the initial delay and repeat period of the
            // Hobart line that announces it, so the chicken changes exactly when
            // the line is spoken -- on the first round and every round after.
            // No summon / despawn task: only the static 48519 spawn is used.
            scheduler.Schedule(Milliseconds(TIMER_GROW), [this](TaskContext context)
            {
                DoGrowChickens();
                DoStartLightning();
                DoGreelySneakAway();
                context.Repeat(Milliseconds(REPEAT_GROW));
            });
            scheduler.Schedule(Milliseconds(TIMER_SHRINK), [this](TaskContext context)
            {
                DoShrinkChickens();
                context.Repeat(Milliseconds(REPEAT_SHRINK));
            });
            scheduler.Schedule(Milliseconds(TIMER_FLY), [this](TaskContext context)
            {
                DoOverrideShout();
                DoFlyChickens();
                context.Repeat(Milliseconds(REPEAT_FLY));
            });
        }

        void UpdateAI(uint32 diff) override
        {
            // Keep every SAI event (idle TALK, gossip emotes, etc.) alive.
            SmartAI::UpdateAI(diff);
            if (!me->IsAlive())
                return;
            scheduler.Update(diff);
        }

        // Grow: clear the previous cycle's fly state, then cast the MOD_SCALE
        // aura directly. This bypasses the fragile dummy-aura -> HAS_AURA -> CAST
        // chain that failed on this core.
        void DoGrowChickens()
        {
            ForEachChicken([this](Creature* chicken)
            {
                chicken->RemoveAura(SPELL_FLY_EXPLODE);
                chicken->CastSpell(chicken, SPELL_SCALE_GROW, true);
            });
            TC_LOG_DEBUG("scripts.mechachicken", "Mechachicken scene: grow (spell %u).", SPELL_SCALE_GROW);
        }

        // Shrink: remove both the grow aura and the (unused) dummy trigger,
        // equivalent to bfa 48519 id7/8/9 REMOVE_AURA 89125 / 104494.
        void DoShrinkChickens()
        {
            ForEachChicken([this](Creature* chicken)
            {
                chicken->RemoveAura(SPELL_SCALE_GROW);
                chicken->RemoveAura(SPELL_DUMMY_GROW_TRIGGER);
            });
            TC_LOG_DEBUG("scripts.mechachicken", "Mechachicken scene: shrink (removed %u/%u).",
                         SPELL_SCALE_GROW, SPELL_DUMMY_GROW_TRIGGER);
        }

        // Lightning starts with GROW and persists through the shrink; it is only
        // cleared at FLY (BFA 4851900 id3/4 -> 4851901). Applied via AddAura so the
        // initial spawn has no lightning, matching the target sequence.
        void DoStartLightning()
        {
            ForEachChicken([this](Creature* chicken)
            {
                chicken->AddAura(SPELL_ELECTRIC_VISUAL, chicken);
            });
            TC_LOG_DEBUG("scripts.mechachicken", "Mechachicken scene: lightning on (spell %u).",
                         SPELL_ELECTRIC_VISUAL);
        }

        void DoStopLightningOn(Creature* chicken)
        {
            if (chicken)
                chicken->RemoveAura(SPELL_ELECTRIC_VISUAL);
        }

        // Fly up and explode, bfa 48519 id6 CAST 91390 -> id7 SET_DESPAWN 5000.
        // The despawn is what actually removes the chicken (and its nameplate)
        // from the client -- casting the dummy visual alone leaves the name
        // hanging in mid-air. Force a short respawn so the next GROW always has
        // a chicken to act on even though the three dialogue repeat periods
        // (495/555/590s) drift relative to each other.
        void DoFlyChickens()
        {
            ForEachChicken([this](Creature* chicken)
            {
                // Clear the lightning aura first (BFA 4851901), then play the
                // explosion visual and the fly state.
                DoStopLightningOn(chicken);
                chicken->CastSpell(chicken, SPELL_ELECTRIC_VISUAL, true);
                chicken->CastSpell(chicken, SPELL_FLY_EXPLODE, true);
                chicken->ForcedDespawn(5000, Seconds(30));
            });
            TC_LOG_DEBUG("scripts.mechachicken", "Mechachicken scene: fly/explode (spell %u/%u), despawn in 5s.",
                         SPELL_ELECTRIC_VISUAL, SPELL_FLY_EXPLODE);
        }

        // Greely sneaks away from the machine when the chicken starts growing
        // (BFA 4849600 id7 MOVE_TO to -8405.3, 1360.25, 104.02).
        void DoGreelySneakAway()
        {
            if (Creature* greely = me->FindNearestCreature(NPC_ASSISTANT_GREELY, 40.0f, true))
            {
                greely->GetMotionMaster()->MovePoint(1, GREELY_AWAY_X, GREELY_AWAY_Y, GREELY_AWAY_Z);
                TC_LOG_DEBUG("scripts.mechachicken", "Mechachicken scene: Greely sneaks away.");
            }
        }

        // Hobart shouts "Flipping the override switch now!" (creature_text id16)
        // at the moment the chicken explodes (BFA 4849400 id25 + id16 line).
        void DoOverrideShout()
        {
            if (me->IsAlive())
            {
                me->Say(TEXT_OVERRIDE_SWITCH, 0, ObjectGuid::Empty);
                TC_LOG_DEBUG("scripts.mechachicken", "Mechachicken scene: override switch shout (text %u).",
                             TEXT_OVERRIDE_SWITCH);
            }
        }

        template <typename F>
        void ForEachChicken(F&& func)
        {
            // Only the single static 48519 spawn is targeted. Search by entry in
            // grid range so the script works regardless of summon ownership.
            std::list<Creature*> chickens;
            me->GetCreatureListWithEntryInGrid(chickens, NPC_MICRO_MECHACHICKEN, 40.0f);
            for (Creature* chicken : chickens)
                func(chicken);
        }
    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_mechachicken_sceneAI(creature);
    }
};

void AddSC_npc_mechachicken_scene()
{
    new npc_mechachicken_scene();
}
