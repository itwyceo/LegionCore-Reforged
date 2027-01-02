////////////////////////////////////////////
///                                      ///
///         LEGIONCORE REFORGED          ///
///    Copyright 2026 Titans-Project     ///
///         All Rights Reserved.         ///
///                                      ///
///      Based on TrinityCore code       ///
///   Copyright 2008-2012 TrinityCore    ///
///   <http://www.trinitycore.org/>      ///
///                                      ///
////////////////////////////////////////////

/*
Phases:
start q14113/14153 spell phase(59073) phase 2.
start q14115 spell phase(59074) phase 4.
start q14116 spell - 59087 phase 8
 */

#include "ScriptPCH.h"
#include "Config.h"
#include "ScriptedEscortAI.h"
#include "SpellMgr.h"
#include "Player.h"
#include "Creature.h"
#include "CreatureTextMgr.h"
#include "Vehicle.h"
#include "QuestData.h"
#include "MoveSpline.h"
#include <unordered_set>
#include <unordered_map>
#include <array>
#include <cmath>

enum Kezan_quests
{
    QUEST_ROLLING_WITH_MY_HOMIES       = 14071,  //Rolling with my Homies
    QUEST_GOOD_HELP_IS_HARD_TO_FIND    = 14069,
    QUEST_NECESSARY_ROUGHNESS          = 24502,
    QUEST_GOAL                         = 24503,
    QUEST_GOAL_2                       = 28414,
    QUEST_LIBERATE_KAJAMITE            = 14124,
    QUEST_GREAT_BANK_HEIST             = 14122,
    QUEST_ROBBING_HOODS                = 14121,
};

// 14071 Rolling with my Homies - ported from HavenCore 8.3.7, adapted to 7.3.5
enum Homies14071
{
    // static friends (DB-spawned) that board the Hot Rod
    NPC_IZZY   = 34890,
    NPC_ACE    = 34892,
    NPC_GOBER  = 34954,

    // quest objective StorageIndex (quest_objectives.StorageIndex for QuestID 14071)
    OBJ_IZZY_PICKED_UP   = 1, // 34959
    OBJ_ACE_PICKED_UP    = 2, // 34957
    OBJ_GOBBER_PICKED_UP = 3, // 34958

    SPELL_INVIS_DETECT_1 = 49416, // Ace
    SPELL_INVIS_DETECT_2 = 49417, // Gobber
    SPELL_INVIS_DETECT_3 = 60922, // Izzy

    // static friends' invisibility auras (creature_template_addon.auras) - the
    // source of the visible white aura on them before they board
    SPELL_INVIS_ACE   = 66403,
    SPELL_INVIS_GOBER = 66404,
    SPELL_INVIS_IZZY  = 66405,

    ITEM_HOT_ROD_KEYS = 46856, // quest_template.StartItem for 14071

    ACTION_HOMIES_ENTER_VEHICLE = 1,
};

// 34830 - defiant troll (ported from HavenCore 8.3.7, adapted to 7.3.5)
enum NPC_DeffiantTroll
{
    SPELL_RAGE                      = 45111,
    SPELL_SLEEP                     = 62248,
    DEFFIANT_KILL_CREDIT            = 34830,
    SPELL_GOBLIN_BELT_SHOCKER       = 66306,
    GO_DEPOSIT                      = 195488 // 195489 has 0 spawns in world_legion; 195488 is the spawned Kaja'mite Deposit
};

// 34830
class npc_defiant_troll : public CreatureScript
{
public:
    npc_defiant_troll() : CreatureScript("npc_defiant_troll") { }

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_defiant_trollAI(creature);
    }

    struct npc_defiant_trollAI : public ScriptedAI
    {
        npc_defiant_trollAI(Creature* creature) : ScriptedAI(creature) { }

        void Reset() override
        {
            rebuffTimer = 5000;
            _shocked = false;
            _depositGUID.Clear();
            _miningTimer = 0;
        }

        void MovementInform(uint32 /*type*/, uint32 /*id*/) override
        {
            // Face the exact deposit we walked to, not a possibly closer neighbour.
            if (GameObject* deposit = ObjectAccessor::GetGameObject(*me, _depositGUID))
                me->SetFacingToObject(deposit);
            me->HandleEmoteCommand(EMOTE_STATE_WORK_MINING);
            me->LoadEquipment(3, true);
            _miningTimer = 10000; // despawn 10s after mining animation starts
        }

        void JustReachedHome() override { }

        void SpellHit(Unit* caster, SpellInfo const* spell) override
        {
            if (_shocked)
                return;

            if (!me->HasAura(SPELL_RAGE))
                return;

            if (spell->Id == SPELL_GOBLIN_BELT_SHOCKER && caster->IsPlayer() &&
                caster->ToPlayer()->GetQuestStatus(QUEST_GOOD_HELP_IS_HARD_TO_FIND) == QUEST_STATUS_INCOMPLETE)
            {
                _shocked = true;
                me->RemoveFlag(UNIT_FIELD_NPC_FLAGS, UNIT_NPC_FLAG_SPELLCLICK); // hide click-cursor, one shock per creature
                caster->ToPlayer()->KilledMonsterCredit(DEFFIANT_KILL_CREDIT, me->GetGUID());
                me->HandleEmoteCommand(EMOTE_ONESHOT_NONE);
                me->RemoveAllAuras();

                Talk(0, caster->GetGUID()); // group 0 holds all 7 lines; SendChat picks a random one

                if (GameObject* deposit = me->FindNearestGameObject(GO_DEPOSIT, 45.0f))
                {
                    _depositGUID = deposit->GetGUID();
                    float x, y, z;
                    deposit->GetContactPoint(me, x, y, z, 1.0f); // ground-corrected point on the troll side of the deposit
                    me->GetMotionMaster()->MovePoint(1, x, y, z);
                }
            }
        }

        void UpdateAI(uint32 diff) override
        {
            if (_shocked)
            {
                if (_miningTimer == 0)
                    return; // still walking to the deposit, mining has not started
                if (_miningTimer > diff)
                    _miningTimer -= diff;
                else
                {
                    me->HandleEmoteCommand(EMOTE_STATE_NONE);
                    me->DespawnOrUnsummon(); // respawn after DB spawntimesecs; Reset() clears _shocked
                }
                return;
            }

            if (me->HasAura(SPELL_RAGE))
                return;

            if (rebuffTimer <= diff)
            {
                switch (urand(0, 2))
                {
                    case 0:
                        me->HandleEmoteCommand(EMOTE_STATE_EXCLAIM);
                        break;
                    case 1:
                        me->HandleEmoteCommand(EMOTE_STATE_DANCE);
                        break;
                    case 2:
                        me->AddAura(SPELL_SLEEP, me);
                        break;
                }

                me->LoadEquipment(urand(1, 2), true);
                rebuffTimer = 60000; // Rebuff again in 1 minute
                me->NearTeleportTo(me->GetHomePosition());
                me->AddAura(SPELL_RAGE, me);
            }
            else
                rebuffTimer -= diff;
        }

    private:
        uint32 rebuffTimer;
        bool _shocked;
        ObjectGuid _depositGUID;
        uint32 _miningTimer;
    };
};


enum Rod_Enum
{
    RADIO_MUSIC                     = 23406,
    GOBLIN_ZONE_MUSIC               = 15962,

    NPC_HIRED_LOOTER                = 35234,
    NPC_KEZAN_CITIZEN               = 35075,
    ITEM_STOLEN_LOOT                = 47530,
    SPELL_ADD_STOLEN_ITEM           = 67041,

    SPELL_RADIO                     = 66299,
    SPELL_STOP_RADIO                = 90247,
    SPELL_KNOCKBACK                 = 66301,

    SPELL_KEY_HOT_ROD               = 91551,  // area spell
    SPELL_EXIT_HOT_ROD              = 66611,

    SPELL_RESUMMON_IZZY             = 66646,
    SPELL_RESUMMON_ACE              = 66644,
    SPELL_RESUMMON_GOBER            = 66645,

    EVENT_KNOCK_BACK                = 1,

    // 14071 homies - forward entries used by hot rod passenger boarding
    NPC_HOT_ROD                     = 34840,
    NPC_IZZY_GUARD_FWD              = 34959,
    NPC_ACE_GUARD_FWD               = 34957,
    NPC_GOBBER_GUARD_FWD            = 34958,
};

int QuestTemplateData [4][4] = {
    //entry     visibility   resumon seatID
    {0, 0, 0},
    {34959, INVISIBILITY_UNK9, 66646, 3},   // IZZY
    {34957, INVISIBILITY_UNK7, 66644, 1},   // ACE
    {34958, INVISIBILITY_UNK8, 66645, 2}    // GOBER
};

// Kezan Citizen (35075): Hot Rod's periodic SPELL_KNOCKBACK (66301) flings
// nearby citizens away from their spawn. Keep the knockback visual, then have
// them run back to their exact home position via HomeMovementGenerator.
// The pending set avoids queueing a new return event on every 500ms knockback tick.
static std::unordered_set<ObjectGuid> sCitizenReturnPending;

// Kezan Citizen (35075) random quotes when run over by the Hot Rod (added in 4.0.3a).
// These are BroadcastText.db2 IDs, so Creature::Say() resolves the text/sound
// directly without requiring creature_text rows.
static uint32 const sCitizenQuotes[] =
{
    35314, // I'll get you, $n!
    35316, // The Trade Prince will hear about this, $n!
    35311, // Learn how to drive you maniac!
    35310, // Watch where you're going!
    35313, // My neck! I'm gonna sue!
    35312, // Ouch!
    35315, // You're a public nuisance, $n!
    35309  // You're gonna hear from my lawyer!
};

class CitizenReturnHomeEvent : public BasicEvent
{
    public:
        explicit CitizenReturnHomeEvent(Creature* creature) : _creature(creature) { }

        bool Execute(uint64 /*currTime*/, uint32 /*diff*/) override
        {
            if (_creature)
            {
                _creature->GetMotionMaster()->Clear();
                _creature->StopMoving();
                _creature->ClearUnitState(UNIT_STATE_ROOT | UNIT_STATE_STUNNED | UNIT_STATE_DISTRACTED);
                _creature->SetWalk(false);
                _creature->GetMotionMaster()->MoveTargetedHome();
                sCitizenReturnPending.erase(_creature->GetGUID());
            }
            return true;
        }

    private:
        Creature* _creature;
};

// Hot Rod - ported driving logic from HavenCore 8.3.7, adapted to 7.3.5
class npc_hot_rod : public CreatureScript
{
    public:
        npc_hot_rod() : CreatureScript("npc_hot_rod") { }

    struct npc_hot_rodAI : public ScriptedAI
    {
        npc_hot_rodAI(Creature* creature) : ScriptedAI(creature) {}

        void Reset() override
        {
            events.Reset();
            events.ScheduleEvent(EVENT_KNOCK_BACK, 500);
        }

        EventMap events;
        ObjectGuid _driverGuid;   // player in seat 0, remembered for follow-on-dismount

        void SpellHitTarget(Unit* target, SpellInfo const* spell) override
        {
            if (spell->Id != SPELL_KNOCKBACK)
                return;

            if (target->GetEntry() == NPC_KEZAN_CITIZEN)
            {
                if (Creature* citizen = target->ToCreature())
                {
                    // Only on the first knockback of each fling, so the 500ms
                    // periodic knockback does not spam the chat window.
                    if (sCitizenReturnPending.insert(citizen->GetGUID()).second)
                    {
                        ObjectGuid driverGuid = ObjectGuid::Empty;
                        if (me->GetVehicleKit())
                        {
                            if (Unit* driver = me->GetVehicleKit()->GetPassenger(0))
                                driverGuid = driver->GetGUID();
                        }

                        citizen->Say(sCitizenQuotes[urand(0, sizeof(sCitizenQuotes) / sizeof(sCitizenQuotes[0]) - 1)], 0, driverGuid);
                        citizen->m_Events.AddEvent(new CitizenReturnHomeEvent(citizen), citizen->m_Events.CalculateTime(2000));
                    }
                }
            }

            if (target->GetEntry() == NPC_HIRED_LOOTER)
            {
                if (!me->GetVehicleKit())
                    return;

                Unit* passanger = me->GetVehicleKit()->GetPassenger(0);
                if (!passanger)
                    return;

                Player* player = passanger->ToPlayer();
                if (!player)
                    return;

                if (player->GetQuestStatus(QUEST_ROBBING_HOODS) != QUEST_STATUS_INCOMPLETE)
                    return;

                player->AddItem(ITEM_STOLEN_LOOT, 1);
                target->CastSpell(target, 3240, false);
            }
        }

        void UpdateAI(uint32 diff) override
        {
            events.Update(diff);

            while (uint32 eventId = events.ExecuteEvent())
            {
                switch (eventId)
                {
                    case EVENT_KNOCK_BACK:
                        DoCast(me, SPELL_KNOCKBACK);
                        events.ScheduleEvent(EVENT_KNOCK_BACK, 500);
                        break;
                }
            }
        }

        void OnCharmed(bool /*apply*/) override { }

        void PassengerBoarded(Unit* who, int8 /*seatId*/, bool apply) override
        {
            if (!me->isSummon())
                return;

            if (!apply)
            {
                // Stop the looping radio music as soon as the driver leaves the
                // Hot Rod (also fires when the vehicle is dismissed on turn-in).
                // HavenCore only starts the radio from spell 66299, never on board.
                if (Player* driver = who->ToPlayer())
                    driver->PlayDistanceSound(GOBLIN_ZONE_MUSIC, driver);

                // 14071: the player just left the Hot Rod. When the driver exits,
                // the vehicle is dismissed and every passenger gets PassengerBoarded
                // (apply=false) with `who` being THAT passenger (the friend), not the
                // player. Stand them up and make them follow the player on foot so
                // they no longer sit on the ground. They board again on the next
                // MoveInLineOfSight when the player re-enters a Hot Rod nearby.
                Creature* friendCrew = who->ToCreature();
                if (!friendCrew)
                    return;

                uint32 entry = friendCrew->GetEntry();
                if (entry != NPC_IZZY && entry != NPC_ACE && entry != NPC_GOBER)
                    return;

                // Seat 0 may already be empty when the vehicle is being dismissed,
                // so prefer the driver GUID remembered at boarding time.
                Player* player = ObjectAccessor::GetPlayer(*me, _driverGuid);
                if (!player)
                {
                    Unit* driver = nullptr;
                    if (Vehicle* kit = me->GetVehicleKit())
                        driver = kit->GetPassenger(0);
                    player = driver ? driver->ToPlayer() : nullptr;
                }
                if (!player)
                    return;

                // Give each friend its own slot in a loose V formation behind the
                // player. All three previously used GetFollowAngle() (PET_FOLLOW_ANGLE)
                // with the same distance, so they stacked on one spot.
                float followDist = 2.5f;
                float followAngle = float(M_PI);
                switch (entry)
                {
                    case NPC_ACE:
                        followDist = 2.5f;
                        followAngle = float(M_PI - 0.7f);   // rear-left
                        break;
                    case NPC_IZZY:
                        followDist = 3.2f;
                        followAngle = float(M_PI);          // directly behind
                        break;
                    case NPC_GOBER:
                        followDist = 2.5f;
                        followAngle = float(M_PI + 0.7f);   // rear-right
                        break;
                    default:
                        break;
                }

                friendCrew->SetStandState(UNIT_STAND_STATE_STAND);
                friendCrew->SetFollowAngle(followAngle);
                friendCrew->GetMotionMaster()->MoveFollow(player, followDist, followAngle);
                return;
            }

            Player* player = who->ToPlayer();
            if (!player)
                return;

            // Remember the driver (seat 0) so friends can follow on dismount even
            // after the vehicle kit has been torn down.
            _driverGuid = player->GetGUID();

            // No radio here: HavenCore only plays RADIO_MUSIC from spell 66299,
            // so accepting the quest / boarding the Hot Rod stays silent.

            // Static friends board by themselves from MoveInLineOfSight when the
            // player drives close. No summoned guards / DoAction needed any more.
        }
    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_hot_rodAI(creature);
    }
};

