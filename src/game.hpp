#pragma once
#include "impact.hpp"
#include "radial.hpp"
#include "controls.hpp"
#include <cstdio>
#include <string>
#include <windows.h>

namespace sp {
using namespace vise::natives;
using H = vise::NativeHandle;
using V = vise::Vec3;
using vise::game::is_finite;
using Inv = vise::game::NativeInvoker;
inline bool same_ent(H a, H b) {
    return a == b;
}
inline float dist3(V a, V b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}
inline V add(V a, V b, float scale = 1) {
    return {a.x + b.x * scale, a.y + b.y * scale, a.z + b.z * scale};
}
inline V scale(V a, float s) {
    return add({}, a, s);
}
inline V forward(V r) {
    return {-sinf(r.z) * cosf(r.x), cosf(r.z) * cosf(r.x), sinf(r.x)};
}

// RAGE 1.0.2.1. The game owns this short-lived array. Copy the handles during
// the same tick before issuing another native. MIT: Kerosene and VISE.
inline size_t copy_nearby(uint64_t address, H* dest, size_t cap) {
    if (address < 65536 || address > UINTPTR_MAX - 16384)
        return 0;
    __try {
        auto q = reinterpret_cast<const uint64_t*>(address);
        size_t count = q[2];
        if (count > 512)
            return 0;
        count = std::min(cap, count);
        memcpy(dest, q + 5, sizeof(H) * count);
        return count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
struct NearbyEntity {
    H entity;
    V pos;
    float dist;
    bool person;
};
struct Game {
    Inv inv;
    Config cfg;
    H ped{}, player_veh{}, group{};
    V me_pos{};
    double now = 0, last_shot_at = -100;
    struct PushState {
        H target;
        V goal, origin;
        double started;
        int impulses = 0;
    };
    std::vector<PushState> pushes;
    std::vector<PunchedEntry> punched;
    std::vector<PunchCarSample> punch_cars;
    impact::HealthSamples punch_hp;
    std::vector<impact::PedContact> punch_contacts;
    std::vector<NearbyEntity> near_all;
    std::string notice;
    double until = 0;
    bool field = false, ignite = false;
    double nextField = 0, nextFire = 0;
    H held{};
    struct FloatItem {
        H target;
        double expires;
    };
    std::vector<FloatItem> floating;
    void trace(std::string_view msg) { inv.host().log(VISE_LOG_INFO, msg); }
    void toast(std::string_view msg) {
        notice = msg;
        until = now + 1.4;
        trace(msg);
    }
    bool live(H e) const { return e.valid() && inv.call<bool>(ENTITY::DOES_ENTITY_EXIST, e); }
    V pos(H e) const { return inv.call<V>(ENTITY::GET_ENTITY_COORDS, e, true); }
    V vel(H e) const { return inv.call<V>(ENTITY::GET_ENTITY_VELOCITY, e, -1); }
    void move(H e, V v) {
        if (is_finite(v))
            inv.call<void>(ENTITY::SET_ENTITY_VELOCITY, e, v);
    }
    bool driver(H e) { return inv.call<H>(VEHICLE::GET_PED_IN_VEHICLE_SEAT, e, -1) == ped; }
    bool valid_target(H e, bool person) {
        if (e == ped || e == player_veh || !live(e) || inv.call<bool>(ENTITY::IS_ENTITY_A_MISSION_ENTITY, e))
            return false;
        if (person)
            return !inv.call<bool>(PED::IS_PED_A_PLAYER, e) &&
                   !inv.call<bool>(PED::IS_PED_IN_ANY_VEHICLE, e, false, false, false) &&
                   !(group.valid() && inv.call<bool>(PED::IS_PED_GROUP_MEMBER, e, group, false));
        return true;
    }
    bool refresh() {
        auto p = inv.call<H>(PLAYER::PLAYER_PED_ID);
        if (!live(p) || inv.call<bool>(ENTITY::IS_ENTITY_DEAD, p))
            return false;
        if (p != ped) {
            cleanup(false);
            ped = p;
        }
        me_pos = pos(ped);
        if (!is_finite(me_pos))
            return false;
        player_veh = inv.call<H>(PED::GET_VEHICLE_PED_IS_USING, ped, false);
        if (!live(player_veh))
            player_veh = {};
        group = inv.call<H>(PED::GET_PED_GROUP_INDEX, ped);
        return true;
    }
    void collect(float radius) {
        near_all.clear();
        for (bool person : {true, false}) {
            alignas(16) uint64_t list[8]{};
            if (person)
                inv.call<void>(PED::GET_PED_NEARBY_PEDS, ped, &list[0], -1);
            else
                inv.call<void>(PED::GET_PED_NEARBY_VEHICLES, ped, &list[0]);
            H copy[64]{};
            auto count = copy_nearby(list[0], copy, 64);
            for (size_t i = 0; i < count; i++) {
                auto e = copy[i];
                if (e == ped || e == player_veh || !live(e))
                    continue;
                auto p = pos(e);
                float d = dist3(p, me_pos);
                if (!is_finite(p) || d > radius ||
                    !inv.call<bool>(person ? ENTITY::IS_ENTITY_A_PED : ENTITY::IS_ENTITY_A_VEHICLE, e))
                    continue;
                if (std::none_of(near_all.begin(), near_all.end(), [&](auto& x) { return x.entity == e; }))
                    near_all.push_back({e, p, d, person});
            }
        }
    }
    bool blast(const NearbyEntity& n, V center, float radius, float power, bool targeted = false) {
        auto w = profile_wave::radial(n.pos.x - center.x, n.pos.y - center.y,
                                      targeted ? 0.f : dist3(n.pos, center), radius, power);
        if (w.z <= 0)
            return false;
        PunchedEntry hit{n.entity, {w.x, w.y, w.z}, now};
        if (!n.person)
            hit.velocity = add(vel(n.entity), hit.velocity);
        if (!is_finite(hit.velocity) || !impact::strike(inv, ped, hit, n.person, targeted))
            return false;
        if (targeted && n.person) {
            std::erase_if(pushes, [&](auto& p) { return p.target == n.entity; });
            if (pushes.size() >= 16)
                pushes.erase(pushes.begin());
            pushes.push_back({n.entity, hit.velocity, n.pos, now});
        }
        return true;
    }
#include "combat.inl"

    void boost(float dt) {
        if (!player_veh.valid() || !driver(player_veh))
            return;
        V f = inv.call<V>(ENTITY::GET_ENTITY_FORWARD_VECTOR, player_veh), v = vel(player_veh);
        if (!is_finite(v) || !is_finite(f) || dist3(v, {}) >= cfg[Boost])
            return;
        v = add(v, f, 45.f * std::clamp(dt, 0.f, .1f));
        float speed = dist3(v, {});
        if (speed > cfg[Boost])
            v = scale(v, cfg[Boost] / speed);
        move(player_veh, v);
    }
    void area(bool wave) {
        const bool pulse = field && now >= nextField, burn = ignite && now >= nextFire;
        if (!wave && !pulse && !burn)
            return;
        if (pulse)
            nextField = now + .14;
        if (burn)
            nextFire = now + .25;
        int hits = 0;
        for (auto& n : near_all) {
            if (!valid_target(n.entity, n.person) || n.entity == held)
                continue;
            if (wave && n.dist <= cfg[Radius])
                hits += blast(n, me_pos, float(cfg[Radius]), float(cfg[Force]));
            else if (pulse && n.dist <= 6)
                blast(n, me_pos, 6, 12);
            if (burn && n.person &&
                inv.call<bool>(ENTITY::IS_ENTITY_TOUCHING_ENTITY, player_veh.valid() ? player_veh : ped,
                               n.entity) &&
                !inv.call<bool>(FIRE::IS_ENTITY_ON_FIRE, n.entity))
                inv.call<void>(FIRE::START_ENTITY_FIRE, n.entity, 0.f, 0, 0);
        }
        if (wave)
            toast("冲击波  ·  " + std::to_string(hits));
    }
#include "powers.inl"
};
} // namespace sp
