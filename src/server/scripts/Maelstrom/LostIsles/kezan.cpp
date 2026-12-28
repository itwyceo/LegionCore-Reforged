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
#include "ScriptedEscortAI.h"
#include "SpellMgr.h"
#include "Player.h"
#include "Creature.h"
#include "CreatureTextMgr.h"
#include "Vehicle.h"
#include "QuestData.h"
#include <unordered_set>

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
    NPC_VEH_PHASE_1                 = 37179,    //q24502
    NPC_VEH_PHASE_2                 = 37213,    //q37203
    NPC_PHASE_2_TARGET              = 37203,    //q37203

    TEXT_VEH_ANNOUNCE               = 0,

    EVENT_START_SHARK               = 1,
    EVENT_PLAY_SOUND                = 2,
    EVENT_FAIL                      = 3,
    EVENT_COMPLETE                  = 4,

    SOUND_START                     = 17466,
    SOUND_START_2                   = 17467,

    SPELL_SUMMON_VEH_PHASE_2        = 70075,
    SPELL_REVEHICLE                 = 70065,    // 70075+70065 

    SPELL_SUMMON                    = 69971,    //summon sharks 1. -8288.62 Y: 1479.97 Z: 43.8908
    SPELL_SUMMON_2                  = 69976,    //summon sharks 2. -8273.75 Y: 1484.46 Z: 42.9395
    SPELL_SUMMON_3                  = 69977,    //summon sharks 3. -8288.08 Y: 1487.72 Z: 43.8463
    SPELL_SUMMON_4                  = 69978,    //summon sharks 4. -8281.04 Y: 1477.49 Z: 43.3046
    SPELL_SUMMON_5                  = 69979,    //summon sharks 5. -8281.33 Y: 1490.41 Z: 43.4756
    SPELL_SUMMON_6                  = 69980,    //summon sharks 6. -8295.1 Y: 1484.91 Z: 44.3231
    SPELL_SUMMON_7                  = 69981,    //-8294.66 Y: 1474.68 Z: 44.2946
    SPELL_SUMMON_8                  = 69982,    //-8294.61 Y: 1493.67 Z: 44.6239
    SPELL_DESPAWN_SHARKS            = 69987,

    WAIPOINTS_SUMMON_1              = 371140,
    WAIPOINTS_SUMMON_2              = 371141,
    WAIPOINTS_SUMMON_3              = 371142,
    WAIPOINTS_SUMMON_4              = 371143,
    WAIPOINTS_SUMMON_5              = 371144,
    WAIPOINTS_SUMMON_6              = 371145,
    WAIPOINTS_SUMMON_7              = 371146,
    WAIPOINTS_SUMMON_8              = 371147,

    MAX_SPELL_ENUM                  = 8,
};

int citizen_emotes[6] = {1, 274, 92, 15, 94, 25};
int spell_summon[8] = {SPELL_SUMMON, SPELL_SUMMON_2, SPELL_SUMMON_3, SPELL_SUMMON_4, SPELL_SUMMON_5, SPELL_SUMMON_6, SPELL_SUMMON_7, SPELL_SUMMON_8};
float spawn_coods[8][3] =
{
    {-8288.62f, 1479.97f, 43.8908f},
    {-8273.75f, 1484.46f, 42.9395f},
    {-8288.08f, 1487.72f, 43.8463f},
    {-8281.04f, 1477.49f, 43.3046f},
    {-8281.33f, 1490.41f, 43.4756f},
    {-8295.1f,  1484.91f, 44.3231f},
    {-8294.66f, 1474.68f, 44.2946f},
    {-8294.61f, 1493.67f, 44.6239f},
};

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

//48526
class npc_bilgewater_buccaneer_click : public CreatureScript
{
    public:
        npc_bilgewater_buccaneer_click() : CreatureScript("npc_bilgewater_buccaneer_click") {}

        struct npc_bilgewater_buccaneer_clickAI : public CreatureAI
        {
            npc_bilgewater_buccaneer_clickAI(Creature* creature) : CreatureAI(creature)
            {
                me->SetReactState(REACT_PASSIVE);
            }

            void Reset() override {}
            