// 34892 Ace / 34954 Gobber / 34890 Izzy - ported from HavenCore 8.3.7
enum Friends
{
    // NPC_IZZY / NPC_ACE / NPC_GOBER are declared in Homies14071 (above) so the
    // Hot Rod AI can use them too.

    // quest_objectives.ObjectID for 14071 still points at the old "summon" entries.
    // Even though we no longer summon them, KilledMonsterCredit must use these IDs.
    NPC_IZZY_CREDIT  = 34959,
    NPC_ACE_CREDIT   = 34957,
    NPC_GOBER_CREDIT = 34958,

    // Hot Rod seats (HavenCore seatPerHomie)
    SEAT_ACE   = 1,
    SEAT_GOBER = 2,
    SEAT_IZZY  = 3,

    SPELL_SUMMON_IZZY   = 66600, // no longer used - kept for reference
    SPELL_SUMMON_ACE    = 66597, // no longer used - kept for reference
    SPELL_SUMMON_GOBER  = 66599, // no longer used - kept for reference
};

class npc_roling_friends : public CreatureScript
{
    public:
        npc_roling_friends() : CreatureScript("npc_roling_friends") { }

    struct npc_roling_friendsAI : public ScriptedAI
    {
        npc_roling_friendsAI(Creature* creature) : ScriptedAI(creature), _detectPulseTimer(0) {}

        void Reset() override
        {
            // 7.3.5: these static friends are non-aggressive, so MoveInLineOfSight
            // is NOT called unless we opt in. This is why driving up to the NPC
            // previously did nothing.
            SetCanSeeEvenInPassiveMode(true);
        }

        void MoveInLineOfSight(Unit* who) override
        {
            // Already boarded -> nothing left to do (also prevents re-credit).
            if (me->IsOnVehicle())
                return;

            // DIAG14071 showed `who` is the PLAYER (guid low, entry 0) when the
            // player drives by, not the Hot Rod creature. Resolve the Hot Rod and
            // its driver from either form:
            //   a) who IS the Hot Rod vehicle  -> driver = seat 0
            //   b) who is the player riding it -> vehicle = player->GetVehicleBase()
            Unit* hotRod = nullptr;
            Player* player = nullptr;

            if (who->IsVehicle() && who->GetEntry() == NPC_HOT_ROD)
            {
                hotRod = who;
                Vehicle* kit = who->GetVehicleKit();
                Unit* driver = kit ? kit->GetPassenger(0) : nullptr;
                player = driver ? driver->ToPlayer() : nullptr;
            }
            else if (Player* p = who->ToPlayer())
            {
                Unit* base = p->GetVehicleBase();
                if (base && base->GetEntry() == NPC_HOT_ROD)
                {
                    hotRod = base;
                    player = p;
                }
            }

            if (!hotRod || !player)
                return;

            // Allow both INCOMPLETE and COMPLETE: once all three friends are
            // credited the quest flips to COMPLETE (still not turned in), and the
            // friends must still be able to re-board after a dismount. Only a
            // not-started / rewarded quest should block boarding.
            QuestStatus qStatus = player->GetQuestStatus(QUEST_ROLLING_WITH_MY_HOMIES);
            if (qStatus != QUEST_STATUS_INCOMPLETE && qStatus != QUEST_STATUS_COMPLETE)
                return;

            if (me->GetDistance(player) > 10.0f)
                return;

            Quest const* qInfo = sQuestDataStore->GetQuestTemplate(QUEST_ROLLING_WITH_MY_HOMIES);
            if (!qInfo)
                return;

            int8 storageIndex;
            uint32 creditEntry;
            int8 seatId;
            switch (me->GetEntry())
            {
                case NPC_IZZY:   storageIndex = OBJ_IZZY_PICKED_UP;   creditEntry = NPC_IZZY_CREDIT;  seatId = SEAT_IZZY;  break;
                case NPC_ACE:    storageIndex = OBJ_ACE_PICKED_UP;    creditEntry = NPC_ACE_CREDIT;   seatId = SEAT_ACE;   break;
                case NPC_GOBER:  storageIndex = OBJ_GOBBER_PICKED_UP; creditEntry = NPC_GOBER_CREDIT; seatId = SEAT_GOBER; break;
                default:
                    return;
            }

            // Credit the objective only once (on the first boarding). An already
            // completed objective must NOT block re-boarding: after the player
            // dismounts, the friend follows on foot, and when the player gets back
            // on a Hot Rod the friend has to take its seat again. IsOnVehicle()
            // at the top already prevents double-boarding while seated.
            if (!player->GetQuestObjectiveData(qInfo, storageIndex))
                player->KilledMonsterCredit(creditEntry);

            // Remove the invisibility aura (white visual) once this friend is
            // picked up. It is restored on quest abandon so re-accepting shows
            // the white aura again until the friend boards.
            switch (me->GetEntry())
            {
                case NPC_IZZY:  me->RemoveAurasDueToSpell(SPELL_INVIS_IZZY);  break;
                case NPC_ACE:   me->RemoveAurasDueToSpell(SPELL_INVIS_ACE);   break;
                case NPC_GOBER: me->RemoveAurasDueToSpell(SPELL_INVIS_GOBER); break;
                default: break;
            }

            // Two-in-one: the STATIC friend itself is the one that boards - no
            // duplicate summon any more. Take the seat directly.
            me->EnterVehicle(hotRod, seatId);
        }

        // The three detect auras (49416/49417/60922) are bound by spell_area to
        // three different sub-areas. The core strips auras whose spell_area no
        // longer matches on area updates - including the delayed update fired
        // right after accepting the quest - so an OnUpdateArea hook alone misses
        // cases and the friend appears invisible again. Pulse the auras onto any
        // nearby player doing the quest so visibility is stable in every timing.
        void UpdateAI(uint32 diff) override
        {
            _detectPulseTimer += diff;
            if (_detectPulseTimer >= 1000)
            {
                _detectPulseTimer = 0;

                std::list<Player*> players;
                Trinity::AnyPlayerInObjectRangeCheck check(me, 40.0f);
                Trinity::PlayerListSearcher<Trinity::AnyPlayerInObjectRangeCheck> searcher(me, players, check);
                me->VisitNearbyObject(40.0f, searcher);

                for (Player* player : players)
                {
                    // Keep the friends visible from quest accept until the actual
                    // turn-in. Once the last objective is met the quest flips to
                    // COMPLETE (reward pending); only REWARDED/not-started should
                    // stop the detect auras. OnQuestReward despawns the friends.
                    QuestStatus qStatus = player->GetQuestStatus(QUEST_ROLLING_WITH_MY_HOMIES);
                    if (qStatus != QUEST_STATUS_INCOMPLETE && qStatus != QUEST_STATUS_COMPLETE)
                        continue;

                    if (!player->HasAura(SPELL_INVIS_DETECT_1))
                        player->CastSpell(player, SPELL_INVIS_DETECT_1, true);
                    if (!player->HasAura(SPELL_INVIS_DETECT_2))
                        player->CastSpell(player, SPELL_INVIS_DETECT_2, true);
                    if (!player->HasAura(SPELL_INVIS_DETECT_3))
                        player->CastSpell(player, SPELL_INVIS_DETECT_3, true);
                }
            }
        }

        uint32 _detectPulseTimer;
    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_roling_friendsAI(creature);
    }
};

enum FriendsGuard
{
    NPC_IZZY_GUARD        = 34959,  //Seat 3
    NPC_ACE_GUARD         = 34957,  //Seat 1
    NPC_GOBER_GUARD       = 34958,  //Seat 2

    EVENT_EMOTE           = 1,

    TEXT_KILL             = 0,
    TEXT_AGGRO            = 1,

};

int EmoteData [6] = { 273, 274, 11, 5, 25, 1 };
int GoberGuardEmote [6] = { 463, 20, 15, 1, 11, 440 };

class npc_roling_friends_guard : public CreatureScript
{
    public:
        npc_roling_friends_guard() : CreatureScript("npc_roling_friends_guard") { }

    struct npc_roling_friends_guardAI : public ScriptedAI
    {
        npc_roling_friends_guardAI(Creature* creature) : ScriptedAI(creature), _boardTimer(0), _boardTries(0) {}

        EventMap events;
        uint32 _boardTimer;
        uint8 _boardTries;

        void OnCharmed(bool apply) override
        {
            //AI should work all time. in original mode id't disabled
        }

        void EnterCombat(Unit* /*victim*/) override
        {
            sCreatureTextMgr->SendChat(me, TEXT_AGGRO);
        }

        void DamageTaken(Unit* /*attacker*/, uint32& damage, DamageEffectType dmgType) override
        {
            // God mode.
            damage = 0;
        }

        void EnterEvadeMode() override
        {
            //should send when our group kill someone. so do it on evade.
            if(me->isInCombat() && me->IsAlive())
                sCreatureTextMgr->SendChat(me, TEXT_KILL);
            ScriptedAI::EnterEvadeMode();
        }

        // Two-in-one decision (user): keep ONLY the static friends (34890/34892/
        // 34954). These summoned copies (34957/34958/34959) are spawned by the
        // 7.3.5 client/DB spell chain when boarding the Hot Rod; they are the
        // unwanted "second Izzy". Remove them immediately so the static friend
        // is the only one that boards and credits the objective.
        void Reset() override
        {
            events.Reset();
            me->DespawnOrUnsummon(0);
        }

        void DoAction(int32 action) override
        {
            if (action == ACTION_HOMIES_ENTER_VEHICLE)
                TryEnterVehicle();
        }

        void TryEnterVehicle()
        {
            if (!me->isSummon() || me->IsOnVehicle() || me->GetVehicle())
                return;

            Unit* owner = me->ToTempSummon()->GetOwner();
            if (!owner)
                owner = me->ToTempSummon()->GetSummoner();
            if (!owner)
                return;

            // HavenCore uses owner->GetVehicle(): the vehicle the OWNER (player) is
            // currently riding, i.e. the Hot Rod. GetVehicleCreatureBase() is the
            // creature base of that vehicle - this is what EnterVehicle needs.
            Vehicle* vehicle = owner->GetVehicle();
            if (!vehicle || !vehicle->GetBase())
                return;

            int8 seatId;
            switch (me->GetEntry())
            {
                case NPC_IZZY_GUARD:   seatId = 3; break;
                case NPC_ACE_GUARD:    seatId = 1; break;
                case NPC_GOBER_GUARD:  seatId = 2; break;
                default:
                    return;
            }

            // NOTE: HavenCore 8.3.7 calls EnterVehicle directly without a
            // HasEmptySeat() precheck. On 7.3.5 the Hot Rod's seat table may not
            // expose seats 1/2/3 the same way, so that precheck can silently block
            // boarding. Call EnterVehicle and let the core validate the seat.
            events.ScheduleEvent(EVENT_EMOTE, urand(1000, 5000));
            me->EnterVehicle(vehicle->GetBase(), seatId);
        }

        uint32 GenerateEmote()
        {
            switch(me->GetEntry())
            {
                case NPC_IZZY_GUARD:
                case NPC_ACE_GUARD:
                    return EmoteData[urand(0,5)];
                case NPC_GOBER_GUARD:
                    return GoberGuardEmote[urand(0,5)];
                default:
                    return 0;
            }
            return 0;
        }

        void UpdateAI(uint32 diff) override
        {
             events.Update(diff);

            // 7.3.5: the guard is summoned while the friend sees the Hot Rod, but at
            // Reset() time the owner may not be seated yet, so TryEnterVehicle()
            // finds no vehicle. Retry for a short window until it succeeds.
            if (!me->IsOnVehicle() && !me->GetVehicle() && _boardTries < 20)
            {
                if (_boardTimer <= diff)
                {
                    _boardTimer = 500;
                    ++_boardTries;
                    TryEnterVehicle();
                }
                else
                    _boardTimer -= diff;
            }

            while (uint32 eventId = events.ExecuteEvent())
            {
                switch (eventId)
                {
                    // emotes only when in vehicle.
                    case EVENT_EMOTE:
                        me->HandleEmoteCommand(GenerateEmote());
                        events.ScheduleEvent(EVENT_EMOTE, urand(4000, 8000));
                        break;
                }
            }

            if (!UpdateVictim())
                return;
            DoMeleeAttackIfReady();
        }

    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_roling_friends_guardAI(creature);
    }
};

/*
    Quest Necessary Roughness id=24502
    Vehicle Bilgewater Buccaneer id=37179 q.24502
*/

enum NecessaryRoughness
{
    NPC_PHASE_2_TARGET              = 37203,    //q37203

    TEXT_VEH_ANNOUNCE               = 0,

    EVENT_START_SHARK               = 1,

    SPELL_REVEHICLE                 = 70065,    // 70075+70065 
    SPELL_CONTROL_VEHICLE           = 63151,    // npc_spellclick_spells 48526 -> 63151

    // HavenCore 8.3.7 quest 24502 port (replaces the spell_summon / waypoint path)
    NPC_STEAMWHEEDLE_SHARK          = 37114,
    ACTION_SHARK_GONE               = 7,
    EVENT_NEXT_WAVE                 = 10,
    EVENT_RETIRE_WAVE               = 11,
    SPELL_THROW_FOOTBOMB            = 69993,
    SPELL_INVIS_DETECT_4            = 65050,
    SPELL_BOARD_BUCCANEER           = 70016,
    BOARDING_KILL_CREDIT            = 48271,
    SHARKS_TO_SUMMON                = 7,
    SHARK_DESPAWN_TIME              = 180 * IN_MILLISECONDS,
    WAVE_REST_TIME                  = 5000,
    // 到线后先原地停住 0.4 秒再从客户端消失，让"停下 -> 消失"看得见
    SHARK_RETIRE_DELAY              = 400,
};

// Quest 24502 spawn origin for every wave of Steamwheedle Sharks (37114),
// supplied by the user; the V formation is summoned around this point.
Position const QUEST_SHARK_ANCHOR = { -8284.548828f, 1484.707520f, 43.648598f, 6.280654f };

// Stop line: 8 yards in front of the vehicle (48526 at -8250.910/1484.290,
// facing 3.124140 = -X, i.e. toward the incoming sharks), so the whole row
// halts in front of the player instead of running into the vehicle.
Position const QUEST_SHARK_STOP_ANCHOR = { -8258.910156f, 1484.429688f, 41.499901f, 3.124140f };

// Static DB copies of 37114 live in a separate phase so quest-accept SAI aura
// removal (37106 removes 65050) can never flash them into the player's view.
uint32 const STATIC_SHARK_HIDDEN_PHASE = 2;

