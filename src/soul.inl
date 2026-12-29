struct Recognition {
    std::optional<int> faction;
    std::array<std::optional<uint32_t>, 3> states{};
    bool operator==(const Recognition&) const = default;
};
Recognition readRecognition(H body, std::optional<int> faction, int stars) {
    Recognition snapshot;
    if (!live(body) || !faction || *faction < 0 || stars < 0) return snapshot;
    snapshot.faction = faction;
    constexpr uint64_t queries[] = {LAW::_GET_RECOGNITION_STATE_FOR_PED_IDENTITY,
                                    LAW::_GET_RECOGNITION_STATE_FOR_PED_APPEARANCE,
                                    LAW::_GET_RECOGNITION_STATE_FOR_PED_VEHICLE};
    for (size_t i = 0; i < std::size(queries); ++i)
        snapshot.states[i] = inv.try_call<uint32_t>(queries[i], body, *faction, stars > 0, false, false, false);
    return snapshot;
}
void logRecognition(std::string_view stage, const Recognition& snapshot) {
    std::string msg = "Possession recognition " + std::string(stage) + " faction=" +
                      std::to_string(snapshot.faction.value_or(-1)) + " identity/appearance/vehicle";
    for (auto value : snapshot.states)
        msg += value ? " " + std::to_string(*value) : " unavailable";
    trace(msg);
}
struct Possession {
    enum Phase { Idle, Entering, Active, Returning } phase = Idle;
    H home{}, host{}, record{};
    std::vector<H> companions;
    H hostGroup{};
    bool unrelated = false, homeHadBuddyGroup = true;
    uint64_t hostModel = 0;
    uint32_t relationship = 0, defaultRelationship = 0;
    static constexpr int meleeFlags[] = {25, 131, 724};
    std::array<bool, 3> originalFlags{};
    bool parked = false;
    double nextStand = 0;
    uint32_t character = 0;
    uint64_t homeModel = 0;
    int homeWanted = -1, hostWanted = -1;
    Recognition original;
    std::optional<std::array<int, 2>> lastIncidents;
    double deadline = 0, retry = 0, sample = 0;
    bool cancelEntry = false, homeHit = false;
    std::optional<int> health;
    std::optional<H> lastDamageSource;
    std::array<std::optional<bool>, 2> damageFlags{};
    std::vector<H> priorEnemies, hostEnemies;
} soul;

struct PreviousHost {
    H entity{};
    uint64_t model = 0;
    double expires = 0;
} previousHost;

struct ReleasedHost {
    H home{}, host{};
    double next = 0, until = 0;
    bool homeHadBuddyGroup = true;
} released;

void checkReleasedHost() {
    auto& r = released;
    if (!r.host.valid() || now < r.next) return;
    if (now > r.until || !live(r.host) || !live(r.home) ||
        inv.call<H>(PLAYER::PLAYER_PED_ID) != r.home) {
        r = {};
        return;
    }
    const bool first = r.next == 0;
    r.next = now + .25;
    const bool buddy = inv.call<bool>(PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP, r.home, r.host);
    if (buddy) {
        inv.invoke_void(PED::_BUDDY_REMOVE_PED, r.home, r.host);
        // When neither actor had a buddy group, also handle a group owned by the host.
        if (!r.homeHadBuddyGroup &&
            inv.call<bool>(PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP, r.home, r.host))
            inv.invoke_void(PED::_BUDDY_REMOVE_PED, r.host, r.home);
    }
    if (first || buddy) inv.invoke_void(PED::_CLEAR_BUDDY_BLIP, r.host);
    H party = inv.call<H>(PED::GET_PED_GROUP_INDEX, r.home);
    const bool member = party.valid() && inv.call<bool>(PED::IS_PED_GROUP_MEMBER, r.host, party, false);
    if (member) inv.invoke_void(PED::REMOVE_PED_FROM_GROUP, r.host);
    if (first || buddy || member)
        trace("Possession release buddy=" + std::to_string(buddy) + " member=" + std::to_string(member));
}

