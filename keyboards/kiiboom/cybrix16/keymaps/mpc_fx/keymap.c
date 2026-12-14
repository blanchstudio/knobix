/* Knobix v1.4 : Cybrix 16 -> controleur MIDI pour MPC Live 2, configurable par le Web
 *
 * Toutes les touches ont une action reglable : Mute (toggle 127/0) ou FX.
 *   FX : rouge = OFF, bleu = ON + selectionne, vert = ON non selectionne (couleurs fixes)
 *        appui simple : OFF -> ON + selection ; vert -> selection ; bleu -> rien
 *        double appui (< DOUBLE_TAP_MS) sur un FX deja ON -> OFF
 *        les 3 encodeurs envoient les 3 CC du FX bleu (valeurs absolues 0..127)
 *   Toggle (Mute) : 127 / 0 a chaque appui ; couleurs eteinte / allumee reglables par touche (rangees 2-4)
 *   Toutes les touches Toggle de meme CC partagent leur etat (d'une page a l'autre).
 * Rangees 2..4 : 1 a 5 pages ; rangee 1 : identique sur toutes les pages.
 * Clic de chaque encodeur : rien, page precedente, page suivante ou groupe FX on/off.
 *   Groupe : les FX coches s'allument / s'eteignent ensemble ; tant que le groupe est
 *   actif, tourner l'encodeur du groupe change ensemble leur 1er parametre.
 *
 * Reglages en EEPROM, lus et ecrits par SysEx (F0 7D 4B 58 cmd ... F7) :
 *   01 HELLO              -> 41 fw_major fw_minor layout size_lo size_hi
 *   Bloc de reglages : 420 octets (knobix_cfg_t), toutes les valeurs 0..127.
 *   02 READ off_lo off_hi len          -> 42 off_lo off_hi len data...
 *   03 WRITE off_lo off_hi len data... -> 43 off_lo off_hi status   (tampon de travail)
 *   04 APPLY  (tampon -> reglages actifs, LED a jour)  -> 44 status
 *   05 SAVE   (reglages actifs -> EEPROM)             -> 45 status
 *   status : 0 = OK, 1 = erreur
 *
 * Bootloader : maintenir la touche en haut a gauche en branchant le cable.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include QMK_KEYBOARD_H
#include <string.h>
#include "qmk_midi.h"
#include "usb_device_state.h"
#include "eeconfig.h"

#define FW_MAJOR 1
#define FW_MINOR 4
#define CFG_MAGIC 0x4B
#define CFG_LAYOUT 5 /* 1 = sans nom (essais v1.3), 2 = v1.3, 3 et 4 = essais v1.4 ; convertis au demarrage */
#define OLD_SIZE 320  /* taille des layouts 1 a 3 */
#define NAME_LEN 16

#define MAX_PAGES 5
#define KEYS_PER_PAGE 12 /* rangees 2, 3 et 4 */
#define NUM_SLOTS (4 + MAX_PAGES * KEYS_PER_PAGE) /* 4 haut, puis 5 pages x 12 */
#define NUM_KNOBS 3
#define NO_SEL 0xFF
#define OWN_NONE 127
#define NUM_COLORS 10
#define F_FX 0x01
#define F_GROUP 0x02

enum { PUSH_NONE, PUSH_PREV, PUSH_NEXT, PUSH_GROUP };

/* Palette : index -> R, G, B (avant LED_LEVEL). Meme ordre que le configurateur. */
static const uint8_t palette[NUM_COLORS][3] = {
    {255, 0, 0},     /* 0 rouge */
    {255, 90, 0},    /* 1 orange */
    {255, 200, 0},   /* 2 jaune */
    {0, 255, 0},     /* 3 vert */
    {0, 200, 255},   /* 4 cyan */
    {0, 0, 255},     /* 5 bleu */
    {150, 0, 255},   /* 6 violet */
    {255, 0, 120},   /* 7 rose */
    {40, 40, 40},    /* 8 blanc faible */
    {0, 0, 0},       /* 9 eteint */
};

typedef struct __attribute__((packed)) {
    uint8_t flags; /* F_FX, F_GROUP */
    uint8_t cc;    /* Mute : CC du toggle ; FX : CC ON/OFF */
    uint8_t knob[NUM_KNOBS]; /* FX : CC des 3 parametres ; Toggle de page : knob[0] = couleur allumee propre, OWN_NONE = commune */
    uint8_t own;   /* Toggle de page : couleur eteinte propre, OWN_NONE = celle de la page */
} key_cfg_t;