// Build the 7-shark V formation around QUEST_SHARK_ANCHOR: one tip at the
// anchor, three on the left wing and three on the right wing sweeping back,
// with generous spacing, all facing QUEST_SHARK_STOP_ANCHOR.
static void BuildSharkWavePositions(Unit* vehicle, Position (&positions)[SHARKS_TO_SUMMON])
{
    float dirX = QUEST_SHARK_STOP_ANCHOR.GetPositionX() - QUEST_SHARK_ANCHOR.GetPositionX();
    float dirY = QUEST_SHARK_STOP_ANCHOR.GetPositionY() - QUEST_SHARK_ANCHOR.GetPositionY();
    float len = std::sqrt(dirX * dirX + dirY * dirY);
    if (len < 0.001f)
    {
        dirX = std::cos(QUEST_SHARK_ANCHOR.GetOrientation());
        dirY = std::sin(QUEST_SHARK_ANCHOR.GetOrientation());
        len = 1.0f;
    }
    dirX /= len;
    dirY /= len;
    float const sideX = -dirY;
    float const sideY = dirX;
    // WoW orientation is atan2(dY, dX); face every shark toward the vehicle.
    float const facing = std::atan2(dirY, dirX);
    float const stepForward = 1.5f;
    // Wide lateral spacing so the wings spread out to both sides instead of
    // bunching together at the stop line.
    float const stepLateral = 3.0f;
    uint8 const perWing = (SHARKS_TO_SUMMON - 1) / 2;

    for (uint8 count = 0; count < SHARKS_TO_SUMMON; ++count)
    {
        // count 0 = V tip at the anchor; remaining sharks split evenly left/right.
        int8 const wing = (count == 0) ? 0 : (count <= perWing ? 1 : -1);
        uint8 const rank = (count == 0) ? 0 : uint8((count - 1) % perWing + 1);
        float const forward = -rank * stepForward;
        float const lateral = wing * rank * stepLateral;

        float x = QUEST_SHARK_ANCHOR.GetPositionX() + dirX * forward + sideX * lateral;
        float y = QUEST_SHARK_ANCHOR.GetPositionY() + dirY * forward + sideY * lateral;
        float z = QUEST_SHARK_ANCHOR.GetPositionZ();
        vehicle->UpdateAllowedPositionZ(x, y, z);
        positions[count] = Position(x, y, z, facing);
    }
}

// Only a player who still has unfinished objectives may ride 48526. Both
// QUEST_STATUS_COMPLETE (all objectives fulfilled, waiting to turn in) and
// QUEST_STATUS_INCOMPLETE with CanCompleteQuest() true mean the work is done:
// stop spawning sharks, dismiss the shredder and refuse further boarding.
// This keeps working across relog / server restart, when 7.3.5 can restore
// the quest with status INCOMPLETE but all objectives already recorded.
static bool IsVehicleQuestActive(Player* player, uint32 questId)
{
    if (!player)
        return false;

    QuestStatus status = player->GetQuestStatus(questId);
    if (status == QUEST_STATUS_INCOMPLETE)
        return !player->CanCompleteQuest(questId);
    return false;
}

// Quest 24502's vehicle summon chain can leave the player with a stale runtime
// phase that hides default-phase NPCs/sharks while the server still simulates
// them. Reset through PhaseMgr so the client also receives a PhaseShiftData
// update back to the default phase.
static bool HasAbnormalPhase(Player* player)
{
    return player && (player->GetPhaseMask() != uint32(PHASEMASK_NORMAL) || !player->GetPhases().empty());
}

static void RestorePlayerDefaultPhase(Player* player)
{
    if (!player)
        return;

    player->GetPhaseMgr().SetCustomPhase(0);
    if (player->GetPhaseMask() != uint32(PHASEMASK_NORMAL))
        player->SetPhaseMask(uint32(PHASEMASK_NORMAL), true);

    std::set<uint32> emptyPhases;
    player->SetPhaseId(emptyPhases, true);

    player->GetPhaseMgr().AddUpdateFlag(PHASE_UPDATE_FLAG_CLIENTSIDE_CHANGED);
    player->GetPhaseMgr().AddUpdateFlag(PHASE_UPDATE_FLAG_SERVERSIDE_CHANGED);
    player->NeedPhaseUpdate = true;
}

class VehicleTriger : public BasicEvent
{
    public:
        explicit VehicleTriger(Unit *owner, uint32 spell) : _owner(owner), _spell(spell) { }

        bool Execute(uint64 /*currTime*/, uint32 /*diff*/) override
        {
            _owner->CastSpell(_owner, _spell, true);
            return true;
        }

    private:
        Unit *_owner;
        uint32 _spell;
};

//48526 - Bilgewater Buccaneer shredder: board it for quest 24502 and run the
//        V-formation shark wave loop from the user-supplied anchor position.
class npc_bilgewater_buccaneer_click : public CreatureScript
{
    public:
        npc_bilgewater_buccaneer_click() : CreatureScript("npc_bilgewater_buccaneer_click") {}

        struct npc_bilgewater_buccaneer_clickAI : public CreatureAI
        {
            npc_bilgewater_buccaneer_clickAI(Creature* creature) : CreatureAI(creature), _summons(creature) { }

            EventMap _events;
            SummonList _summons;
            bool _boarding = false;
            bool _goalActive = false;
            bool _waveRetiring = false;
            bool _dismissing = false;
            uint8 _waveAlive = 0;
            uint8 _arrivedSharks = 0;
            uint32 _spellClickTimer = 0;

            void Reset() override
            {
                _events.Reset();
                _summons.DespawnAll();
                _boarding = false;
                _goalActive = false;
                _waveRetiring = false;
                _dismissing = false;
                _waveAlive = 0;
                _arrivedSharks = 0;
                _spellClickTimer = 0;
                me->SetReactState(REACT_PASSIVE);
                UpdateSpellClickFlag();
            }

            // The green curved arrow on 48526 is driven by the client seeing
            // UNIT_NPC_FLAG_SPELLCLICK. Expose it while a nearby player is on
            // 24502 (Necessary Roughness) or 24503/28414 (Fourth and Goal), so
            // abandoning the quest hides the arrow.
            void UpdateSpellClickFlag()
            {
                bool hasQuestPlayer = false;
                Map::PlayerList const& players = me->GetMap()->GetPlayers();
                for (Map::PlayerList::const_iterator itr = players.begin(); itr != players.end(); ++itr)
                {
                    Player* player = itr->getSource();
                    if (player && player->GetDistance(me) < 100.0f &&
                        (IsVehicleQuestActive(player, QUEST_NECESSARY_ROUGHNESS) ||
                         IsVehicleQuestActive(player, QUEST_GOAL) ||
                         IsVehicleQuestActive(player, QUEST_GOAL_2)))
                    {
                        // A relog / server restart can leave a task player in a
                        // stale runtime phase that hides the default-phase
                        // launcher, so restore the default phase before relying
                        // on the spellclick flag to show the green arrow.
                        if (HasAbnormalPhase(player))
                            RestorePlayerDefaultPhase(player);
                        hasQuestPlayer = true;
                        break;
                    }
                }

                // Do not force the click flag back on while someone is already
                // driving: Vehicle::AddPassenger clears it when the last usable
                // seat is taken, and re-adding it confuses the client cursor.
                if (hasQuestPlayer && !GetPassenger())
                {
                    if (!me->HasFlag(UNIT_FIELD_NPC_FLAGS, UNIT_NPC_FLAG_SPELLCLICK))
                        me->SetFlag(UNIT_FIELD_NPC_FLAGS, UNIT_NPC_FLAG_SPELLCLICK);
                }
                else if (me->HasFlag(UNIT_FIELD_NPC_FLAGS, UNIT_NPC_FLAG_SPELLCLICK))
                    me->RemoveFlag(UNIT_FIELD_NPC_FLAGS, UNIT_NPC_FLAG_SPELLCLICK);
            }

            Player* GetPassenger() const
            {
                if (me->GetVehicleKit())
                    if (Unit* passenger = me->GetVehicleKit()->GetPassenger(0))
                        return passenger->ToPlayer();

                // 座位索引不一定总是 0（换座位或重登后可能变了），用载具
                // 控制者兜底，避免轮询看不到驾驶员而一直刷怪、无法强制下车。
                if (Unit* charmer = me->GetCharmer())
                    return charmer->ToPlayer();

                return nullptr;
            }

            void JustSummoned(Creature* summon) override
            {
                _summons.Summon(summon);
                if (summon->GetEntry() == NPC_STEAMWHEEDLE_SHARK)
                {
                    ++_waveAlive;
                    _events.CancelEvent(EVENT_NEXT_WAVE);
                }
            }

            void SummonedCreatureDespawn(Creature* summon) override
            {
                _summons.Despawn(summon);
                if (summon->GetEntry() == NPC_STEAMWHEEDLE_SHARK && _waveAlive)
                {
                    --_waveAlive;
                    // Only respawn once every shark of the wave has truly despawned.
                    if (_boarding && !_waveAlive)
                        _events.ScheduleEvent(EVENT_NEXT_WAVE, WAVE_REST_TIME);
                    else if (_boarding && !_waveRetiring && _arrivedSharks >= _waveAlive)
                    {
                        _waveRetiring = true;
                        _events.ScheduleEvent(EVENT_RETIRE_WAVE, SHARK_RETIRE_DELAY);
                    }
                }

                // A shark death can be the objective that finishes the quest.
                // Dismiss immediately instead of waiting for the next UpdateAI
                // tick, so no further wave can be spawned after the 8th kill.
                if (!_dismissing)
                {
                    if (Player* passenger = GetPassenger())
                    {
                        if (!IsVehicleQuestActive(passenger, QUEST_NECESSARY_ROUGHNESS) &&
                            !IsVehicleQuestActive(passenger, QUEST_GOAL) &&
                            !IsVehicleQuestActive(passenger, QUEST_GOAL_2))
                            DismissCompletedQuestVehicle(passenger);
                    }
                }
            }

            // 37114 reports once when it reaches the horizontal stop line;
            // bombed sharks despawn on their own and reduce _waveAlive instead.
            // Retire the wave only when every surviving shark has arrived.
            void DoAction(int32 const action) override
            {
                if (action != ACTION_SHARK_GONE || !_boarding || !_waveAlive || _waveRetiring)
                    return;

                if (++_arrivedSharks >= _waveAlive)
                {
                    _waveRetiring = true;
                    _events.ScheduleEvent(EVENT_RETIRE_WAVE, SHARK_RETIRE_DELAY);
                }
            }

            void SpawnWave()
            {
                // Never allow overlapping waves: despawn any lingering summon
                // before creating exactly SHARKS_TO_SUMMON sharks.
                _events.CancelEvent(EVENT_NEXT_WAVE);
                _events.CancelEvent(EVENT_RETIRE_WAVE);
                _summons.DespawnAll();
                _waveAlive = 0;
                _arrivedSharks = 0;
                _waveRetiring = false;

                Position wavePos[SHARKS_TO_SUMMON];
                BuildSharkWavePositions(me, wavePos);

                for (uint8 count = 0; count < SHARKS_TO_SUMMON; ++count)
                {
                    if (Creature* shark = me->SummonCreature(NPC_STEAMWHEEDLE_SHARK, wavePos[count], TEMPSUMMON_MANUAL_DESPAWN))
                    {
                        // Keep the scripted wave in the player's normal phase,
                        // visible, selectable and with normal health bars / mouseover
                        // state; the static DB spawns are isolated in phase 2.
                        shark->SetPhaseMask(PHASEMASK_NORMAL, true);
                        shark->SetVisible(true);
                        shark->RemoveAurasDueToSpell(SPELL_INVIS_DETECT_4);
                        shark->RemoveFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_SELECTABLE);
                    }
                }

            }

            // 48526 is the single static launcher for both quest 24502 and
            // 24503/28414, but VehicleId 582 builds the action bar from this
            // creature's m_templateSpells. Give each boarding player the bar for
            // their own quest: 69992 (RangeIndex 6, mouse-aimable ground reticle)
            // + 83721 (4s cooldown timer) for 24502, and 70051 (RangeIndex 13,
            // long-range Kick Footbomb) for 24503/28414.
            void UpdateVehicleActionBar(Player* player)
            {
                if (!player)
                    return;

                for (uint8 i = 0; i < CREATURE_MAX_SPELLS; ++i)
                    me->m_templateSpells[i] = 0;

                if (IsVehicleQuestActive(player, QUEST_NECESSARY_ROUGHNESS))
                {
                    me->m_templateSpells[0] = 69992;
                    me->m_templateSpells[1] = 83721;
                }
                else if (IsVehicleQuestActive(player, QUEST_GOAL) ||
                         IsVehicleQuestActive(player, QUEST_GOAL_2))
                {
                    me->m_templateSpells[0] = 70051;
                }
            }

            // Idempotent start of the wave loop. PassengerBoarded normally calls
            // it, but if the seat hook was skipped (e.g. control aura race) the
            // passenger check in UpdateAI will still start the wave.
            void StartWave()
            {
                if (_boarding)
                    return;

                Player* player = GetPassenger();
                if (!IsVehicleQuestActive(player, QUEST_NECESSARY_ROUGHNESS))
                    return;

                if (HasAbnormalPhase(player))
                    RestorePlayerDefaultPhase(player);

                _boarding = true;
                // Match the proven 37179 (npc_bilgewater_buccaneer) pin: keep
                // the client in vehicle control mode (SetClientControl(false)
                // locked 70051's reticle and left the vehicle draggable) and
                // instead clamp the movement speed to near zero. 48526 has
                // UNIT_FLAG2_DISABLE_TURN in its template, so drop it while
                // the player is aboard; otherwise the mouse cannot swing the
                // aiming reticle either.
                me->SetSpeed(MOVE_RUN, 0.001f);
                me->SetSpeed(MOVE_WALK, 0.001f);
                me->RemoveFlag(UNIT_FIELD_FLAGS_2, UNIT_FLAG2_DISABLE_TURN);
                // Quest 24502 objective 48271 ("Bilgewater Buccaneer"). Pass no
                // GUID: KilledMonsterCredit would otherwise replace 48271 with
                // the vehicle's own entry (48526) and never count the objective.
                player->KilledMonsterCredit(BOARDING_KILL_CREDIT);
                me->AddAura(SPELL_BOARD_BUCCANEER, me);
                // Boarding credit itself can complete the quest when the shark
                // objective is already satisfied; never spawn a wave in that case.
                if (!IsVehicleQuestActive(player, QUEST_NECESSARY_ROUGHNESS))
                    return;
                SpawnWave();
            }

            void StopRun()
            {
                _boarding = false;
                _waveRetiring = false;
                _waveAlive = 0;
                _arrivedSharks = 0;
                _events.Reset();
                _summons.DespawnAll();
                ReleaseLauncher();
            }

            void ReleaseLauncher()
            {
                me->SetSpeed(MOVE_RUN, 1.0f);
                me->SetSpeed(MOVE_WALK, 1.0f);
                me->SetFlag(UNIT_FIELD_FLAGS_2, UNIT_FLAG2_DISABLE_TURN);
            }

