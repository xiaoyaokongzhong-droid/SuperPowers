// VISE 0.9.9, core/include/vise/vehicle_create.hpp. VISECRV1 accepts
// {model,position,heading}, returns a queue status, NOT an entity handle.
struct Cannon {
    enum Phase { Idle, Load, Find, Settle, Launch } phase = Idle;
    static constexpr uint64_t model = 0xEFA16C1FC306C197ULL; // phantom3, JoBuilt Phantom Custom
    static constexpr uint64_t create = 0x5649534543525631ULL;
    V spawn{}, dir{};
    float road = 0;
    H found{}, retiring{};
    double retryRemoval = 0, launchAfter = 0;
    bool staged = false;
    double deadline = 0;
    std::vector<H> previous;
} cannon;
double nextCar = 0;
// Accepted creates reserve a slot even if the game never returns a matching handle.
// Never delete an arbitrary nearby Phantom to recover a lost reservation.
std::vector<H> launchedTrucks;
size_t unconfirmedTrucks = 0;
static constexpr size_t truckLimit = 5;
bool truckSlot() {
    std::erase_if(launchedTrucks, [&](H e) {
        auto exists = inv.try_call<bool>(ENTITY::DOES_ENTITY_EXIST, e);
        if (!exists)
            return false;
        if (!*exists)
            return true;
        auto model = inv.try_call<uint64_t>(ENTITY::GET_ENTITY_MODEL, e);
        return model && *model && *model != Cannon::model;
    });
    // Re-check after the game has processed the queued deletion.
    if (cannon.retiring.valid() &&
        std::find(launchedTrucks.begin(), launchedTrucks.end(), cannon.retiring) == launchedTrucks.end()) {
        std::erase_if(floating, [&](auto& f) { return f.target == cannon.retiring; });
        cannon.retiring = {};
        trace("Truck: deferred removal confirmed");
    }
    if (launchedTrucks.size() + unconfirmedTrucks < truckLimit)
        return true;
    if (now < cannon.retryRemoval)
        return false;
    auto it = std::find_if(launchedTrucks.begin(), launchedTrucks.end(),
                           [&](H e) { return e != player_veh && e != held && empty_car(e); });
    if (it == launchedTrucks.end())
        return false;
    H oldest = *it;
    alignas(16) H ref = oldest;
    inv.invoke_void(ENTITY::SET_ENTITY_AS_MISSION_ENTITY, oldest, true, true);
    inv.invoke_void(VEHICLE::DELETE_VEHICLE, &ref);
    if (!inv.try_call<bool>(ENTITY::DOES_ENTITY_EXIST, oldest).value_or(true)) {
        std::erase_if(floating, [&](auto& f) { return f.target == oldest; });
        launchedTrucks.erase(it);
        trace("Truck: oldest available truck removed");
        return true;
    }
    if (cannon.retiring != oldest)
        trace("Truck: queued deferred removal; launch will resume after deletion");
    inv.invoke_void(ENTITY::_DELETE_ENTITY_DEFERRED, oldest);
    cannon.retiring = oldest;
    cannon.retryRemoval = now + .25;
    return false;
}

