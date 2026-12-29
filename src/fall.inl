// A short force couple rotates the body about its centre instead of launching it.
struct Falling {
    H target;
    double start;
    V sideways;
    bool retry;
};
std::vector<Falling> falls;
bool streetPed(H e) {
    if (!live(e) || !inv.call<bool>(ENTITY::IS_ENTITY_A_PED, e) || !valid_target(e, true) ||
        inv.call<bool>(PED::IS_PED_DEAD_OR_DYING, e, true) || impact::paired(inv, ped, e) ||
        inv.call<bool>(ENTITY::IS_ENTITY_ATTACHED, e))
        return false;
    auto pop = inv.call<uint32_t>(ENTITY::GET_ENTITY_POPULATION_TYPE, e);
    return pop != 7;
}
void sweepLegs(H e, V sideways) {
    // World-space impulse at shin height, balanced at the torso. No knockout task or HP writes.
    inv.invoke_void(ENTITY::APPLY_FORCE_TO_ENTITY, e, 1, sideways, V{0, 0, -.68f}, 0, false, true, true, false,
                    true);
    inv.invoke_void(ENTITY::APPLY_FORCE_TO_ENTITY, e, 1, scale(sideways, -.88f), V{0, 0, .20f}, 0, false, true,
                    true, false, true);
}
void startFall(H e) {
    if (!streetPed(e)) {
        toast("目标暂时无法绊倒");
        return;
    }
    if (inv.call<bool>(PED::IS_PED_RAGDOLL, e)) {
        toast("目标已经倒地");
        return;
    }
    if (falls.size() >= 12 || std::any_of(falls.begin(), falls.end(), [&](auto& f) { return f.target == e; }))
        return;
    auto d = add(pos(e), me_pos, -1);
    float len = std::hypot(d.x, d.y);
    if (!is_finite(d) || len < .05f) {
        toast("目标太近");
        return;
    }
    V side{-d.y * 2.25f / len, d.x * 2.25f / len, 0};
    inv.call<void>(PED::SET_PED_CAN_RAGDOLL, e, true);
    vise::game::RagdollParams params{};
    params.type_hash = vise::game::Ragdoll::kTypeRelax;
    params.min_time_ms = 360;
    params.max_time_ms = 850;
    bool accepted = vise::game::Ragdoll(inv).request(e, params);
    sweepLegs(e, side);
    trace(accepted ? "Trip: relax accepted, shin impulse" : "Trip: relax declined, shin impulse");
    falls.push_back({e, now, side, true});
    toast("绊倒 · 扫腿");
}
void updateFalls() {
    std::erase_if(falls, [&](Falling& f) {
        auto e = f.target;
        if (!streetPed(e) || held == e)
            return true;
        double age = now - f.start;
        if (inv.call<bool>(PED::IS_PED_RAGDOLL, e)) {
            if (f.retry && age <= .12)
                sweepLegs(e, scale(f.sideways, .45f));
            trace("Trip: ragdoll confirmed");
            toast("绊倒 · 已失衡");
            return true;
        }
        if (age >= .35) {
            toast("行人未失衡");
            return true;
        }
        if (f.retry && age >= .05 && age <= .12) {
            sweepLegs(e, scale(f.sideways, .55f));
            f.retry = false;
        }
        return false;
    });
}