            // Quest 24503 / 28414 (Fourth and Goal) on the same 48526 vehicle.
            // The aiming reticle for 70051 (Kick Footbomb) is mouse-controlled
            // only when the client is out of vehicle driving mode; turning off
            // client control keeps the CHARM_TYPE_VEHICLE action bar while the
            // mouse freely aims the footbomb, exactly like quest 24502.
            void StartGoal(Player* player)
            {
                if (_goalActive || !player)
                    return;

                _goalActive = true;
                me->SetSpeed(MOVE_RUN, 0.001f);
                me->SetSpeed(MOVE_WALK, 0.001f);
                me->RemoveFlag(UNIT_FIELD_FLAGS_2, UNIT_FLAG2_DISABLE_TURN);
                me->AddAura(SPELL_REVEHICLE, me);
                sCreatureTextMgr->SendChat(me, TEXT_VEH_ANNOUNCE, player->GetGUID());
                player->CastSpell(player, 76651, true);
                if (Creature* target = me->FindNearestCreature(NPC_PHASE_2_TARGET, 500.0f, true))
                    me->SetFacingToObject(target);
            }

            void StopGoal(Player* departing = nullptr)
            {
                if (!_goalActive)
                    return;

                _goalActive = false;
                me->RemoveAurasDueToSpell(SPELL_REVEHICLE);
                ReleaseLauncher();
                Player* player = departing ? departing : GetPassenger();
                if (player)
                    player->RemoveAurasDueToSpell(76651);
            }

            // Once the passenger's 24502 / 24503 / 28414 quest is completed (or
            // abandoned), force them off the shredder and despawn this launcher.
            // 48526 has a ScriptName, so its SAI PASSENGER_REMOVED -> FORCE_DESPAWN
            // never runs; do it here instead. Delay the despawn slightly so the
            // seat-exit event finishes first. As a static creature it respawns
            // after spawntimesecs, so the remaining quest chain still works.
            void DismissCompletedQuestVehicle(Player* player)
            {
                // 每次都先把状态收干净再退：以前一旦 _dismissing 置位就永久
                // 返回，任何一次下车/停刷失败都会导致之后继续刷怪。
                StopRun();
                StopGoal(player);

                if (player && player->GetVehicle() && player->GetVehicle()->GetBase() == me)
                    player->ExitVehicle();

                if (!_dismissing)
                {
                    _dismissing = true;
                    me->DespawnOrUnsummon(500);
                }
            }

            void UpdateAI(uint32 diff) override
            {
                _spellClickTimer += diff;
                if (_spellClickTimer >= 500)
                {
                    _spellClickTimer = 0;
                    UpdateSpellClickFlag();

                    // PassengerBoarded can be skipped if the seat control hook
                    // aborts early; falling back to the actual seat occupant
                    // guarantees the quest run starts once boarded.
                    Player* passenger = GetPassenger();
                    if (passenger)
                    {
                        if (IsVehicleQuestActive(passenger, QUEST_NECESSARY_ROUGHNESS))
                            StartWave();
                        else if (IsVehicleQuestActive(passenger, QUEST_GOAL) ||
                                 IsVehicleQuestActive(passenger, QUEST_GOAL_2))
                            StartGoal(passenger);
                        else
                        {
                            // Quest rewarded (or abandoned) while riding:
                            // force the passenger off and dismiss the shredder.
                            DismissCompletedQuestVehicle(passenger);
                        }
                    }
                    else
                    {
                        if (_boarding)
                            StopRun();
                        if (_goalActive)
                            StopGoal();
                    }
                }

                _events.Update(diff);
                while (uint32 eventId = _events.ExecuteEvent())
                {
                    if (eventId == EVENT_RETIRE_WAVE)
                    {
                        // All sharks reached the horizontal line: retire them
                        // together, then wait for the despawn callback to
                        // schedule the next wave after WAVE_REST_TIME.
                        _summons.DespawnAll();
                        continue;
                    }

                    if (eventId != EVENT_NEXT_WAVE)
                        continue;

                    Player* player = GetPassenger();
                    if (!_boarding || !IsVehicleQuestActive(player, QUEST_NECESSARY_ROUGHNESS))
                    {
                        StopRun();
                        continue;
                    }

                    SpawnWave();
                }
            }

            void OnSpellClick(Unit* clicker) override
            {
                Player* player = clicker->ToPlayer();
                if (!player)
                    return;

                // 重登/掉线可能残留上一次的载具关系，此时点击会被直接忽略，
                // 表现为"任务没完成却上不了载具"。先把残留的同类载具解除。
                if (Vehicle* veh = player->GetVehicle())
                {
                    Creature* base = veh->GetBase() ? veh->GetBase()->ToCreature() : nullptr;
                    if (base && (base->GetEntry() == me->GetEntry() || base->GetEntry() == 37179))
                        player->ExitVehicle();
                    else
                        return;
                }

                // Official 7.3.5: 48526 itself is the Bilgewater Buccaneer
                // vehicle (VehicleId 582) and npc_spellclick_spells 63151 carries
                // SPELL_AURA_CONTROL_VEHICLE, so clicking it boards this exact
                // NPC directly. Never summon a separate 37179/37213 copy.
                bool const roughness = IsVehicleQuestActive(player, QUEST_NECESSARY_ROUGHNESS);
                bool const goal = IsVehicleQuestActive(player, QUEST_GOAL) ||
                                  IsVehicleQuestActive(player, QUEST_GOAL_2);
                if (!roughness && !goal)
                {
                    // HandleSpellClick casts 63151 before calling OnSpellClick,
                    // which queues a VehicleJoinEvent. Removing the control aura
                    // from the launcher aborts that pending join so a player who
                    // already finished both quests can never board 48526.
                    me->RemoveAurasDueToSpell(SPELL_CONTROL_VEHICLE);
                    if (player->GetVehicle() && player->GetVehicle()->GetBase() == me)
                        player->ExitVehicle();
                    return;
                }

                UpdateVehicleActionBar(player);

                // Safety net if the click aura was consumed before the seat join
                // was scheduled (e.g. a delegated spell click).
                ObjectGuid playerGuid = player->GetGUID();
                me->AddDelayedEvent(150, [this, playerGuid]() -> void
                {
                    if (!me->IsInWorld())
                        return;
                    Player* p = ObjectAccessor::GetPlayer(*me, playerGuid);
                    if (!p || p->GetVehicle())
                        return;
                    if (!IsVehicleQuestActive(p, QUEST_NECESSARY_ROUGHNESS) &&
                        !IsVehicleQuestActive(p, QUEST_GOAL) &&
                        !IsVehicleQuestActive(p, QUEST_GOAL_2))
                        return;
                    p->EnterVehicle(me, 0);
                });
            }

            // VehicleJoinEvent::Execute calls SetCharmedBy() before it calls
            // PassengerBoarded(). SetCharmedBy() invokes CreatureAI::OnCharmed(),
            // whose default implementation sets IsAIEnabled=false, so the
            // PassengerBoarded hook and every subsequent UpdateAI tick are
            // skipped and the 8-shark wave never spawns. Keep this AI enabled.
            void OnCharmed(bool /*apply*/) override { }

            void PassengerBoarded(Unit* who, int8 /*seatId*/, bool apply) override
            {
                Player* player = who->ToPlayer();
                if (!player)
                    return;

                if (!apply)
                {
                    StopRun();
                    StopGoal(player);
                    return;
                }

                if (!IsVehicleQuestActive(player, QUEST_NECESSARY_ROUGHNESS) &&
                    !IsVehicleQuestActive(player, QUEST_GOAL) &&
                    !IsVehicleQuestActive(player, QUEST_GOAL_2))
                {
                    DismissCompletedQuestVehicle(player);
                    return;
                }

                // Keep the CHARM_TYPE_VEHICLE relation so the client shows the
                // vehicle action bar. Re-apply the per-quest spells for this
                // passenger and refresh the bar in case another player clicked
                // 48526 with a different quest in the meantime.
                UpdateVehicleActionBar(player);
                player->VehicleSpellInitialize();

                if (IsVehicleQuestActive(player, QUEST_NECESSARY_ROUGHNESS))
                    StartWave();
                else if (IsVehicleQuestActive(player, QUEST_GOAL) ||
                         IsVehicleQuestActive(player, QUEST_GOAL_2))
                    StartGoal(player);
            }

            void EnterCombat(Unit* /*who*/) override { }
            void AttackStart(Unit* /*who*/) override { }
        };

        CreatureAI* GetAI(Creature* creature) const override
        {
            return new npc_bilgewater_buccaneer_clickAI(creature);
        }
};

// HavenCore 8.3.7 npc_shark_gob port for 37114 (keeps the 7.3.5 ScriptName).
class npc_steamwheedle_shark : public CreatureScript
{
    public:
        npc_steamwheedle_shark() : CreatureScript("npc_steamwheedle_shark") { }

        struct npc_steamwheedle_sharkAI : public ScriptedAI
        {
            npc_steamwheedle_sharkAI(Creature* creature) : ScriptedAI(creature) { }

            bool _reported = false;
            EventMap events;

            void Reset() override
            {
                _reported = false;
                events.Reset();
                me->SetReactState(REACT_PASSIVE);
                me->SetWalk(true);

                // Static DB spawns of 37114 stay hidden in their own phase with
                // aura 65050 and NOT_SELECTABLE; 37106's SAI removes 65050 on
                // quest accept, so phase isolation prevents any flash-visible.
                if (!me->ToTempSummon())
                {
                    if (!me->HasAura(SPELL_INVIS_DETECT_4))
                        me->AddAura(SPELL_INVIS_DETECT_4, me);
                    me->SetFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_SELECTABLE);
                    me->SetPhaseMask(STATIC_SHARK_HIDDEN_PHASE, true);
                    me->SetVisible(false);
                    return;
                }

                // creature_template_addon applies 65050 (MOD_INVISIBILITY) to
                // 37114 and 37106 SAI can re-apply it; strip both that and the
                // NOT_SELECTABLE flag so the wave is always visible, targetable
                // and shows normal health bars / mouseover state like retail.
                me->RemoveAurasDueToSpell(SPELL_INVIS_DETECT_4);
                me->RemoveFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_SELECTABLE);
                me->SetPhaseMask(PHASEMASK_NORMAL, true);
                me->SetVisible(true);
                // When the vehicle's bomb kills a shark, drop its corpse after
                // 1 second instead of the default 60s Corpse.Decay.NORMAL so
                // TempSummon::UnSummon / SummonedCreatureDespawn fires quickly
                // and the next wave can respawn on schedule. Sharks that reach
                // the stop line still disappear normally via DespawnAll().
                me->SetCorpseDelay(1);
                events.ScheduleEvent(EVENT_START_SHARK, 3000);
            }

            void ReportSharkGone()
            {
                if (_reported)
                    return;

                _reported = true;
                if (TempSummon* summon = me->ToTempSummon())
                    if (Unit* summoner = summon->GetSummoner())
                        if (Creature* vehicle = summoner->ToCreature())
                            if (vehicle->IsAIEnabled)
                                vehicle->AI()->DoAction(ACTION_SHARK_GONE);
            }

            // Snap the shark exactly onto the horizontal stop line 8 yards in
            // front of the vehicle (X = -8258.910156), then report the arrival.
            void SnapToStopLine()
            {
                float dirX = QUEST_SHARK_STOP_ANCHOR.GetPositionX() - QUEST_SHARK_ANCHOR.GetPositionX();
                float dirY = QUEST_SHARK_STOP_ANCHOR.GetPositionY() - QUEST_SHARK_ANCHOR.GetPositionY();
                float len = std::sqrt(dirX * dirX + dirY * dirY);
                if (len < 0.001f)
                {
                    dirX = std::cos(QUEST_SHARK_ANCHOR.GetOrientation());
                    dirY = std::sin(QUEST_SHARK_ANCHOR.GetOrientation());
                    len = 1.0f;
                }
                dirX /= len;
                dirY /= len;
                float const sideX = -dirY;
                float const sideY = dirX;
                float const relX = me->GetPositionX() - QUEST_SHARK_ANCHOR.GetPositionX();
                float const relY = me->GetPositionY() - QUEST_SHARK_ANCHOR.GetPositionY();
                float const lateral = relX * sideX + relY * sideY;

                me->GetMotionMaster()->Clear();
                me->StopMoving();
                float stopX = QUEST_SHARK_STOP_ANCHOR.GetPositionX() + sideX * lateral;
                float stopY = QUEST_SHARK_STOP_ANCHOR.GetPositionY() + sideY * lateral;
                float stopZ = QUEST_SHARK_STOP_ANCHOR.GetPositionZ();
                me->UpdateAllowedPositionZ(stopX, stopY, stopZ);
                me->SetPosition(Position(stopX, stopY, stopZ, QUEST_SHARK_STOP_ANCHOR.GetOrientation()));
                ReportSharkGone();
            }

            void MovementInform(uint32 type, uint32 id) override
            {
                if (type != POINT_MOTION_TYPE || id != 1 || _reported)
                    return;

                SnapToStopLine();
            }

            void SpellHit(Unit* caster, SpellInfo const* spell) override
            {
                if (spell->Id != SPELL_THROW_FOOTBOMB || _reported)
                    return;

                if (caster->GetVehicleKit())
                    if (Unit* passenger = caster->GetVehicleKit()->GetPassenger(0))
                        if (Player* player = passenger->ToPlayer())
                        {
                            player->KilledMonsterCredit(me->GetEntry(), me->GetGUID());
                        }

                // Bombed sharks die on their own: mark reported without
                // counting as an arrival, so the wave retires only when all
                // surviving sharks have reached the horizontal stop line.
                _reported = true;
                caster->Kill(me);
                me->DespawnOrUnsummon(1000);
            }

            void UpdateAI(uint32 diff) override
            {
                if (!me->ToTempSummon())
                {
                    // Keep the 12 static DB spawns hidden in phase 2 even after
                    // 37106 SAI removes 65050 on quest accept.
                    if (!me->HasAura(SPELL_INVIS_DETECT_4))
                        me->AddAura(SPELL_INVIS_DETECT_4, me);
                    if (!me->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_SELECTABLE))
                        me->SetFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_SELECTABLE);
                    if (me->GetPhaseMask() != STATIC_SHARK_HIDDEN_PHASE)
                        me->SetPhaseMask(STATIC_SHARK_HIDDEN_PHASE, true);
                    return;
                }

                // 37106 SAI may add 65050 on quest events; keep the wave visible.
                if (me->HasAura(SPELL_INVIS_DETECT_4))
                    me->RemoveAurasDueToSpell(SPELL_INVIS_DETECT_4);
                if (me->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_SELECTABLE))
                    me->RemoveFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_SELECTABLE);

                // Hard stop line 8 yards in front of the vehicle:
                // (-8258.910156, 1484.429688, 41.499901). Never allow a shark
                // to advance past it; stop and report as soon as it is reached.
                float dirX = QUEST_SHARK_STOP_ANCHOR.GetPositionX() - QUEST_SHARK_ANCHOR.GetPositionX();
                float dirY = QUEST_SHARK_STOP_ANCHOR.GetPositionY() - QUEST_SHARK_ANCHOR.GetPositionY();
                float len = std::sqrt(dirX * dirX + dirY * dirY);
                if (len < 0.001f)
                {
                    dirX = std::cos(QUEST_SHARK_ANCHOR.GetOrientation());
                    dirY = std::sin(QUEST_SHARK_ANCHOR.GetOrientation());
                    len = 1.0f;
                }
                dirX /= len;
                dirY /= len;
                float const sideX = -dirY;
                float const sideY = dirX;

                float const relX = me->GetPositionX() - QUEST_SHARK_ANCHOR.GetPositionX();
                float const relY = me->GetPositionY() - QUEST_SHARK_ANCHOR.GetPositionY();
                float const lateral = relX * sideX + relY * sideY;

                float const past = (me->GetPositionX() - QUEST_SHARK_STOP_ANCHOR.GetPositionX()) * dirX
                                 + (me->GetPositionY() - QUEST_SHARK_STOP_ANCHOR.GetPositionY()) * dirY;
                if (!_reported && past > -0.35f)
                    SnapToStopLine();

                events.Update(diff);
                while (uint32 eventId = events.ExecuteEvent())
                {
                    if (eventId != EVENT_START_SHARK)
                        continue;

                    // Advance the V formation into a horizontal line spread
                    // left/right across the user's stop coordinate. X is pinned
                    // to QUEST_SHARK_STOP_ANCHOR.X so no shark can ever walk
                    // past the given coordinate before disappearing.
                    float const relX = me->GetPositionX() - QUEST_SHARK_ANCHOR.GetPositionX();
                    float const relY = me->GetPositionY() - QUEST_SHARK_ANCHOR.GetPositionY();
                    float const lateral = relX * sideX + relY * sideY;

                    float x = QUEST_SHARK_STOP_ANCHOR.GetPositionX();
                    float y = QUEST_SHARK_STOP_ANCHOR.GetPositionY() + sideY * lateral;
                    float z = QUEST_SHARK_STOP_ANCHOR.GetPositionZ();
                    me->UpdateAllowedPositionZ(x, y, z);
                    if (!_reported && me->GetDistance(x, y, z) < 0.25f)
                        SnapToStopLine();
                    else if (!_reported)
                        me->GetMotionMaster()->MovePoint(1, x, y, z);
                }
            }
        };

        CreatureAI* GetAI(Creature* creature) const override
        {
            return new npc_steamwheedle_sharkAI(creature);
        }
};