void end_cannon() {
    if (cannon.phase == Cannon::Find && unconfirmedTrucks)
        --unconfirmedTrucks;
    if (cannon.staged && live(cannon.found))
        inv.call<void>(ENTITY::FREEZE_ENTITY_POSITION, cannon.found, false);
    if (cannon.phase != Cannon::Idle)
        inv.call<void>(STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED, Cannon::model);
    cannon = {};
}
H nearest_model() {
    return inv.call<H>(VEHICLE::GET_CLOSEST_VEHICLE, cannon.spawn, 8.f, Cannon::model, 71);
}
void start_cannon(const Aim& a) {
    if (cannon.phase != Cannon::Idle || now < nextCar) {
        toast("大运来啦冷却中");
        return;
    }
    if (!inv.call<bool>(STREAMING::IS_MODEL_VALID, Cannon::model)) {
        toast("车型不可用");
        return;
    }
    if (a.dir.z < -.25f) {
        toast("请抬高视角");
        return;
    }
    // Downward camera pitch must never lower the cab into the road.
    float planar = std::hypot(a.dir.x, a.dir.y);
    if (planar < .5f) {
        toast("请向前瞄准");
        return;
    }
    V ahead{a.dir.x / planar, a.dir.y / planar, 0};
    V spawn = add(me_pos, ahead, 8.f);
    float floor = me_pos.z - 1.f;
    bool measured = false;
    for (float d : {-3.f, 0.f, 4.f}) {
        auto probe = add(spawn, ahead, d);
        probe.z += 4.f;
        auto z = vise::game::World(inv).get_ground_z(probe);
        if (z && std::isfinite(*z) && std::abs(*z - me_pos.z) < 4.f) {
            floor = measured ? std::max(floor, *z) : *z;
            measured = true;
        }
    }
    cannon.road = floor;
    spawn.z = floor + .9f;
    if (spawn.z - me_pos.z > 6.f) {
        toast("请换到开阔的平路");
        return;
    }
    cannon.dir = ahead;
    cannon.dir.z = 0;
    cannon.spawn = spawn;
    inv.call<void>(STREAMING::REQUEST_COLLISION_AT_COORD, spawn);
    cannon.phase = Cannon::Load;
    cannon.deadline = now + 3;
    inv.call<void>(STREAMING::REQUEST_MODEL, Cannon::model, false);
    toast("大运来啦 · 牵引车就位中");
}
bool empty_car(H e) {
    return live(e) && inv.call<uint64_t>(ENTITY::GET_ENTITY_MODEL, e) == Cannon::model &&
           !inv.call<H>(VEHICLE::GET_PED_IN_VEHICLE_SEAT, e, -1).valid() &&
           inv.try_call<int>(VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS, e).value_or(1) == 0;
}
void update_cannon() {
    auto& c = cannon;
    if (c.phase == Cannon::Idle)
        return;
    if (now > c.deadline || player_veh.valid() || dist3(c.spawn, me_pos) > 15) {
        toast(c.retiring.valid() ? "旧车尚未清除 · 请稍后再试" : "投射已取消或超时");
        end_cannon();
        return;
    }
    if (c.phase == Cannon::Load) {
        if (!inv.call<bool>(STREAMING::HAS_MODEL_LOADED, Cannon::model))
            return;
        // Use the loaded model's lower bound, then settle the wheels on the road.
        alignas(16) float low[8]{}, high[8]{};
        inv.call<void>(MISC::GET_MODEL_DIMENSIONS, Cannon::model, &low[0], &high[0]);
        float offset = .85f;
        if (high[2] > low[2] && -low[2] > .15f && -low[2] < 2.5f)
            offset = -low[2];
        c.spawn.z = c.road + offset + .05f;
        V from = me_pos;
        from.z += 1.2f;
        auto path = vise::game::World(inv).raycast(from, add(c.spawn, c.dir, 3), -1, ped, 4);
        auto nearby = nearest_model();
        const bool ownNearby = nearby.valid() && std::find(launchedTrucks.begin(), launchedTrucks.end(),
                                                           nearby) != launchedTrucks.end();
        if (!path || dist3(c.spawn, me_pos) < 5 || (nearby.valid() && !ownNearby) ||
            (path->hit && !(ownNearby && path->entity == nearby))) {
            toast("前方空间不足或有同款车");
            end_cannon();
            return;
        }
        if (!truckSlot())
            return;
        if (nearest_model().valid()) {
            toast("前方空间不足或有同款车");
            end_cannon();
            return;
        }
        c.previous.clear();
        for (auto& n : near_all)
            if (!n.person)
                c.previous.push_back(n.entity);
        auto result = inv.try_call<int>(Cannon::create, Cannon::model, c.spawn, std::atan2(-c.dir.x, c.dir.y));
        if (!result || *result < 0) {
            toast("VISE 创建车辆失败");
            end_cannon();
            return;
        }
        if (*result == 0)
            return;
        ++unconfirmedTrucks;
        c.phase = Cannon::Find;
        c.deadline = now + 1.6;
        nextCar = now + 2;
        return;
    }
    if (c.phase == Cannon::Find) {
        auto e = nearest_model();
        if (!empty_car(e))
            return;
        auto p = pos(e);
        if (!is_finite(p) || std::hypot(p.x - c.spawn.x, p.y - c.spawn.y) > 2.5f ||
            std::abs(p.z - c.spawn.z) > 5.f ||
            std::find(c.previous.begin(), c.previous.end(), e) != c.previous.end())
            return;
        if (std::find(launchedTrucks.begin(), launchedTrucks.end(), e) != launchedTrucks.end())
            return;
        --unconfirmedTrucks;
        launchedTrucks.push_back(e);
        trace(std::string("Truck: tracked=") + std::to_string(launchedTrucks.size()) +
              " pending=" + std::to_string(unconfirmedTrucks));
        c.found = e;
        c.phase = Cannon::Settle;
        c.deadline = now + 2.0;
        return;
    }
    if (!empty_car(c.found) || dist3(pos(c.found), c.spawn) >= 5.5f || dist3(me_pos, pos(c.found)) < 5) {
        end_cannon();
        return;
    }
    inv.call<void>(STREAMING::REQUEST_COLLISION_AT_COORD, c.spawn);
    inv.call<void>(STREAMING::REQUEST_ADDITIONAL_COLLISION_AT_COORD, add(c.spawn, c.dir, 15.f));
    if (c.phase == Cannon::Settle && !c.staged) {
        if (!inv.invoke_void(ENTITY::SET_ENTITY_COORDS_NO_OFFSET, c.found, c.spawn, false, false, false,
                             -1.f)) {
            toast("牵引车定位失败");
            end_cannon();
            return;
        }
        inv.call<void>(ENTITY::SET_ENTITY_ROTATION, c.found, V{0, 0, std::atan2(-c.dir.x, c.dir.y)}, 2, true);
        inv.call<void>(ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG, c.found, true);
        inv.call<void>(ENTITY::SET_ENTITY_SHOULD_FREEZE_WAITING_ON_COLLISION, c.found, true);
        inv.call<void>(ENTITY::SET_ENTITY_COLLISION, c.found, true, true, false);
        inv.call<void>(ENTITY::FREEZE_ENTITY_POSITION, c.found, true);
        c.staged = true;
        return;
    }
    auto loaded = inv.try_call<bool>(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY, c.found);
    if ((loaded && !*loaded) ||
        inv.try_call<bool>(ENTITY::IS_ENTITY_WAITING_FOR_WORLD_COLLISION, c.found).value_or(false) ||
        inv.try_call<bool>(ENTITY::GET_ENTITY_COLLISION_DISABLED, c.found).value_or(false))
        return;
    if (c.phase == Cannon::Settle) {
        if (!inv.call<bool>(VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY, c.found, false, 0, false))
            return;
        c.phase = Cannon::Launch;
        c.launchAfter = now + .10;
        return;
    }
    if (now < c.launchAfter)
        return;
    inv.call<void>(ENTITY::SET_ENTITY_SHOULD_FREEZE_WAITING_ON_COLLISION, c.found, false);
    inv.call<void>(ENTITY::FREEZE_ENTITY_POSITION, c.found, false);
    c.staged = false;
    inv.call<void>(ENTITY::SET_ENTITY_DYNAMIC, c.found, true);
    inv.call<void>(ENTITY::SET_ENTITY_HAS_GRAVITY, c.found, true);
    inv.call<void>(PHYSICS::ACTIVATE_PHYSICS, c.found);
    inv.call<void>(VEHICLE::SET_VEHICLE_ENGINE_ON, c.found, true, true, false);
    inv.call<void>(VEHICLE::SET_VEHICLE_FORWARD_SPEED, c.found, 34.f, false);
    trace("Truck: collision ready, grounded, launched");
    toast("大运来啦");
    end_cannon();
}