typedef struct __attribute__((packed)) {
    uint8_t   magic, layout, channel, page_count;
    uint8_t   page_color[MAX_PAGES]; /* touches Toggle de page eteintes (sauf couleur propre) */
    uint8_t   page_on[MAX_PAGES];    /* touches Toggle de page allumees (sauf couleur propre) */
    uint8_t   mute_off, mute_on; /* touches Toggle de la rangee 1 */
    uint8_t   push[NUM_KNOBS];
    uint8_t   reserved;
    key_cfg_t key[NUM_SLOTS];
    char      name[NAME_LEN]; /* nom affiche par le configurateur, ASCII 32..126, complete par des 0 */
} knobix_cfg_t;

_Static_assert(sizeof(knobix_cfg_t) == EECONFIG_USER_DATA_SIZE, "taille des reglages");

static knobix_cfg_t cfg, staging;

enum custom_keycodes {
    KX_K0 = SAFE_RANGE,
    KX_K15 = KX_K0 + 15,
    KX_PUSH0,
    KX_PUSH1,
    KX_PUSH2,
};

// clang-format off
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = LAYOUT(
        KX_K0,      KX_K0 + 1,  KX_K0 + 2,  KX_K0 + 3,
        KX_K0 + 4,  KX_K0 + 5,  KX_K0 + 6,  KX_K0 + 7,
        KX_K0 + 8,  KX_K0 + 9,  KX_K0 + 10, KX_K0 + 11,
        KX_K0 + 12, KX_K0 + 13, KX_K0 + 14, KX_K15,
        /* ligne 4 de la matrice, ordre LAYOUT : [4,0], [4,2], [4,1], [4,3]
         * [4,2] = clic encodeur 0 (gauche), [4,1] = clic encodeur 1 (droite), [4,3] = gros */
        KC_NO,      KX_PUSH0,   KX_PUSH1,   KX_PUSH2
    ),
};
// clang-format on

/* ---- Reglages ------------------------------------------------------ */
static void knobix_defaults(knobix_cfg_t *c) {
    /* rangees 2-3 propres a chaque page, rangee 4 = CC 28-31 sur toutes les pages */
    static const uint8_t page_cc[MAX_PAGES][KEYS_PER_PAGE] = {
        {20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31},
        {70, 71, 72, 73, 74, 75, 76, 77, 28, 29, 30, 31},
        {78, 79, 80, 81, 82, 83, 118, 119, 28, 29, 30, 31},
        {85, 86, 87, 88, 89, 90, 91, 92, 28, 29, 30, 31},
        {3, 9, 14, 15, 16, 17, 18, 19, 28, 29, 30, 31},
    };
    static const uint8_t page_color[MAX_PAGES] = {8, 6, 3, 5, 2};
    memset(c, 0, sizeof(*c));
    c->magic        = CFG_MAGIC;
    c->layout       = CFG_LAYOUT;
    c->channel      = 0;
    c->page_count   = MAX_PAGES;
    memcpy(c->page_color, page_color, MAX_PAGES);
    memset(c->page_on, 1, MAX_PAGES);
    c->mute_off     = 8;
    c->mute_on      = 1;
    c->push[0]      = PUSH_PREV;
    c->push[1]      = PUSH_NEXT;
    c->push[2]      = PUSH_GROUP;
    memcpy(c->name, "Knobix", 6);
    for (uint8_t i = 0; i < NUM_SLOTS; i++) {
        c->key[i].own     = OWN_NONE;
        c->key[i].knob[0] = OWN_NONE; /* couleur active commune (remplace pour les FX ci-dessous) */
    }
    for (uint8_t i = 0; i < 4; i++) {
        c->key[i].flags = F_FX | (i < 3 ? F_GROUP : 0);
        c->key[i].cc    = 102 + i;
        for (uint8_t k = 0; k < NUM_KNOBS; k++) {
            c->key[i].knob[k] = 106 + 3 * i + k;
        }
    }
    for (uint8_t p = 0; p < MAX_PAGES; p++) {
        for (uint8_t j = 0; j < KEYS_PER_PAGE; j++) {
            c->key[4 + p * KEYS_PER_PAGE + j].cc = page_cc[p][j];
        }
    }
}