class spell_gen_stop_playing_current_music : public SpellScriptLoader
{
public:
    spell_gen_stop_playing_current_music() : SpellScriptLoader("spell_gen_stop_playing_current_music") { }

    class spell_gen_stop_playing_current_music_SpellScript : public SpellScript
    {
        PrepareSpellScript(spell_gen_stop_playing_current_music_SpellScript);
              
        void HandleScript(SpellEffIndex /*effIndex*/)
        {
            if (Unit* owner =  GetCaster()->GetOwner())
            {
                if (Player* player = owner->ToPlayer())
                    player->PlayDistanceSound(GOBLIN_ZONE_MUSIC, player);
            }
        }

        void Register() override
        {
            OnEffectHitTarget += SpellEffectFn(spell_gen_stop_playing_current_music_SpellScript::HandleScript, EFFECT_0, SPELL_EFFECT_DUMMY);
        }
    };

    SpellScript* GetSpellScript() const override
    {
        return new spell_gen_stop_playing_current_music_SpellScript();
    }
};

class spell_gen_radio : public SpellScriptLoader
{
public:
    spell_gen_radio() : SpellScriptLoader("spell_gen_radio") { }

    class spell_gen_radio_SpellScript : public SpellScript
    {
        PrepareSpellScript(spell_gen_radio_SpellScript);

        void HandleScript(SpellEffIndex /*effIndex*/)
        {
            if (Unit* owner =  GetCaster()->GetOwner())
            {
                if (Player* player = owner->ToPlayer())
                    player->PlayDistanceSound(RADIO_MUSIC, player);
            }
        }

        void Register() override
        {
            OnEffectHitTarget += SpellEffectFn(spell_gen_radio_SpellScript::HandleScript, EFFECT_0, SPELL_EFFECT_DUMMY);
        }
    };

    SpellScript* GetSpellScript() const override
    {
        return new spell_gen_radio_SpellScript();
    }
};

enum event_hacking
{
    EVENT_BANK_INTRO    = 1,
    EVENT_BANK_INTRO_2  = 2,
    EVENT_BANK_INTRO_3  = 3,
    EVENT_BANK_GENERATE = 4,
    EVENT_TIMEOUT       = 5,

};

enum bank_text
{
    TEXT_INTRO_1        = 0,
    TEXT_INTRO_2        = 1,
    TEXT_INTRO_3        = 2,

    TEXT_TIMEOUT        = 4,
    TEXT_RIGHT          = 7,
    TEXT_WRONG          = 10,
    TEXT_WIN            = 11,

    TEXT_REQ_SPELL_1    = 3,
    TEXT_REQ_SPELL_2    = 5,
    TEXT_REQ_SPELL_3    = 6,
    TEXT_REQ_SPELL_4    = 9,
    TEXT_REQ_SPELL_5    = 8,

    TEXT_EMPTY_STRING   = 12,   //Yes it's off-like, for cleaning string.
};

enum bank_data
{
    SPELL_TIMER             = 67502,
    SPELL_POWER_CORRECT     = 67493, //The Great Bank Heist: Power Correct
    SPELL_POWER_INCORECT    = 67494,//The Great Bank Heist: Power Incorrect
};

// The Great Bank Heist: Vault Interact
class spell_great_bank_heist : public SpellScriptLoader
{
public:
    spell_great_bank_heist() : SpellScriptLoader("spell_great_bank_heist") { }

    class spell_great_bank_heist_SpellScript : public SpellScript
    {
        PrepareSpellScript(spell_great_bank_heist_SpellScript);

        void HandleScript(SpellEffIndex /*effIndex*/)
        {
            if (Unit* caster =  GetCaster())
            {
                if (caster->GetTypeId() == TYPEID_PLAYER &&
                    caster->ToPlayer()->GetQuestStatus(QUEST_GREAT_BANK_HEIST) != QUEST_STATUS_INCOMPLETE)
                    return;

                Position pos = caster->GetPosition();
                TempSummon* summon = caster->GetMap()->SummonCreature(35486, pos, NULL, 0, caster);

                //
                caster->CastSpell(summon, 67476, true);
            }
        }

        void Register() override
        {
            OnEffectHitTarget += SpellEffectFn(spell_great_bank_heist_SpellScript::HandleScript, EFFECT_0, SPELL_EFFECT_SCRIPT_EFFECT);
        }
    };

    SpellScript* GetSpellScript() const override
    {
        return new spell_great_bank_heist_SpellScript();
    }
};

//hacking bank spells
class spell_gen_bank_hacking_spell : public SpellScriptLoader
{
public:
    spell_gen_bank_hacking_spell() : SpellScriptLoader("spell_bank_hacking_spells") { }

    class spell_gen_bank_hacking_spell_SpellScript : public SpellScript
    {
        PrepareSpellScript(spell_gen_bank_hacking_spell_SpellScript);

        void HandleScript(SpellEffIndex /*effIndex*/)
        {
            Unit* caster = GetCaster();
            if (!caster)
                return;

            Creature *vehicle = caster->GetVehicleCreatureBase();
            if (!vehicle)
                return;

            if (!vehicle->IsAIEnabled || vehicle->GetTypeId() != TYPEID_UNIT)
                return;

            vehicle->AI()->SetData(m_scriptSpellId, 0);
        }

        void Register() override
        {
            OnEffectHitTarget += SpellEffectFn(spell_gen_bank_hacking_spell_SpellScript::HandleScript, EFFECT_0, SPELL_EFFECT_DUMMY);
        }
    };

    SpellScript* GetSpellScript() const override
    {
        return new spell_gen_bank_hacking_spell_SpellScript();
    }
};

uint32 const hacking_spell[5] = { 67526, 67508, 67524, 67525, 67522 };
uint32 const hacking_text[5] =  {TEXT_REQ_SPELL_1, TEXT_REQ_SPELL_2, TEXT_REQ_SPELL_3, TEXT_REQ_SPELL_4, TEXT_REQ_SPELL_5};

class npc_hack_bank_controller : public CreatureScript
{
    public:
        npc_hack_bank_controller() : CreatureScript("npc_hack_bank_controller") { }

    struct npc_hack_bank_controllerAI : public ScriptedAI
    {
        npc_hack_bank_controllerAI(Creature* creature) : ScriptedAI(creature)
        {
            me->SetPowerType(POWER_MANA);
            me->SetMaxPower(POWER_MANA, 100);
            me->SetPower(POWER_MANA, 0);
        }

        EventMap events;
        uint32 _select;
        ObjectGuid _playerGUID;

        void Reset() override
        { 
            events.Reset();
            _select = 0;
            _playerGUID.Clear();
        }

        void generate()
        {
            if (Player *pPlayer = Unit::GetPlayer(*me, _playerGUID))
            {
                _select = urand(0, 4);
                sCreatureTextMgr->SendChat(me, hacking_text[_select], _playerGUID); //
                sCreatureTextMgr->SendChat(me, TEXT_EMPTY_STRING, _playerGUID);
                events.ScheduleEvent(EVENT_TIMEOUT, 5000);
                pPlayer->CastSpell(pPlayer, SPELL_TIMER, true);
            }else
                me->DespawnOrUnsummon();            
        }

        void SetData(uint32 type, uint32 data) override
        {
            if (Player *pPlayer = Unit::GetPlayer(*me, _playerGUID))
                pPlayer->RemoveAura(SPELL_TIMER);

            events.CancelEvent(EVENT_TIMEOUT);
            
            if (hacking_spell[_select] == type)
            {
                // Right
                me->CastSpell(me, SPELL_POWER_CORRECT, true);
                if (me->GetPower(me->GetPowerType()) < 100)
                {
                    events.ScheduleEvent(EVENT_BANK_GENERATE, urand(1000, 5000));
                    sCreatureTextMgr->SendChat(me, TEXT_RIGHT, _playerGUID);
                    sCreatureTextMgr->SendChat(me, TEXT_EMPTY_STRING, _playerGUID);
                }
                else
                {
                    //Win
                    me->DespawnOrUnsummon();
                    sCreatureTextMgr->SendChat(me, TEXT_WIN, _playerGUID);
                    sCreatureTextMgr->SendChat(me, TEXT_EMPTY_STRING, _playerGUID);
                    if (Player *pPlayer = Unit::GetPlayer(*me, _playerGUID))
                        pPlayer->AddItem(46858, 1);
                }
            }else
            {
                // Wrong
                events.ScheduleEvent(EVENT_BANK_GENERATE, 5000);
                sCreatureTextMgr->SendChat(me, TEXT_WRONG, _playerGUID);
                sCreatureTextMgr->SendChat(me, TEXT_EMPTY_STRING, _playerGUID);
                me->CastSpell(me, SPELL_POWER_INCORECT, true);
            }

            // privent lagging casts.
            _select = 100;
        }

        void UpdateAI(uint32 diff) override
        {
            events.Update(diff);

            while (uint32 eventId = events.ExecuteEvent())
            {
                switch (eventId)
                {
                    // emotes only when in vehicle.
                    case EVENT_BANK_INTRO:
                        sCreatureTextMgr->SendChat(me, TEXT_INTRO_1, _playerGUID);
                        sCreatureTextMgr->SendChat(me, TEXT_EMPTY_STRING, _playerGUID);
                        events.ScheduleEvent(EVENT_BANK_INTRO_2, 10000);
                        break;
                    case EVENT_BANK_INTRO_2:
                        sCreatureTextMgr->SendChat(me, TEXT_INTRO_2, _playerGUID);
                        sCreatureTextMgr->SendChat(me, TEXT_EMPTY_STRING, _playerGUID);
                        events.ScheduleEvent(EVENT_BANK_INTRO_3, 10000);
                        break;
                    case EVENT_BANK_INTRO_3:
                        sCreatureTextMgr->SendChat(me, TEXT_INTRO_3, _playerGUID);
                        sCreatureTextMgr->SendChat(me, TEXT_EMPTY_STRING, _playerGUID);
                        events.ScheduleEvent(EVENT_BANK_GENERATE, 10000);
                        break;
                    case EVENT_BANK_GENERATE:
                        generate();
                        break;
                    case EVENT_TIMEOUT:
                        sCreatureTextMgr->SendChat(me, TEXT_TIMEOUT, _playerGUID);
                        sCreatureTextMgr->SendChat(me, TEXT_EMPTY_STRING, _playerGUID);
                        me->DespawnOrUnsummon();
                        break;
                    default:
                        break;
                }
            }
        }

        void OnCharmed(bool apply) override
        {
            //AI should work all time. in original mode id't disabled
        }

        void PassengerBoarded(Unit* who, int8 /*seatId*/, bool apply) override
        {
            if (!who->ToPlayer() || !apply)
            {
                me->DespawnOrUnsummon(1000);
                return;
            }

            _playerGUID = who->GetGUID();
            events.ScheduleEvent(EVENT_BANK_INTRO, 1000);
            who->ToPlayer()->KilledMonsterCredit(35486);
        }
    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_hack_bank_controllerAI(creature);
    }
};

//67502 - ����������� |cFFFF2222����������� �����-���������!|r$B|TInterface\Icons\INV_Misc_EngGizmos_20.blp:64|t
//67020 - sound - 847 - 16381 - spell 67494
//67502 -67496 ����������� |cFFFF2222�������������!|r$B|TInterface\Icons\INV_Misc_Bomb_07.blp:64|t

//Kaja'mite Deposit
enum misc_data
{
    GO_KAJAMITE_CHUNK       = 195492, //Kaja'mite Chunk
};

class go_kajamite_deposit : public GameObjectScript
{
public:
    go_kajamite_deposit() : GameObjectScript("go_kajamite_deposit") { }

    bool OnGossipHello(Player* player, GameObject* go) override
    {
        if (player->GetQuestStatus(QUEST_LIBERATE_KAJAMITE) == QUEST_STATUS_INCOMPLETE)
        {
            go->SendCustomAnim(0);
            go->SetLootState(GO_JUST_DEACTIVATED);

            uint8 count = urand(1, 4);
            Position pos;
            while(count > 0)
            {
                go->GetRandomPoint(*go, 5.0f, pos);
                go->SummonGameObject(GO_KAJAMITE_CHUNK, pos.m_positionX, pos.m_positionY, pos.m_positionZ, 0, 0, 0, 0, 0, 30000);
                --count;
            }
        }
        return true;
    }
};

// 14124 - Remove leftover Kaja'mite Chunk (195492) objects around the player when
// the objective is completed or the quest is turned in, so no pickup cursor remains.
class player_kezan_kajamite_cleanup : public PlayerScript
{
public:
    player_kezan_kajamite_cleanup() : PlayerScript("player_kezan_kajamite_cleanup") { }

    void OnQuestComplete(Player* player, Quest const* quest) override
    {
        if (quest && quest->GetQuestId() == QUEST_LIBERATE_KAJAMITE)
            RemoveChunksAroundPlayer(player);
    }

    void OnQuestReward(Player* player, Quest const* quest) override
    {
        if (quest && quest->GetQuestId() == QUEST_LIBERATE_KAJAMITE)
            RemoveChunksAroundPlayer(player);
    }

private:
    void RemoveChunksAroundPlayer(Player* player) const
    {
        if (!player)
            return;

        std::list<GameObject*> chunks;
        player->GetGameObjectListWithEntryInGrid(chunks, GO_KAJAMITE_CHUNK, 10.0f);
        for (GameObject* chunk : chunks)
            chunk->Delete();
    }
};

