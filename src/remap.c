#include "remap.h"
#include "bt_host.h"        /* BT_MAP_DIR */
#include "log.h"

#include <stdio.h>
#include <string.h>

const char *const remap_names[REMAP_N] = {
    "cross", "circle", "square", "triangle", "l1", "r1", "l2", "r2", "l3", "r3",
    "create", "options", "ps", "touchpad", "up", "down", "left", "right"
};
const uint32_t remap_bits[REMAP_N] = {
    PAD_BTN_CROSS, PAD_BTN_CIRCLE, PAD_BTN_SQUARE, PAD_BTN_TRIANGLE, PAD_BTN_L1, PAD_BTN_R1,
    PAD_BTN_L2, PAD_BTN_R2, PAD_BTN_L3, PAD_BTN_R3, PAD_BTN_CREATE, PAD_BTN_OPTIONS,
    PAD_BTN_PS, PAD_BTN_TOUCHPAD, PAD_DPAD_UP, PAD_DPAD_DOWN, PAD_DPAD_LEFT, PAD_DPAD_RIGHT
};
enum { I_L2 = 6, I_R2 = 7 };

static int name_index(const char *s)
{
    for (int i = 0; i < REMAP_N; i++)
        if (strcmp(s, remap_names[i]) == 0) return i;
    return -1;
}

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
    return s;
}

int remap_load(const char *id, uint32_t map[REMAP_N])
{
    char path[160], line[128];
    int n = 0;

    for (int i = 0; i < REMAP_N; i++) map[i] = remap_bits[i];
    if (!id || !*id) return 0;
    snprintf(path, sizeof path, BT_MAP_DIR "/%s.map", id);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(line), *v = trim(eq + 1);
        if (strncmp(k, "remap_", 6) != 0) continue;
        int from = name_index(k + 6);
        if (from < 0) continue;
        if (strcmp(v, "none") == 0) { map[from] = 0; n++; continue; }
        int to = name_index(v);
        if (to < 0) continue;
        map[from] = remap_bits[to];
        if (to != from) n++;
    }
    fclose(f);
    if (n) log_line("remap %s: %d button override(s)", id, n);
    return n;
}

void remap_load_deadzones(const char *id, uint8_t *left_pct, uint8_t *right_pct)
{
    char path[160], line[128];

    *left_pct = 0;
    *right_pct = 0;
    if (!id || !*id) return;
    snprintf(path, sizeof path, BT_MAP_DIR "/%s.map", id);
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(line), *v = trim(eq + 1);
        uint8_t *dst = strcmp(k, "deadzone_left") == 0  ? left_pct
                     : strcmp(k, "deadzone_right") == 0 ? right_pct : NULL;
        if (!dst) continue;
        int pct = 0;
        while (*v >= '0' && *v <= '9') pct = pct * 10 + (*v++ - '0');
        *dst = (uint8_t)(pct > 99 ? 99 : pct);
    }
    fclose(f);
    if (*left_pct || *right_pct)
        log_line("deadzone %s: left %d%%, right %d%%", id, *left_pct, *right_pct);
}

/* Newton's square root: the payload links no libm. */
static float dz_sqrt(float v)
{
    if (v <= 0.0f) return 0.0f;
    float r = v > 1.0f ? v : 1.0f;
    for (int i = 0; i < 16; i++) r = 0.5f * (r + v / r);
    return r;
}

static uint8_t dz_axis(float n)
{
    int o = 128 + (int)(n * 127.0f + (n >= 0.0f ? 0.5f : -0.5f));
    return (uint8_t)(o < 0 ? 0 : o > 255 ? 255 : o);
}

void deadzone_apply(uint8_t *x, uint8_t *y, int pct)
{
    if (pct <= 0) return;
    if (pct > 99) pct = 99;
    float nx = ((int)*x - 128) / 127.0f, ny = ((int)*y - 128) / 127.0f;
    float m = dz_sqrt(nx * nx + ny * ny), d = pct / 100.0f;
    if (m <= d) { *x = 128; *y = 128; return; }
    float k = (m - d) / (1.0f - d);
    if (k > 1.0f) k = 1.0f;
    k /= m;
    *x = dz_axis(nx * k);
    *y = dz_axis(ny * k);
}

void remap_apply(const uint32_t map[REMAP_N], pad_state_t *st)
{
    uint32_t known = 0, in = st->buttons, out;
    int l2 = 0, r2 = 0;

    for (int i = 0; i < REMAP_N; i++) known |= remap_bits[i];
    out = in & ~known;
    for (int i = 0; i < REMAP_N; i++) {
        if (!(in & remap_bits[i])) continue;
        out |= map[i];
        /* A digital button sent to a trigger presses it fully. */
        if (i != I_L2 && i != I_R2) {
            if (map[i] & PAD_BTN_L2) l2 = 255;
            if (map[i] & PAD_BTN_R2) r2 = 255;
        }
    }
    /* The analog triggers follow where L2/R2 were sent. */
    if (map[I_L2] & PAD_BTN_L2 && st->l2 > l2) l2 = st->l2;
    if (map[I_R2] & PAD_BTN_L2 && st->r2 > l2) l2 = st->r2;
    if (map[I_L2] & PAD_BTN_R2 && st->l2 > r2) r2 = st->l2;
    if (map[I_R2] & PAD_BTN_R2 && st->r2 > r2) r2 = st->r2;
    /* A trigger sent to a button presses it past the usual threshold. */
    if (st->l2 >= PAD_TRIGGER_DIGITAL_THRESHOLD) out |= map[I_L2];
    if (st->r2 >= PAD_TRIGGER_DIGITAL_THRESHOLD) out |= map[I_R2];
    if (l2 >= PAD_TRIGGER_DIGITAL_THRESHOLD) out |= PAD_BTN_L2; else out &= ~PAD_BTN_L2;
    if (r2 >= PAD_TRIGGER_DIGITAL_THRESHOLD) out |= PAD_BTN_R2; else out &= ~PAD_BTN_R2;
    /* ...unless a digital source asked for it outright. */
    for (int i = 0; i < REMAP_N; i++) {
        if (i == I_L2 || i == I_R2 || !(in & remap_bits[i])) continue;
        out |= map[i];
    }
    st->buttons = out;
    st->l2 = (uint8_t)l2;
    st->r2 = (uint8_t)r2;
}
