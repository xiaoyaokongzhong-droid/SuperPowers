#pragma once
#include <algorithm>
#include <vector>
#include <utility>
#include <vise_game.hpp>
#include <cmath>

namespace sp {
struct PunchCarSample {
    vise::NativeHandle entity{};
    float body = 0;
    bool attributed = false;
};
struct PunchedEntry {
    vise::NativeHandle entity{};
    vise::Vec3 velocity{};
    double hit_at = 0.0;
    bool await_handoff = false;
    bool vehicle = false;
    bool limit_roll = false;
    vise::Vec3 start{};
};

namespace impact {
using namespace vise::natives;

template <class Inv> bool paired(const Inv& inv, vise::NativeHandle me, vise::NativeHandle target) {
    auto held = [&](vise::NativeHandle h) {
        return inv.template call<bool>(PED::GET_PED_IS_GRAPPLING, h) ||
               inv.template call<bool>(PED::GET_PED_IS_BEING_GRAPPLED, h) ||
               inv.template call<int32_t>(PED::GET_PED_GRAPPLE_STATE, h) > 0;
    };
    return held(me) || held(target) ||
           inv.template call<bool>(ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY, me, target) ||
           inv.template call<bool>(ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY, target, me) ||
           inv.template call<bool>(PED::IS_PED_BEING_STEALTH_KILLED, target);
}

// Record normal punches too, so pressing the modifier after a hit cannot replay it.
struct HealthSample {
    vise::NativeHandle entity;
    int32_t hp;
    bool byPlayer;
};
using HealthSamples = std::vector<HealthSample>;
inline bool observe(const HealthSamples& previous, HealthSamples& seen, vise::NativeHandle e, int32_t hp,
                    bool armed, bool byPlayer = false) {
    seen.push_back({e, hp, byPlayer});
    if (!armed)
        return false;
    for (const auto& [other, old_hp, byPlayerBefore] : previous) {
        if (other.lo == e.lo && other.hi == e.hi)
            return hp < old_hp;
    }
    return false;
}

// A short-lived sample joins the hit and its attribution if the game updates
// them on different ticks. Only an armed health drop can start the window.
inline bool fresh_melee_damage(const HealthSamples& previous, vise::NativeHandle entity, bool byPlayer) {
    if (!byPlayer) return false;
    for (const auto& sample : previous)
        if (sample.entity == entity) return !sample.byPlayer;
    return false;
}

struct PedContact {
    vise::NativeHandle entity;
    double deadline;
};
inline bool ped_contact(bool armed, bool recent_shot, bool hp_loss, bool attributed, double now,
                        double& deadline) {
    if (!armed || recent_shot) {
        deadline = -1;
        return false;
    }
    if (hp_loss)
        deadline = now + .12;
    if (!attributed || deadline < now)
        return false;
    deadline = -1;
    return true;
}

inline bool car_contact(const PunchCarSample& prev, const PunchCarSample& cur, bool hp_loss, bool melee,
                        bool touching, bool recent_shot) {
    if (recent_shot)
        return false;
    const bool dent = cur.body + 0.01f < prev.body;
    return (cur.attributed && (!prev.attributed || hp_loss || dent)) ||
           (melee && touching && (hp_loss || dent));
}

constexpr float wave_radius = 6.0f;
constexpr float kick_speed = 8.0f;
constexpr float kick_range = 4.5f;
// Only trim our own forward momentum. Never drive through collisions or steer a driver.
inline float trim_roll(float travel, float along, float side, double age, float range = kick_range) {
    if (age <= 0 || age > 1.2 || along <= 0 || along > kick_speed + 1 || std::abs(side) > 1.5f)
        return 0;
    const float allowed = std::sqrt(36.f * std::max(0.f, range - travel));
    return std::max(0.f, along - allowed);
}

// VISE 1.0.2.1 uses normalized health. Estimate the struck panel from the
// attacker's position in vehicle space (+X right, +Y forward).
struct Crash {
    float body = -1.f;
    float engine_loss = 0;
    int panel = -1;
    bool severe = false;
};
inline Crash crash_plan(float body, float speed, vise::Vec3 local, float multiplier = 1.f) {
    if (!(body > 0.f && body <= 1.f) || !std::isfinite(speed) || !std::isfinite(local.x) ||
        !std::isfinite(local.y))
        return {};
    const float scale = std::clamp(speed / 30.f, 0.5f, 2.f) * multiplier;
    const float remaining = std::max(0.f, body - .22f * scale);
    const bool end = std::abs(local.y) > std::max(1.f, 1.65f * std::abs(local.x));
    const int panel = end ? (local.y > 0 ? 4 : 5) : (local.x > 0 ? 1 : 0) + (local.y < 0 ? 2 : 0);
    return {remaining,
            (panel == 4   ? .12f
             : panel == 5 ? .03f
                          : .04f) *
                scale,
            panel, remaining <= .60f || scale >= 1.75f};
}

// Only for a direct, confirmed powered strike. Never called for splash targets.
template <class Inv>
Crash crash_damage(const Inv& inv, vise::NativeHandle e, vise::Vec3 attacker, float speed,
                   float multiplier = 1.f) {
    const auto model = inv.template call<uint64_t>(ENTITY::GET_ENTITY_MODEL, e);
    if (!model || !inv.template call<bool>(VEHICLE::IS_THIS_MODEL_A_CAR, model))
        return {};
    const auto local =
        inv.template call<vise::Vec3>(ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS, e, attacker);
    const float body = inv.template call<float>(VEHICLE::GET_VEHICLE_BODY_HEALTH, e);
    auto c = crash_plan(body, speed, local, multiplier);
    if (c.panel < 0)
        return c;
    const float engine = inv.template call<float>(VEHICLE::GET_VEHICLE_ENGINE_HEALTH, e);
    inv.template call<void>(VEHICLE::SET_VEHICLE_BODY_HEALTH, e, c.body);
    if (engine > 0 && engine <= 1) {
        const float after = std::max(0.f, engine - c.engine_loss);
        const float current = inv.template call<float>(VEHICLE::GET_VEHICLE_ENGINE_HEALTH, e);
        if (current > after && current <= engine)
            inv.template call<void>(VEHICLE::SET_VEHICLE_ENGINE_HEALTH, e, after);
    }
    // On a two-door car the back half of the same side may have no door.
    auto exists = [&](int i) { return inv.template call<bool>(VEHICLE::_DOES_VEHICLE_HAVE_DOOR, e, i); };
    if ((c.panel == 2 || c.panel == 3) && !exists(c.panel))
        c.panel -= 2;
    if (!exists(c.panel))
        return c;
    if (c.panel < 4 && inv.template call<bool>(VEHICLE::IS_VEHICLE_WINDOW_INTACT, e, c.panel))
        inv.template call<void>(VEHICLE::SMASH_VEHICLE_WINDOW, e, c.panel);
    if (!inv.template call<bool>(VEHICLE::IS_VEHICLE_DOOR_DAMAGED, e, c.panel)) {
        if (c.severe)
            inv.template call<void>(VEHICLE::SET_VEHICLE_DOOR_BROKEN, e, c.panel, false);
        else if (c.panel >= 4)
            inv.template call<void>(VEHICLE::SET_VEHICLE_DOOR_OPEN, e, c.panel, false, true);
    }
    return c;
}

// Called on the confirmed damage tick, before optional area effects.
template <class Inv>
bool strike(const Inv& inv, vise::NativeHandle me, PunchedEntry& hit, bool is_ped, bool targetedWave = false) {
    const auto e = hit.entity;
    if (is_ped) {
        if (inv.template call<bool>(PED::IS_PED_A_PLAYER, e) ||
            inv.template call<bool>(PED::IS_PED_IN_ANY_VEHICLE, e, false, false, false) || paired(inv, me, e))
            return false;
        const auto pop = inv.template call<uint32_t>(ENTITY::GET_ENTITY_POPULATION_TYPE, e);
        // Only request a physics transition on ambient NPCs. Do not issue
        // knockout/clear-task calls or write health to simulate a fall.
        if ((targetedWave || (pop >= 1 && pop <= 5)) && !inv.template call<bool>(PED::IS_PED_RAGDOLL, e)) {
            inv.template call<void>(PED::SET_PED_CAN_RAGDOLL, e, true);
            vise::game::RagdollParams params{};
            params.type_hash = vise::game::Ragdoll::kTypeRelax;
            params.min_time_ms = 450;
            params.max_time_ms = 950;
            inv.template call<bool>(PED::_REQUEST_RAGDOLL_FOR_PED, e, &params);
            hit.await_handoff = true;
        }
    } else {
        inv.template call<void>(PHYSICS::ACTIVATE_PHYSICS, e);
    }
    inv.template call<void>(ENTITY::SET_ENTITY_VELOCITY, e, hit.velocity);
    return true;
}

// Only repair momentum lost when animation hands off to physics. Never
// continuously pin velocity, restart a late throw or reverse a rebound.
template <class Inv> void follow(const Inv& inv, vise::NativeHandle me, PunchedEntry& hit, double age) {
    if (!hit.await_handoff || age <= 0 || age > 0.100)
        return;
    const auto e = hit.entity;
    if (!inv.template call<bool>(PED::IS_PED_RAGDOLL, e))
        return;
    hit.await_handoff = false;
    if (paired(inv, me, e) || inv.template call<bool>(PED::IS_PED_IN_ANY_VEHICLE, e, false, false, false))
        return;
    const auto v = inv.template call<vise::Vec3>(ENTITY::GET_ENTITY_VELOCITY, e, int32_t(-1));
    const auto goal = hit.velocity;
    const float along = v.x * goal.x + v.y * goal.y;
    const float power = goal.x * goal.x + goal.y * goal.y;
    if (along >= 0.0f && along < power * 0.25f && std::abs(v.z) < 3.f)
        inv.template call<void>(ENTITY::SET_ENTITY_VELOCITY, e, goal);
}
} // namespace impact
} // namespace sp
