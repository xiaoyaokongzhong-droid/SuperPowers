#undef NDEBUG
#include "impact.hpp"
#include "radial.hpp"
#include <cassert>
#include <iostream>
#include <tuple>
using namespace sp;
using namespace vise::natives;
struct Fake {
    mutable int requests = 0, launches = 0, activates = 0;
    bool rag = false, grab = false, seated = false, player = false;
    uint32_t pop = 4;
    vise::Vec3 velocity{};
    template <class T, class... Args> T call(uint64_t id, [[maybe_unused]] Args... args) const {
        if constexpr (std::is_same_v<T, void>) {
            if (id == ENTITY::SET_ENTITY_VELOCITY) {
                ++launches;
                if constexpr (std::is_same_v<std::tuple<Args...>, std::tuple<vise::NativeHandle, vise::Vec3>>) {
                    auto v = std::get<1>(std::make_tuple(args...));
                    assert(v.x == 30 && v.y == 0 && v.z == 12);
                } else
                    assert(false);
            } else if (id == PHYSICS::ACTIVATE_PHYSICS)
                ++activates;
            else
                assert(id == PED::SET_PED_CAN_RAGDOLL);
            return;
        } else if constexpr (std::is_same_v<T, vise::Vec3>) {
            assert(id == ENTITY::GET_ENTITY_VELOCITY);
            return velocity;
        } else {
            if (id == PED::_REQUEST_RAGDOLL_FOR_PED) {
                ++requests;
                if constexpr (std::is_same_v<std::tuple<Args...>,
                                             std::tuple<vise::NativeHandle, vise::game::RagdollParams*>>) {
                    auto p = std::get<1>(std::make_tuple(args...));
                    assert(p->type_hash == 0x4349E22B && p->min_time_ms <= p->max_time_ms);
                } else
                    assert(false);
                return true;
            }
            if (id == PED::IS_PED_RAGDOLL)
                return rag;
            if (id == PED::GET_PED_IS_GRAPPLING)
                return grab;
            if (id == PED::IS_PED_A_PLAYER)
                return player;
            if (id == PED::IS_PED_IN_ANY_VEHICLE)
                return seated;
            if (id == ENTITY::GET_ENTITY_POPULATION_TYPE)
                return static_cast<T>(pop);
            return T{};
        }
    }
};
struct CrashSim {
    mutable float body = 1, engine = 1;
    mutable int smashed = -1, broken = -1, opened = -1;
    bool car = true, two = false, intact = true;
    vise::Vec3 local{};
    template <class T> T call(uint64_t id, uint64_t model) const {
        assert(id == VEHICLE::IS_THIS_MODEL_A_CAR && model == 1);
        return car;
    }
    template <class T, class... A> T call(uint64_t id, vise::NativeHandle, [[maybe_unused]] A... a) const {
        if constexpr (std::is_same_v<T, void>) {
            auto value = std::get<0>(std::make_tuple(a...));
            if (id == VEHICLE::SET_VEHICLE_BODY_HEALTH)
                body = float(value);
            else if (id == VEHICLE::SET_VEHICLE_ENGINE_HEALTH)
                engine = float(value);
            else if (id == VEHICLE::SMASH_VEHICLE_WINDOW)
                smashed = int(value);
            else if (id == VEHICLE::SET_VEHICLE_DOOR_OPEN)
                opened = int(value);
            else if (id == VEHICLE::SET_VEHICLE_DOOR_BROKEN)
                broken = int(value);
            else
                assert(false);
        } else if constexpr (std::is_same_v<T, vise::Vec3>) {
            assert(id == ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS);
            return local;
        } else {
            if (id == ENTITY::GET_ENTITY_MODEL)
                return 1;
            if (id == VEHICLE::GET_VEHICLE_BODY_HEALTH)
                return T(body);
            if (id == VEHICLE::GET_VEHICLE_ENGINE_HEALTH)
                return T(engine);
            if (id == VEHICLE::IS_VEHICLE_WINDOW_INTACT)
                return intact;
            if (id == VEHICLE::IS_VEHICLE_DOOR_DAMAGED)
                return false;
            if constexpr (sizeof...(a) == 1)
                if (id == VEHICLE::_DOES_VEHICLE_HAVE_DOOR) {
                    auto i = std::get<0>(std::make_tuple(a...));
                    return !(two && (i == 2 || i == 3));
                }
            assert(false);
            return {};
        }
    }
};
int main() {
    auto hit = [](CrashSim& c, float speed = 30.f) { return impact::crash_damage(c, {2, 0}, {}, speed); };
    auto eq = [](float a, float b) { return std::abs(a - b) < 1e-5f; };
    CrashSim front;
    front.local.y = 2.5f;
    hit(front);
    assert(eq(front.body, .78f) && eq(front.engine, .88f) && front.opened == 4 && front.smashed < 0);
    hit(front);
    assert(eq(front.body, .56f) && front.broken == 4);
    CrashSim rear;
    rear.local.y = -3;
    hit(rear);
    assert(rear.opened == 5 && eq(rear.engine, .97f));
    for (int i = 0; i < 4; i++) {
        CrashSim side;
        side.local = {(i & 1) ? 1.5f : -1.5f, i < 2 ? .5f : -.5f, 0};
        hit(side);
        assert(side.smashed == i && side.opened < 0 && eq(side.engine, .96f));
    }
    CrashSim coupe;
    coupe.local = {-1.5f, -.5f, 0};
    coupe.two = true;
    hit(coupe, 100);
    assert(coupe.smashed == 0 && coupe.broken == 0 && eq(coupe.body, .56f));
    CrashSim bike;
    bike.car = false;
    hit(bike);
    assert(bike.body == 1 && bike.engine == 1 && bike.smashed < 0);
    CrashSim weak;
    weak.body = .02f;
    weak.engine = .01f;
    weak.intact = false;
    hit(weak);
    assert(weak.body == 0 && weak.engine == 0 && weak.smashed < 0);
    assert(impact::crash_plan(1000, 30, {}).panel < 0);
    std::cout << "PASS: front/rear, four sides, two-door fallback, repeated impacts, damage limits, non-car "
                 "exclusion\n";
    static_assert(impact::wave_radius == 6.f);
    assert(profile_wave::radial(6, 0, 6, impact::wave_radius, 20).x > 0);
    assert(profile_wave::radial(6.01f, 0, 6.01f, impact::wave_radius, 20).x == 0);
    std::cout << "PASS: punch and wave enabled, manual off, 6m boundary\n";
    for (float d : {1.f, 7.5f, 15.f})
        for (float s : {5.f, 40.f, 150.f})
            for (int i = 0; i < 16; i++) {
                float x = std::cos(i * 0.39269908f) * d, y = std::sin(i * 0.39269908f) * d;
                auto w = profile_wave::radial(x, y, d, 15.f, s);
                float speed = std::hypot(w.x, w.y);
                assert(w.x * x + w.y * y > 0 && std::abs(w.x * y - w.y * x) < 0.001f);
                assert(std::abs(speed - s * (1 - d / 30.f)) < 0.001f && w.z <= 2.5f && w.z <= 0.06001f * speed);
            }
    assert(profile_wave::radial(0, 0, 0, 15, 40).z == 0 && profile_wave::radial(16, 0, 16, 15, 40).x == 0);
    std::cout << "PASS: wave radial direction, attenuation, lift ceiling, center and radius boundary\n";
    PunchCarSample a{{7, 0}, 1000, false}, b = a;
    assert(!impact::car_contact(a, b, false, true, true, false));
    b.attributed = true;
    assert(impact::car_contact(a, b, false, false, false, false));
    assert(!impact::car_contact(a, b, false, false, false, true));
    assert(!impact::car_contact(b, b, false, true, true, false));
    b.attributed = false;
    b.body = 990;
    assert(impact::car_contact(a, b, false, true, true, false));
    assert(!impact::car_contact(a, b, false, false, true, false));
    assert(impact::trim_roll(5, -1, 0, .5) == 0 && impact::trim_roll(5, 6, 3, .5) == 0);
    for (int fps : {16, 30, 60, 120})
        for (float friction : {0.f, 2.f, 6.f}) {
            float s = impact::kick_speed, d = 0;
            for (int i = 1; i <= fps * 2; i++) {
                d += s / fps;
                s = std::max(0.f, s - friction / fps);
                s -= impact::trim_roll(d, s, 0, i / double(fps));
            }
            assert(d >= 4.f && d <= 5.f);
            std::cout << d << " ";
        }
    std::cout << "PASS: kick, no stale hit, shot exclusion, simple roll model\n";
    const vise::NativeHandle me{1, 0};
    const PunchedEntry start{{2, 0}, {30, 0, 12}, 1.0};
    double deadline = -1;
    assert(!impact::ped_contact(true, false, true, false, 1.0, deadline));
    assert(impact::ped_contact(true, false, false, true, 1.04, deadline));
    assert(!impact::ped_contact(true, false, false, true, 1.05, deadline));
    assert(!impact::ped_contact(false, false, true, false, 2.0, deadline));
    assert(!impact::ped_contact(true, false, false, true, 2.05, deadline));
    assert(!impact::ped_contact(true, false, true, false, 3.0, deadline));
    assert(!impact::ped_contact(true, false, false, true, 3.2, deadline));
    impact::HealthSamples prev, next;
    assert(!impact::fresh_melee_damage(prev, start.entity, true));
    assert(!impact::observe(prev, next, start.entity, 100, false));
    assert(impact::fresh_melee_damage(next, start.entity, true));
    next.clear();
    auto tick = [&](int hp, bool hold) {
        next.clear();
        bool trigger = impact::observe(prev, next, start.entity, hp, hold);
        prev.swap(next);
        return trigger;
    };
    assert(!tick(100, true)); // new target
    assert(!tick(90, false)); // normal hit
    assert(!tick(90, true));  // late press
    assert(tick(80, true));   // powered hit
    assert(!tick(80, true));  // no repeated damage
    assert(!tick(70, false)); // released
    assert(!tick(75, true));  // healing
    assert(tick(65, true));
    std::cout << "PASS: normal hit, late press, powered hit, release, healing, re-arm\n";
    for (double delay : {0.025, 0.05, 0.09, 0.13, 0.50, 1.25}) {
        Fake inv;
        auto p = start;
        assert(impact::strike(inv, me, p, true));
        assert(inv.launches == 1 && inv.requests == 1);
        impact::follow(inv, me, p, 0.01);
        assert(inv.launches == 1);
        inv.rag = true;
        impact::follow(inv, me, p, delay);
        impact::follow(inv, me, p, delay + 0.005);
        assert(inv.launches == (delay <= 0.1 ? 2 : 1));
    }
    for (float vx : {-12.f, 20.f, 30.f}) {
        Fake inv;
        auto p = start;
        impact::strike(inv, me, p, true);
        inv.rag = true;
        inv.velocity.x = vx;
        impact::follow(inv, me, p, 0.033);
        assert(inv.launches == 1);
    }
    for (int i = 0; i < 3; ++i) {
        Fake inv;
        auto p = start;
        inv.player = i == 0;
        inv.grab = i == 1;
        inv.seated = i == 2;
        assert(!impact::strike(inv, me, p, true));
        assert(!inv.launches && !inv.requests);
    }
    Fake mission;
    mission.pop = 7;
    auto p = start;
    impact::strike(mission, me, p, true);
    assert(!mission.requests);
    Fake car;
    impact::strike(car, me, p, false);
    assert(car.activates == 1 && car.launches == 1 && !car.requests);
    std::cout << "PASS: contact tick, single handoff, late ragdoll, existing velocity, rebound, grapple, "
                 "vehicle and player guards\n";
}
