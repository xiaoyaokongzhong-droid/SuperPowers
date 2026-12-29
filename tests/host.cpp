#undef NDEBUG
#include <windows.h>
#include <vise.hpp>
#include <cassert>
#include <cstdio>
#include <bit>
static vise_tick_fn step{};
static vise_hud_fn render{};
static void* obj{};
static int frames = 0;
int main() {
    HMODULE module = LoadLibraryW(L".\\SuperPowers.asi");
    assert(module);
    auto init = std::bit_cast<vise_plugin_entry_fn>(GetProcAddress(module, "vise_plugin_init"));
    auto stop = std::bit_cast<vise_plugin_shutdown_fn>(GetProcAddress(module, "vise_plugin_shutdown"));
    assert(init && stop);
    vise_host_api_v1 api{};
    vise_plugin_info_v1 info{};
    api.size = sizeof(api);
    api.abi_major = VISE_ABI_MAJOR;
    api.abi_minor = 0;
    assert(init(&api, &info) == VISE_ERR_ABI_MISMATCH);
    api.abi_minor = VISE_ABI_MINOR;
    api.register_tick = [](void*, vise_tick_fn fn, void* user, vise_handle_t* handle) {
        step = fn;
        obj = user;
        *handle = {1, 1};
        return VISE_OK;
    };
    api.register_hud = [](void*, vise_hud_fn fn, void*, vise_handle_t* handle) {
        render = fn;
        *handle = {2, 1};
        return VISE_OK;
    };
    api.unregister_tick = [](void*, vise_handle_t h) {
        assert(h.id == 1);
        step = nullptr;
        return VISE_OK;
    };
    api.unregister_hud = [](void*, vise_handle_t h) {
        assert(h.id == 2);
        render = nullptr;
        return VISE_OK;
    };
    api.target_image = [](void*, vise_target_image_info_v1* i) {
        ++frames;
        i->build = vise::view("unsupported");
        return VISE_OK;
    };
    api.invoke_native = [](void*, uint64_t, vise_native_ctx_v1*) {
        assert(false);
        return VISE_ERR_UNAVAILABLE;
    };
    for (int n = 0; n < 2; n++) {
        assert(init(&api, &info) == VISE_OK);
        assert(vise::view(info.name) == "SuperPowers");
        assert(init(&api, &info) == VISE_ERR_ALREADY_REGISTERED);
        assert(step && render);
        step(obj, .016);
        vise_draw_api_v1 d{};
        d.size = sizeof(d);
        render(obj, &d);
        stop(&api);
        assert(!step && !render);
    }
    assert(frames == 2);
    api.register_tick = [](void*, vise_tick_fn, void*, vise_handle_t*) { return VISE_ERR_INTERNAL; };
    assert(init(&api, &info) == VISE_ERR_INTERNAL && !render);
    FreeLibrary(module);
    puts("ASI ABI, startup, callback rollback, unsupported version and unload OK");
}