static bool cfg_valid(const knobix_cfg_t *c) {
    if (c->magic != CFG_MAGIC || c->layout != CFG_LAYOUT || c->channel > 15) return false;
    if (c->page_count < 1 || c->page_count > MAX_PAGES) return false;
    for (uint8_t p = 0; p < MAX_PAGES; p++) {
        if (c->page_color[p] >= NUM_COLORS || c->page_on[p] >= NUM_COLORS) return false;
    }
    if (c->mute_off >= NUM_COLORS || c->mute_on >= NUM_COLORS) return false;
    for (uint8_t n = 0; n < NUM_KNOBS; n++) {
        if (c->push[n] > PUSH_GROUP) return false;
    }
    for (uint8_t i = 0; i < NUM_SLOTS; i++) {
        const key_cfg_t *k = &c->key[i];
        if (k->flags > (F_FX | F_GROUP) || k->cc > 127) return false;
        if (k->own >= NUM_COLORS && k->own != OWN_NONE) return false;
        for (uint8_t n = 0; n < NUM_KNOBS; n++) {
            if (k->knob[n] > 127) return false;
        }
        if (!(k->flags & F_FX) && k->knob[0] >= NUM_COLORS && k->knob[0] != OWN_NONE) return false;
    }
    if (c->name[0] < 32 || c->name[0] > 126) return false;
    for (uint8_t i = 1; i < NAME_LEN; i++) {
        char ch = c->name[i];
        if (ch != 0 && (ch < 32 || ch > 126)) return false;
    }
    return true;
}

/* Anciens reglages -> layout 5. Ancien en-tete (16 octets) : magic layout channel page_count page_color[5]
 * active mute_off mute_on push[3] reserved. Layouts 1-3 (320 octets) : 4 haut, 4 bas, 5 pages x 8, nom en 304 ;
 * la rangee du bas est recopiee sur chaque page avec ses couleurs Playing/Muted. Layout 4 (416 octets, essais
 * v1.4) : 4 haut puis 5 pages x 12, nom en 400. La couleur active commune devient celle de chaque page. */
static void migrate_old(knobix_cfg_t *c, const uint8_t *old) {
    const key_cfg_t *ok     = (const key_cfg_t *)(old + 16);
    uint8_t          layout = old[1];
    memset(c, 0, sizeof(*c));
    memcpy(c, old, 4 + MAX_PAGES); /* magic, layout, channel, page_count, page_color */
    memset(c->page_on, old[9], MAX_PAGES);
    c->mute_off = old[10];
    c->mute_on  = old[11];
    memcpy(c->push, old + 12, NUM_KNOBS);
    c->layout = CFG_LAYOUT;
    if (layout == 1) {
        memcpy(c->name, "Knobix", 6);
    } else {
        memcpy(c->name, old + (layout == 4 ? 400 : OLD_SIZE - NAME_LEN), NAME_LEN);
    }
    if (layout == 4) {
        memcpy(c->key, ok, sizeof(c->key));
        return;
    }
    for (uint8_t i = 0; i < 4; i++) c->key[i] = ok[i];
    for (uint8_t p = 0; p < MAX_PAGES; p++) {
        for (uint8_t j = 0; j < 8; j++) {
            key_cfg_t k = ok[8 + p * 8 + j];
            if (layout < 3 && !(k.flags & F_FX)) k.knob[0] = OWN_NONE; /* v1.3 : couleur allumee commune */
            c->key[4 + p * KEYS_PER_PAGE + j] = k;
        }
        for (uint8_t j = 0; j < 4; j++) {
            key_cfg_t k = ok[4 + j];
            if (!(k.flags & F_FX)) {
                k.own     = old[10]; /* mute_off */
                k.knob[0] = old[11]; /* mute_on */
            }
            c->key[4 + p * KEYS_PER_PAGE + 8 + j] = k;
        }
    }
    for (uint8_t i = 0; i < 4; i++) {
        if (!(c->key[i].flags & F_FX)) c->key[i].knob[0] = OWN_NONE;
    }
}

/* ---- Etat ---------------------------------------------------------- */
static bool     on[NUM_SLOTS]; /* FX ON, ou Mute actif */
static uint8_t  selected = NO_SEL;
static uint32_t last_press[NUM_SLOTS];
static bool     waiting_second[NUM_SLOTS];
static bool     was_on[NUM_SLOTS];
static uint8_t  enc_value[NUM_SLOTS][NUM_KNOBS];
static uint32_t enc_last_turn[NUM_KNOBS];
static uint8_t  page = 0;
static bool     group_active = false;

static bool     startup_sent = false;
static bool     usb_seen     = false;
static uint16_t usb_seen_time;

static inline bool is_fx(uint8_t slot) {
    return cfg.key[slot].flags & F_FX;
}

