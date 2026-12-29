// Adapted from VISE sandbox_toys.cpp and the Profile A patch.
void combat(bool modifier) {
    if (cfg[Punch] && inv.call<bool>(PED::IS_PED_SHOOTING, ped)) {
        last_shot_at = now;
    }
    for (std::size_t i = 0u; i < punched.size();) {
        PunchedEntry& p = punched[i];
        const double age = now - p.hit_at;
        const bool done = !cfg[Punch] || age < 0.0 ||
                          age > (p.limit_roll ? 1.2
                                 : p.vehicle  ? 0.45
                                              : 0.2) ||
                          !live(p.entity);
        if (!done && p.limit_roll) {
            const auto pos = inv.call<vise::Vec3>(ENTITY::GET_ENTITY_COORDS, p.entity, true);
            const auto vel = inv.call<vise::Vec3>(ENTITY::GET_ENTITY_VELOCITY, p.entity, int32_t(-1));
            const auto driver =
                inv.call<vise::NativeHandle>(VEHICLE::GET_PED_IN_VEHICLE_SEAT, p.entity, int32_t(-1));
            const float dx = p.velocity.x / impact::kick_speed, dy = p.velocity.y / impact::kick_speed;
            const float along = vel.x * dx + vel.y * dy, side = vel.x * dy - vel.y * dx;
            if (!vise::game::is_finite(pos) || !vise::game::is_finite(vel) || driver.valid() || along < 0.1f ||
                along > impact::kick_speed + 1 || std::abs(side) > 1.5f)
                p.limit_roll = false;
            else {
                const float travel = (pos.x - p.start.x) * dx + (pos.y - p.start.y) * dy;
                const float trim = impact::trim_roll(travel, along, side, age, cfg[Roll] * .01f);
                if (trim > 0)
                    inv.call<void>(ENTITY::SET_ENTITY_VELOCITY, p.entity,
                                   vise::Vec3{vel.x - trim * dx, vel.y - trim * dy, vel.z});
            }
        }
        if (!done)
            impact::follow(inv, ped, p, age);
        if (done) {
            p = punched.back();
            punched.pop_back();
        } else {
            ++i;
        }
    }
    if (!cfg[Punch]) {
        punch_hp.clear();
        punch_contacts.clear();
        punch_cars.clear();
    } else {
        const bool armed = !player_veh.valid() && now - last_shot_at > 0.1 && modifier;
        const bool in_melee = armed && inv.call<bool>(PED::IS_PED_IN_MELEE_COMBAT, ped);
        const auto melee_target =
            armed ? inv.call<vise::NativeHandle>(PED::GET_MELEE_TARGET_FOR_PED, ped) : vise::NativeHandle{};
        if (!armed)
            punch_contacts.clear();
        std::erase_if(punch_contacts, [&](const auto& contact) { return contact.deadline < now; });
        impact::HealthSamples seen;
        std::vector<PunchCarSample> cars;
        for (const NearbyEntity& n : near_all) {
            if (n.dist > 6.0f) {
                continue;
            }
            const int32_t hp = inv.call<int32_t>(ENTITY::GET_ENTITY_HEALTH, n.entity);

            const bool is_ped = inv.call<bool>(ENTITY::IS_ENTITY_A_PED, n.entity);
            auto pending = std::find_if(punch_contacts.begin(), punch_contacts.end(),
                                        [&](const auto& hit) { return same_ent(hit.entity, n.entity); });
            const bool by_me =
                inv.call<bool>(ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY, n.entity, ped, true, false);
            const bool hp_loss = impact::observe(punch_hp, seen, n.entity, hp, armed, by_me);
            const bool is_target = melee_target.valid() && same_ent(melee_target, n.entity);
            const bool shot = now - last_shot_at <= 0.5;
            if (!is_ped) {
                const auto body = inv.call<float>(VEHICLE::GET_VEHICLE_BODY_HEALTH, n.entity);
                cars.push_back({n.entity, body, by_me});
                if (!armed || shot)
                    continue;
                const auto& prev = punch_cars;
                auto it = std::find_if(prev.begin(), prev.end(),
                                       [&](auto& x) { return same_ent(x.entity, n.entity); });
                if (it == prev.end())
                    continue;
                const bool touch = inv.call<bool>(ENTITY::IS_ENTITY_TOUCHING_ENTITY, ped, n.entity);
                if (!impact::car_contact(*it, cars.back(), hp_loss, in_melee || is_target, touch, shot))
                    continue;
            } else {
                double deadline = pending == punch_contacts.end() ? -1 : pending->deadline;
                const bool damageEdge = armed && !shot && in_melee && is_target &&
                                        impact::fresh_melee_damage(punch_hp, n.entity, by_me);
                const bool matchedHealth = impact::ped_contact(
                    armed, shot, hp_loss, by_me && (in_melee || is_target || n.dist < 3.f), now, deadline);
                if (pending != punch_contacts.end()) {
                    if (deadline < now)
                        punch_contacts.erase(pending);
                    else
                        pending->deadline = deadline;
                } else if (deadline >= now) {
                    punch_contacts.push_back({n.entity, deadline});
                }
                if (!matchedHealth && !damageEdge)
                    continue;
            }
            bool already = false;
            for (const PunchedEntry& pe : punched) {
                if (same_ent(pe.entity, n.entity)) {
                    already = true;
                    break;
                }
            }
            if (already || !valid_target(n.entity, is_ped))
                continue;
            {
                float dx = n.pos.x - me_pos.x;
                float dy = n.pos.y - me_pos.y;
                const float l = std::hypot(dx, dy);
                if (l < 0.05f) {
                    dx = 0.0f;
                    dy = 1.0f;
                } else {
                    dx /= l;
                    dy /= l;
                }
                PunchedEntry hit{
                    n.entity,
                    {dx * float(cfg[Speed]), dy * float(cfg[Speed]), float(cfg[Speed]) * (cfg[Lift] * .01f)},
                    now};
                if (!is_ped) {
                    auto old = inv.call<vise::Vec3>(ENTITY::GET_ENTITY_VELOCITY, n.entity, int32_t(-1));
                    if (!vise::game::is_finite(old))
                        continue;
                    hit.vehicle = true;
                    hit.start = n.pos;
                    hit.limit_roll =
                        std::hypot(old.x, old.y) < 0.5f &&
                        !inv.call<vise::NativeHandle>(VEHICLE::GET_PED_IN_VEHICLE_SEAT, n.entity, int32_t(-1))
                             .valid();
                    hit.velocity = {dx * impact::kick_speed, dy * impact::kick_speed, old.z};
                    if (!hit.limit_roll) {
                        hit.velocity.x += old.x;
                        hit.velocity.y += old.y;
                    }
                }
                if (!impact::strike(inv, ped, hit, is_ped))
                    continue;
                if (!is_ped) {
                    const auto crash = cfg[Damage] ? impact::crash_damage(inv, n.entity, me_pos,
                                                                          float(cfg[Speed]), cfg[Damage] * .01f)
                                                   : impact::Crash{};
                    if (crash.panel >= 0) {
                        cars.back().body = crash.body;
                        char msg[144]{};
                        std::snprintf(msg, sizeof(msg),
                                      "Punch: vehicle kick panel=%d requested_body=%.3f severe=%d", crash.panel,
                                      crash.body, int(crash.severe));
                        trace(msg);
                    } else
                        trace("Punch: vehicle kick (physics only)");
                }
                inv.call<void>(ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY, n.entity);
                punched.push_back(hit);
                trace(hit.await_handoff ? "Punch: contact launch, requested ragdoll" : "Punch: contact launch");
            }
            if (cfg[Wave]) {
                for (const NearbyEntity& other : near_all) {
                    if (same_ent(other.entity, n.entity) || dist3(other.pos, n.pos) > float(cfg[Range]) ||
                        !valid_target(other.entity, other.person)) {
                        continue;
                    }
                    const bool car = !inv.call<bool>(ENTITY::IS_ENTITY_A_PED, other.entity);
                    const float power = car ? std::clamp(float(cfg[Speed]) * 0.4f, 6.f, 16.f)
                                            : std::clamp(float(cfg[Speed]) * 0.7f, 8.f, 32.f);
                    if (blast(other, n.pos, float(cfg[Range]), power))
                        trace(car ? "Wave: car" : "Wave: ped");
                }
            }
        }
        punch_hp.swap(seen);
        punch_cars.swap(cars);
    }
}
