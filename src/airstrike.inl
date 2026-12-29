// Game-thread only. Schedule impact effects only after a successful shot request.
struct Airstrike {
    struct Impact { V pos{}; bool valid = false; };
    std::array<Impact, airstrikePoints> points{};
    size_t next = airstrikePoints;
    V target{};
    uint32_t scatter = 1;
    static constexpr int burstSize = 27, roundLimit = 3 * burstSize;
    struct CannonHit { V point; double due; };
    std::vector<CannonHit> hits;
    int rounds = 0;
    double nextRound = 0;
    float randomUnit() {
        scatter = scatter * 1664525u + 1013904223u;
        return float(scatter >> 8) / 16777216.f;
    }
    double nextImpact = 0, cooldown = 0;
} airstrike;

struct Flyby {
    enum Phase { Idle, Loading, Finding, Flying, Removing } phase = Idle;
    // Hauners P-996 LAZER, VISE 0.9.9 build 1.0.2.1 military catalog.
    static constexpr uint64_t model = 0x6C0088BE0B1440A1ULL;
    static constexpr uint64_t pilotModel = 0x4C7734F50820B5A9ULL; // s_m_x_aa_airplanepilot_00
    static constexpr uint64_t createPed = 0x5649534550454431ULL; // VISE::_CREATE_PED
    V spawn{}, origin{}, direction{};
    static constexpr float speed = 100.f, entry = -320.f, exit = 480.f;
    float along = entry;
    bool strafe = false;
    bool departing = false, corrected = false;
    // A descending tangent into a level firing run and a climbing break to the right.
    V path(float d) const {
        const float approach = std::clamp(d + 65.f, -280.f, 0.f);
        const float climb = std::max(0.f, d - 12.f);
        V p = add(origin, direction, d);
        p.z += .0014f * approach * approach + .00063f * climb * climb;
        return add(p, {direction.y, -direction.x, 0}, (strafe ? -.00052f : .00052f) * climb * climb);
    }
    H entity{}, pilot{};
    V pilotSpawn{};
    double pilotDeadline = 0, nextPilotPoll = 0;
    bool pilotQueued = false;
    double lastTick = 0, deadline = 0, nextPoll = 0, nextEngineCheck = 0;
    bool cancelled = false, modelReady = false;
} flyby, bomber;