static inline bool in_group(uint8_t slot) {
    return (cfg.key[slot].flags & (F_FX | F_GROUP)) == (F_FX | F_GROUP);
}

/* slot existant avec le nombre de pages actuel */
static inline bool slot_used(uint8_t slot) {
    return slot < 4 || (slot - 4) / KEYS_PER_PAGE < cfg.page_count;
}

static uint8_t slot_for_key(uint8_t i) {
    if (i < 4) return i;
    return 4 + page * KEYS_PER_PAGE + (i - 4);
}

/* ---- MIDI ---------------------------------------------------------- */
static void send_cc(uint8_t cc, uint8_t value) {
    midi_send_cc(&midi_device, cfg.channel, cc, value);
}

static void send_state(uint8_t cc, bool state, bool pulse) {
    if (pulse) {
        send_cc(cc, CC_ON);
        send_cc(cc, CC_OFF);
    } else {
        send_cc(cc, state ? CC_ON : CC_OFF);
    }
}

/* ---- FX ------------------------------------------------------------ */
static void fx_turn_on_and_select(uint8_t slot) {
    on[slot] = true;
    selected = slot;
    send_state(cfg.key[slot].cc, true, FX_PULSE_MODE);
}

static void fx_turn_off(uint8_t slot) {
    on[slot] = false;
    if (in_group(slot)) {
        group_active = false;
    }
    if (selected == slot) {
        selected = NO_SEL;
    }
    send_state(cfg.key[slot].cc, false, FX_PULSE_MODE);
}

static void fx_pressed(uint8_t slot) {
    if (waiting_second[slot] && timer_elapsed32(last_press[slot]) < DOUBLE_TAP_MS) {
        waiting_second[slot] = false;
        if (was_on[slot] && on[slot]) {
            fx_turn_off(slot);
        }
        return;
    }
    was_on[slot]         = on[slot];
    waiting_second[slot] = true;
    last_press[slot]     = timer_read32();
    if (!on[slot]) {
        fx_turn_on_and_select(slot);
    } else if (selected != slot) {
        selected = slot;
    }
}

static void mute_pressed(uint8_t slot) {
    on[slot] = !on[slot];
    /* les autres touches Toggle du meme CC (autres pages) suivent */
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (s != slot && slot_used(s) && !is_fx(s) && cfg.key[s].cc == cfg.key[slot].cc) on[s] = on[slot];
    }
    send_state(cfg.key[slot].cc, on[slot], MUTE_PULSE_MODE);
}

/* ---- Groupe -------------------------------------------------------- */
static void group_toggle(void) {
    if (!group_active) {
        for (uint8_t s = 0; s < NUM_SLOTS; s++) {
            if (slot_used(s) && in_group(s) && !on[s]) {
                on[s] = true;
                send_state(cfg.key[s].cc, true, FX_PULSE_MODE);
            }
        }
        group_active = true;
    } else {
        for (uint8_t s = 0; s < NUM_SLOTS; s++) {
            if (slot_used(s) && in_group(s) && on[s]) {
                fx_turn_off(s);
            }
        }
        group_active = false;
    }
}

static uint8_t step_for(uint8_t knob) {
    uint8_t step = timer_elapsed32(enc_last_turn[knob]) < ENC_FAST_MS ? ENC_FAST_STEP : 1;
    enc_last_turn[knob] = timer_read32();
    return step;
}

static void bump(uint8_t slot, uint8_t knob, bool up, uint8_t step) {
    uint8_t *value = &enc_value[slot][knob];
    int16_t  next  = (int16_t)*value + (up ? step : -step);
    if (next < 0) next = 0;
    if (next > 127) next = 127;
    if (next != *value) {
        *value = (uint8_t)next;
        send_cc(cfg.key[slot].knob[knob], *value);
    }
}

static void group_turn(uint8_t knob, bool up) {
    uint8_t step = step_for(knob);
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (slot_used(s) && in_group(s)) {
            bump(s, 0, up, step); /* 1er parametre de chaque FX du groupe */
        }
    }
}

/* ---- Pages --------------------------------------------------------- */
static void page_step(bool next) {
    uint8_t n = cfg.page_count;
    page      = next ? (page + 1) % n : (page + n - 1) % n;
}