            void OnSpellClick(Unit* clicker) override
            {
                if (clicker->ToPlayer()) //HACK!!!!!!!!
                {
                    if (clicker->ToPlayer()->GetQuestStatus(QUEST_NECESSARY_ROUGHNESS) == QUEST_STATUS_INCOMPLETE)
                    {
                        clicker->ToPlayer()->CompleteQuest(QUEST_NECESSARY_ROUGHNESS);
                        //clicker->CastSpell(clicker, 70015, true); // VEH_PHASE_1
                    }
                    else if (clicker->ToPlayer()->GetQuestStatus(QUEST_GOAL) == QUEST_STATUS_INCOMPLETE)
                    {
                        clicker->ToPlayer()->KilledMonsterCredit(NPC_PHASE_2_TARGET);
                        //clicker->CastSpell(clicker, SPELL_SUMMON_VEH_PHASE_2, true);
                    }
                    else if (clicker->ToPlayer()->GetQuestStatus(QUEST_GOAL_2) == QUEST_STATUS_INCOMPLETE)
                    {
                        clicker->ToPlayer()->KilledMonsterCredit(NPC_PHASE_2_TARGET);
                        //clicker->CastSpell(clicker, SPELL_SUMMON_VEH_PHASE_2, true);
                    }
                }
            }
            
            void EnterCombat(Unit* who) override {}

            void UpdateAI(uint32 diff) override {}
        };

        CreatureAI* GetAI(Creature* creature) const override
        {
            return new npc_bilgewater_buccaneer_clickAI(creature);
        }
};

class npc_bilgewater_buccaneer : public CreatureScript
{
    public:
        npc_bilgewater_buccaneer() : CreatureScript("npc_bilgewater_buccaneer") {}

    struct npc_bilgewater_buccaneerAI : public ScriptedAI
    {
        npc_bilgewater_buccaneerAI(Creature* creature) : ScriptedAI(creature), summons(creature)
        {
            me->SetControlled(true, UNIT_STATE_ROOT);
        }

        EventMap events;
        SummonList summons;
        uint32 soundID;

        void Reset() override
        { 
            events.Reset();
            soundID = 0;
        }

        Player * GetPassenger()
        {
            if(me->GetVehicleKit())
                if(Unit* passanger = me->GetVehicleKit()->GetPassenger(0))
                    return passanger->ToPlayer();
            return NULL;
        }

        void JustSummoned(Creature* summon) override
        {
            summons.Summon(summon);
        }

        void SummonedCreatureDespawn(Creature* summon) override
        {
            summons.Despawn(summon);
        }

        void DoAction(int32 const param) override
        {
            switch(param)
            {
                // at complete just despawn and exit
                case EVENT_COMPLETE:
                case EVENT_FAIL:
                    summons.DespawnAll();
                    if (me->GetVehicleKit())
                        me->GetVehicleKit()->RemoveAllPassengers();
                    break;
                default:
                    break;
            }
        }

        void UpdateAI(uint32 diff) override
        {
            events.Update(diff);

            while (uint32 eventId = events.ExecuteEvent())
            {
                switch (eventId)
                {
                    case EVENT_PLAY_SOUND:
                        if (Player* plr = GetPassenger())
                        {
                            plr->PlayDirectSound(SOUND_START, plr);
                            events.ScheduleEvent(EVENT_PLAY_SOUND, 1000);
                        }
                        break;
                    case EVENT_START_SHARK:
                    {
                        for(int i = 0; i < MAX_SPELL_ENUM; ++i)
                            me->CastSpell(spawn_coods[i][0], spawn_coods[i][1], spawn_coods[i][2], spell_summon[i], true);
                        break;
                    }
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
            if (Player* player = who->ToPlayer())
            {
                if (apply)
                {
                    if (player->GetQuestStatus(QUEST_NECESSARY_ROUGHNESS) == QUEST_STATUS_INCOMPLETE)
                    {
                        sCreatureTextMgr->SendChat(me, TEXT_VEH_ANNOUNCE, player->GetGUID());
                        events.ScheduleEvent(EVENT_START_SHARK, 5000);
                        events.ScheduleEvent(EVENT_PLAY_SOUND, 1000);
                    }
                }else
                {
                    //hard event stop
                    summons.DespawnAll();
                }
            }
        }
    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_bilgewater_buccaneerAI(creature);
    }
};

class npc_bilgewater_buccaneer_2 : public CreatureScript
{
    public:
        npc_bilgewater_buccaneer_2() : CreatureScript("npc_bilgewater_buccaneer_2") {}

    struct npc_bilgewater_buccaneer_2_AI : public ScriptedAI
    {
        npc_bilgewater_buccaneer_2_AI(Creature* creature) : ScriptedAI(creature), summons(creature)
        {
            me->SetControlled(true, UNIT_STATE_ROOT);
        }

        EventMap events;
        SummonList summons;

        void Reset() override
        { 
            events.Reset();
        }

        void SetVisibilityDetect(Unit* target, InvisibilityType type, bool apply)
        {
            if (apply)
                target->m_invisibilityDetect.AddFlag(type);
            else
                target->m_invisibilityDetect.DelFlag(type);

            target->m_invisibilityDetect.AddValue(type, apply ? 1 : -1);
        }