// 35239 - Troll Slave: waits beside a Kaja'mite Deposit doing mining emote 233.
// When the deposit is blown up with the 14124 kablooey bomb (item 48768), the slave
// stops mining within ~2 seconds and wanders in a small radius; once the deposit
// respawns, it stops wandering, faces the deposit and resumes mining emote 233.
enum KajamiteSlaveData
{
    GO_KAJAMITE_DEPOSIT_SLAVE   = 195488,
    GO_KAJAMITE_DEPOSIT_ALT     = 202593, // Kaja'mite Deposit (respawned variant)
    KAJAMITE_DEPOSIT_CHECK_MS   = 250,
};

float constexpr KAJAMITE_DEPOSIT_DIST     = 5.0f;
float constexpr KAJAMITE_SLAVE_WANDER_RAD = 3.0f;

class npc_kezan_kajamite_slave : public CreatureScript
{
public:
    npc_kezan_kajamite_slave() : CreatureScript("npc_kezan_kajamite_slave") { }

    struct npc_kezan_kajamite_slaveAI : public ScriptedAI
    {
        enum State
        {
            STATE_MINING = 0,
            STATE_REACTING,
            STATE_WANDERING
        };

        npc_kezan_kajamite_slaveAI(Creature* creature) : ScriptedAI(creature)
        {
            _enabled = sConfigMgr->GetBoolDefault("Kezan.KajamiteSlaveWander", true);
        }

        void Reset() override
        {
            _state = STATE_MINING;
            _checkTimer = KAJAMITE_DEPOSIT_CHECK_MS;
            _reactionTimer = 0;
            _moveTimer = 0;
            _depositGUID.Clear();
            if (GameObject* deposit = FindDepositInRange())
            {
                _depositGUID = deposit->GetGUID();
                me->SetFacingToObject(deposit);
                me->SetUInt32Value(UNIT_FIELD_EMOTE_STATE, EMOTE_STATE_WORK_MINING);
            }
        }

        void UpdateAI(uint32 diff) override
        {
            if (!_enabled)
                return;

            // Periodic check: is there a mineable Kaja'mite Deposit within 5 yards?
            if (_checkTimer <= diff)
            {
                _checkTimer = KAJAMITE_DEPOSIT_CHECK_MS;
                GameObject* deposit = FindDepositInRange();
                if (deposit)
                {
                    if (_state != STATE_MINING)
                    {
                        // Deposit is back: stop wandering, face it and resume mining.
                        TC_LOG_INFO("scripts.kezan", "Kajamite slave %u: deposit %u back (dist %.2f, lootState %u, respawn %lld) -> resume mining",
                            me->GetGUID().GetCounter(), deposit->GetEntry(), me->GetDistance2d(deposit),
                            deposit->getLootState(), static_cast<long long>(deposit->GetRespawnTime()));
                        me->GetMotionMaster()->Clear();
                        me->GetMotionMaster()->MoveIdle();
                        me->StopMoving();
                        _state = STATE_MINING;
                        _reactionTimer = 0;
                        _moveTimer = 0;
                        _depositGUID = deposit->GetGUID();
                        me->SetUInt32Value(UNIT_FIELD_EMOTE_STATE, EMOTE_STATE_WORK_MINING);
                        me->HandleEmoteCommand(EMOTE_STATE_WORK_MINING);
                        me->SetFacingToObject(deposit);
                    }
                    else
                    {
                        // Re-assert mining emote and facing on every check so a deposit
                        // that appeared after the slave spawned is always picked up.
                        if (_depositGUID != deposit->GetGUID())
                            _depositGUID = deposit->GetGUID();
                        if (me->GetUInt32Value(UNIT_FIELD_EMOTE_STATE) != EMOTE_STATE_WORK_MINING)
                        {
                            me->SetUInt32Value(UNIT_FIELD_EMOTE_STATE, EMOTE_STATE_WORK_MINING);
                            me->HandleEmoteCommand(EMOTE_STATE_WORK_MINING);
                        }
                        me->SetFacingToObject(deposit);
                    }
                }
                else if (_state == STATE_MINING)
                {
                    // No deposit within 5 yards: react within ~2s (0.25s poll + 1.0~1.5s delay).
                    TC_LOG_INFO("scripts.kezan", "Kajamite slave %u: no deposit within 5y -> stop mining", me->GetGUID().GetCounter());
                    _state = STATE_REACTING;
                    _reactionTimer = urand(1000, 1500);
                }
            }
            else
                _checkTimer -= diff;

            if (_state == STATE_REACTING)
            {
                if (_reactionTimer <= diff)
                {
                    StopMiningAndStartWander();
                    _reactionTimer = 0;
                }
                else
                    _reactionTimer -= diff;
            }
            else if (_state == STATE_WANDERING)
            {
                // Keep the mining emote cleared while wandering.
                if (me->GetUInt32Value(UNIT_FIELD_EMOTE_STATE) != EMOTE_STATE_NONE)
                    me->SetUInt32Value(UNIT_FIELD_EMOTE_STATE, EMOTE_STATE_NONE);
                if (_moveTimer <= diff)
                    WanderStep();
                else
                    _moveTimer -= diff;
            }
        }

    private:
        // Detect a mineable Kaja'mite Deposit within 5 yards.
        // Avoid isSpawned()/GO_READY alone: a respawned deposit can temporarily
        // carry a non-zero respawn timestamp or leftover loot state, and would be
        // skipped so the slave would neither mine nor start wandering.
        GameObject* FindDepositInRange() const
        {
            uint32 const depositEntries[] = { GO_KAJAMITE_DEPOSIT_SLAVE, GO_KAJAMITE_DEPOSIT_ALT };
            GameObject* best = nullptr;
            float bestDist = KAJAMITE_DEPOSIT_DIST;
            uint32 now = GameTime::GetGameTime();
            for (uint32 entry : depositEntries)
            {
                std::list<GameObject*> deposits;
                me->GetGameObjectListWithEntryInGrid(deposits, entry, KAJAMITE_DEPOSIT_DIST);
                for (GameObject* go : deposits)
                {
                    if (go->getLootState() == GO_JUST_DEACTIVATED ||
                        go->GetRespawnTime() > now)
                        continue;
                    float dist = me->GetDistance2d(go);
                    if (dist < bestDist)
                    {
                        bestDist = dist;
                        best = go;
                    }
                }
            }
            return best;
        }

        void StopMiningAndStartWander()
        {
            TC_LOG_INFO("scripts.kezan", "Kajamite slave %u: start wandering (3y)", me->GetGUID().GetCounter());
            // EMOTE_STATE_NONE (30) explicitly ends the looping mining emote 233 on the client.
            me->SetUInt32Value(UNIT_FIELD_EMOTE_STATE, EMOTE_STATE_NONE);
            me->HandleEmoteCommand(EMOTE_STATE_NONE);
            _depositGUID.Clear();
            _state = STATE_WANDERING;
            _moveTimer = 0;
            WanderStep();
        }

        void WanderStep()
        {
            Position const& home = me->GetHomePosition();
            float angle = frand(0.0f, 2.0f * static_cast<float>(M_PI));
            float dist = frand(0.5f, KAJAMITE_SLAVE_WANDER_RAD);
            float x = home.m_positionX + std::cos(angle) * dist;
            float y = home.m_positionY + std::sin(angle) * dist;
            // Walk, never run: PointMovementGenerator does not set MOVEMENTFLAG_WALKING,
            // and MoveSplineInit takes it from the unit, so without SetWalk(true) the
            // client plays the run animation even when speed_walk == speed_run.
            me->SetWalk(true);
            // Keep the terrace height: no vmtile under Kezan's mine (map 648, grid 47/28-29),
            // GetHeight would drop the slave through the floor. Disable path generation
            // (no navmesh there) so the point move is not rejected or recalculated.
            me->GetMotionMaster()->MovePoint(1, x, y, me->GetPositionZ(), false);
            _moveTimer = urand(2000, 4000);
        }

        bool _enabled;
        State _state;
        uint32 _checkTimer;
        uint32 _reactionTimer;
        uint32 _moveTimer;
        ObjectGuid _depositGUID;
    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_kezan_kajamite_slaveAI(creature);
    }
};

// 447: Gasbot (37598) - official C++ script ported from AshamaneCore/HavenCore kezan.cpp
// 70253 (Gasbot Control Panel) casts 70252 (Summon Gasbot) + 70254 (summon visual);
// Gasbot casts 70256 (gas stream), walks into KTC HQ, then casts 70259 (big fire) + 70262 (explosion).
enum Gasbot447
{
    QUEST_447                   = 14125,
    NPC_GASBOT                  = 37598,
    SPELL_GASBOT_SUMMON         = 70252,
    SPELL_GASBOT_MASTER         = 70253,
    SPELL_GASBOT_SUMMON_VISUAL  = 70254,
    SPELL_GASBOT_GAS_STREAM     = 70256,
    SPELL_GASBOT_BIG_FIRE       = 70259,
    SPELL_GASBOT_EXPLOSION      = 70262,
    POINT_GASBOT_ENTRANCE       = 1,
    POINT_GASBOT_HEADQUARTERS   = 2,
    EVENT_GASBOT_MOVE           = 1,
    EVENT_GASBOT_RECHECK        = 2,
};

// Front doorway of KTC Headquarters (between the control panel and the interior floor).
// Straight-line legs through the front door avoid both mmap pathfinding failures and wall clipping.
Position const GasbotEntrancePos = { -8424.0f, 1347.0f, 104.66f, 0.0f };
Position const GasbotHeadquartersPos = { -8423.85f, 1365.88f, 104.7f, 0.0f };

// 70253 - 447: AICast Gasbot Master
class spell_kezan_gasbot_master : public SpellScriptLoader
{
public:
    spell_kezan_gasbot_master() : SpellScriptLoader("spell_kezan_gasbot_master") { }

    class spell_kezan_gasbot_master_SpellScript : public SpellScript
    {
        PrepareSpellScript(spell_kezan_gasbot_master_SpellScript);

        void HandleAfterCast()
        {
            Player* player = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!player)
                return;

            // Keep the control panel usable after 447 (14125) is turned in.
            uint32 questStatus = player->GetQuestStatus(QUEST_447);
            if (questStatus != QUEST_STATUS_INCOMPLETE && questStatus != QUEST_STATUS_COMPLETE && questStatus != QUEST_STATUS_REWARDED)
                return;

            // 7.3.5 Unit::CastSpell rejects a nullptr victim, so target the player explicitly.
            player->CastSpell(player, SPELL_GASBOT_SUMMON, true);
            player->CastSpell(player, SPELL_GASBOT_SUMMON_VISUAL, true);
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_kezan_gasbot_master_SpellScript::HandleAfterCast);
        }
    };

    SpellScript* GetSpellScript() const override
    {
        return new spell_kezan_gasbot_master_SpellScript();
    }
};

class npc_kezan_gasbot : public CreatureScript
{
public:
    npc_kezan_gasbot() : CreatureScript("npc_kezan_gasbot") { }

    struct npc_kezan_gasbotAI : public ScriptedAI
    {
        npc_kezan_gasbotAI(Creature* creature) : ScriptedAI(creature), _retryCount(0), _arrived(false) { }

        EventMap events;
        uint8 _retryCount;
        bool _arrived;

        void Reset() override
        {
            events.Reset();
            _retryCount = 0;
            _arrived = false;
            me->SetReactState(REACT_PASSIVE);
            me->SetWalk(true);
            DoCast(me, SPELL_GASBOT_GAS_STREAM, true);
            events.ScheduleEvent(EVENT_GASBOT_MOVE, 500);
        }

        void HandleArrival()
        {
            if (_arrived)
                return;
            _arrived = true;

            DoCast(me, SPELL_GASBOT_BIG_FIRE, true);
            DoCast(me, SPELL_GASBOT_EXPLOSION, true);

            if (TempSummon* summon = me->ToTempSummon())
                if (Unit* summoner = summon->GetSummoner())
                    if (Player* player = summoner->ToPlayer())
                        player->KilledMonsterCredit(me->GetEntry());
        }

        void StartStraightMove(uint32 pointId, Position const& dest)
        {
            // 70256 leaves UNIT_STATE_CASTING set, which makes PointMovementGenerator stop the spline.
            if (me->HasUnitState(UNIT_STATE_CASTING))
                me->InterruptNonMeleeSpells(false);
            me->ClearUnitState(UNIT_STATE_CASTING);
            me->SetWalk(true);
            me->GetMotionMaster()->MovePoint(pointId, dest, false);
        }

        void MovementInform(uint32 type, uint32 id) override
        {
            if (type != POINT_MOTION_TYPE)
                return;

            if (id == POINT_GASBOT_ENTRANCE)
            {
                StartStraightMove(POINT_GASBOT_HEADQUARTERS, GasbotHeadquartersPos);
                events.ScheduleEvent(EVENT_GASBOT_RECHECK, 1000);
            }
            else if (id == POINT_GASBOT_HEADQUARTERS)
            {
                if (me->GetDistance2d(GasbotHeadquartersPos.GetPositionX(), GasbotHeadquartersPos.GetPositionY()) <= 5.0f)
                    HandleArrival();
            }
        }

        void UpdateAI(uint32 diff) override
        {
            events.Update(diff);

            while (uint32 eventId = events.ExecuteEvent())
            {
                if (eventId == EVENT_GASBOT_MOVE)
                {
                    // Walk straight through the front door, then straight on to the HQ detonation point.
                    StartStraightMove(POINT_GASBOT_ENTRANCE, GasbotEntrancePos);
                    events.ScheduleEvent(EVENT_GASBOT_RECHECK, 1000);
                }
                else if (eventId == EVENT_GASBOT_RECHECK)
                {
                    if (_arrived)
                        return;

                    // Let an active straight-line spline finish.
                    if (!me->movespline->Finalized())
                    {
                        events.ScheduleEvent(EVENT_GASBOT_RECHECK, 1000);
                        return;
                    }

                    bool atDoor = me->GetDistance2d(GasbotEntrancePos.GetPositionX(), GasbotEntrancePos.GetPositionY()) <= 3.0f;
                    uint32 pointId = atDoor ? POINT_GASBOT_HEADQUARTERS : POINT_GASBOT_ENTRANCE;
                    Position const& dest = atDoor ? GasbotHeadquartersPos : GasbotEntrancePos;

                    if (me->GetDistance2d(dest.GetPositionX(), dest.GetPositionY()) <= 3.0f)
                    {
                        if (atDoor)
                        {
                            StartStraightMove(POINT_GASBOT_HEADQUARTERS, GasbotHeadquartersPos);
                            events.ScheduleEvent(EVENT_GASBOT_RECHECK, 1000);
                        }
                        else
                            HandleArrival();
                        return;
                    }

                    // Reissue the straight leg if the spline ended early (max 3 retries).
                    if (_retryCount < 3)
                    {
                        ++_retryCount;
                        StartStraightMove(pointId, dest);
                    }
                    events.ScheduleEvent(EVENT_GASBOT_RECHECK, 1000);
                }
            }
        }
    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_kezan_gasbotAI(creature);
    }
};

// 14071 - ported from HavenCore 8.3.7 QuestScript::OnQuestStatusChange.
// 7.3.5 has no QuestScript, so use PlayerScript::OnQuestAccept/OnQuestComplete.
class player_rolling_with_my_homies : public PlayerScript
{
    public:
        player_rolling_with_my_homies() : PlayerScript("player_rolling_with_my_homies") { }