void enableSoulMelee() {
    if (soul.phase != Possession::Active || !live(soul.host) ||
        inv.call<H>(PLAYER::PLAYER_PED_ID) != soul.host ||
        live(inv.call<H>(PED::GET_VEHICLE_PED_IS_USING, soul.host, false))) return;
    for (const char* action : {"INPUT_ATTACK", "INPUT_MELEE_ATTACK", "INPUT_MELEE_ATTACK_LIGHT",
                               "INPUT_MELEE_ATTACK_HEAVY"})
        inv.invoke_void(PAD::ENABLE_CONTROL_ACTION, 0, vise::game::joaat32(action), true);
}

bool switchBody(H body) {
    auto player = inv.try_call<int>(PLAYER::GET_PLAYER_INDEX);
    return player && live(body) && inv.invoke_void(PLAYER::_CHANGE_PLAYER_TO_PED, *player, body,
                                                   false, false, false);
}
int wanted(H body) {
    return inv.try_call<int>(PLAYER::GET_PLAYER_WANTED_LEVEL, body).value_or(-1);
}
void restoreWanted(H body, int level) {
    if (!live(body) || level < 0 || level > 6) return;
    const int actual = wanted(body);
    if (actual >= 0 && actual != level)
        inv.invoke_void(PLAYER::SET_PLAYER_WANTED_LEVEL, body, level);
}
std::vector<H> soulEnemies(H target) {
    alignas(16) uint64_t list[8]{};
    inv.call<void>(PED::GET_PED_NEARBY_PEDS, target, list, -1);
    H copy[64]{};
    const auto count = copy_nearby(list[0], copy, 64);
    std::vector<H> enemies;
    for (size_t i = 0; i < count; ++i)
        if (copy[i] != target && live(copy[i]) && inv.call<bool>(PED::IS_PED_IN_COMBAT, copy[i], target))
            enemies.push_back(copy[i]);
    return enemies;
}
void sampleHomeDamage() {
    auto& s = soul;
    if (!live(s.home)) return;
    if (auto hp = inv.try_call<int>(ENTITY::GET_ENTITY_HEALTH, s.home)) {
        if (!s.homeHit && s.health && *hp < *s.health) {
            s.homeHit = true;
            trace("Possession home health fell " + std::to_string(*s.health) + " -> " + std::to_string(*hp));
        }
        s.health = hp;
    }
    const auto source = inv.try_call<H>(ENTITY::GET_LAST_ENTITY_TO_DAMAGE_ENTITY, s.home);
    const bool newSource = s.lastDamageSource && source && source->valid() &&
                           source != s.lastDamageSource && *source != s.home && live(*source);
    s.lastDamageSource = source;
    constexpr uint64_t flags[] = {ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED,
                                  ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE};
    for (size_t i = 0; i < std::size(flags); ++i) {
        if (auto hit = inv.try_call<bool>(flags[i], s.home)) {
            if (!s.homeHit && s.damageFlags[i] == false && *hit) {
                if (newSource) s.homeHit = true;
                trace(std::string("Possession home damage flag ") + (i == 0 ? "ped" : "vehicle") +
                      (newSource ? " with fresh source" : " without fresh source"));
            }
            s.damageFlags[i] = hit;
        }
    }
}
void endSoulParty(H leader) {
    auto& s = soul;
    if (!s.parked) return;
    H party = live(leader) ? inv.call<H>(PED::GET_PED_GROUP_INDEX, leader) : H{};
    for (H ally : s.companions) {
        if (!live(ally)) continue;
        inv.invoke_void(PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS, ally, false);
        inv.invoke_void(TASK::CLEAR_PED_TASKS, ally, false, false);
        if (party.valid()) inv.invoke_void(PED::SET_PED_AS_GROUP_MEMBER, ally, party);
    }
    if (live(s.home))
        inv.invoke_void(PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS, s.home, false);
    if (live(s.host) && s.host != leader) {
        H groupNow = inv.call<H>(PED::GET_PED_GROUP_INDEX, s.host);
        if (groupNow.valid() && groupNow != s.hostGroup)
            inv.invoke_void(PED::REMOVE_PED_FROM_GROUP, s.host);
        if (s.hostGroup.valid() && s.hostGroup != groupNow)
            inv.invoke_void(PED::SET_PED_AS_GROUP_MEMBER, s.host, s.hostGroup);
        if (s.defaultRelationship)
            inv.invoke_void(PED::SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH, s.host, s.defaultRelationship);
        if (s.relationship)
            inv.invoke_void(PED::SET_PED_RELATIONSHIP_GROUP_HASH, s.host, s.relationship);
        for (size_t i = 0; i < s.originalFlags.size(); ++i)
            inv.invoke_void(PED::SET_PED_CONFIG_FLAG, s.host, s.meleeFlags[i], s.originalFlags[i]);
    }
    s.parked = false;
}
void keepSoulPartyStill() {
    auto& s = soul;
    if (now < s.nextStand) return;
    s.nextStand = now + .4;
    auto stay = [&](H actor) {
        if (!live(actor)) return;
        inv.invoke_void(PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS, actor, true);
        inv.invoke_void(TASK::TASK_STAND_STILL, actor, 750);
    };
    stay(s.home);
    for (H ally : s.companions) stay(ally);
}
void traceSoulLaw(std::string_view phase, bool force = false) {
    auto& s = soul;
    auto incident = [&](H who) {
        return live(who) ? inv.try_call<int>(LAW::_GET_WANTED_INCIDENT_FOR_PED, who, 0, false).value_or(-2) : -2;
    };
    const std::array ids{incident(s.home), incident(s.host)};
    if (!force && s.lastIncidents == ids) return;
    s.lastIncidents = ids;
    auto index = inv.try_call<int>(PLAYER::GET_PLAYER_INDEX);
    auto story = index ? inv.try_call<uint32_t>(PLAYER::_GET_PLAYER_CHARACTER_HASH, *index) : std::nullopt;
    trace("Possession law [" + std::string(phase) + "] first incident home/host: " +
          std::to_string(ids[0]) + "/" + std::to_string(ids[1]) +
          ", player character hash: " + (story ? std::to_string(*story) : "unavailable"));
}
void updateSoul(bool finish = false) {
    auto& s = soul;
    if (s.phase == Possession::Idle) { checkReleasedHost(); return; }
    const H current = inv.call<H>(PLAYER::PLAYER_PED_ID);
    if (s.phase == Possession::Entering) {
        s.cancelEntry |= finish;
        if (current == s.host) {
            s.parked = true;
            for (H ally : s.companions)
                if (live(ally)) inv.invoke_void(PED::REMOVE_PED_FROM_GROUP, ally);
            for (int flag : s.meleeFlags)
                inv.invoke_void(PED::SET_PED_CONFIG_FLAG, s.host, flag, false);
            s.hostWanted = wanted(current);
            s.phase = Possession::Active;
            s.deadline = now + 20.;
            traceSoulLaw("entered", true);
            toast("灵魂入侵 · 20 秒，再按返回");
        } else if (now < s.deadline) return;
    }
    if (s.phase == Possession::Active && current == s.host) {
        const bool dead = !live(current) || inv.call<bool>(PED::IS_PED_DEAD_OR_DYING, current, true);
        keepSoulPartyStill();
        sampleHomeDamage();
        const bool ending = s.homeHit || finish || s.cancelEntry || dead || now >= s.deadline ||
                            inv.call<bool>(PLAYER::IS_PLAYER_BEING_ARRESTED, current, true);
        if (!dead && (ending || now >= s.sample)) {
            s.sample = now + .25;
            for (int flag : s.meleeFlags)
                if (inv.call<bool>(PED::GET_PED_CONFIG_FLAG, current, flag))
                    inv.invoke_void(PED::SET_PED_CONFIG_FLAG, current, flag, false);
            s.hostEnemies = soulEnemies(current);
            s.hostWanted = wanted(current);
            traceSoulLaw("active");
        }
        if (!ending) return;
    }
    if (current == s.home && live(current)) {
        const bool failed = s.phase == Possession::Entering;
        if (!failed) {
            endSoulParty(current);
            if (s.unrelated) {
                released = {current, s.host, 0, now + 2., s.homeHadBuddyGroup};
                checkReleasedHost();
            }
            restoreWanted(s.home, s.homeWanted);
            const bool hostAlive = live(s.host) && !inv.call<bool>(PED::IS_PED_DEAD_OR_DYING, s.host, true);
            const auto returned = readRecognition(s.home, s.original.faction, wanted(s.home));
            logRecognition("returned", returned);
            if (returned != s.original)
                trace("Possession: recognition changed, preserving records for comparison");
            for (H enemy : s.hostEnemies) {
                if (enemy == s.home || !live(enemy) ||
                    std::find(s.priorEnemies.begin(), s.priorEnemies.end(), enemy) != s.priorEnemies.end() ||
                    !inv.call<bool>(PED::IS_PED_IN_COMBAT, enemy, s.home))
                    continue;
                if (hostAlive)
                    inv.invoke_void(TASK::TASK_COMBAT_PED, enemy, s.host, 0, 0, 0, 0);
                else
                    inv.invoke_void(TASK::CLEAR_PED_TASKS, enemy, false, false);
            }
            if (hostAlive) {
                H opponent{}, pursuer{};
                for (H enemy : s.hostEnemies) {
                    if (enemy == s.home || !live(enemy)) continue;
                    if (!opponent.valid()) opponent = enemy;
                    if (inv.call<bool>(PED::_IS_PED_A_COP, enemy)) pursuer = enemy;
                }
                H car = inv.call<H>(PED::GET_VEHICLE_PED_IS_USING, s.host, false);
                if (live(car) && inv.call<H>(VEHICLE::GET_PED_IN_VEHICLE_SEAT, car, -1) == s.host &&
                    !opponent.valid() && s.hostWanted <= 0 && inv.call<bool>(VEHICLE::IS_THIS_MODEL_A_CAR,
                        inv.call<uint64_t>(ENTITY::GET_ENTITY_MODEL, car)))
                    inv.invoke_void(TASK::TASK_VEHICLE_DRIVE_WANDER, s.host, car, 12.f, 786603u, false);
                else if (pursuer.valid() || s.hostWanted > 0 || !opponent.valid())
                    inv.invoke_void(TASK::TASK_FLEE_PED, s.host, pursuer.valid() ? pursuer : s.home, 0, 0);
                else
                    inv.invoke_void(TASK::TASK_COMBAT_PED, s.host, opponent, 0, 0, 0, 0);
            }
            if (hostAlive) previousHost = {s.host, s.hostModel, now + 30.};
            traceSoulLaw("returned", true);
            trace("Possession return wanted home/host: " + std::to_string(wanted(s.home)) + "/" +
                  std::to_string(live(s.host) ? wanted(s.host) : -1));
        }
        const bool homeHit = s.homeHit;
        s = {};
        toast(failed ? "接管未生效" : homeHit ? "本体受击，已返回" : "已返回本体");
        return;
    }
    if (live(current) && current != s.host && current != s.home) {
        const H pc = inv.call<H>(PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX, current);
        if (s.character && pc.valid() && inv.call<uint32_t>(PERSCHAR::_GET_PERSCHAR_INFO_HASH, pc) == s.character) {
            s.home = current;
            s.phase = Possession::Returning;
        } else if (pc.valid() && inv.call<uint32_t>(PERSCHAR::_GET_PERSCHAR_INFO_HASH, pc)) {
            endSoulParty(current);
            s = {};
            toast("游戏已切换角色");
            return;
        }
    }
    if (s.phase == Possession::Active && current == s.host)
        logRecognition("home while away", readRecognition(s.home, s.original.faction, wanted(s.home)));
    s.phase = Possession::Returning;
    if (now < s.retry) return;
    s.retry = now + .5;
    if (live(s.home) && inv.call<uint64_t>(ENTITY::GET_ENTITY_MODEL, s.home) == s.homeModel) {
        switchBody(s.home);
        return;
    }
    if (!s.record.valid() || !inv.call<bool>(PERSCHAR::_IS_PERSISTENT_CHARACTER_VALID, s.record)) {
        if (!s.character) return;
        s.record = inv.call<H>(PERSCHAR::_QUERY_PERSCHAR_INDEX_FROM_HASH, s.character);
        if (!s.record.valid())
            s.record = inv.call<H>(PERSCHAR::_CREATE_PERSISTENT_CHARACTER, s.character);
    }
    if (!s.record.valid()) return;
    H home = inv.call<H>(PERSCHAR::_GET_PERSCHAR_PED_INDEX, s.record);
    if (live(home)) {
        s.home = home;
        switchBody(home);
    } else {
        inv.call<H>(PERSCHAR::_FORCE_SPAWN_PERSCHAR, s.record);
    }
}
void startSoul(H target) {
    H vehicle{};
    if (live(target) && inv.call<bool>(ENTITY::IS_ENTITY_A_VEHICLE, target)) {
        vehicle = target;
        target = inv.call<H>(VEHICLE::GET_PED_IN_VEHICLE_SEAT, vehicle, -1);
        if (!live(target)) {
            toast("驾驶位没人");
            return;
        }
    }
    if (!live(target) || target == ped || !inv.call<bool>(ENTITY::IS_ENTITY_A_PED, target) ||
        !inv.call<bool>(PED::IS_PED_HUMAN, target) || inv.call<bool>(PED::IS_PED_A_PLAYER, target) ||
        inv.call<bool>(PED::IS_PED_DEAD_OR_DYING, target, true)) {
        toast("请瞄准路人或车辆");
        return;
    }
    if (!vehicle.valid())
        vehicle = inv.call<H>(PED::GET_VEHICLE_PED_IS_USING, target, false);
    if (!live(vehicle)) vehicle = {};
    if (group.valid() && inv.call<bool>(PED::IS_PED_GROUP_MEMBER, target, group, false)) {
        toast("无法接管同行队友");
        return;
    }
    // General interaction states also cover conversations. Only reject actual physical restraints.
    if ((!vehicle.valid() && inv.call<bool>(ENTITY::IS_ENTITY_ATTACHED, target)) ||
        inv.call<bool>(PED::GET_PED_IS_GRAPPLING, target) ||
        inv.call<bool>(PED::GET_PED_IS_BEING_GRAPPLED, target) ||
        inv.call<bool>(PED::IS_PED_BEING_STEALTH_KILLED, target) ||
        inv.call<bool>(PED::GET_PED_IS_GRAPPLING, ped) ||
        inv.call<bool>(PED::GET_PED_IS_BEING_GRAPPLED, ped)) {
        toast("挣脱后再接管");
        return;
    }
    const auto population = inv.call<unsigned>(ENTITY::GET_ENTITY_POPULATION_TYPE, target);
    const H targetRecord = inv.call<H>(PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX, target);
    const auto identity = targetRecord.valid() ? inv.call<uint32_t>(PERSCHAR::_GET_PERSCHAR_INFO_HASH, targetRecord) : 0;
    const bool cop = inv.call<bool>(PED::_IS_PED_A_COP, target);
    trace("Possession target population=" + std::to_string(population) +
          " identity=" + std::to_string(identity) + " cop=" + std::to_string(cop) +
          " seated=" + std::to_string(vehicle.valid()));
    if (cop && (inv.call<bool>(PED::IS_PED_RESPONDING_TO_THREAT, target) ||
                inv.call<bool>(PED::IS_PED_IN_COMBAT, target, H{}) ||
                inv.call<bool>(PED::IS_PED_SHOOTING, target) ||
                (vehicle.valid() && inv.call<bool>(VEHICLE::IS_VEHICLE_SIREN_ON, vehicle)) ||
                !soulEnemies(target).empty())) {
        toast("高度紧张，无法上身");
        return;
    }
    const bool sameReleasedHost = previousHost.entity == target && now <= previousHost.expires &&
                                  previousHost.model == inv.call<uint64_t>(ENTITY::GET_ENTITY_MODEL, target);
    if (identity || population < 1 || (population > 6 && !(population == 8 && sameReleasedHost))) {
        toast("剧情或场景角色无法接管");
        return;
    }
    H record = inv.call<H>(PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX, ped);
    uint32_t character = record.valid() ? inv.call<uint32_t>(PERSCHAR::_GET_PERSCHAR_INFO_HASH, record) : 0;
    if (!record.valid() || inv.call<H>(PERSCHAR::_GET_PERSCHAR_PED_INDEX, record) != ped) {
        record = {};
        for (uint32_t lead : {0x072B3FF4u, 0xD058819Fu}) {
            H candidate = inv.call<H>(PERSCHAR::_QUERY_PERSCHAR_INDEX_FROM_HASH, lead);
            if (candidate.valid() && inv.call<H>(PERSCHAR::_GET_PERSCHAR_PED_INDEX, candidate) == ped) {
                record = candidate;
                character = lead;
                break;
            }
        }
    }
    if (!record.valid()) {
        toast("无法确认本体，已取消");
        return;
    }
    soul = {};
    soul.phase = Possession::Entering;
    soul.home = ped;
    released = {};
    soul.host = target;
    soul.hostModel = inv.call<uint64_t>(ENTITY::GET_ENTITY_MODEL, target);
    soul.homeHadBuddyGroup = inv.try_call<bool>(PED::_HAS_BUDDY_GROUP, ped) != false;
    soul.unrelated = inv.try_call<bool>(PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP, ped, target) == false &&
                     inv.try_call<bool>(PED::_HAS_BUDDY_GROUP, target) == false;
    soul.hostGroup = inv.call<H>(PED::GET_PED_GROUP_INDEX, target);
    soul.relationship = inv.call<uint32_t>(PED::GET_PED_RELATIONSHIP_GROUP_HASH, target);
    soul.defaultRelationship = inv.call<uint32_t>(PED::GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH, target);
    for (size_t i = 0; i < soul.originalFlags.size(); ++i)
        soul.originalFlags[i] = inv.call<bool>(PED::GET_PED_CONFIG_FLAG, target, soul.meleeFlags[i]);
    if (group.valid()) {
        for (int i = 0; i < 8; ++i) {
            H ally = inv.call<H>(PED::GET_PED_AS_GROUP_MEMBER, group, i);
            if (ally != ped && ally != target && live(ally) &&
                std::find(soul.companions.begin(), soul.companions.end(), ally) == soul.companions.end())
                soul.companions.push_back(ally);
        }
    }
    soul.record = record;
    soul.character = character;
    soul.homeModel = inv.call<uint64_t>(ENTITY::GET_ENTITY_MODEL, ped);
    sampleHomeDamage();

    soul.homeWanted = wanted(ped);
    soul.original = readRecognition(ped, inv.try_call<int>(LAW::_GET_LAW_FACTION_OF_PED, ped), soul.homeWanted);
    logRecognition("before", soul.original);
    soul.priorEnemies = soulEnemies(ped);
    soul.deadline = now + 1.5;
    traceSoulLaw("before", true);
    if (!switchBody(target)) {
        soul = {};
        toast("接管未生效");
    }
}