bool ownsFlyby(H jet) {
    return live(jet) && inv.call<uint64_t>(ENTITY::GET_ENTITY_MODEL, jet) == Flyby::model;
}
H findFlybyPilot(Flyby& f) {
    alignas(16) H candidate{};
    if (!inv.call<bool>(PED::GET_CLOSEST_PED, f.pilotSpawn, 2.5f, true, true, &candidate,
                        false, false, false, false) ||
        candidate == ped || (!f.strafe && candidate == flyby.pilot) || !live(candidate) ||
        inv.call<uint64_t>(ENTITY::GET_ENTITY_MODEL, candidate) != Flyby::pilotModel)
        return {};
    return candidate;
}
void finishFlybyPilot(Flyby& f) {
    if (live(f.pilot) && inv.call<uint64_t>(ENTITY::GET_ENTITY_MODEL, f.pilot) == Flyby::pilotModel) {
        alignas(16) H ref = f.pilot;
        inv.invoke_void(PED::DELETE_PED, &ref);
        if (live(f.pilot)) {
            ref = f.pilot;
            inv.invoke_void(ENTITY::SET_PED_AS_NO_LONGER_NEEDED, &ref);
        }
    }
    f.pilot = {};
    inv.call<void>(STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED, Flyby::pilotModel);
}
void updateFlybyPilot(Flyby& f) {
    if (!f.pilotDeadline || now < f.nextPilotPoll)
        return;
    f.nextPilotPoll = now + .10;
    if (f.pilot.valid()) {
        if (inv.call<H>(VEHICLE::GET_PED_IN_VEHICLE_SEAT, f.entity, -1) == f.pilot) {
            trace("Airstrike: pilot in the cockpit");
            f.pilotDeadline = 0;
            inv.call<void>(STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED, Flyby::pilotModel);
            return;
        }
    } else if (f.pilotQueued) {
        f.pilot = findFlybyPilot(f);
        if (f.pilot.valid()) {
            inv.call<void>(ENTITY::SET_ENTITY_AS_MISSION_ENTITY, f.pilot, true, true);
            inv.call<void>(PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS, f.pilot, true);
            inv.call<void>(PED::SET_PED_INTO_VEHICLE, f.pilot, f.entity, -1);
        }
    } else if (inv.call<bool>(STREAMING::HAS_MODEL_LOADED, Flyby::pilotModel)) {
        if (findFlybyPilot(f).valid()) {
            trace("Airstrike: pilot spawn occupied; continuing scripted flyby");
            f.pilotDeadline = 0;
            return;
        }
        const float heading = std::atan2(-f.direction.x, f.direction.y);
        f.pilotQueued = inv.try_call<int>(Flyby::createPed, Flyby::pilotModel, f.pilotSpawn, heading).value_or(0) == 1;
    }
    if (now >= f.pilotDeadline) {
        trace("Airstrike: pilot unavailable; continuing scripted flyby");
        finishFlybyPilot(f);
        f.pilotDeadline = 0;
    }
}
void clearFlyby(Flyby& f) {
    finishFlybyPilot(f);
    inv.call<void>(STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED, Flyby::model);
    if (!f.strafe || !f.departing)
        airstrike.next = airstrikePoints;
    f = {};
}
void stopFlyby(Flyby& f) {
    if (f.phase == Flyby::Idle)
        return;
    if (f.phase == Flyby::Finding) {
        f.cancelled = true; // The queued request may still return an entity.
        return;
    }
    if (f.phase == Flyby::Removing && now < f.nextPoll)
        return;
    if (f.phase == Flyby::Loading || !ownsFlyby(f.entity)) {
        if (f.phase == Flyby::Removing)
            trace("Airstrike: deferred removal confirmed");
        clearFlyby(f);
        return;
    }

    const H jet = f.entity;
    if (f.phase != Flyby::Removing) {
        finishFlybyPilot(f);
        inv.call<void>(ENTITY::SET_ENTITY_VISIBLE, jet, false);
        inv.call<void>(VEHICLE::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED, jet, false);
        inv.call<void>(VEHICLE::SET_VEHICLE_ENGINE_ON, jet, false, true, true);
        f.phase = Flyby::Removing;
        f.deadline = now + 1.;
        trace("Airstrike: retiring LAZER");
    }
    alignas(16) H ref = jet;
    inv.invoke_void(ENTITY::SET_ENTITY_AS_MISSION_ENTITY, jet, true, true);
    inv.invoke_void(VEHICLE::DELETE_VEHICLE, &ref);
    if (!ownsFlyby(jet)) {
        trace("Airstrike: removal confirmed");
        clearFlyby(f);
        return;
    }
    inv.call<void>(ENTITY::_DELETE_ENTITY_DEFERRED, jet);
    if (now >= f.deadline) {
        // Release the hidden, muted jet to game streaming even if deletion never confirms.
        ref = jet;
        inv.invoke_void(ENTITY::SET_VEHICLE_AS_NO_LONGER_NEEDED, &ref);
        trace("Airstrike: removal timed out; released aircraft to streaming");
        clearFlyby(f);
        return;
    }
    f.nextPoll = now + .25;
}
void stopAirstrike() {
    airstrike.hits.clear();
    airstrike.next = airstrikePoints;
    stopFlyby(flyby);
    stopFlyby(bomber);
}

