#include "charta_wasm_api.h"

#ifdef __EMSCRIPTEN__

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace {

std::string photoRgbaToLevelJs(emscripten::val rgbaVal, int width, int height) {
    if (rgbaVal.isNull() || rgbaVal.isUndefined()) {
        return IKore::wasm::photoRgbaToLevel(nullptr, 0, width, height);
    }

    std::vector<std::uint8_t> bytes;
    const emscripten::val uint8Ctor = emscripten::val::global("Uint8Array");
    const emscripten::val clampedCtor = emscripten::val::global("Uint8ClampedArray");
    if (rgbaVal.instanceof(uint8Ctor) || rgbaVal.instanceof(clampedCtor)) {
        const std::size_t len = rgbaVal["length"].as<std::size_t>();
        bytes.resize(len);
        if (len > 0) {
            emscripten::val memView =
                emscripten::val(emscripten::typed_memory_view(len, bytes.data()));
            memView.call<void>("set", rgbaVal);
        }
    } else {
        bytes = emscripten::vecFromJSArray<std::uint8_t>(rgbaVal);
    }

    return IKore::wasm::photoRgbaToLevel(bytes.data(), bytes.size(), width, height);
}

} // namespace

EMSCRIPTEN_BINDINGS(charta_wasm) {
    emscripten::function("verticalSliceSummary", &IKore::wasm::verticalSliceSummary);
    emscripten::function("solveLevelJson", &IKore::wasm::solveLevelJson);
    emscripten::function("repairLevelJson", &IKore::wasm::repairLevelJson);
    emscripten::function("encodeShareCode", &IKore::wasm::encodeShareCode);
    emscripten::function("decodeShareCode", &IKore::wasm::decodeShareCode);
    emscripten::function("verifyGhostReplay", &IKore::wasm::verifyGhostReplay);
    emscripten::function("photoRgbaToLevel", &photoRgbaToLevelJs);

    emscripten::class_<IKore::wasm::WasmDungeonSession>("WasmDungeonSession")
        .constructor<>()
        .function("loadFromLevelJson", &IKore::wasm::WasmDungeonSession::loadFromLevelJson)
        .function("step", &IKore::wasm::WasmDungeonSession::step)
        .function("stateJson", &IKore::wasm::WasmDungeonSession::stateJson)
        .function("stateDigest", &IKore::wasm::WasmDungeonSession::stateDigest)
        .function("status", &IKore::wasm::WasmDungeonSession::status)
        .function("isLoaded", &IKore::wasm::WasmDungeonSession::isLoaded);
}

#endif // __EMSCRIPTEN__