        Player * GetPassenger()
        {
            if(me->GetVehicleKit())
                if(Unit* passanger = me->GetVehicleKit()->GetPassenger(0))
                    return passanger->ToPlayer();
            return NULL;
        }

        // Used for 2-nd phase vehicle summon
        void IsSummonedBy(Unit* summoner) override
        {
            summoner->AddDelayedEvent(100, [summoner]() -> void
            {
                summoner->CastSpell(summoner, SPELL_REVEHICLE, true);
            });
        }

        void UpdateAI(uint32 diff) override
        {
            events.Update(diff);

            while (uint32 eventId = events.ExecuteEvent())
            {
                switch (eventId)
                {
                    case EVENT_PLAY_SOUND:
                        if (Player* plr = GetPassenger())
                        {
                            plr->PlayDirectSound(SOUND_START_2, plr);
                            events.ScheduleEvent(EVENT_PLAY_SOUND, 1000);
                        }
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
            if (Player* player = who->ToPlayer())
            {
                if (apply)
                {
                    if (player->GetQuestStatus(QUEST_GOAL) == QUEST_STATUS_INCOMPLETE)
                    {
                        sCreatureTextMgr->SendChat(me, TEXT_VEH_ANNOUNCE, player->GetGUID());
                        player->CastSpell(player, 76651, true);
                        //SetVisibilityDetect(player, INVISIBILITY_UNK15, true);
                        if (Creature* target = me->FindNearestCreature(NPC_PHASE_2_TARGET, 500.0f, true))
                            me->SetFacingToObject(target);
                    }
                }else
                {
                    //SetVisibilityDetect(player, INVISIBILITY_UNK15, false);
                    me->DespawnOrUnsummon();
                }
            }
        }
    };

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_bilgewater_buccaneer_2_AI(creature);
    }
};

int wp_steamwheedle_shark[8] = { WAIPOINTS_SUMMON_1, WAIPOINTS_SUMMON_2, WAIPOINTS_SUMMON_3, WAIPOINTS_SUMMON_4, WAIPOINTS_SUMMON_5, WAIPOINTS_SUMMON_6, WAIPOINTS_SUMMON_7, WAIPOINTS_SUMMON_8 };
int final_point[8] = { 4, 3, 4, 4, 4, 5, 5, 5 };

enum
{
    SPELL_BALL_HIT      = 69993,
    SPELL_DEATH         = 29266,
};

// Steamwheedle Shark
class npc_steamwheedle_shark : public CreatureScript
{
    public:
        npc_steamwheedle_shark() : CreatureScript("npc_steamwheedle_shark") { }

        struct npc_steamwheedle_sharkAI : public npc_escortAI
    {
        npc_steamwheedle_sharkAI(Creature* creature) : npc_escortAI(creature) {}

        uint8 _ID;
        EventMap events;

        void Reset() override { _ID = 0;}

        void IsSummonedBy(Unit* summoner) override
        {
            // as at creation we didn't get spellId creation use event for check it.
            events.ScheduleEvent(EVENT_START_SHARK, 1000);
        }

        void SpellHit(Unit* caster, SpellInfo const* spell) override
        {
            if (spell->Id == SPELL_BALL_HIT && !me->HasAura(SPELL_DEATH))
            {
                if (caster->GetTypeId() == TYPEID_UNIT && caster->ToCreature()->IsVehicle())
                {
                    if(caster->GetVehicleKit())
                    if (Unit* passanger = caster->GetVehicleKit()->GetPassenger(0))
                        if(Player* plr = passanger->ToPlayer())
                        {
                            plr->KilledMonsterCredit(me->GetEntry(), me->GetGUID());
                            //check if we are on complete state
                            if(plr->GetQuestStatus(QUEST_NECESSARY_ROUGHNESS) == QUEST_STATUS_COMPLETE)
                            {
                                if (caster->ToCreature() && caster->IsAIEnabled)
                                    caster->ToCreature()->AI()->DoAction(EVENT_COMPLETE);
                            }
                        }
                }
                me->CastSpell(me, SPELL_DEATH, true);
                //hack for dummy effectof that spell.
                me->SetFlag(UNIT_FIELD_FLAGS_2, UNIT_FLAG2_FEIGN_DEATH);
                me->RemoveFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_PREVENT_EMOTES);
                me->GetMotionMaster()->Clear(false);
                me->GetMotionMaster()->MoveIdle();
                me->DespawnOrUnsummon(1000);
            }
        }

