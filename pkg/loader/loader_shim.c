// SPDX-License-Identifier: MIT OR Apache-2.0
#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef uint64_t U;
typedef uint32_t Status;
typedef struct SystemFrame {
    U tick; float fixed_dt, chunk_size;
    uint32_t role, phase, system_index, lane;
    _Bool is_prediction_step;
} SystemFrame;
_Static_assert(sizeof(SystemFrame) == 40, "SystemFrame ABI");
typedef struct { U magic; uint32_t version, reserved; U compiler; uint8_t hash[32]; U counts[8]; } Table;
typedef struct { uint32_t op; U a, b, len, cap; } Call;
typedef struct { Status status; U a, b, len; } Result;
typedef Result (*HostCall)(void *, Call, const uint8_t *, uint8_t *);
typedef Result (*Callback)(void *, uint32_t, U, U, const uint8_t *, size_t, uint8_t *, size_t);
typedef struct { void *ctx; Callback call; } Bridge;
typedef struct {
    void *lib;
    const Table *(*entry)(void);
    Status (*manifest)(uint8_t *, U);
    Status (*bind_ids)(void *, HostCall, uint16_t *, U);
    Status (*run_system)(U, const SystemFrame *, const uint16_t *, U, void *, HostCall);
    Status (*step_probe)(U, U, const SystemFrame *, const uint16_t *, U, void *, HostCall);
    Status (*generate_chunk)(U, U, int32_t, int32_t, int32_t, float, U, uint8_t *, U, U *);
    U (*code)(void);
    const char *(*message)(void);
} Module;
/* The loader reads these immediately after a failed export. Shared read-only
 * calls (including chunk generation) must not race on module scratch space. */
static _Thread_local U last_trap;
static _Thread_local char last_text[257];
enum { MAX_HOST_IO_BYTES = 64 * 1024 * 1024 };
static Result host(void *ctx, Call c, const uint8_t *in, uint8_t *out) {
    Bridge *b = ctx;
    uintptr_t i = (uintptr_t)in, o = (uintptr_t)out;
    if (!b || c.op > 37 || (!in && c.len) || (!out && c.cap) ||
        c.len > MAX_HOST_IO_BYTES || c.cap > MAX_HOST_IO_BYTES ||
        c.len > UINTPTR_MAX - i || c.cap > UINTPTR_MAX - o ||
        (c.len && c.cap && i < o + c.cap && o < i + c.len))
        return (Result){.status = 1};
    return b->call(b->ctx, c.op, c.a, c.b, in, c.len, out, c.cap);
}
static Status checked(Module *m, Status status) {
    return (last_trap = m->code()) ? 5 : status;
}
U mycelium_loader_code(Module *m) { (void)m; return last_trap; }
const char *mycelium_loader_message(Module *m) {
    const char *msg = last_trap && m->message ? m->message() : NULL;
    size_t n = 0;
    while (msg && n < sizeof last_text - 1 && msg[n]) { last_text[n] = msg[n]; ++n; }
    last_text[n] = 0; return last_text;
}
void mycelium_loader_close(Module *m) { dlclose(m->lib); free(m); }
Module *mycelium_loader_open(const char *path, size_t n) {
    if (n < 2 || path[n-1] || memchr(path, 0, n-1)) return NULL;
    Module *m = calloc(1, sizeof *m);
    if (m && !(m->lib = dlopen(path, RTLD_NOW | RTLD_LOCAL))) { free(m); return NULL; }
    return m;
}
Status mycelium_loader_entry(Module *m, Table *out) {
#define LOAD(field, name, required) do { \
    void *sym = dlsym(m->lib, name); \
    if (!sym && (required)) return 4; \
    if (sym) memcpy(&m->field, &sym, sizeof m->field); \
} while (0)
    LOAD(entry, "mycelium_logic_entry", 1);
    LOAD(manifest, "mycelium_logic_manifest", 1);
    LOAD(bind_ids, "mycelium_logic_bind_ids", 1);
    LOAD(run_system, "mycelium_logic_run_system", 1);
    LOAD(step_probe, "mycelium_logic_step_probe", 1);
    LOAD(generate_chunk, "mycelium_logic_generate_chunk", 1);
    LOAD(code, "blood_last_trap_code", 1);
    LOAD(message, "blood_last_trap_msg", 0);
#undef LOAD
    const Table *table = m->entry();
    if (checked(m, 0)) return 5;
    if (!table || (uintptr_t)table % _Alignof(Table)) return 1;
    memset(out, 0, sizeof *out);
    memcpy(out, table, offsetof(Table, counts));
    if (out->magic == 0x4d5943454c4f4749ULL && out->version == 5 && !out->reserved)
        memcpy(out->counts, table->counts, sizeof out->counts);
    return 0;
}
Status mycelium_loader_manifest(Module *m, uint8_t *out, size_t cap) {
    return checked(m, m->manifest(out, cap));
}
Status mycelium_loader_dispatch(Module *m, uint32_t kind, U index, U step, const SystemFrame *frame, uint16_t *ids, size_t count, void *ctx, Callback cb) {
    Bridge b = {ctx, cb};
    if (!kind) return checked(m, m->bind_ids(&b, host, ids, count));
    if (kind == 1) return checked(m, m->run_system(index, frame, ids, count, &b, host));
    return checked(m, m->step_probe(index, step, frame, ids, count, &b, host));
}
Status mycelium_loader_generate(Module *m, U index, U seed, int32_t x, int32_t y, int32_t z, float size,
                               U stage_seed, uint8_t *out, size_t cap, U *len) {
    return checked(m, m->generate_chunk(index, seed, x, y, z, size, stage_seed, out, cap, len));
}
