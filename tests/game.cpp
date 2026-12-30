#undef NDEBUG
#include "game.hpp"
#include "options.hpp"
#include "hud.hpp"
#include <cassert>
#include <iostream>
using namespace sp;
struct Scene {
    bool existing = false, spawned = false, passenger = false, block = false;
    int submits = 0, velocities = 0, bodyWrites = 0;
    int answer = 1, impulses = 0;
    bool shin = false, deleteBlocked = false;
    uint64_t deleted = 0, vanished = 0;
    bool armed = false, person = false, mission = false, fixed = false, gravity = true;
    int tag = -1;
    float shake = 0, power = 0, height = 0;
    bool audible = false;
    int explosions = 0, warps = 0, falls = 0;
    int jetRequests = 0, rockets = 0;
    bool jetAppeared = false, skyBlocked = false, skyUnavailable = false, skyRay = false;
    std::array<uint64_t, 7> vehicleResult{};
    bool hidden = false, jetEngine = false, keepJetEngine = false;
    int releasedJets = 0, jetStarts = 0, pilotRequests = 0;
    bool pilotSpawned = false, pilotSeated = false, pilotDeleted = false;
    int rounds = 0, cannonHits = 0;
    V bomberPos{};
    V jetSpeed{}, jetOrigin{}, jetPos{}, lastRocket{};
    H target{3, 0}, behindHeld{};
    bool skippedHeld = false;
    float distance = 20, normalZ = 1;
    bool damage = false, rag = false;
    int hp = 100, knocks = 0, clears = 0;
    int population = 0, settles = 0;
    float lift = 0, forwardSpeed = 0, impulseY = 0;
    float body = 1;
    bool ground = false;
    uint64_t controlled = 1;
    float hostDistance = 0;
    bool testAlly = false, transferred = false;
    bool hostBlocked = true;
    unsigned style = 7;
    bool homeDamageFlag = false, hostDamageFlag = false;
    bool cop = false, dispatched = false;
    bool driving = false, cruising = false, siren = false;
    bool simulateFight = false, deadHost = false;
    int redirects = 0, disengages = 0;
    std::array<uint64_t, 7> pedestrians{};
    int homeWanted = 1, hostWanted = 0;
    int relocated = 0, launches = 0, deferred = 0;
    bool collisionReady = false;
    bool buddy = false, buddyOwnedByHost = false;
    int removed = 0, blips = 0, meleeInputs = 0;
    static vise_status_t dispatch(void* ctx, uint64_t id, vise_native_ctx_v1* c) {
        auto& s = *static_cast<Scene*>(ctx);
        c->return_count = 1;
        c->returns[0] = 0;
        if (id == PLAYER::PLAYER_PED_ID || id == PERSCHAR::_GET_PERSCHAR_PED_INDEX ||
            id == PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX) {
            c->return_count = 2;
            c->returns[1] = 0;
            c->returns[0] = id == PLAYER::PLAYER_PED_ID ? s.controlled :
                id == PERSCHAR::_GET_PERSCHAR_PED_INDEX ? 1 : c->args[0] == 1 ? 11 : 0;
            return VISE_OK;
        }
        if (s.testAlly) {
            if (id == PED::GET_PED_GROUP_INDEX || id == PED::GET_PED_AS_GROUP_LEADER || id == PED::GET_PED_AS_GROUP_MEMBER) {
                c->return_count = 2;
                c->returns[1] = 0;
                c->returns[0] = id == PED::GET_PED_GROUP_INDEX ? (c->args[0] == 1 ? 11 : 12) :
                                (id == PED::GET_PED_AS_GROUP_MEMBER && c->args[2] == 0 ? 7 : 0);
                return VISE_OK;
            }
            if (id == PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP) {
                c->returns[0] = c->args[2] == 7 && s.transferred;
                return VISE_OK;
            }
            if (id == PED::_BUDDY_REMOVE_PED || id == PED::_CLEAR_BUDDY_BLIP) {
                if (id == PED::_BUDDY_REMOVE_PED) {
                    assert(c->args[0] == 1 && c->args[2] == 7);
                    s.transferred = false;
                }
                return VISE_OK;
            }
        }
        if (id == PED::_ARE_PED_MELEE_ACTION_DISABLE_FLAGS_SET) {
            auto query = reinterpret_cast<const uint64_t*>(c->args[2]);
            assert(query[1] == 1 && query[2] == 8 && query[5] < 64);
            c->returns[0] = query[5] == 2 || (query[5] == 42 && c->args[0] == 3 && s.hostBlocked);
        }
        if (id == PED::_CLEAR_PED_MELEE_ACTION_DISABLE_FLAG || id == PED::_SET_PED_MELEE_ACTION_DISABLE_FLAG) {
            assert(c->args[0] == 3 && c->args[2] == 42);
            s.hostBlocked = id == PED::_SET_PED_MELEE_ACTION_DISABLE_FLAG;
        }
        if (id == PED::_GET_PED_BRAWLING_STYLE) c->returns[0] = c->args[0] == 3 ? s.style : 5;
        if (id == PED::_SET_PED_BRAWLING_STYLE) {
            assert(c->args[0] == 3);
            s.style = unsigned(c->args[2]);
        }
        if (id == PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP) c->returns[0] = s.buddy;
        if (id == PED::_BUDDY_REMOVE_PED) {
            const bool homeFirst = c->args[0] == 1 && c->args[2] == 3;
            const bool hostFirst = c->args[0] == 3 && c->args[2] == 1;
            assert(homeFirst || hostFirst);
            if ((!s.buddyOwnedByHost && homeFirst) || (s.buddyOwnedByHost && hostFirst)) {
                ++s.removed;
                s.buddy = false;
            }
        }
        if (id == PED::_CLEAR_BUDDY_BLIP) { assert(c->args[0] == 3); ++s.blips; }
        if (id == PAD::ENABLE_CONTROL_ACTION) ++s.meleeInputs;
        if (id == PED::_IS_PED_A_COP || id == PED::IS_PED_RESPONDING_TO_THREAT) {
            c->returns[0] = id == PED::_IS_PED_A_COP ? s.cop : s.dispatched;
            return VISE_OK;
        }
        if (s.driving) {
            if (id == ENTITY::IS_ENTITY_A_VEHICLE || id == ENTITY::IS_ENTITY_A_PED) {
                c->returns[0] = c->args[0] == (id == ENTITY::IS_ENTITY_A_VEHICLE ? 6 : 3);
                return VISE_OK;
            }
            if (id == VEHICLE::GET_PED_IN_VEHICLE_SEAT || id == PED::GET_VEHICLE_PED_IS_USING) {
                c->return_count = 2;
                c->returns[0] = id == VEHICLE::GET_PED_IN_VEHICLE_SEAT ? 3 : 6;
                c->returns[1] = 0;
                return VISE_OK;
            }
            if (id == VEHICLE::IS_VEHICLE_SIREN_ON) c->returns[0] = s.siren;
            if (id == PED::_IS_PED_RESPONDING_TO_ANY_EVENT || id == ENTITY::IS_ENTITY_ATTACHED ||
                id == PED::IS_PED_IN_ANY_VEHICLE) c->returns[0] = 1;
            if (id == TASK::TASK_VEHICLE_DRIVE_WANDER) s.cruising = true;
        }
        if (id == ENTITY::GET_LAST_ENTITY_TO_DAMAGE_ENTITY) {
            c->return_count = 2;
            c->returns[0] = s.homeDamageFlag && s.buddy ? 7 : 0;
            c->returns[1] = 0;
        }
        if (id == ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED) {
            c->returns[0] = c->args[0] == 1 ? s.homeDamageFlag : s.hostDamageFlag;
            return VISE_OK;
        }
        if (s.simulateFight && id == PED::GET_PED_NEARBY_PEDS) {
            s.pedestrians[2] = 1;
            s.pedestrians[5] = 7;
            *reinterpret_cast<uint64_t*>(c->args[2]) = reinterpret_cast<uint64_t>(s.pedestrians.data());
            return VISE_OK;
        }
        if (s.simulateFight && id == PED::IS_PED_IN_COMBAT) {
            c->returns[0] = c->args[0] == 7 && c->args[2] == s.controlled;
            return VISE_OK;
        }
        if (s.simulateFight && id == TASK::TASK_COMBAT_PED) {
            assert(c->args[0] == 7 && c->args[2] == 3);
            ++s.redirects;
        }
        if (s.simulateFight && id == TASK::CLEAR_PED_TASKS) {
            assert(c->args[0] == 7);
            ++s.disengages;
        }
        if (id == PED::IS_PED_DEAD_OR_DYING && c->args[0] == 3) {
            c->returns[0] = s.deadHost;
            return VISE_OK;
        }
        if (id == LAW::_GET_LAW_FACTION_OF_PED) {
            c->returns[0] = 12;
            return VISE_OK;
        }
        if (id == LAW::_GET_RECOGNITION_STATE_FOR_PED_IDENTITY ||
            id == LAW::_GET_RECOGNITION_STATE_FOR_PED_APPEARANCE ||
            id == LAW::_GET_RECOGNITION_STATE_FOR_PED_VEHICLE) {
            assert(c->arg_count == 7 && c->args[0] == 1 && c->args[2] == 12);
            c->returns[0] = 42;
            return VISE_OK;
        }
        if (id == PLAYER::GET_PLAYER_WANTED_LEVEL) {
            c->returns[0] = c->args[0] == 1 ? s.homeWanted : s.hostWanted;
            return VISE_OK;
        }
        if (id == PLAYER::SET_PLAYER_WANTED_LEVEL) {
            assert(c->args[0] == 1);
            s.homeWanted = int(c->args[2]);
            return VISE_OK;
        }
        if (id == PLAYER::_CHANGE_PLAYER_TO_PED) {
            assert(c->arg_count == 6 && !c->args[3] && !c->args[4] && !c->args[5]);
            s.controlled = c->args[1];
            if (s.controlled == 1) s.homeWanted = s.hostWanted;
            return VISE_OK;
        }
        if (id == PERSCHAR::_IS_PERSISTENT_CHARACTER_VALID || id == PED::IS_PED_HUMAN) {
            c->returns[0] = 1;
            return VISE_OK;
        }
        if (id == Game::Flyby::createPed) {
            assert(c->args[0] == Game::Flyby::pilotModel);
            ++s.pilotRequests;
            s.pilotSpawned = true;
            c->returns[0] = 1;
        } else if (id == PED::GET_CLOSEST_PED && s.pilotSpawned && !s.pilotDeleted) {
            *reinterpret_cast<H*>(c->args[5]) = H{9, 0};
            c->returns[0] = 1;
        } else if (id == PED::SET_PED_INTO_VEHICLE) {
            assert(c->args[0] == 9 && c->args[2] == 8 && uint32_t(c->args[4]) == UINT32_MAX);
            s.pilotSeated = true;
        } else if (id == VEHICLE::GET_PED_IN_VEHICLE_SEAT && c->args[0] == 8 && s.pilotSeated) {
            c->return_count = 2;
            c->returns[0] = 9;
        } else if (id == PED::DELETE_PED) {
            assert(reinterpret_cast<const H*>(c->args[0])->lo == 9);
            s.pilotDeleted = true;
            s.pilotSeated = false;
        } else if (id == VEHICLE::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED && c->args[0] == 8) {
            s.keepJetEngine = c->args[2] != 0;
        } else if (id == VEHICLE::SET_VEHICLE_ENGINE_ON && c->args[0] == 8) {
            s.jetEngine = c->args[2] != 0;
            if (s.jetEngine)
                ++s.jetStarts;
        } else if (id == VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING && c->args[0] == 8) {
            c->returns[0] = s.jetEngine;
        } else if (id == ENTITY::SET_VEHICLE_AS_NO_LONGER_NEEDED) {
            const auto* ref = reinterpret_cast<const H*>(c->args[0]);
            assert(ref->lo == 8 || ref->lo == 10);
            ++s.releasedJets;
        } else if (id == ENTITY::SET_ENTITY_VISIBLE && c->args[0] == 8) {
            s.hidden = !c->args[2];
        } else if (id == VEHICLE::DELETE_VEHICLE) {
            auto* ref = reinterpret_cast<H*>(c->args[0]);
            s.deleted = ref->lo;
            *ref = {};
        } else if (id == ENTITY::_DELETE_ENTITY_DEFERRED) {
            ++s.deferred;
        } else if (id == VEHICLE::SET_VEHICLE_FORWARD_SPEED) {
            assert(s.collisionReady && s.settles && !s.fixed);
            ++s.launches;
        } else if (id == ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY) {
            c->returns[0] = s.collisionReady;
        } else if (id == ENTITY::DOES_ENTITY_EXIST &&
                   ((c->args[0] == 9 && s.pilotDeleted) || c->args[0] == s.vanished || (c->args[0] == s.deleted && !s.deleteBlocked))) {
            c->returns[0] = 0;
        } else if (id == ENTITY::APPLY_FORCE_TO_ENTITY) {
            assert(c->arg_count == 13 && c->args[2] == 1);
            ++s.impulses;
            s.impulseY = std::bit_cast<float>(uint32_t(c->args[3] >> 32));
            if (std::bit_cast<float>(uint32_t(c->args[6])) < -.5f)
                s.shin = true;
        } else if (id == Game::Cannon::create && c->args[0] == Game::Flyby::model) {
            assert(c->arg_count == 4);
            ++s.jetRequests;
            s.jetOrigin = {std::bit_cast<float>(uint32_t(c->args[1])),
                           std::bit_cast<float>(uint32_t(c->args[1] >> 32)),
                           std::bit_cast<float>(uint32_t(c->args[2]))};
            if (s.jetRequests == 2)
                s.bomberPos = s.jetOrigin;
            else
                s.jetPos = s.jetOrigin;
            c->returns[0] = s.answer;
        } else if (id == Game::Cannon::create) {
            ++s.submits;
            assert(c->arg_count == 4 && c->args[0] == Game::Cannon::model);
            assert(s.velocities == 0);
            c->returns[0] = s.answer;
        } else if (id == MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD && s.ground) {
            *reinterpret_cast<float*>(c->args[2]) = .25f;
            if (c->args[3])
                *reinterpret_cast<vise::game::AlignedVec3*>(c->args[3]) =
                    vise::game::AlignedVec3::from_vec3({0, 0, 1});
            c->returns[0] = 1;
        } else if (id == VEHICLE::GET_CLOSEST_VEHICLE) {
            c->return_count = 2;
            c->returns[0] = c->args[3] != Game::Flyby::model && (s.existing || s.spawned) ? 3 : 0;
        } else if (id == PED::GET_PED_NEARBY_VEHICLES && s.jetAppeared) {
            s.vehicleResult[2] = 1;
            s.vehicleResult[5] = s.jetRequests == 2 ? 10 : 8;
            *reinterpret_cast<uint64_t*>(c->args[2]) = reinterpret_cast<uint64_t>(s.vehicleResult.data());
        } else if (id == ENTITY::GET_ENTITY_MODEL)
            c->returns[0] = (c->args[0] == 8 || c->args[0] == 10) ? Game::Flyby::model :
                           c->args[0] == 9 ? Game::Flyby::pilotModel : Game::Cannon::model;
        else if (id == VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS)
            c->returns[0] = s.passenger;
        else if (id == ENTITY::GET_ENTITY_VELOCITY) {
            vise::NativeCall a;
            a.push_vec3({0, s.forwardSpeed, 0});
            c->returns[0] = a.ctx.args[0];
            c->returns[1] = a.ctx.args[1];
            c->return_count = 2;
        } else if (id == ENTITY::GET_ENTITY_COORDS || id == ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS) {
            vise::NativeCall a;
            a.push_vec3(c->args[0] == 8 ? s.jetPos : c->args[0] == 10 ? s.bomberPos : V{c->args[0] == 3 ? s.hostDistance : 0.f, 10.f, -.5f});
            c->returns[0] = a.ctx.args[0];
            c->returns[1] = a.ctx.args[1];
            c->return_count = 2;
        } else if (id == ENTITY::DOES_ENTITY_EXIST || id == STREAMING::IS_MODEL_VALID ||
                   id == STREAMING::HAS_MODEL_LOADED ||
                   id == VEHICLE::IS_THIS_MODEL_A_CAR)
            c->returns[0] = 1;
        else if (id == SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE) {
            s.skippedHeld = s.behindHeld.valid() && c->args[5] == s.target.lo;
            s.skyRay = std::bit_cast<float>(uint32_t(c->args[1])) >= 30.f;
            c->returns[0] = !(s.skyRay && s.skyUnavailable);
        }
        else if (id == SHAPETEST::GET_SHAPE_TEST_RESULT) {
            *reinterpret_cast<int*>(c->args[1]) = int(s.skyRay ? s.skyBlocked : s.block);
            using OutVec = vise::game::AlignedVec3;
            *reinterpret_cast<OutVec*>(c->args[2]) = OutVec::from_vec3({0, s.distance, 0});
            *reinterpret_cast<OutVec*>(c->args[3]) = OutVec::from_vec3({0, 0, s.normalZ});
            *reinterpret_cast<H*>(c->args[4]) = s.skippedHeld ? s.behindHeld : s.target;
            c->returns[0] = 2;
        } else if (id == WEAPON::IS_PED_ARMED)
            c->returns[0] = s.armed;
        else if (id == ENTITY::IS_ENTITY_A_PED)
            c->returns[0] = s.person;
        else if (id == ENTITY::IS_ENTITY_A_VEHICLE)
            c->returns[0] = !s.person;
        else if (id == ENTITY::IS_ENTITY_A_MISSION_ENTITY)
            c->returns[0] = s.mission;
        else if (id == ENTITY::GET_ENTITY_POPULATION_TYPE)
            c->returns[0] = s.population;
        else if (id == VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY) {
            ++s.settles;
            c->returns[0] = 1;
        } else if (id == PED::IS_PED_RAGDOLL)
            c->returns[0] = s.rag;
        else if (id == TASK::TASK_KNOCKED_OUT)
            ++s.knocks;
        else if (id == TASK::CLEAR_PED_TASKS)
            ++s.clears;
        else if (id == ENTITY::SET_ENTITY_HEALTH)
            s.hp = int(c->args[2]);
        else if (id == PED::_REQUEST_RAGDOLL_FOR_PED) {
            assert(reinterpret_cast<vise::game::RagdollParams*>(c->args[2])->type_hash ==
                   vise::game::Ragdoll::kTypeRelax);
            ++s.falls;
        } else if (id == ENTITY::FREEZE_ENTITY_POSITION)
            s.fixed = c->args[2] != 0;
        else if (id == ENTITY::SET_ENTITY_HAS_GRAVITY)
            s.gravity = c->args[2] != 0;
        else if (id == FIRE::ADD_EXPLOSION) {
            assert(c->arg_count == 7);
            s.height = std::bit_cast<float>(uint32_t(c->args[1]));
            s.tag = int(c->args[2]);
            s.power = std::bit_cast<float>(uint32_t(c->args[3]));
            s.audible = c->args[4] != 0;
            s.shake = std::bit_cast<float>(uint32_t(c->args[6]));
            if (s.tag == 19) {
                assert(s.power == .25f && s.audible && s.shake == .08f && s.rounds > 0 && !s.rockets);
                ++s.cannonHits;
            } else
                ++s.explosions;
        } else if (id == ENTITY::SET_ENTITY_COORDS_NO_OFFSET) {
            assert(c->arg_count == 8 && std::bit_cast<float>(uint32_t(c->args[7])) == -1.f);
            if (c->args[0] == 1)
                ++s.warps;
            else if (c->args[0] == 8 || c->args[0] == 10)
                (c->args[0] == 8 ? s.jetPos : s.bomberPos) = {std::bit_cast<float>(uint32_t(c->args[2])),
                            std::bit_cast<float>(uint32_t(c->args[2] >> 32)),
                            std::bit_cast<float>(uint32_t(c->args[3]))};
            else {
                auto z = std::bit_cast<float>(uint32_t(c->args[3]));
                assert(z > .25f && z < 1.8f);
                ++s.relocated;
            }
        } else if (id == MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS) {
            const bool mg = c->args[6] == 0xD1882243u;
            assert(c->arg_count == 12 && (mg || c->args[6] == 0x1FEF3CBDu));
            const V aircraft = mg ? s.jetPos : s.bomberPos;
            assert(std::bit_cast<float>(uint32_t(c->args[1])) == aircraft.z - 2.5f);
            assert(std::abs(std::bit_cast<float>(uint32_t(c->args[0] >> 32)) - aircraft.y - 3.f) < .001f);
            const V target{std::bit_cast<float>(uint32_t(c->args[2])),
                           std::bit_cast<float>(uint32_t(c->args[2] >> 32)),
                           std::bit_cast<float>(uint32_t(c->args[3]))};
            if (mg) {
                assert(s.jetRequests == 1 && !s.rockets && std::hypot(target.x, target.y - 30.f) <= 10.001f);
                ++s.rounds;
                return VISE_OK;
            }
            assert(s.jetRequests == 2 && s.rounds == 81);
            s.lastRocket = target;
            ++s.rockets;
        } else if (id == GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD) {
            *reinterpret_cast<float*>(c->args[2]) = .5f;
            *reinterpret_cast<float*>(c->args[3]) = .75f;
            c->returns[0] = 1;
        } else if (id == ENTITY::SET_ENTITY_VELOCITY) {
            assert(c->args[0] != 1);
            s.lift = std::bit_cast<float>(uint32_t(c->args[3]));
            if (c->args[0] == 8)
                s.jetSpeed = {std::bit_cast<float>(uint32_t(c->args[2])),
                              std::bit_cast<float>(uint32_t(c->args[2] >> 32)), s.lift};
            ++s.velocities;
        } else if (id == VEHICLE::GET_VEHICLE_BODY_HEALTH)
            c->returns[0] = std::bit_cast<uint32_t>(s.body);
        else if (id == VEHICLE::SET_VEHICLE_BODY_HEALTH) {
            ++s.bodyWrites;
            s.body = std::bit_cast<float>(uint32_t(c->args[2]));
        } else if (id == ENTITY::GET_ENTITY_HEALTH)
            c->returns[0] = s.hp;
        else if (id == ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY)
            c->returns[0] = s.damage && c->args[0] == 3;
        return VISE_OK;
    }
};
int main() {
    vise_host_api_v1 api{};
    api.size = sizeof(api);
    api.abi_major = VISE_ABI_MAJOR;
    api.abi_minor = VISE_ABI_MINOR;
    api.query_capability = [](void*, vise_str_view_t, int32_t* out) {
        *out = 1;
        return VISE_OK;
    };
    api.invoke_native = Scene::dispatch;
    for (bool aimAtCar : {true, false}) {
        Scene scene;
        Game game;
        api.ctx = &scene;
        game.inv.bind(&api);
        game.ped = {1, 0};
        scene.driving = scene.cop = scene.siren = true;
        scene.population = 6;
        scene.target = aimAtCar ? H{6, 0} : H{3, 0};
        scene.block = true;
        game.cast(Soul);
        assert(scene.controlled == 1 && game.notice == "高度紧张，无法上身");
        scene.siren = false;
        game.cast(Soul);
        assert(scene.controlled == 3);
        game.updateSoul();
        game.updateSoul(true);
        game.updateSoul();
        assert(scene.controlled == 1 && scene.cruising);
    }
    {
        Scene scene;
        scene.testAlly = true;
        Game game;
        api.ctx = &scene;
        game.inv.bind(&api);
        game.soul.home = {1,0};
        game.soul.host = {3,0};
        game.soul.hostGroup = {12,0};
        game.rememberHostAllies();
        assert(game.soul.hostAllies.size() == 1);
        scene.transferred = true;
        game.detachHostAlly(game.soul.hostAllies.front(), {1,0}, {11,0});
        assert(!scene.transferred);
        game.soul.hostAllies.clear();
        game.soul.companions.push_back({7,0});
        game.rememberHostAllies();
        assert(game.soul.hostAllies.empty());
    }
    for (int exit = 0; exit < 7; ++exit) {
        Scene scene;
        Game game;
        api.ctx = &scene;
        game.inv.bind(&api);
        game.ped = {1,0};
        scene.person = true;
        scene.population = 8;
        game.startSoul({3,0});
        assert(scene.controlled == 1);
        scene.population = 4;
        scene.mission = true;
        scene.cop = exit != 0;
        if (scene.cop) {
            scene.dispatched = true;
            game.startSoul({3,0});
            assert(scene.controlled == 1 && game.notice == "高度紧张，无法上身");
            scene.dispatched = false;
        }
        scene.buddy = exit == 4;
        scene.buddyOwnedByHost = exit == 0;
        scene.homeDamageFlag = false;
        game.startSoul({3,0});
        assert(scene.controlled == 3);
        scene.hostDamageFlag = true;
        scene.simulateFight = true;
        game.updateSoul();
        assert(game.soul.phase == Game::Possession::Active);
        for (auto state : game.soul.original.states) assert(state == 42);
        game.enableSoulMelee();
        assert(scene.meleeInputs == 8 && !scene.hostBlocked && scene.style == 5);
        scene.buddy = true;
        scene.hostWanted = 3;
        game.soul.record = {};
        scene.deadHost = exit == 2;
        if (exit == 3) --scene.hp;
        if (exit >= 3 && exit <= 5) scene.homeDamageFlag = true;
        if (exit == 5) { scene.buddy = false; scene.hp -= 50; }
        if (exit == 6) scene.hostDistance = 46.f;
        game.now = exit == 1 ? 20.1 : 1.;
        game.updateSoul(exit == 0);
        if (exit == 5) {
            assert(scene.controlled == 3 && !game.soul.homeHit);
            game.updateSoul(true);
        }
        assert(scene.controlled == 1);
        game.updateSoul();
        assert(game.soul.phase == Game::Possession::Idle);
        if (exit == 0 || exit == 4) {
            scene.buddy = true;
            game.now += .4;
            game.updateSoul();
            game.enableSoulMelee();
            assert(scene.meleeInputs == 8);
            assert(scene.removed == (exit == 0 ? 2 : 0) && scene.blips == scene.removed);
        }
        assert(scene.hostBlocked && scene.style == 7);
        if (exit == 6) assert(game.notice == "超范围，已返回");
        if (exit == 3 || exit == 4) assert(game.notice == "本体受击，已返回");
        assert(scene.homeWanted == 1 && scene.hostWanted == 3);
        assert(scene.deadHost ? scene.disengages == 1 : scene.redirects == 1);
    }
    for (int mode = 0; mode < 7; mode++) {
        Game game;
        Scene s;
        api.ctx = &s;
        game.inv.bind(&api);
        game.ped = {1, 0};
        s.existing = mode == 1;
        s.block = mode == 2;
        s.answer = mode == 3 ? -1 : mode == 4 ? 0 : 1;
        s.ground = true;
        game.start_cannon({{}, {0, .98f, -.2f}, {}, true});
        assert(game.cannon.dir.z == 0 && game.cannon.spawn.z < 1.8f);
        assert(Game::Cannon::model == 0xEFA16C1FC306C197ULL);
        if (mode == 6)
            game.near_all.push_back({{3, 0}, {}, 0, false});
        game.update_cannon();
        assert(s.submits == int(mode != 1 && mode != 2));
        s.spawned = true;
        s.passenger = mode == 5;
        game.update_cannon();
        assert(s.velocities == 0);
        game.update_cannon();
        assert(!s.launches && s.relocated == int(mode == 0));
        game.now = .2;
        game.update_cannon();
        assert(!s.settles && !s.launches);
        s.collisionReady = true;
        game.update_cannon();
        assert(s.settles == int(mode == 0) && !s.launches);
        game.now = .25;
        game.update_cannon();
        assert(!s.launches);
        game.now = .4;
        game.update_cannon();
        assert(s.launches == int(mode == 0));
        game.now = 5;
        game.update_cannon();
        assert(game.cannon.phase == Game::Cannon::Idle);
    }
    {
        Scene s;
        Game g;
        api.ctx = &s;
        g.inv.bind(&api);
        g.ped = {1, 0};
        assert(g.cfg[Damage] == 70);
        g.launchedTrucks = {{12, 0}, {13, 0}, {14, 0}, {15, 0}, {16, 0}};
        g.cleanup();
        s.passenger = true;
        assert(!g.truckSlot() && !s.deleted);
        s.passenger = false;
        s.deleteBlocked = true;
        s.ground = true;
        g.start_cannon({{}, {0, 1, 0}, {}, true});
        g.update_cannon();
        assert(s.deleted == 12 && s.deferred == 1 && s.submits == 0);
        assert(g.cannon.phase == Game::Cannon::Load && g.launchedTrucks.size() == 5);
        g.now = .05;
        g.update_cannon();
        assert(s.deferred == 1 && s.submits == 0);
        s.vanished = 12;
        g.now = .10;
        g.update_cannon();
        assert(s.submits == 1 && g.unconfirmedTrucks == 1);
        s.spawned = true;
        g.update_cannon();
        g.update_cannon();
        assert(g.launchedTrucks.size() == 5 && g.launchedTrucks.front().lo == 13 &&
               g.launchedTrucks.back().lo == 3 && !g.unconfirmedTrucks);
        s.vanished = 15;
        s.deleted = 0;
        assert(g.truckSlot() && !s.deleted && g.launchedTrucks.size() == 4);
    }
    for (int mode = 0; mode < 4; mode++) {
        Game game;
        Scene s;
        api.ctx = &s;
        game.inv.bind(&api);
        game.ped = {1, 0};
        game.near_all = {{{3, 0}, {1, 0, 0}, 1, false}, {{4, 0}, {5, 0, 0}, 5, false}};
        if (mode == 1)
            game.cfg.set(Damage, 0);
        if (mode == 2)
            game.cfg.set(Punch, 0);
        game.combat(false);
        s.damage = true;
        game.combat(mode != 3);
        assert(s.bodyWrites == int(mode == 0));
        if (!mode)
            assert(std::abs(s.body - .846f) < .0001f);
        assert(s.velocities == (mode < 2 ? 2 : 0));
        game.combat(true);
        assert(s.bodyWrites == int(mode == 0));
    }
    {
        Game g;
        Scene s;
        api.ctx = &s;
        g.inv.bind(&api);
        g.ped = {1, 0};
        s.block = true;
        s.armed = true;
        g.cast(Push);
        assert(s.velocities == 1);
        s.velocities = 0;
        s.armed = false;
        g.player_veh = {2, 0};
        g.cast(Push);
        assert(s.velocities == 1);
        s.velocities = 0;
        g.player_veh = {};
        s.mission = true;
        g.cast(Push);
        s.mission = false;
        s.block = false;
        g.cast(Push);
        assert(s.velocities == 0);
        s.block = true;
        g.cast(Push);
        assert(s.velocities == 1);
        g.cast(Gravity);
        assert(!s.gravity && g.floating.size() == 1);
        g.now = 3.9;
        g.update_hold();
        assert(!s.gravity);
        g.now = 4;
        g.update_hold();
        assert(s.gravity && g.floating.empty());
        s.person = true;
        g.cast(Soul);
        s.person = false;
        assert(g.soul.phase == Game::Possession::Idle && !s.fixed);
        g.cleanup();
        g.grab();
        assert(g.held.valid() && !s.gravity);
        s.behindHeld = {7, 0};
        int beforePush = s.velocities;
        g.cast(Push);
        assert(s.skippedHeld && s.velocities == beforePush + 1 && g.held == s.target && !s.gravity);
        s.block = false;
        g.cast(Push);
        assert(s.velocities == beforePush + 1 && g.held == s.target && !s.gravity);
        s.behindHeld = {};
        s.block = true;
        g.grab();
        assert(!g.held.valid() && s.gravity);
        g.cast(Fall);
        assert(!s.falls);
        s.person = true;
        int prior = s.velocities;
        g.cast(Fall);
        assert(s.falls == 1 && g.falls.size() == 1 && s.impulses == 2 && s.shin);
        s.rag = true;
        g.updateFalls();
        assert(g.falls.empty() && s.velocities == prior && s.hp == 100 && !s.knocks && !s.clears);
        s.rag = false;
        g.cast(Fall);
        g.now += .4;
        g.updateFalls();
        assert(g.falls.empty() && !s.knocks && !s.clears && s.hp == 100);
        s.population = 7;
        g.cast(Fall);
        g.cast(Push);
        assert(g.falls.empty() && s.velocities == prior);
        s.population = 6;
        g.cast(Push);
        assert(s.velocities == prior + 1 && s.lift > 0 && s.lift <= 2.5f && g.falls.empty());
        assert(s.falls == 3 && !s.knocks && !s.clears && s.hp == 100);
        const int before = s.impulses;
        assert(g.pushes.size() == 1);
        g.now += .03;
        s.rag = false;
        g.updatePushes();
        assert(s.impulses == before);
        g.now += .03;
        s.rag = true;
        g.updatePushes();
        assert(s.impulses == before + 1 && s.impulseY > 0);
        s.forwardSpeed = 27;
        g.now += .03;
        g.updatePushes();
        assert(g.pushes.empty() && s.impulses == before + 1);
        s.forwardSpeed = 0;
        g.cast(Push);
        for (int i = 0; i < 6; i++) {
            g.now += .03;
            g.updatePushes();
        }
        assert(g.pushes.empty() && s.impulses == before + 4 && s.hp == 100);
        s.rag = false;
        g.cleanup();
        g.cast(Warp);
        assert(!s.warps);
        s.target = {};
        s.normalZ = .1f;
        g.cast(Warp);
        assert(!s.warps);
        s.normalZ = 1;
        g.cast(Warp);
        assert(s.warps == 1 && g.warp.pending);
        g.now += .5;
        g.updateWarp();
        assert(!g.warp.pending && g.notice == "未到达落点，请换近处地面");
        s.normalZ = 0;
        s.ground = true;
        g.held = {7, 0};
        const int carriedMoves = s.relocated;
        g.cast(Warp);
        assert(s.warps == 2 && g.warp.pending);
        g.me_pos = g.warp.to;
        g.now += .04;
        g.updateWarp();
        assert(!g.warp.pending && g.notice == "瞬间移动 · 已到达");
        assert(g.held == (H{7, 0}) && s.relocated == carriedMoves + 1);
        g.grab();
        g.me_pos = {};
        s.distance = 9;
        g.cast(Blast);
        g.cast(Barrage);
        assert(!s.explosions);
        s.distance = 12;
        g.cast(Blast);
        g.cast(Barrage);
        assert(s.explosions == 1);
        s.distance = 20;
        s.skyBlocked = true;
        g.cast(Barrage);
        assert(g.flyby.phase == Game::Flyby::Idle && !s.rockets);
        s.skyBlocked = false;
        s.skyUnavailable = true;
        s.distance = 30;
        const double launch = g.now;
        g.cast(Barrage);
        assert(g.flyby.phase == Game::Flyby::Loading && s.explosions == 1 && !s.rockets);
        assert(g.strikeMarks()[0].visible && g.strikeMarks()[4].visible);
        g.now = launch + .16;
        g.updateFlyby();
        assert(s.jetRequests == 1 && g.flyby.phase == Game::Flyby::Finding);
        assert(s.jetOrigin.y == -15.f && s.jetOrigin.z == 1.75f);
        g.now = launch + .3;
        s.jetAppeared = true;
        g.updateFlyby();
        assert(g.flyby.phase == Game::Flyby::Flying && !s.rockets && s.jetPos.z > 100.f && !s.fixed && s.jetSpeed.z < 0);
        assert(s.jetPos.y < -140.f && s.jetPos.x == 0.f && s.jetSpeed.y > 0.f);
        assert(s.keepJetEngine && s.jetEngine && s.jetStarts == 1);
        s.jetEngine = false;
        g.cast(Barrage);
        assert(g.notice == "空袭 · 等待战机就位" && g.airstrike.cooldown <= g.now);
        s.deleteBlocked = true;
        double previousLaunch = 0;
        for (int i = 1; i <= 401; ++i) {
            const int count = s.rockets;
            // Integrate velocity, then simulate sleeping physics on departure.
            if (i <= 185)
                s.jetPos = add(s.jetPos, s.jetSpeed, .02f);
            g.now = launch + .3 + i * .02;
            g.updateFlyby();
            if (i < 128)
                assert(!s.rockets && !g.flyby.corrected);
            if (count != s.rockets) {
                assert(g.now - previousLaunch >= .459 && s.lastRocket.y == 21.f + 9.f * float(count));
                if (count == 1)
                    assert(s.lastRocket.x == 0.f && s.lastRocket.y == 30.f);
                previousLaunch = g.now;
            }
            if (i == 16)
                assert(s.jetEngine && s.jetStarts == 2 && s.pilotSeated && s.pilotRequests == 1);
            if (i == 170)
                assert(g.flyby.departing && s.cannonHits == 17 && s.rounds == 81 && s.rockets == 0 && !g.flyby.corrected);
            if (i > 230 && i < 399)
                assert(dist3(s.jetPos, g.flyby.path(g.flyby.along)) < .4f);
            if (i == 395)
                assert(s.jetPos.y > 490 && s.jetSpeed.z > 0 && g.flyby.corrected);
            if (i < 399)
                assert(!s.hidden && !s.deleted);
        }
        assert(s.pilotDeleted && s.hidden && !s.jetEngine && !s.keepJetEngine && s.deleted == 8);
        assert(g.flyby.phase == Game::Flyby::Removing);
        g.now += 1.1;
        g.updateFlyby();
        assert(g.flyby.phase == Game::Flyby::Idle && s.explosions == 1 && s.releasedJets == 1);
        assert(s.rockets == 5 && g.bomber.departing && s.jetRequests == 2);
        s.deleteBlocked = false;
        for (int i = 0; i < 250; ++i) {
            g.now += .02;
            g.updateFlyby();
        }
        assert(g.bomber.phase == Game::Flyby::Idle && s.deleted == 10);
        s.jetAppeared = false;
        g.cast(Barrage);
        assert(g.flyby.phase == Game::Flyby::Loading);
        g.now += .16;
        g.updateFlyby();
        assert(g.flyby.phase == Game::Flyby::Finding);
        g.cleanup();
        s.jetAppeared = true;
        s.deleted = 0;
        g.now += .09;
        g.updateFlyby();
        assert(g.flyby.phase == Game::Flyby::Idle && s.rockets == 5 && s.deleted == 8);
        g.cfg.set(BlastScale, 150);
        g.cfg.set(BlastSound, 0);
        g.cfg.set(BlastShake, 0);
        g.cfg.set(BlastHeight, 200);
        for (int i = 0; i < blastCount; i++) {
            g.cfg.set(BlastStyle, i);
            g.cast(Blast);
            assert(s.tag == blastTags[i] && s.height == 2.f && !s.audible && s.shake == 0 && s.power == 1.5f);
        }
        assert(s.explosions == 1 + blastCount);
    }
    uint64_t buf[10]{};
    H result[2]{};
    buf[2] = 2;
    buf[5] = 4;
    buf[7] = 5;
    assert(copy_nearby(uint64_t(buf), result, 2) == 2 && result[1].lo == 5);
    buf[2] = 513;
    assert(!copy_nearby(uint64_t(buf), result, 2) && !copy_nearby(0, result, 2));
    Hud hud;
    hud.start();
    assert(hud.gdip);
    for (int i = -1; i < 8; i++) {
        auto rgba = art::pixels({}, i);
        assert(rgba.size() == 768 * 768 * 4 && rgba[3] == 0 && rgba[(768 * 380 + 384) * 4 + 3] > 100);
    }
    Panel panel;
    panel.toggle();
    for (int i = 0; i < 5; i++) {
        panel.tab = i;
        auto rgba = art::pixels({}, -1, panel);
        assert(rgba.size() == 768 * 768 * 4 && rgba[(768 * 8 + 100) * 4 + 3] == 255);
    }
    hud.stop();
    std::cout << "PASS: VISECRV1 async, obstacle, refusal, busy timeout, existing cars and occupants, direct "
                 "vs splash, power casts and cleanup, HUD artwork\\n";
}