        void WaypointReached(uint32 id) override
        {
            if(final_point[_ID]==id)
            {
                //quest event failed
                if (TempSummon* summon = me->ToTempSummon())
                {
                    if (Unit* summoner = summon->GetSummoner())
                        if (summoner->ToCreature() && summoner->IsAIEnabled)
                            summoner->ToCreature()->AI()->DoAction(EVENT_FAIL);
                }
            }
        }

        void UpdateAI(uint32 diff) override
        {
            npc_escortAI::UpdateAI(diff);
            events.Update(diff);
            while (uint32 eventId = events.ExecuteEvent())
            {
                switch (eventId)
                {
                    case EVENT_START_SHARK:
                    {
                        switch(me->GetUInt32Value(UNIT_FIELD_CREATED_BY_SPELL))
                        {
                            case SPELL_SUMMON:
                                _ID = 0;
                                AddWaypoint(0, -8289.612f, 1479.857f, 43.79533f, 0);
                                AddWaypoint(1, -8288.619f, 1479.970f, 43.79533f, 5000);
                                AddWaypoint(2, -8278.678f, 1481.103f, 43.17033f, 5000);
                                AddWaypoint(3, -8268.736f, 1482.235f, 42.54533f, 5000);
                                AddWaypoint(4, -8260.878f, 1483.131f, 42.17003f, 5000);
                                break;
                            case SPELL_SUMMON_2:
                                _ID = 1;
                                AddWaypoint(0, -8274.75f, 1484.469f, 42.92033f, 0);
                                AddWaypoint(1, -8273.75f, 1484.46f, 42.92033f, 5000);
                                AddWaypoint(2, -8264.75f, 1484.381f, 42.3981f, 5000);
                                AddWaypoint(3, -8260.942f, 1484.347f, 42.1601f, 10000);
                                break;
                            case SPELL_SUMMON_3:
                                _ID = 2;
                                AddWaypoint(0, -8289.076f, 1487.813f, 43.92033f, 0);
                                AddWaypoint(1, -8288.08f, 1487.72f, 43.92033f, 5000);
                                AddWaypoint(2, -8281.107f, 1487.07f, 43.29533f, 5000);
                                AddWaypoint(3, -8269.154f, 1485.957f, 42.67033f, 5000);
                                AddWaypoint(4, -8261.186f, 1485.215f, 42.1481f, 5000);
                                break;
                            case SPELL_SUMMON_4:
                                _ID = 3;
                                AddWaypoint(0, -8282.017f, 1477.271f, 43.29533f, 0);
                                AddWaypoint(1, -8281.041f, 1477.49f, 43.29533f, 5000);
                                AddWaypoint(2, -8270.32f, 1479.907f, 42.67033f, 5000);
                                AddWaypoint(3, -8261.549f, 1481.885f, 42.1481f, 5000);
                                AddWaypoint(4, -8260.705f, 1482.075f, 42.1481f, 5000);
                                break;
                            case SPELL_SUMMON_5:
                                _ID = 4;
                                AddWaypoint(0, -8282.311f, 1490.609f, 43.54533f, 0);
                                AddWaypoint(1, -8281.33f, 1490.41f, 43.54533f, 5000);
                                AddWaypoint(2, -8273.486f, 1488.824f, 42.92033f, 5000);
                                AddWaypoint(3, -8264.662f, 1487.04f, 42.3981f, 5000);
                                AddWaypoint(4, -8260.743f, 1486.248f, 42.14829f, 5000);
                                break;
                            case SPELL_SUMMON_6:
                                _ID = 5;
                                AddWaypoint(0, -8296.1f, 1484.925f, 44.29533f, 0);
                                AddWaypoint(1, -8295.1f, 1484.91f, 44.29533f, 5000);
                                AddWaypoint(2, -8284.1f, 1484.749f, 43.54533f, 5000);
                                AddWaypoint(3, -8274.1f, 1484.603f, 42.92033f, 5000);
                                AddWaypoint(4, -8265.1f, 1484.471f, 42.3981f, 5000);
                                AddWaypoint(5, -8260.942f, 1484.41f, 42.1481f, 5000);
                                break;
                            case SPELL_SUMMON_7:
                                _ID = 6;
                                AddWaypoint(0, -8295.637f, 1474.465f, 44.17033f, 0);
                                AddWaypoint(1, -8294.66f, 1474.68f, 44.17033f, 5000);
                                AddWaypoint(2, -8284.895f, 1476.818f, 43.54533f, 5000);
                                AddWaypoint(3, -8274.152f, 1479.171f, 42.92033f, 5000);
                                AddWaypoint(4, -8266.34f, 1480.882f, 42.3981f, 5000);
                                AddWaypoint(5, -8260.713f, 1482.114f, 42.1481f, 5000);
                                break;
                            case SPELL_SUMMON_8:
                                _ID = 7;
                                AddWaypoint(0, -8295.589f, 1493.881f, 44.29533f, 0);
                                AddWaypoint(1, -8294.611f, 1493.67f, 44.29533f, 5000);
                                AddWaypoint(2, -8284.846f, 1491.561f, 43.67033f, 5000);
                                AddWaypoint(3, -8275.08f, 1489.451f, 43.04533f, 5000);
                                AddWaypoint(4, -8266.291f, 1487.553f, 42.5231f, 5000);
                                AddWaypoint(5, -8260.721f, 1486.349f, 42.16659f, 5000);
                                break;
                            default:
                                return;
                        }
                        Start(false, false);
                        break;
                    }
                    default:
                        break;
                }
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

// 447: the Gasbot Control Panel sends Gasbot into the KTC headquarters, where it sets the place ablaze
enum Gasbot447
{
    QUEST_447                   = 14125,
    NPC_GASBOT                  = 37598,
    SPELL_GASBOT_GAS_STREAM     = 70256,
    SPELL_GASBOT_EXPLOSION      = 70259,
    POINT_GASBOT_HEADQUARTERS   = 1,
    EVENT_GASBOT_GAS            = 1,
    EVENT_GASBOT_EXPLODE        = 2,
    EVENT_GASBOT_DESPAWN        = 3,
};

Position const GasbotHeadquartersPos = { -8413.0f, 1366.0f, 104.7f, 0.0f };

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
            if (!player || player->GetQuestStatus(QUEST_447) != QUEST_STATUS_INCOMPLETE)
                return;

            std::list<Creature*> gasbots;
            player->GetCreatureListWithEntryInGrid(gasbots, NPC_GASBOT, 100.0f);
            for (Creature* gasbot : gasbots)
                if (TempSummon* summon = gasbot->ToTempSummon())
                    if (summon->GetSummonerGUID() == player->GetGUID())
                        return;

            Position pos = player->GetNearPosition(2.0f, 0.0f);
            player->SummonCreature(NPC_GASBOT, pos, TEMPSUMMON_TIMED_DESPAWN, 60000, 0, player->GetGUID());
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
        npc_kezan_gasbotAI(Creature* creature) : ScriptedAI(creature) { }

        ObjectGuid playerGUID;
        EventMap events;

        void IsSummonedBy(Unit* summoner) override
        {
            playerGUID = summoner->GetGUID();
            me->SetReactState(REACT_PASSIVE);
            me->SetWalk(true);
            me->GetMotionMaster()->MovePoint(POINT_GASBOT_HEADQUARTERS, GasbotHeadquartersPos);
        }

        void MovementInform(uint32 type, uint32 id) override
        {
            if (type == POINT_MOTION_TYPE && id == POINT_GASBOT_HEADQUARTERS)
                events.ScheduleEvent(EVENT_GASBOT_GAS, 500);
        }

        void UpdateAI(uint32 diff) override
        {
            events.Update(diff);

            while (uint32 eventId = events.ExecuteEvent())
            {
                switch (eventId)
                {
                    case EVENT_GASBOT_GAS:
                        DoCast(me, SPELL_GASBOT_GAS_STREAM, true);
                        events.ScheduleEvent(EVENT_GASBOT_EXPLODE, 4000);
                        break;
                    case EVENT_GASBOT_EXPLODE:
                        DoCast(me, SPELL_GASBOT_EXPLOSION, true);
                        if (Player* player = ObjectAccessor::GetPlayer(*me, playerGUID))
                            player->KilledMonsterCredit(NPC_GASBOT);
                        events.ScheduleEvent(EVENT_GASBOT_DESPAWN, 1500);
                        break;
                    case EVENT_GASBOT_DESPAWN:
                        me->DespawnOrUnsummon();
                        break;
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

void AddSC_kezan()
{
    new npc_defiant_troll;
    new npc_hot_rod();
    new npc_roling_friends();
    new npc_roling_friends_guard();
    new player_rolling_with_my_homies();
    new npc_bilgewater_buccaneer_click();
    new npc_bilgewater_buccaneer();
    new npc_bilgewater_buccaneer_2();
    //new npc_steamwheedle_shark();
    new spell_gen_stop_playing_current_music();
    new spell_gen_radio();
    new spell_great_bank_heist();
    new spell_gen_bank_hacking_spell();
    new npc_hack_bank_controller();
    new go_kajamite_deposit();
    new spell_kezan_gasbot_master();
    new npc_kezan_gasbot();
}