        void OnQuestAccept(Player* player, Quest const* quest) override
        {
            if (!quest || quest->GetQuestId() != QUEST_ROLLING_WITH_MY_HOMIES)
                return;

            // Make the three friends detectable while the quest is active, and
            // restore the white invisibility aura on friends not yet picked up.
            EnsureDetectAuras(player);
            RestoreFriendInvisibility(player);
        }

        // spell_area binds each detect aura to a different sub-area (49416->4767,
        // 49417->4737, 60922->4765). The core strips auras whose spell_area no
        // longer matches the current area in Player::UpdateAreaDependentAuras,
        // which runs before this hook. Re-cast all three on every area change so
        // the friends stay visible regardless of which sub-area the player enters.
        void OnUpdateArea(Player* player, uint32 /*newArea*/) override
        {
            EnsureDetectAuras(player);
        }

        // 7.3.5: PlayerScript::OnQuestComplete fires from CompleteQuest(), i.e. the
        // moment the LAST objective is met - which is exactly when the last homie
        // boards. Dismounting here kicks them straight off again. HavenCore uses
        // QUEST_STATUS_REWARDED (the actual turn-in); the 7.3.5 equivalent hook is
        // OnQuestReward (fired from RewardQuest).
        void OnQuestReward(Player* player, Quest const* quest) override
        {
            if (!quest || quest->GetQuestId() != QUEST_ROLLING_WITH_MY_HOMIES)
                return;

            DismountHomies(player, false);
            RemoveHotRodKeys(player);
            StopRadio(player);
        }

        void OnQuestAbandon(Player* player, Quest const* quest) override
        {
            if (!quest || quest->GetQuestId() != QUEST_ROLLING_WITH_MY_HOMIES)
                return;

            // Abandon: put the static friends straight back at their spawn points
            // instead of despawning them and waiting for the 120s respawn timer.
            DismountHomies(player, true);
            RemoveHotRodKeys(player);
            RestoreFriendInvisibility(player);
            StopRadio(player);
        }

    private:
        // Restore the Kezan zone music so the looping Hot Rod radio never lingers
        // after turn-in or abandon.
        void StopRadio(Player* player)
        {
            if (player)
                player->PlayDistanceSound(GOBLIN_ZONE_MUSIC, player);
        }

        // Restore the white invisibility aura on the three static friends when
        // the quest is abandoned / re-accepted, so it shows again until they board.
        void RestoreFriendInvisibility(Player* player)
        {
            if (!player)
                return;

            struct FriendInvis { uint32 entry; uint32 spell; } friends[] =
            {
                { NPC_IZZY,  SPELL_INVIS_IZZY  },
                { NPC_ACE,   SPELL_INVIS_ACE   },
                { NPC_GOBER, SPELL_INVIS_GOBER }
            };

            for (auto const& f : friends)
            {
                std::list<Creature*> creatures;
                Trinity::AllCreaturesOfEntryInRange check(player, f.entry, 500.0f);
                Trinity::CreatureListSearcher<Trinity::AllCreaturesOfEntryInRange> searcher(player, creatures, check);
                player->VisitNearbyObject(500.0f, searcher);
                for (Creature* homie : creatures)
                    if (!homie->HasAura(f.spell))
                        homie->AddAura(f.spell, homie);
            }
        }

        // 14071 StartItem (46856) is handed out on accept; make sure the Hot Rod
        // keys are gone on both turn-in and abandon even if the core's automatic
        // TakeQuestSourceItem path did not remove them.
        void RemoveHotRodKeys(Player* player)
        {
            if (!player)
                return;

            uint32 count = player->GetItemCount(ITEM_HOT_ROD_KEYS, false);
            if (count)
                player->DestroyItemCount(ITEM_HOT_ROD_KEYS, count, true, true);
        }

        // Re-apply the three invisibility-detect auras while the quest is active.
        // Guarded by HasAura so it is harmless to call from both OnQuestAccept and
        // OnUpdateArea. Keep them through COMPLETE (objectives done, reward pending)
        // so the friends stay visible until the actual turn-in; only stop once
        // REWARDED / not-started.
        void EnsureDetectAuras(Player* player)
        {
            if (!player)
                return;
            QuestStatus qStatus = player->GetQuestStatus(QUEST_ROLLING_WITH_MY_HOMIES);
            if (qStatus != QUEST_STATUS_INCOMPLETE && qStatus != QUEST_STATUS_COMPLETE)
                return;

            if (!player->HasAura(SPELL_INVIS_DETECT_1))
                player->CastSpell(player, SPELL_INVIS_DETECT_1, true);
            if (!player->HasAura(SPELL_INVIS_DETECT_2))
                player->CastSpell(player, SPELL_INVIS_DETECT_2, true);
            if (!player->HasAura(SPELL_INVIS_DETECT_3))
                player->CastSpell(player, SPELL_INVIS_DETECT_3, true);
        }

        void DismountHomies(Player* player, bool resetToSpawn)
        {
            // Static friends are DB-spawned creatures (not minions).
            // On turn-in: take them off the Hot Rod and despawn as before.
            // On abandon: return them immediately to their DB spawn point so the
            // player does not have to wait for the normal respawn timer.
            uint32 friendEntries[] = { NPC_IZZY, NPC_ACE, NPC_GOBER };
            for (uint32 entry : friendEntries)
            {
                std::list<Creature*> friends;
                Trinity::AllCreaturesOfEntryInRange check(player, entry, 100.0f);
                Trinity::CreatureListSearcher<Trinity::AllCreaturesOfEntryInRange> searcher(player, friends, check);
                player->VisitNearbyObject(100.0f, searcher);
                for (Creature* homie : friends)
                {
                    if (homie->IsOnVehicle())
                        homie->ExitVehicle();

                    if (resetToSpawn)
                    {
                        // ExitVehicle() schedules MoveFollow on the player; clear
                        // it and restore the creature to its original spawn state.
                        homie->GetMotionMaster()->Clear();
                        homie->GetMotionMaster()->MoveIdle();
                        homie->SetStandState(UNIT_STAND_STATE_STAND);
                        Position const& home = homie->GetHomePosition();
                        homie->NearTeleportTo(home.GetPositionX(), home.GetPositionY(), home.GetPositionZ(), home.GetOrientation());
                    }
                    else
                        homie->DespawnOrUnsummon(1000);
                }
            }
        }
};

// 14113 / 14153 - Life of the Party: the Awesome Party Ensemble.
// Blizzard implements 66908 (Awesome Party Ensemble) as the 3-piece bonus of
// ItemSet 842 (ItemSetSpell 2764, Threshold=3), applied natively by the core's
// AddItemsSetItem -> ApplyEquipSpell. 66927/66928 (Life of the Party: Outfit -
// Female/Male) holster the weapons; the dressed-up look comes from equipping the
// three set pieces: Cool Shades (60622, head), Dress / Jacket and Pants
// (60624/60625, chest) and Shiny Bling (47045, neck).
enum KezanPartyEnsemble
{
    QUEST_LIFE_OF_THE_PARTY_MALE      = 14113,
    QUEST_LIFE_OF_THE_PARTY_FEMALE    = 14153,

    SPELL_LOTP_OUTFIT_FEMALE          = 66927,
    SPELL_LOTP_OUTFIT_MALE            = 66928,
    SPELL_LOTP_DISARM                 = 66985, // Forced by 66927/66928 (MOD_DISARM / OFFHAND / RANGED)

    ITEM_LOTP_NECK                    = 47045, // Shiny Bling (hotfixed to neck, ItemSet 842)
    ITEM_LOTP_HEAD                    = 60622, // Cool Shades (hotfixed to ItemSet 842)
    ITEM_LOTP_DRESS_FEMALE            = 60624, // Dress (hotfixed to ItemSet 842)
    ITEM_LOTP_JACKET_MALE             = 60625, // Jacket and Pants (hotfixed to ItemSet 842)
};

// Optional party atmosphere for 14115 (Kezan.PartygoerPanic = 0 disables):
// nearby guests shout and scurry away when Southsea pirates crash the party,
// without affecting the 14113/14153 favor quest or need auras.
enum KezanPartyPanic
{
    QUEST_PIRATE_PARTY_CRASHERS       = 14115,
    NPC_PIRATE_PARTY_CRASHER          = 35200,
    TALK_PANIC                        = 10,
    PANIC_MOVE_POINT                  = 42,
    PANIC_COOLDOWN_MS                 = 30000,
};

class player_kezan_party_ensemble : public PlayerScript
{
    public:
        player_kezan_party_ensemble() : PlayerScript("player_kezan_party_ensemble") { }

        void OnQuestAccept(Player* player, Quest const* quest) override
        {
            if (!player || !quest)
                return;

            if (quest->GetQuestId() == QUEST_PIRATE_PARTY_CRASHERS)
            {
                TriggerPartygoerPanic(player, nullptr);
                return;
            }

            if (!IsPartyQuest(quest->GetQuestId()))
                return;

            // Keep the gear worn before the party so it can be restored on turn-in / abandon.
            _originalGear[player->GetGUID()] = {
                GetEquipmentEntry(player, EQUIPMENT_SLOT_HEAD),
                GetEquipmentEntry(player, EQUIPMENT_SLOT_NECK),
                GetEquipmentEntry(player, EQUIPMENT_SLOT_CHEST)
            };

            bool female = player->getGender() == GENDER_FEMALE;
            player->CastSpell(player, female ? SPELL_LOTP_OUTFIT_FEMALE : SPELL_LOTP_OUTFIT_MALE, true);
            EquipCostumeItem(player, ITEM_LOTP_HEAD);
            EquipCostumeItem(player, female ? ITEM_LOTP_DRESS_FEMALE : ITEM_LOTP_JACKET_MALE);
            EquipCostumeItem(player, ITEM_LOTP_NECK);
        }

        void OnQuestReward(Player* player, Quest const* quest) override
        {
            if (!player || !quest || !IsPartyQuest(quest->GetQuestId()))
                return;

            RestoreGear(player);
        }

        void OnQuestAbandon(Player* player, Quest const* quest) override
        {
            if (!player || !quest || !IsPartyQuest(quest->GetQuestId()))
                return;

            RestoreGear(player);
        }

        void OnEnterCombat(Player* player, Unit* target) override
        {
            if (!player || !target || target->GetEntry() != NPC_PIRATE_PARTY_CRASHER)
                return;

            if (player->GetQuestStatus(QUEST_PIRATE_PARTY_CRASHERS) != QUEST_STATUS_INCOMPLETE)
                return;

            TriggerPartygoerPanic(player, target);
        }

    private:
        void TriggerPartygoerPanic(Player* player, Unit* threat);
        static bool IsPartyQuest(uint32 questId)
        {
            return questId == QUEST_LIFE_OF_THE_PARTY_MALE || questId == QUEST_LIFE_OF_THE_PARTY_FEMALE;
        }

        static uint32 GetEquipmentEntry(Player* player, uint8 slot)
        {
            if (Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                return item->GetEntry();
            return 0;
        }

        static void EquipItem(Player* player, Item* item)
        {
            if (!item || item->IsEquipped())
                return;

            uint16 equipDest = NULL_SLOT;
            if (player->CanEquipItem(NULL_SLOT, equipDest, item, true) == EQUIP_ERR_OK)
            {
                player->SwapItem(item->GetPos(), equipDest);
                player->AutoUnequipOffhandIfNeed();
            }
        }

        static void EquipCostumeItem(Player* player, uint32 itemId)
        {
            // Shiny Bling is a quest item bought in 14109/14110; reuse it instead of creating a duplicate.
            if (Item* existing = player->GetItemByEntry(itemId))
            {
                EquipItem(player, existing);
                return;
            }

            ItemPosCountVec dest;
            if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, itemId, 1) != EQUIP_ERR_OK)
                return;

            Item* item = player->StoreNewItem(dest, itemId, true);
            if (!item)
                return;

            player->SendNewItem(item, 1, false, true);
            EquipItem(player, item);
        }

        void RestoreGear(Player* player)
        {
            // All three ensemble pieces (including Shiny Bling) are consumed on turn-in / abandon.
            uint32 const costumeItems[] = {
                ITEM_LOTP_HEAD, ITEM_LOTP_DRESS_FEMALE, ITEM_LOTP_JACKET_MALE, ITEM_LOTP_NECK
            };
            for (uint32 entry : costumeItems)
                player->DestroyItemCount(entry, 1, true, true);

            player->RemoveAurasDueToSpell(SPELL_LOTP_OUTFIT_FEMALE);
            player->RemoveAurasDueToSpell(SPELL_LOTP_OUTFIT_MALE);
            // 66927/66928 force-cast 66985, a permanent disarm (Aura 67/254/278)
            // that blocks both weapon attacks and unequipping the weapon.
            player->RemoveAurasDueToSpell(SPELL_LOTP_DISARM);

            auto it = _originalGear.find(player->GetGUID());
            if (it == _originalGear.end())
                return;

            for (uint32 entry : it->second)
            {
                if (!entry)
                    continue;

                if (Item* item = player->GetItemByEntry(entry))
                    EquipItem(player, item);
            }
            _originalGear.erase(it);
        }

        std::unordered_map<ObjectGuid, std::array<uint32, 3>> _originalGear;
        std::unordered_map<ObjectGuid, uint32> _lastPanic;
};

// 14113 / 14153 - Kezan Partygoer (35175 / 35186).
// Each partygoer randomly wants one of five party favors, shown as an aura above
// the NPC (75042 Bubbly, 75044 Bucket, 75046 Dance, 75048 Fireworks, 75050
// Hors D'oeuvres) plus the matching request yell. Only the matching favor spell
// (66909..66913) satisfies the guest: Happy Partygoer (66916) is applied and
// KilledMonsterCredit(35175) advances the "Partygoer entertained" objective (10).
enum KezanPartygoer
{
    NPC_PARTYGOER_KILLCREDIT        = 35175,

    SPELL_HAPPY_PARTYGOER           = 66916,
    SPELL_COSMETIC_STUN             = 46957,
    SPELL_COSMETIC_DRUNKEN          = 55664,
    SPELL_FIREWORKS_BLUE            = 66917,
    SPELL_FIREWORKS_GREEN           = 66918,
    SPELL_FIREWORKS_RED             = 66919,
    SPELL_SUMMON_DISCO_BALL         = 66930,
    SPELL_SUMMON_BUCKET             = 66931,

    SPELL_DRINK                     = 66909,
    SPELL_BUCKET                    = 66910,
    SPELL_DANCE                     = 66911,
    SPELL_FIREWORKS                 = 66912,
    SPELL_FOOD                      = 66913,

    SPELL_NEED_DRINK                = 75042,
    SPELL_NEED_BUCKET               = 75044,
    SPELL_NEED_DANCE                = 75046,
    SPELL_NEED_FIREWORKS            = 75048,
    SPELL_NEED_FOOD                 = 75050,

    TALK_NEED_DANCE                 = 0,
    TALK_NEED_BUCKET                = 1,
    TALK_NEED_DRINK                 = 2,
    TALK_NEED_FIREWORKS             = 3,
    TALK_NEED_FOOD                  = 4,

    TALK_DRINK                      = 5,
    TALK_BUCKET                     = 6,
    TALK_DANCE                      = 7,
    TALK_FIREWORKS                  = 8,
    TALK_FOOD                       = 9,
};

