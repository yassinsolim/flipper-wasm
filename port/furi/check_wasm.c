/*
 * furi_crash / furi_halt for the webassembly build (replaces furi/core/check.c).
 * a crash is reported to javascript, which can reboot the module and show the
 * message on the next boot, like the device does after a watchdog reset.
 * gpl-3.0-or-later.
 */
#include <stdio.h>
#include <stdlib.h>

#include <emscripten.h>

#include <furi.h>

EM_JS(void, flipper_js_crash, (const char* message, const char* file, int line, int halt), {
    const text = UTF8ToString(message);
    const where = UTF8ToString(file) + ":" + line;
    if(Module["onFlipperCrash"]) Module["onFlipperCrash"](text, where, !!halt);
});

static const char* furi_wasm_crash_text(const void* message) {
    if(message == NULL) return "Fatal Error";
    if(message == (const void*)__FURI_ASSERT_MESSAGE_FLAG) return "furi_assert failed";
    if(message == (const void*)__FURI_CHECK_MESSAGE_FLAG) return "furi_check failed";
    return (const char*)message;
}

static FURI_NORETURN void furi_wasm_die(const void* message, const char* file, int line, int halt) {
    const char* text = furi_wasm_crash_text(message);
    const char* thread_name = "(no thread)";
    if(furi_kernel_is_running() && !FURI_IS_IRQ_MODE()) {
        const char* name = furi_thread_get_name(furi_thread_get_current_id());
        if(name) thread_name = name;
    }
    fprintf(
        stderr,
        "\n[furi] %s: %s at %s:%d in %s\n",
        halt ? "halt" : "crash",
        text,
        file,
        line,
        thread_name);
    flipper_js_crash(text, file, line, halt);
    abort();
}

FURI_NORETURN void __furi_crash_wasm(const void* message, const char* file, int line) {
    furi_wasm_die(message, file, line, 0);
}

FURI_NORETURN void __furi_halt_wasm(const void* message, const char* file, int line) {
    furi_wasm_die(message, file, line, 1);
}

FURI_NORETURN void __furi_crash_implementation(void) {
    furi_wasm_die(NULL, "unknown", 0, 0);
}

FURI_NORETURN void __furi_halt_implementation(void) {
    furi_wasm_die(NULL, "unknown", 0, 1);
}
