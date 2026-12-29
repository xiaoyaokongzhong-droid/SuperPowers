// All game calls run on the script tick, never on the HUD thread.
struct Aim {
    V from, dir;
    vise::game::World::RaycastHit hit;
    bool ok;
};
Aim aim(bool skipHeld = false) {
    auto c = inv.call<V>(CAMERA::GET_GAMEPLAY_CAM_COORD);
    auto r = inv.call<V>(CAMERA::GET_GAMEPLAY_CAM_ROT, 2);
    if (!is_finite(c) || !is_finite(r) || dist3(c, me_pos) > 25)
        return {};
    V dir = forward(r);
    const V end = add(c, dir, 250);
    auto world = vise::game::World(inv);
    auto res = world.raycast(c, end, -1, ped, 4);
    if (skipHeld && held.valid() && res && res->hit && res->entity == held) {
        // Start at the first hit so ignoring the held entity can't hit the caster behind it.
        res = world.raycast(res->coords, end, -1, held, 4);
    }
    if (!res || !is_finite(res->coords))
        return {};
    return {c, dir, *res, true};
}
bool can_move(H e) {
    if (!live(e))
        return false;
    bool person = inv.call<bool>(ENTITY::IS_ENTITY_A_PED, e);
    if (!valid_target(e, person) || inv.call<bool>(ENTITY::IS_ENTITY_ATTACHED, e))
        return false;
    if (person)
        return !impact::paired(inv, ped, e);
    return inv.call<bool>(ENTITY::IS_ENTITY_A_VEHICLE, e) || inv.call<bool>(ENTITY::IS_ENTITY_AN_OBJECT, e);
}
void loose(H e) {
    if (!live(e))
        return;
    inv.call<void>(ENTITY::SET_ENTITY_HAS_GRAVITY, e, true);
}
#include "fall.inl"
#include "soul.inl"
// Ragdoll can replace the animation velocity. Correct only missing forward momentum,
// for a short window after contact. Stop at rebounds or a change of target state.
void updatePushes() {
    std::erase_if(pushes, [&](PushState& p) {
        H e = p.target;
        const double age = now - p.started;
        if (age < 0 || age > .30 || !streetPed(e) || held == e)
            return true;
        bool rag = inv.call<bool>(PED::IS_PED_RAGDOLL, e);
        if (!rag && age < .09)
            return false;
        const V v = vel(e), delta = add(pos(e), p.origin, -1);
        const float speed = std::hypot(p.goal.x, p.goal.y);
        if (!is_finite(v) || !is_finite(delta) || speed < .01f)
            return true;
        V dir = {p.goal.x / speed, p.goal.y / speed, 0};
        float along = dir.x * v.x + dir.y * v.y, travel = dir.x * delta.x + dir.y * delta.y;
        char line[180];
        std::snprintf(line, sizeof(line), "Push: age=%.3f rag=%d forward=%.2f m/s travel=%.2f m impulses=%d",
                      age, int(rag), along, travel, p.impulses);
        trace(line);
        if (travel > 1.4f || travel < -.5f || along < -4.f || std::abs(v.z) > 7.f || age > .22 ||
            p.impulses >= 3)
            return true;
        float goal = std::min(speed, 30.f);
        if (along >= goal * .6f)
            return rag || age >= .16;
        if (!rag && p.impulses)
            return false;
        float magnitude = std::clamp((goal - std::max(0.f, along)) * 1.4f, 0.f, 30.f);
        V impulse = scale(dir, magnitude);
        impulse.z = p.impulses == 0 ? std::min(4.f, magnitude * .16f) : 0.f;
        inv.invoke_void(ENTITY::APPLY_FORCE_TO_ENTITY, e, 1, impulse, V{0, 0, .10f}, 0, false, true, true,
                        false, true);
        ++p.impulses;
        return false;
    });
}
void release() {
    pushes.clear();
    falls.clear();
    loose(held);
    held = {};
    for (auto f : floating)
        loose(f.target);
    floating.clear();
}
void grab() {
    if (held.valid()) {
        auto e = held;
        held = {};
        loose(e);
        if (can_move(e)) {
            auto dir = forward(inv.call<V>(CAMERA::GET_GAMEPLAY_CAM_ROT, 2));
            move(e, scale(dir, 45));
            toast("念力投掷");
        }
        return;
    }
    auto a = aim();
    H e = a.hit.entity;
    if (!a.ok || !a.hit.hit || !can_move(e)) {
        toast("没有可抓取目标");
        return;
    }
    if (inv.call<bool>(ENTITY::IS_ENTITY_A_PED, e)) {
        PunchedEntry kick{e, {0, 0, 2}, now};
        if (!impact::strike(inv, ped, kick, true))
            return;
    }
    held = e;
    std::erase_if(floating, [&](auto f) { return f.target == e; });
    inv.call<void>(PHYSICS::ACTIVATE_PHYSICS, e);
    inv.call<void>(ENTITY::SET_ENTITY_HAS_GRAVITY, e, false);
    toast("念力抓取  ·  再按投掷");
}
void update_hold() {
    std::erase_if(floating, [&](auto f) {
        if (now < f.expires && live(f.target))
            return false;
        loose(f.target);
        return true;
    });
    if (!held.valid())
        return;
    if (player_veh.valid() || !can_move(held) || dist3(me_pos, pos(held)) > 110) {
        loose(held);
        held = {};
        return;
    }
    V dir = forward(inv.call<V>(CAMERA::GET_GAMEPLAY_CAM_ROT, 2));
    V goal = add(me_pos, dir, 6);
    goal.z += 1.5f;
    V diff = add(goal, pos(held), -1);
    move(held, scale(diff, std::min(8.f, 36.f / std::max(.01f, dist3(diff, {})))));
}