// 35175 / 35186
struct npc_kezan_partygoer : public ScriptedAI
{
    npc_kezan_partygoer(Creature* creature) : ScriptedAI(creature) { }

    struct NeedEntry
    {
        uint32 favorSpell;
        uint32 needAura;
        uint8 needTalk;
        uint8 thanksTalk;
    };

    struct PartyQuestPlayerCheck
    {
        PartyQuestPlayerCheck(WorldObject const* obj, float range) : _obj(obj), _range(range) { }

        bool operator()(Player* player) const
        {
            if (!player || !player->IsAlive())
                return false;
            if (!player->IsWithinDist(_obj, _range, false))
                return false;
            return player->GetQuestStatus(QUEST_LIFE_OF_THE_PARTY_MALE) == QUEST_STATUS_INCOMPLETE ||
                   player->GetQuestStatus(QUEST_LIFE_OF_THE_PARTY_FEMALE) == QUEST_STATUS_INCOMPLETE;
        }

        WorldObject const* _obj;
        float _range;
    };

    static NeedEntry const* GetNeed(uint8 index)
    {
        static NeedEntry const needs[5] =
        {
            { SPELL_DRINK,     SPELL_NEED_DRINK,     TALK_NEED_DRINK,     TALK_DRINK     },
            { SPELL_BUCKET,    SPELL_NEED_BUCKET,    TALK_NEED_BUCKET,    TALK_BUCKET    },
            { SPELL_DANCE,     SPELL_NEED_DANCE,     TALK_NEED_DANCE,     TALK_DANCE     },
            { SPELL_FIREWORKS, SPELL_NEED_FIREWORKS, TALK_NEED_FIREWORKS, TALK_FIREWORKS },
            { SPELL_FOOD,      SPELL_NEED_FOOD,      TALK_NEED_FOOD,      TALK_FOOD      }
        };
        return &needs[index];
    }

    void Reset() override
    {
        ApplyNeedAura();
    }

    void ApplyNeedAura()
    {
        _selectedNeed = urand(0, 4);
        NeedEntry const* need = GetNeed(_selectedNeed);

        me->RemoveAllAuras();
        me->AddAura(need->needAura, me);
        if (need->needAura == SPELL_NEED_BUCKET)
        {
            me->AddAura(SPELL_COSMETIC_STUN, me);
            me->AddAura(SPELL_COSMETIC_DRUNKEN, me);
        }

        // 58 partygoers share this AI; stagger the first request so they do not
        // all shout at once when the party starts.
        _needTalkTimer = urand(20000, 60000);
        _happyTimer = 0;
        _panicTimer = 0;
    }

    void Panic(Unit* threat)
    {
        if (!me || me->HasAura(SPELL_HAPPY_PARTYGOER) || _panicTimer)
            return;

        sCreatureTextMgr->SendChat(me, TALK_PANIC, ObjectGuid::Empty, CHAT_MSG_MONSTER_SAY,
            LANG_UNIVERSAL, TEXT_RANGE_NORMAL, 0, TEAM_OTHER, false, nullptr, true);

        // Kezan's party terrace (map tiles 0648_47_28 / 47_29) has no vmap data
        // on this core, so Map::GetHeight() falls back to the raw terrain height
        // far below the terrace. Moving to that Z makes the guest vanish into the
        // ground, so keep the current terrace height and stay inside the party area.
        float const z = me->GetPositionZ();
        float angle = threat ? me->GetAngle(threat) + 3.14159265f : float(urand(0, 6283)) / 1000.0f;
        float dist = float(urand(500, 900));
        float x = me->GetPositionX() + std::cos(angle) * dist;
        float y = me->GetPositionY() + std::sin(angle) * dist;

        float const centerX = -8488.0f;
        float const centerY = 1341.0f;
        float dx = x - centerX;
        float dy = y - centerY;
        float radius = std::sqrt(dx * dx + dy * dy);
        if (radius > 55.0f)
        {
            x = centerX + dx * (55.0f / radius);
            y = centerY + dy * (55.0f / radius);
        }

        me->GetMotionMaster()->MovePoint(PANIC_MOVE_POINT, x, y, z);

        // Pause need yells while scurrying; the caller's quest logic stays untouched.
        _needTalkTimer = 0;
        _panicTimer = urand(3500, 5500);
    }

    void SpellHit(Unit* caster, SpellInfo const* spell) override
    {
        if (!caster || !spell || me->HasAura(SPELL_HAPPY_PARTYGOER))
            return;

        NeedEntry const* need = GetNeed(_selectedNeed);
        if (spell->Id != need->favorSpell)
            return;

        Player* player = caster->ToPlayer();
        if (!player)
            return;

        if (player->GetQuestStatus(QUEST_LIFE_OF_THE_PARTY_MALE)   != QUEST_STATUS_INCOMPLETE &&
            player->GetQuestStatus(QUEST_LIFE_OF_THE_PARTY_FEMALE) != QUEST_STATUS_INCOMPLETE)
            return;

        me->RemoveAllAuras();
        Talk(need->thanksTalk, player->GetGUID());
        me->AddAura(SPELL_HAPPY_PARTYGOER, me);
        player->KilledMonsterCredit(NPC_PARTYGOER_KILLCREDIT);

        if (spell->Id == SPELL_BUCKET)
            me->CastSpell(static_cast<Unit*>(nullptr), SPELL_SUMMON_BUCKET, true);
        else if (spell->Id == SPELL_DANCE)
            me->CastSpell(static_cast<Unit*>(nullptr), SPELL_SUMMON_DISCO_BALL, true);

        _needTalkTimer = 0;
        _happyTimer = 30000;
        if (_panicTimer)
        {
            _panicTimer = 0;
            me->GetMotionMaster()->MoveTargetedHome();
        }
    }

    void UpdateAI(uint32 diff) override
    {
        if (_panicTimer)
        {
            if (_panicTimer <= diff)
            {
                _panicTimer = 0;
                // Scurry out of sight, then despawn and come back on the normal
                // creature respawn timer (spawntimesecs) instead of running home.
                me->DespawnOrUnsummon();
            }
            else
                _panicTimer -= diff;
            return;
        }

        if (_happyTimer)
        {
            if (_happyTimer <= diff)
                ApplyNeedAura();
            else
                _happyTimer -= diff;
            return;
        }

        if (_needTalkTimer)
        {
            if (_needTalkTimer <= diff)
            {
                // Guests stay visible during 14115 for the panic reaction, but favors
                // can only be turned in on 14113/14153. Skip the request yell unless
                // a nearby player is actually on that quest; keep the need aura.
                Player* questPlayer = nullptr;
                PartyQuestPlayerCheck check(me, 30.0f);
                Trinity::PlayerSearcher<PartyQuestPlayerCheck> searcher(me, questPlayer, check);
                me->VisitNearbyObject(30.0f, searcher);
                if (questPlayer)
                    Talk(GetNeed(_selectedNeed)->needTalk);

                // 58 partygoers share this AI; space out repeat reminders so the
                // party chat does not flood the log.
                _needTalkTimer = urand(120000, 480000);
            }
            else
                _needTalkTimer -= diff;
        }
    }

private:
    uint8 _selectedNeed = 0;
    uint32 _needTalkTimer = 0;
    uint32 _happyTimer = 0;
    uint32 _panicTimer = 0;
};

void player_kezan_party_ensemble::TriggerPartygoerPanic(Player* player, Unit* threat)
{
    if (!sConfigMgr->GetBoolDefault("Kezan.PartygoerPanic", true))
        return;

    uint32 const now = getMSTime();
    uint32& last = _lastPanic[player->GetGUID()];
    if (last && now - last < PANIC_COOLDOWN_MS)
        return;
    last = now;

    std::list<Creature*> guests;
    for (uint32 entry : { uint32(35175), uint32(35186) })
    {
        Trinity::AllCreaturesOfEntryInRange check(player, entry, 40.0f);
        Trinity::CreatureListSearcher<Trinity::AllCreaturesOfEntryInRange> searcher(player, guests, check);
        player->VisitNearbyObject(40.0f, searcher);
    }

    uint32 maxPanic = urand(3, 5);
    for (Creature* guest : guests)
    {
        if (!maxPanic)
            break;
        if (!guest->GetAI() || guest->HasAura(SPELL_HAPPY_PARTYGOER))
            continue;

        npc_kezan_partygoer* ai = dynamic_cast<npc_kezan_partygoer*>(guest->GetAI());
        if (!ai)
            continue;

        ai->Panic(threat);
        --maxPanic;
    }
}

// 66912
class spell_kezan_fireworks : public SpellScript
{
    PrepareSpellScript(spell_kezan_fireworks);

    void HandleFireworks(SpellEffIndex /*effIndex*/)
    {
        GetCaster()->CastSpell(static_cast<Unit*>(nullptr), urand(SPELL_FIREWORKS_BLUE, SPELL_FIREWORKS_RED), true);
    }

    void Register() override
    {
        OnEffectHitTarget += SpellEffectFn(spell_kezan_fireworks::HandleFireworks, EFFECT_1, SPELL_EFFECT_SCRIPT_EFFECT);
    }
};

// 48572 - Deathwing: flyover over Kezan when 28414 (Fourth and Goal) is turned in.
// creature_template.ScriptName already points at npc_fourth_and_goal_deathwing but no
// AI existed for it, and the creature has no DB spawn point, so it never appeared.
// It is summoned here and flies a fixed path over the city, then despawns.
enum FourthAndGoalDeathwing
{
    NPC_DEATHWING_48572         = 48572,

    TALK_DEATHWING_LEG_1        = 0,    // spoken after the 1st leg
    TALK_DEATHWING_LEG_3        = 1,    // spoken after the 3rd leg

    DEATHWING_FLYOVER_MS        = 90000, // safety despawn if the path never finishes
};

static float const DEATHWING_FLIGHT_SPEED = 5.0f;

// Flight end point, computed by the quest hook below (only one flyover at a time).
static Position g_deathwingDest;
static bool g_deathwingDestValid = false;

// Fallback path, used only when the creature has no summoner (e.g. spawned by hand).
static Position const DeathwingFlyPath[] =
{
    { -8750.0f, 1050.0f, 300.0f, 0.0f },
    { -8600.0f, 1250.0f, 290.0f, 0.0f },
    { -8400.0f, 1450.0f, 280.0f, 0.0f },
    { -8200.0f, 1650.0f, 270.0f, 0.0f },
    { -7900.0f, 1950.0f, 260.0f, 0.0f },
};

class npc_fourth_and_goal_deathwing : public CreatureScript
{
public:
    npc_fourth_and_goal_deathwing() : CreatureScript("npc_fourth_and_goal_deathwing") { }

    struct npc_fourth_and_goal_deathwingAI : public ScriptedAI
    {
        npc_fourth_and_goal_deathwingAI(Creature* creature) : ScriptedAI(creature) { }

        void InitializeAI() override
        {
            me->SetCanFly(true);
            me->SetDisableGravity(true);
            me->SetSpeed(MOVE_FLIGHT, DEATHWING_FLIGHT_SPEED);
            me->SetReactState(REACT_PASSIVE);
            me->setFaction(35); // friendly to everyone: pure spectacle, no aggro
            me->SetFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NON_ATTACKABLE);
            me->SetFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PC);
            me->SetFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_NPC);
            me->SetFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_SELECTABLE);

            // Fly from the summon point straight over the summoner and past him.
            // Doing it from the summoner's facing keeps the dragon inside the
            // player's view no matter where on Kezan the quest is handed in.
            Position dest = DeathwingFlyPath[4];
            if (g_deathwingDestValid)
                dest = g_deathwingDest;

            me->GetMotionMaster()->MovePoint(0, dest, false, false);

            _talkTimer1 = 3000;
            _talkTimer2 = 9000;
            _despawnTimer = 26000;
        }

        void UpdateAI(uint32 diff) override
        {
            if (_talkTimer1)
            {
                if (_talkTimer1 <= diff) { _talkTimer1 = 0; Talk(TALK_DEATHWING_LEG_1); }
                else _talkTimer1 -= diff;
            }

            if (_talkTimer2)
            {
                if (_talkTimer2 <= diff) { _talkTimer2 = 0; Talk(TALK_DEATHWING_LEG_3); }
                else _talkTimer2 -= diff;
            }

            if (_despawnTimer <= diff)
            {
                _despawnTimer = 0;
                me->DespawnOrUnsummon();
                return;
            }
            _despawnTimer -= diff;
        }

    private:
        uint32 _talkTimer1 = 0;
        uint32 _talkTimer2 = 0;
        uint32 _despawnTimer = 0;
    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_fourth_and_goal_deathwingAI(creature);
    }
};

// 28414 Fourth and Goal: on turn-in, send Deathwing across the Kezan sky.
class player_fourth_and_goal_deathwing : public PlayerScript
{
public:
    player_fourth_and_goal_deathwing() : PlayerScript("player_fourth_and_goal_deathwing") { }

    void OnQuestReward(Player* player, Quest const* quest) override
    {
        if (!player || !quest || quest->GetQuestId() != QUEST_GOAL_2)
            return;

        if (player->GetMapId() != 648) // Kezan
            return;

        // Only one flyover at a time.
        if (player->FindNearestCreature(NPC_DEATHWING_48572, 800.0f, true))
        {
            TC_LOG_INFO("scripts", "Kezan: Deathwing already airborne, skip for %s", player->GetName());
            return;
        }

        // Start 140 yards ahead of the player and 70 yards up, facing back at him,
        // so the model is guaranteed to be inside the visible range.
        float o = player->GetOrientation();
        Position start(player->GetPositionX() + 140.0f * cos(o),
                       player->GetPositionY() + 140.0f * sin(o),
                       player->GetPositionZ() + 70.0f,
                       o + 3.14159f);

        g_deathwingDest = Position(player->GetPositionX() - 260.0f * cos(o),
                                   player->GetPositionY() - 260.0f * sin(o),
                                   player->GetPositionZ() + 90.0f,
                                   o);
        g_deathwingDestValid = true;

        if (Creature* deathwing = player->SummonCreature(NPC_DEATHWING_48572, start,
            TEMPSUMMON_TIMED_DESPAWN, 40000))
        {
            TC_LOG_INFO("scripts", "Kezan: Deathwing flyover summoned for %s at %.1f %.1f %.1f",
                player->GetName(), start.m_positionX, start.m_positionY, start.m_positionZ);
        }
        else
        {
            TC_LOG_ERROR("scripts", "Kezan: failed to summon Deathwing 48572 for %s", player->GetName());
        }
    }
};

void AddSC_kezan()
{
    new player_kezan_party_ensemble();
    RegisterCreatureAI(npc_kezan_partygoer);
    new spell_kezan_fireworks();
    new npc_defiant_troll;
    new npc_hot_rod();
    new npc_roling_friends();
    new npc_roling_friends_guard();
    new player_rolling_with_my_homies();
    new npc_bilgewater_buccaneer_click();
    new npc_steamwheedle_shark();
    new spell_gen_stop_playing_current_music();
    new spell_gen_radio();
    new spell_great_bank_heist();
    new spell_gen_bank_hacking_spell();
    new npc_hack_bank_controller();
    new go_kajamite_deposit();
    new player_kezan_kajamite_cleanup();
    new npc_kezan_kajamite_slave();
    new spell_kezan_gasbot_master();
    new npc_kezan_gasbot();
    new npc_fourth_and_goal_deathwing();
    new player_fourth_and_goal_deathwing();
}