bool startFlyby(Flyby& f, V at, V direction, bool strafe) {
    if (f.phase != Flyby::Idle) {
        toast("空袭 · 上一架战机正在撤离");
        return false;
    }
    if (!inv.call<bool>(STREAMING::IS_MODEL_VALID, Flyby::model)) {
        toast("空袭取消 · 战机模型不可用");
        return false;
    }
    const vise::game::World world(inv);
    const V side{direction.y, -direction.x, 0.f};
    V from = at;
    const float baseHeight = std::max(me_pos.z, at.z);
    bool routed = false;
    for (float height : {34.f, 48.f, 62.f}) {
        from.z = baseHeight + height;
        // Query map geometry only. An unavailable ray is not proof of an obstacle.
        auto path = world.raycast(add(from, direction, -105.f), add(from, direction, 90.f), 1, ped, 4);
        if (path && !path->hit) {
            routed = true;
            break;
        }
        if (!path && height == 62.f) {
            trace("Airstrike: sky query unavailable; using elevated collisionless pass");
            routed = true;
        }
    }
    if (!routed) {
        toast("空袭取消 · 航线有障碍");
        return false;
    }
    // Spawn on streamed ground close to the player. The create queue gives no
    // handle, and an airborne request can be unresolved or outside the vehicle query.
    V spawn{};
    bool staged = false;
    for (float offset : {0.f, 9.f, -9.f}) {
        auto probe = add(add(me_pos, direction, -15.f), side, offset);
        probe.z += 5.f;
        auto z = world.get_ground_z(probe);
        if (z && std::isfinite(*z) && std::abs(*z - me_pos.z) < 5.f) {
            spawn = {probe.x, probe.y, *z + 1.5f};
            staged = true;
            break;
        }
    }
    if (!staged) {
        toast("空袭取消 · 附近没有可用的战机生成点");
        return false;
    }
    f.strafe = strafe;
    f.spawn = spawn;
    f.pilotSpawn = add(spawn, side, 4.f);
    if (const auto z = world.get_ground_z(add(f.pilotSpawn, {0, 0, 4.f})); z && std::isfinite(*z)) {
        f.pilotSpawn.z = *z + .25f;
        if (inv.call<bool>(STREAMING::IS_MODEL_VALID, Flyby::pilotModel))
            inv.call<void>(STREAMING::REQUEST_MODEL, Flyby::pilotModel);
    }
    f.origin = from;
    f.direction = direction;
    const float targetRange = std::hypot(at.x - me_pos.x, at.y - me_pos.y);
    f.along = std::min(Flyby::entry, -targetRange - 140.f);
    f.phase = Flyby::Loading;
    f.deadline = now + 5.;
    f.nextPoll = now + .15;
    inv.call<void>(STREAMING::REQUEST_COLLISION_AT_COORD, spawn);
    inv.call<void>(STREAMING::REQUEST_MODEL, Flyby::model);
    trace("Airstrike: requesting LAZER model for near-ground spawn");
    return true;
}
H findFlyby(Flyby& f) {
    const auto matches = [&](H e) {
        if ((!f.strafe && e == flyby.entity) || !ownsFlyby(e))
            return false;
        const V p = pos(e);
        return is_finite(p) && std::hypot(p.x - f.spawn.x, p.y - f.spawn.y) <= 7.f &&
               std::abs(p.z - f.spawn.z) <= 6.f;
    };
    alignas(16) uint64_t list[8]{};
    inv.call<void>(PED::GET_PED_NEARBY_VEHICLES, ped, &list[0]);
    std::array<H, 64> nearby{};
    const size_t count = copy_nearby(list[0], nearby.data(), nearby.size());
    for (size_t i = 0; i < count; ++i)
        if (matches(nearby[i]))
            return nearby[i];
    for (int flags : {0, 71}) {
        H e = inv.call<H>(VEHICLE::GET_CLOSEST_VEHICLE, f.spawn, 8.f, Flyby::model, flags);
        if (matches(e))
            return e;
    }
    return {};
}
void fireStrafeRound(const Flyby& f, V aircraft) {
    // Sweep near to far in three bursts. Keep the lateral spread inside a 10 m disk.
    const float forwardOffset = -9.f + 18.f * (float(airstrike.rounds) + airstrike.randomUnit()) / Airstrike::roundLimit;
    const float width = std::sqrt(100.f - forwardOffset * forwardOffset);
    const V side{f.direction.y, -f.direction.x, 0};
    V ground = add(add(airstrike.target, f.direction, forwardOffset), side,
                   (2.f * airstrike.randomUnit() - 1.f) * width);
    ++airstrike.rounds;

    auto z = vise::game::World(inv).get_ground_z(add(ground, {0, 0, 5.f}));
    if (!z || !std::isfinite(*z) || std::abs(*z - ground.z) > 5.f)
        return;
    ground.z = *z;
    if (dist3(ground, me_pos) < 7.f)
        return;
    constexpr uint32_t combatMG = 0xD1882243u;
    const V muzzle = add(add(aircraft, f.direction, 3.f), {0, 0, -2.5f});
    if (!inv.invoke_void(MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS, muzzle, ground, 22, true,
                         combatMG, H{}, true, 550.f, false)) {
        trace("Airstrike: MG unavailable, continuing to second pass");
        airstrike.rounds = Airstrike::roundLimit;
    } else if (airstrike.rounds % 5 == 1) {
        airstrike.hits.push_back({ground, now + dist3(muzzle, ground) / 550.});
    }
}
void strafeTarget(const Flyby& f, V aircraft) {
    if (!airstrike.rounds) {
        trace("Airstrike: lead starting three 27-round bursts");
        airstrike.nextRound = now;
    }
    // Catch up at lower frame rates without dumping a whole burst after a stall.
    for (int n = 0; n < 5 && airstrike.rounds < Airstrike::roundLimit && now >= airstrike.nextRound; ++n) {
        fireStrafeRound(f, aircraft);
        if (airstrike.rounds % Airstrike::burstSize == 0) {
            airstrike.nextRound = now + .14;
            break;
        }
        airstrike.nextRound += .017;
    }
}
void updateCannonHits() {
    std::erase_if(airstrike.hits, [&](const Airstrike::CannonHit& hit) {
        if (now < hit.due)
            return false;
        if (now - hit.due < .25 && dist3(hit.point, me_pos) >= 7.f) {
            constexpr int vehicleBullet = 19; // EXP_TAG_VEHICLE_BULLET
            inv.invoke_void(FIRE::ADD_EXPLOSION, add(hit.point, {0, 0, .12f}), vehicleBullet,
                            .25f, true, false, .08f);
        }
        return true;
    });
}
void launchAirstrikeMissile(const Flyby& f, V aircraft) {
    if (now < airstrike.nextImpact || airstrike.next >= airstrikePoints)
        return;
    while (airstrike.next < airstrikePoints) {
        const auto& point = airstrike.points[airstrike.next++];
        if (!point.valid || dist3(point.pos, me_pos) < 7.f)
            continue;
        // The verified 32-bit Hauners H-AT RPG weapon entry. Start below the aircraft skin.
        constexpr uint32_t rocket = 0x1FEF3CBDu;
        const V muzzle = add(add(aircraft, f.direction, 3.f), {0, 0, -2.5f});
        if (inv.invoke_void(MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS, muzzle, point.pos, 35, true,
                            rocket, H{}, true, 240.f, false)) {
            if (airstrike.cooldown <= now)
                airstrike.cooldown = now + 6.;
            trace("Airstrike: launched projectile from P-996 LAZER");
        } else {
            toast("空袭导弹发射请求失败");
            stopAirstrike();
            return;
        }
        airstrike.nextImpact = now + .46;
        return;
    }
}
void updateFlyby(Flyby& f) {
    if (f.phase == Flyby::Loading || f.phase == Flyby::Finding) {
        if (now >= f.deadline) {
            if (!f.cancelled) {
                if (f.phase == Flyby::Finding)
                    toast("空袭取消 · 创建已提交，但未找到战机");
                else if (f.modelReady)
                    toast("空袭取消 · 载具创建队列繁忙");
                else
                    toast("空袭取消 · 战机模型加载超时");
            }
            clearFlyby(f);
            return;
        }
        if (now < f.nextPoll)
            return;
        f.nextPoll = now + (f.phase == Flyby::Finding ? .01 : .08);
        if (f.phase == Flyby::Loading) {
            if (!inv.call<bool>(STREAMING::HAS_MODEL_LOADED, Flyby::model))
                return;
            if (!f.modelReady) {
                f.modelReady = true;
                trace("Airstrike: LAZER model loaded");
            }
            if (findFlyby(f).valid()) {
                toast("空袭取消 · 生成点已有同款战机");
                clearFlyby(f);
                return;
            }
            auto heading = std::atan2(-f.direction.x, f.direction.y);
            auto submit = inv.try_call<int>(Cannon::create, Flyby::model, f.spawn, heading);
            if (!submit || *submit < 0) {
                toast(submit ? "空袭取消 · 游戏拒绝创建战机" : "空袭取消 · 载具创建接口不可用");
                clearFlyby(f);
            } else if (*submit > 0) {
                f.phase = Flyby::Finding;
                f.nextPoll = now;
                f.deadline = now + 4.;
                trace("Airstrike: LAZER create queued; searching nearby vehicles");
            }
            return;
        }
        const H candidate = findFlyby(f);
        if (!candidate.valid() ||
            inv.call<H>(VEHICLE::GET_PED_IN_VEHICLE_SEAT, candidate, -1).valid() ||
            inv.try_call<int>(VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS, candidate).value_or(1) != 0)
            return;
        f.entity = candidate;
        f.phase = Flyby::Flying;
        if (f.cancelled) {
            stopFlyby(f);
            return;
        }
        inv.call<void>(ENTITY::SET_ENTITY_AS_MISSION_ENTITY, candidate, true, true);
        if (!inv.invoke_void(ENTITY::SET_ENTITY_COLLISION, candidate, false, false) ||
            !inv.invoke_void(ENTITY::SET_ENTITY_HAS_GRAVITY, candidate, false) ||
            !inv.invoke_void(ENTITY::FREEZE_ENTITY_POSITION, candidate, false) ||
            !inv.invoke_void(ENTITY::SET_ENTITY_COORDS_NO_OFFSET, candidate, f.path(f.along), false, false, false, -1.f)) {
            toast("空袭取消 · 战机无法转入空中");
            stopFlyby(f);
            return;
        }
        inv.call<void>(ENTITY::SET_ENTITY_INVINCIBLE, candidate, true);
        inv.call<void>(VEHICLE::CONTROL_LANDING_GEAR, candidate, 3);
        inv.call<void>(VEHICLE::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED, candidate, true);
        inv.call<void>(VEHICLE::SET_VEHICLE_ENGINE_ON, candidate, true, true, false);
        f.nextEngineCheck = now + .25;
        f.lastTick = now;
        f.pilotDeadline = now + 2.;
        trace("Airstrike: LAZER inbound");
    }
    if (f.phase == Flyby::Flying) {
        if (!ownsFlyby(f.entity)) {
            trace("Airstrike: lost aircraft during pass");
            clearFlyby(f);
            return;
        }
        // Bound frame skips so a pause cannot jump across the attack run.
        f.along += Flyby::speed * float(std::clamp(now - f.lastTick, 0., .12));
        f.lastTick = now;
        if (f.along >= Flyby::exit) {
            trace("Airstrike: egress complete");
            stopFlyby(f);
            return;
        }
        updateFlybyPilot(f);
        if (now >= f.nextEngineCheck) {
            const auto running = inv.try_call<bool>(VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING, f.entity);
            if (running && !*running) {
                inv.call<void>(VEHICLE::SET_VEHICLE_ENGINE_ON, f.entity, true, true, false);
                trace("Airstrike: engine was stopped; restarted LAZER");
            }
            f.nextEngineCheck = now + 1.;
        }
        const V desired = f.path(f.along);
        const V tangent = add(f.path(f.along + .5f), f.path(f.along - .5f), -1.f);
        const float bank = (f.strafe ? .46f : -.46f) * std::clamp((f.along - 4.f) / 44.f, 0.f, 1.f);
        const V rotation{std::atan2(tangent.z, std::hypot(tangent.x, tangent.y)), bank,
                         std::atan2(-tangent.x, tangent.y)};
        inv.call<void>(ENTITY::SET_ENTITY_ROTATION, f.entity, rotation, 2, true);
        V actual = pos(f.entity);
        if (!is_finite(actual)) {
            stopFlyby(f);
            return;
        }
        // Let the engine integrate velocity. Recover if empty vehicle physics sleeps.
        if (dist3(actual, desired) > (f.corrected ? .35f : 3.f)) {
            if (!f.corrected)
                trace("Airstrike: correcting aircraft drift");
            f.corrected = true;
            inv.invoke_void(ENTITY::SET_ENTITY_COORDS_NO_OFFSET, f.entity, desired, false, false, false, -1.f);
            actual = pos(f.entity);
            if (!is_finite(actual) || dist3(actual, desired) > 12.f) {
                trace("Airstrike: aircraft failed to follow path");
                stopFlyby(f);
                return;
            }
        }
        move(f.entity, add(scale(tangent, Flyby::speed), add(desired, actual, -1.f), 4.f));
        const V delta = add(actual, f.origin, -1.f);
        const float progress = delta.x * f.direction.x + delta.y * f.direction.y;
        if (progress >= -245.f && progress < -12.f) {
            if (f.strafe)
                strafeTarget(f, actual);
            else
                launchAirstrikeMissile(f, actual);
        } else if (progress >= 0.f && !f.departing) {
            f.departing = true;
            if (f.strafe && startFlyby(bomber, airstrike.target, f.direction, false))
                toast("空袭 · 二号机进场");
            else
                airstrike.next = airstrikePoints;
            trace("Airstrike: crossed target, banking out");
        }
    } else if (f.phase == Flyby::Removing && now >= f.nextPoll) {
        stopFlyby(f);
    }
}