#include "cannon.inl"
#include "airstrike.inl"

struct WarpState {
    bool pending = false;
    V to{}, from{};
    H carried{};
    double sent = 0;
} warp;
void updateWarp() {
    if (!warp.pending || now <= warp.sent)
        return;
    if (dist3(me_pos, warp.to) < 2.0f) {
        warp.pending = false;
        if (held.valid() && held == warp.carried && live(held)) {
            V destination = add(pos(held), add(me_pos, warp.from, -1));
            if (is_finite(destination))
                inv.invoke_void(ENTITY::SET_ENTITY_COORDS_NO_OFFSET, held, destination, false, false, false, -1.f);
        }
        toast("瞬间移动 · 已到达");
    } else if (now - warp.sent > .45) {
        warp.pending = false;
        toast("未到达落点，请换近处地面");
    }
}
void cast(int slot) {
    if (soul.phase != Possession::Idle) {
        updateSoul(true);
        return;
    }
    if (slot == Barrage) {
        if (now < airstrike.cooldown) {
            toast("空袭冷却 · " + std::to_string(int(std::ceil(airstrike.cooldown - now))) + " s");
            return;
        }
        if (airstrike.next < airstrikePoints) {
            toast("空袭 · 等待战机就位");
            return;
        }
    }
    Aim a = aim(true);
    if (!a.ok) {
        toast("视线检测失败");
        return;
    }
    if (slot == ThrowCar) {
        start_cannon(a);
        return;
    }
    if (!a.hit.hit) {
        toast("未瞄准目标");
        return;
    }
    auto at = a.hit.coords;
    H e = a.hit.entity;
    if (slot == Soul) {
        startSoul(e);
        return;
    }
    if (slot == Warp) {
        if (live(e) &&
            (inv.call<bool>(ENTITY::IS_ENTITY_A_PED, e) || inv.call<bool>(ENTITY::IS_ENTITY_A_VEHICLE, e))) {
            toast("请瞄准脚下的地面");
            return;
        }
        V normal = a.hit.normal;
        if (!is_finite(normal) || normal.z < .58f || live(e)) {
            V probe = at;
            probe.z += 1.5f;
            auto ground = vise::game::World(inv).ground_z_and_normal(probe);
            if (!ground || !std::isfinite(ground->z) || !is_finite(ground->normal) || ground->normal.z < .58f ||
                std::abs(ground->z - at.z) > .75f) {
                toast("请选择平坦地面");
                return;
            }
            at.z = ground->z;
        }
        at.z += 1.f;
        if (dist3(me_pos, at) < 2.f) {
            toast("落点太近");
            return;
        }
        inv.call<void>(STREAMING::REQUEST_COLLISION_AT_COORD, at);
        if (!inv.invoke_void(ENTITY::SET_ENTITY_COORDS_NO_OFFSET, ped, at, false, false, false, -1.f)) {
            toast("瞬移请求失败");
            return;
        }
        warp = {true, at, me_pos, held, now};
        toast("瞬间移动 · 确认落点中");
        return;
    } else if (slot == Blast || slot == Barrage) {
        if (dist3(at, me_pos) < (slot == Barrage ? 15 : 10)) {
            toast("距离太近");
            return;
        }
        if (slot == Blast) {
            int style = cfg[BlastStyle];
            at.z += cfg[BlastHeight] * .01f;
            bool ok = inv.invoke_void(FIRE::ADD_EXPLOSION, at, blastTags[style], cfg[BlastScale] * .01f,
                                      cfg[BlastSound] != 0, false, cfg[BlastShake] * .01f);
            if (ok)
                toast(std::string("定点爆破 · ") + blastNames[style]);
            else
                toast("定点爆破请求失败");
            return;
        }
        startAirstrike(at);
        return;
    } else {
        if (!can_move(e)) {
            toast("没有可用目标");
            return;
        }
        std::erase_if(floating, [&](auto i) {
            if (i.target != e)
                return false;
            loose(e);
            return true;
        });
        std::erase_if(pushes, [&](auto& p) { return p.target == e; });
        bool person = inv.call<bool>(ENTITY::IS_ENTITY_A_PED, e);
        {
            if (slot == Fall) {
                if (!person)
                    toast("请瞄准行人");
                else
                    startFall(e);
                return;
            }
            if (slot == Push && person) {
                // A single-target version of the radial wave with no distance attenuation.
                auto atPed = pos(e);
                if (!is_finite(atPed) || !streetPed(e)) {
                    toast("没有可用的行人目标");
                    return;
                }
                std::erase_if(falls, [&](auto& f) { return f.target == e; });
                V center = me_pos;
                center.z = atPed.z;
                float distance = dist3(atPed, center);
                if (distance < .05f) {
                    toast("目标太近");
                    return;
                }
                if (blast({e, atPed, distance, true}, center, float(cfg[Radius]), float(cfg[Force]), true)) {
                    trace("Push: single target shockwave");
                    toast("念力冲击");
                } else
                    toast("目标暂时无法推动");
                return;
            }
            V velocity = slot == Push ? scale(a.dir, 35) : V{0, 0, 6};
            PunchedEntry kick{e, velocity, now};
            if (!impact::strike(inv, ped, kick, person))
                return;
            if (slot == Gravity) {
                floating.push_back({e, now + 4});
                inv.call<void>(ENTITY::SET_ENTITY_HAS_GRAVITY, e, false);
            }
        }
    }
    toast(names[slot]);
}
void cleanup(bool returnHome = true) {
    if (returnHome) updateSoul(true);
    warp = {};
    stopAirstrike();
    release();
    end_cannon();
    field = ignite = false;
    punched.clear();
    punch_cars.clear();
    punch_hp.clear();
    punch_contacts.clear();
    near_all.clear();
    last_shot_at = -100;
}
