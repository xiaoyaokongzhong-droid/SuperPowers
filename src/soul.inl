struct Possession {
    enum Phase { Idle, Entering, Active, Returning } phase = Idle;
    H home{}, host{}, record{};
    std::vector<H> companions;
    H hostGroup{};
    uint32_t relationship = 0, defaultRelationship = 0;
    static constexpr int meleeFlags[] = {25, 131, 724};
    std::array<bool, 3> originalFlags{};
    bool parked = false;
    double nextStand = 0;
    uint32_t character = 0;
    uint64_t homeModel = 0;
    int homeWanted = -1, hostWanted = -1;
    double deadline = 0, retry = 0, sample = 0;
    bool cancelEntry = false, homeHit = false;
    std::optional<int> health;
    std::array<std::optional<bool>, 2> damageFlags{};
    std::vector<H> priorEnemies, hostEnemies;
} soul;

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
        if (s.health && *hp < *s.health) s.homeHit = true;
        s.health = hp;
    }
    constexpr uint64_t flags[] = {ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED,
                                  ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE};
    for (size_t i = 0; i < std::size(flags); ++i) {
        if (auto hit = inv.try_call<bool>(flags[i], s.home)) {
            if (s.damageFlags[i] == false && *hit) s.homeHit = true;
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
void updateSoul(bool finish = false) {
    auto& s = soul;
    if (s.phase == Possession::Idle) return;
    const H current = inv.call<H>(PLAYER::PLAYER_PED_ID);
    if (s.phase == Possession::Entering) {
        s.cancelEntry |= finish;
        if (current == s.host) {
            s.parked = true;
            for (H ally : s.companions)
                if (live(ally)) inv.invoke_void(PED::REMOVE_PED_FROM_GROUP, ally);
            for (int flag : s.meleeFlags)
                inv.invoke_void(PED::SET_PED_CONFIG_FLAG, s.host, flag, false);
            restoreWanted(s.host, s.hostWanted);
            s.phase = Possession::Active;
            s.deadline = now + 20.;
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
            s.hostEnemies = soulEnemies(current);
            s.hostWanted = wanted(current);
        }
        if (!ending) return;
    }
    if (current == s.home && live(current)) {
        const bool failed = s.phase == Possession::Entering;
        if (!failed) {
            endSoulParty(current);
            restoreWanted(s.home, s.homeWanted);
            const bool hostAlive = live(s.host) && !inv.call<bool>(PED::IS_PED_DEAD_OR_DYING, s.host, true);
            if (hostAlive) restoreWanted(s.host, s.hostWanted);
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
                if (pursuer.valid() || s.hostWanted > 0 || !opponent.valid())
                    inv.invoke_void(TASK::TASK_FLEE_PED, s.host, pursuer.valid() ? pursuer : s.home, 0, 0);
                else
                    inv.invoke_void(TASK::TASK_COMBAT_PED, s.host, opponent, 0, 0, 0, 0);
            }
            auto incident = [&](H who) {
                return live(who) ? inv.try_call<int>(LAW::_GET_WANTED_INCIDENT_FOR_PED, who, 0, false).value_or(-1) : -1;
            };
            trace("Possession return first incident home/host: " + std::to_string(incident(s.home)) + "/" +
                  std::to_string(incident(s.host)));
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
    if (!live(target) || target == ped || !inv.call<bool>(ENTITY::IS_ENTITY_A_PED, target) ||
        !inv.call<bool>(PED::IS_PED_HUMAN, target) || inv.call<bool>(PED::IS_PED_A_PLAYER, target) ||
        inv.call<bool>(PED::IS_PED_DEAD_OR_DYING, target, true) ||
        inv.call<bool>(PED::IS_PED_IN_ANY_VEHICLE, target, false, false, false) ||
        inv.call<bool>(ENTITY::IS_ENTITY_ATTACHED, target) || impact::paired(inv, ped, target) ||
        (group.valid() && inv.call<bool>(PED::IS_PED_GROUP_MEMBER, target, group, false))) {
        toast("请瞄准徒步的普通行人");
        return;
    }
    const auto population = inv.call<unsigned>(ENTITY::GET_ENTITY_POPULATION_TYPE, target);
    const bool cop = inv.try_call<bool>(PED::_IS_PED_A_COP, target).value_or(true);
    if (cop && (population < 1 || population > 5 ||
                inv.try_call<bool>(PED::IS_PED_RESPONDING_TO_THREAT, target).value_or(true) ||
                inv.try_call<bool>(PED::_IS_PED_RESPONDING_TO_ANY_EVENT, target).value_or(true) ||
                inv.try_call<bool>(PED::IS_PED_IN_COMBAT, target, H{}).value_or(true) ||
                !soulEnemies(target).empty())) {
        toast("高度紧张，无法上身");
        return;
    }
    const H targetRecord = inv.call<H>(PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX, target);
    if (population < 1 || population > 5 ||
        (targetRecord.valid() && inv.call<uint32_t>(PERSCHAR::_GET_PERSCHAR_INFO_HASH, targetRecord))) {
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
    soul.host = target;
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
    soul.hostWanted = wanted(target);
    soul.homeWanted = wanted(ped);
    soul.priorEnemies = soulEnemies(ped);
    soul.deadline = now + 1.5;
    if (!switchBody(target)) {
        soul = {};
        toast("接管未生效");
    }
}