static void push_pressed(uint8_t knob) {
    switch (cfg.push[knob]) {
        case PUSH_PREV: page_step(false); break;
        case PUSH_NEXT: page_step(true); break;
        case PUSH_GROUP: group_toggle(); break;
        default: break;
    }
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (keycode >= KX_K0 && keycode <= KX_K15) {
        if (record->event.pressed) {
            uint8_t slot = slot_for_key(keycode - KX_K0);
            if (is_fx(slot)) {
                fx_pressed(slot);
            } else {
                mute_pressed(slot);
            }
        }
        return false;
    }
    if (keycode >= KX_PUSH0 && keycode <= KX_PUSH2) {
        if (record->event.pressed) {
            push_pressed(keycode - KX_PUSH0);
        }
        return false;
    }
    return true;
}

bool encoder_update_user(uint8_t index, bool clockwise) {
    if (index >= NUM_KNOBS) return false;
    bool reverse = index == 0 ? ENC_REVERSE_0 : (index == 1 ? ENC_REVERSE_1 : ENC_REVERSE_2);
    bool up      = reverse ? !clockwise : clockwise;
    if (group_active && cfg.push[index] == PUSH_GROUP) {
        group_turn(index, up);
        return false;
    }
    if (selected == NO_SEL || !is_fx(selected)) {
        return false;
    }
    bump(selected, index, up, step_for(index));
    return false;
}

/* ---- Application d'une nouvelle config ------------------------------ */
static void apply_staging(void) {
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if ((staging.key[s].flags & F_FX) != (cfg.key[s].flags & F_FX)) {
            /* action changee : etat remis a zero */
            on[s]             = false;
            waiting_second[s] = false;
            for (uint8_t k = 0; k < NUM_KNOBS; k++) {
                enc_value[s][k] = ENC_START_VALUE;
            }
            if (selected == s) selected = NO_SEL;
        }
    }
    cfg = staging;
    if (page >= cfg.page_count) page = 0;
    if (selected != NO_SEL && !slot_used(selected)) selected = NO_SEL;
    bool any = false;
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (slot_used(s) && in_group(s) && on[s]) any = true;
    }
    if (!any) group_active = false;
}

/* ---- SysEx --------------------------------------------------------- */
#define SX_MAX 48
static uint8_t rx[SX_MAX];
static bool    rx_overflow;

static void sx_reply(uint8_t cmd, const uint8_t *payload, uint8_t n) {
    uint8_t buf[SX_MAX];
    if (n > SX_MAX - 6) return;
    buf[0] = 0xF0;
    buf[1] = 0x7D;
    buf[2] = 0x4B;
    buf[3] = 0x58;
    buf[4] = cmd;
    memcpy(buf + 5, payload, n);
    buf[5 + n] = 0xF7;
    midi_send_array(&midi_device, 6 + n, buf);
}

static void sx_handle(uint16_t n) {
    if (n < 6 || rx[1] != 0x7D || rx[2] != 0x4B || rx[3] != 0x58) return;
    uint8_t  cmd  = rx[4];
    uint8_t *p    = rx + 5;
    uint16_t plen = n - 6;
    uint8_t  out[40];
    switch (cmd) {
        case 0x01: /* HELLO */
            staging = cfg;
            out[0]  = FW_MAJOR;
            out[1]  = FW_MINOR;
            out[2]  = CFG_LAYOUT;
            out[3]  = sizeof(knobix_cfg_t) & 0x7F;
            out[4]  = sizeof(knobix_cfg_t) >> 7;
            sx_reply(0x41, out, 5);
            break;
        case 0x02: { /* READ */
            if (plen < 3) return;
            uint16_t off = p[0] | (p[1] << 7);
            uint8_t  len = p[2];
            out[0] = p[0];
            out[1] = p[1];
            if (len > 32 || off + len > sizeof(knobix_cfg_t)) {
                out[2] = 0;
                sx_reply(0x42, out, 3);
                return;
            }
            out[2] = len;
            memcpy(out + 3, (const uint8_t *)&cfg + off, len);
            sx_reply(0x42, out, 3 + len);
            break;
        }
        case 0x03: { /* WRITE */
            if (plen < 3) return;
            uint16_t off = p[0] | (p[1] << 7);
            uint8_t  len = p[2];
            out[0] = p[0];
            out[1] = p[1];
            out[2] = 1;
            if (len <= 32 && plen == 3u + len && off + len <= sizeof(knobix_cfg_t)) {
                memcpy((uint8_t *)&staging + off, p + 3, len);
                out[2] = 0;
            }
            sx_reply(0x43, out, 3);
            break;
        }
        case 0x04: /* APPLY */
            if (cfg_valid(&staging)) {
                apply_staging();
                out[0] = 0;
            } else {
                staging = cfg;
                out[0]  = 1;
            }
            sx_reply(0x44, out, 1);
            break;
        case 0x05: /* SAVE */
            eeconfig_update_user_datablock(&cfg, 0, sizeof(cfg));
            out[0] = 0;
            sx_reply(0x45, out, 1);
            break;
        default:
            break;
    }
}

