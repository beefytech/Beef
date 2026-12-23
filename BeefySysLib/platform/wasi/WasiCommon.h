#pragma once

// The same wasm32 types and helpers as the Emscripten build
#include "../wasm/WasmCommon.h"

// Built without exceptions, so NOT_IMPL can't throw
#undef NOT_IMPL
#define NOT_IMPL BF_FATAL("Unimplemented");