void updateFlyby() {
    updateCannonHits();
    updateFlyby(flyby);
    updateFlyby(bomber);
}

void startAirstrike(V at) {
    if (flyby.phase != Flyby::Idle || bomber.phase != Flyby::Idle) {
        toast("空袭 · 上一架战机正在撤离");
        return;
    }
    const float dx = at.x - me_pos.x, dy = at.y - me_pos.y;
    const float range = std::hypot(dx, dy);
    if (range < 15.f) {
        toast("距离太近");
        return;
    }
    const V direction{dx / range, dy / range, 0.f};
    // Shift the pattern forward for nearby marks, retaining one direct hit on the mark.
    constexpr std::array<float, airstrikePoints> lateral{-5.f, 7.f, 0.f, -7.f, 5.f};
    const size_t center = range >= 33.f ? 2 : range >= 24.f ? 1 : 0;
    bool any = false;
    for (size_t i = 0; i < airstrike.points.size(); ++i) {
        const float offset = 9.f * (float(i) - float(center));
        const float across = lateral[(i + 2 - center) % lateral.size()];
        V p = add(add(at, direction, offset), {direction.y, -direction.x, 0}, across);
        V probe = p;
        probe.z += 5.f;
        auto z = vise::game::World(inv).get_ground_z(probe);
        const bool valid = z && std::isfinite(*z) && std::abs(*z - at.z) <= 5.f;
        if (valid)
            p.z = *z + .25f;
        airstrike.points[i] = {p, valid};
        any |= valid;
    }
    if (!any) {
        toast("空袭需要开阔地面");
        return;
    }
    if (!startFlyby(flyby, at, direction, true))
        return;
    airstrike.target = at;
    airstrike.scatter = uint32_t(uint64_t(now * 1000.));
    airstrike.rounds = 0;
    airstrike.nextRound = now;
    airstrike.next = 0;
    airstrike.nextImpact = now;
    toast("空袭 · 一号机扫射");
}
StrikeMarks strikeMarks() {
    StrikeMarks result{};
    for (size_t i = airstrike.next; i < airstrikePoints; ++i) {
        const auto& point = airstrike.points[i];
        if (!point.valid)
            continue;
        float x = 0, y = 0;
        if (inv.call<bool>(GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD, point.pos, &x, &y) &&
            std::isfinite(x) && std::isfinite(y) && x >= 0 && x <= 1 && y >= 0 && y <= 1)
            result[i] = {x, y, true};
    }
    return result;
}