static void sysex_cb(MidiDevice *device, uint16_t start, uint8_t length, uint8_t *data) {
    if (start == 0) rx_overflow = false;
    for (uint8_t i = 0; i < length; i++) {
        uint16_t pos = start + i;
        if (pos < SX_MAX) {
            rx[pos] = data[i];
        } else {
            rx_overflow = true;
        }
        if (data[i] == 0xF7) {
            if (!rx_overflow) sx_handle(pos + 1);
            return;
        }
    }
}

/* ---- Demarrage ----------------------------------------------------- */
void keyboard_post_init_user(void) {
    if (eeconfig_is_user_datablock_valid()) {
        eeconfig_read_user_datablock(&cfg, 0, sizeof(cfg));
        if (cfg.magic == CFG_MAGIC && cfg.layout >= 1 && cfg.layout <= 4) {
            static uint8_t old[416];
            memcpy(old, &cfg, sizeof(old));
            migrate_old(&cfg, old);
        }
    }
    if (!cfg_valid(&cfg)) {
        knobix_defaults(&cfg);
    }
    staging = cfg;
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        for (uint8_t k = 0; k < NUM_KNOBS; k++) {
            enc_value[s][k] = ENC_START_VALUE;
        }
    }
    midi_register_sysex_callback(&midi_device, sysex_cb);
    /* fond noir : seules nos couleurs s'affichent */
    rgb_matrix_enable_noeeprom();
    rgb_matrix_mode_noeeprom(RGB_MATRIX_SOLID_COLOR);
    rgb_matrix_sethsv_noeeprom(0, 0, 0);
}

void housekeeping_task_user(void) {
    if (startup_sent) {
        return;
    }
    if (usb_device_state_get_configure_state() != USB_DEVICE_STATE_CONFIGURED) {
        usb_seen = false;
        return;
    }
    if (!usb_seen) {
        usb_seen      = true;
        usb_seen_time = timer_read();
        return;
    }
    if (timer_elapsed(usb_seen_time) >= STARTUP_DELAY_MS) {
        startup_sent = true;
#if STARTUP_SEND_FX_OFF
        for (uint8_t s = 0; s < NUM_SLOTS; s++) {
            if (slot_used(s) && is_fx(s)) {
                send_cc(cfg.key[s].cc, CC_OFF);
            }
        }
#endif
    }
}

/* ---- LED ----------------------------------------------------------- */
static void set_key_rgb(uint8_t row, uint8_t col, uint8_t r, uint8_t g, uint8_t b) {
    uint8_t led = g_led_config.matrix_co[row][col];
    if (led == NO_LED) {
        return;
    }
    rgb_matrix_set_color(led, (uint16_t)r * LED_LEVEL / 255, (uint16_t)g * LED_LEVEL / 255, (uint16_t)b * LED_LEVEL / 255);
}

static void set_key_palette(uint8_t row, uint8_t col, uint8_t color) {
    if (color >= NUM_COLORS) color = NUM_COLORS - 1;
    set_key_rgb(row, col, palette[color][0], palette[color][1], palette[color][2]);
}

bool rgb_matrix_indicators_user(void) {
    for (uint8_t i = 0; i < 16; i++) {
        uint8_t row = i / 4, col = i % 4;
        uint8_t s   = slot_for_key(i);
        if (is_fx(s)) {
            if (!on[s]) {
                set_key_rgb(row, col, COLOR_FX_OFF);
            } else if (selected == s) {
                set_key_rgb(row, col, COLOR_FX_SELECTED);
            } else {
                set_key_rgb(row, col, COLOR_FX_ON);
            }
        } else if (s < 4) {
            set_key_palette(row, col, on[s] ? cfg.mute_on : cfg.mute_off);
        } else if (on[s]) {
            uint8_t act = cfg.key[s].knob[0];
            set_key_palette(row, col, act != OWN_NONE ? act : cfg.page_on[page]);
        } else {
            uint8_t own = cfg.key[s].own;
            set_key_palette(row, col, own != OWN_NONE ? own : cfg.page_color[page]);
        }
    }
    return false;
}
