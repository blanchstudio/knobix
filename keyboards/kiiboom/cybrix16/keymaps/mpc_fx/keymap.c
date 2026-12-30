/* Knobix v1.5 : Cybrix 16 -> controleur MIDI pour MPC Live 2, configurable par le Web
 *
 * Toutes les touches ont une action reglable : Mute (toggle 127/0), FX ou Sequencer.
 *   Sequencer (v1.5): the key plays one of the 12 sequences stored in the keyboard (imported from a
 *        "jx08-sequence" JSON file by the configurator) on its own MIDI channel, in sync with the
 *        incoming MIDI clock (Start / Stop / Continue / Song Position / Clock, 24 ppqn, 4/4).
 *        Press: optional Bank Select + Program Change, then the key blinks red in time until the next
 *        bar, where the sequence starts and loops; the key then blinks in its colour.
 *        Press while playing: stops at the next bar (blinks colour / red). Press while waiting: cancel.
 *        MIDI Stop ends every playing sequence; waiting keys start on the next Start.
 *        Follow master (LCH_FOLLOW): the sequence also starts by itself at each Start or Continue.
 *   Sequencer page (F_PAGE, v1.5): rows 1-4 of that page are the 16 steps of one bar of a sequence, no FX and no Toggle.
 *        Tap = step added, then muted / unmuted (it keeps its notes); held + click of a small knob = deleted; hold + turn = note, velocity, octave, chance (big knob pressed); every audible change is
 *        sent at once as a short note. No key held: bar shown, number of bars, steps per bar. Double click on the big
 *        knob = save. Big knob held + any key = play / stop; pressed and turned = octave of the whole sequence. One click = Pads: the keys
 *        play the scale; big knob held for 1 s = record them. See "Sequencer page" below.
 *   FX : rouge = OFF, bleu = ON + selectionne, vert = ON non selectionne (couleurs fixes)
 *        appui simple : OFF -> ON + selection ; vert -> selection ; bleu -> rien
 *        double appui (< DOUBLE_TAP_MS) sur un FX deja ON -> OFF
 *        les 3 encodeurs envoient les 3 CC du FX bleu (valeurs absolues 0..127)
 *   FX in Hold mode (F_HOLD, v1.5): ON only while the key is held. Red = OFF, green = held (ON), blue = OFF but
 *        selected: the knobs edit it. ON as soon as the key is pressed (no delay), OFF on release, then blue.
 *        Back to red after HOLD_EDIT_MS without use.
 *        In the FX group, the group push still switches it on and off with the others.
 *   Toggle (Mute) : 127 / 0 a chaque appui ; couleurs eteinte / allumee reglables par touche (rangees 2-4)
 *   Toutes les touches Toggle de meme CC partagent leur etat (d'une page a l'autre).
 * Rangees 2..4 : 1 a 5 pages ; rangee 1 : identique sur toutes les pages.
 * Clic de chaque encodeur : rien, page precedente, page suivante ou groupe FX on/off.
 *   Groupe : les FX coches s'allument / s'eteignent ensemble ; tant que le groupe est
 *   actif, tourner l'encodeur du groupe change ensemble leur 1er parametre.
 *
 * Reglages en EEPROM, lus et ecrits par SysEx (F0 7D 4B 58 cmd ... F7) :
 *   01 HELLO              -> 41 fw_major fw_minor layout size_lo size_hi features (bit 0 = FX Hold mode, bit 1 = Sequencer pages, bit 2 = Follow master, bit 3 = muted steps)
 *   Bloc de reglages : 2000 octets (knobix_cfg_t : 416 + 12 sequences x 132), toutes les valeurs 0..127.
 *   02 READ off_lo off_hi len          -> 42 off_lo off_hi len data...
 *   03 WRITE off_lo off_hi len data... -> 43 off_lo off_hi status   (tampon de travail)
 *   04 APPLY  (tampon -> reglages actifs, LED a jour)  -> 44 status
 *   05 SAVE   (reglages actifs -> EEPROM)             -> 45 status
 *   status : 0 = OK, 1 = erreur
 *   46 CHANGED flags : sent by Knobix alone, once a HELLO was received, after a change made on the keys of a
 *        Sequencer page: bit 0 = settings changed, bit 1 = settings saved. APPLY then answers 1 until the settings
 *        are read again from offset 0, so that an editor cannot overwrite a change it has not seen.
 *   47 VIEW page pads bar octave : sent by Knobix alone when a Sequencer page shows something else, and after a READ of
 *        offset 0: pads 1 = Pads, 0 = Steps; bar 0..7; octave 0..4 (2 = as set).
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
#define FW_MINOR 5
#define CFG_MAGIC 0x4B
#define CFG_LAYOUT 6 /* 5 = v1.5 test builds (fixed sequences), 6 = v1.5 (sequence pool); 1 = sans nom (essais v1.3), 2 = v1.3, 3 = essais v1.4 (320 octets), 4 = v1.4 (416) ; convertis au demarrage */
#define V14_SIZE 416 /* layouts 4 and 5 = this block without the sequence pool */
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
#define F_HOLD 0x08 /* with F_FX: Hold mode (ON while held) instead of On/Off */
#define F_PAGE 0x10 /* the 12 keys of a Sequencer page, all alike; the first one holds its settings: cc = sequence, knob[0] = MIDI channel, knob[1] = launch (as for F_SEQ) */
#define FEATURES 0x0F /* HELLO: bit 0 = F_HOLD known, bit 1 = F_PAGE known, bit 2 = LCH_FOLLOW known, bit 3 = STEP_MUTED known */
#define F_SEQ 0x04 /* Sequencer key: cc = sequence 0..NUM_SEQS-1 (127 = none), knob[0] = MIDI channel 0..15, knob[1] = launch (LCH_*), own = colour */
#define LCH_START_MASK 0x03 /* knob[1] of a Sequencer key, bits 0-1: start at the next bar (0), the next beat (1) or now (2) */
#define LCH_BAR 0
#define LCH_BEAT 1
#define LCH_NOW 2
#define LCH_ONCE 0x04       /* play the sequence once instead of looping */
#define LCH_STOP_NOW 0x08   /* a second tap stops at once instead of at the end of the bar */
#define LCH_FOLLOW 0x10     /* starts by itself with the Start or Continue of the clock master */
#define LCH_ALL 0x1F

/* ---- Sequences (v1.5) ----
 * The sequences sit one after the other in a pool (seq_pool), in the format of the step sequencer:
 * 1 to 8 bars, 1 to 16 steps per bar, each bar with its own root, scale and octave, each step a set
 * of scale degrees (several = a chord). Every byte is 0..127 (sent over SysEx).
 *   0-1   record size, 7 bits + 7 bits (0 = end of the pool)
 *   2-13  name, ASCII 32..126, padded with 0
 *   14    SQF_* flags
 *   15-17 bank MSB, bank LSB, program
 *   18    steps per bar 1..16      19 bars 1..8
 *   20    swing 50..75 %           21 gate 1..100 %
 *   22-23 tempo of the editor (bpm, 7 + 7 bits, not used: the tempo comes from the MIDI clock)
 *   24    MIDI channel suggested for a key, 0 = none, 1..16
 *   25+   per bar: root 0..11, scale 0..5 | octave 0..5 << 3
 *   then  bars x steps per bar x 3 bytes: degrees 0-6, degrees 7-12 (+ STEP_MUTED), STF_* flags */
#define NUM_SEQS 16
#define SEQ_NAME_LEN 12
#define SEQ_HEAD 25
#define SEQ_MAX_BARS 8
#define SEQ_MAX_LEN 16
#define SQF_PC 0x01        /* send a Program Change before the sequence */
#define SQF_MSB 0x02       /* send Bank Select MSB (CC 0) before it */
#define SQF_LSB 0x04       /* send Bank Select LSB (CC 32) before it */
#define SQF_CHORD 0x08     /* chord mode of the editor (shown only) */
#define SQF_GENERIC 0x10   /* unused since v1.5 (was: other synth than the JX-08) */
#define SQF_COND 0x20      /* steps have a 4th byte: their condition (A:B) */
#define SQF_ALL 0x3F
#define STEP_MUTED 0x40    /* in the second byte: the step keeps its notes and settings but is silent */
#define STF_ACCENT 0x01    /* velocity bit 0 (accent) */
#define STF_SLIDE 0x02     /* slide: the notes are held until the next step starts (legato) */
#define STF_OCT_UP 0x04    /* one octave up */
#define STF_OCT_DOWN 0x08  /* one octave down */
#define STF_PROBA_SHIFT 4  /* bits 4-5: probability 100, 75, 50, 25 % */
#define STF_VEL_LOW 0x40   /* velocity bit 1, inverted: level = (low ? 0 : 2) + accent -> 40, 64, 88, 124 */
/* condition byte (4th byte, sequences with SQF_COND): 0 = always, else bits 0-2 = A-1, bits 3-5 = B-1 (2..8):
 * the step plays on pass A of every B passes of the sequence */
#define NUM_SCALES 6
#define CHORD_MAX 8        /* notes played per step at most (the lowest ones) */
#define SUB_PER_CLOCK 4 /* MIDI clocks are interpolated in 4 sub-ticks */
#define CLOCKS_PER_STEP 6 /* a step is a 16th note */
#define SUB_PER_STEP (SUB_PER_CLOCK * CLOCKS_PER_STEP)
#define CLOCKS_PER_BAR 96 /* 4/4 */

/* rows of the editor, from the bottom: the scale, then its octave (scale_count rows), then more notes up to 13 rows, used
 * by chords wider than an octave. Same order as the configurator. */
static const uint8_t scale_rows[NUM_SCALES][13] = {
    {0, 2, 3, 5, 7, 8, 10, 12, 14, 15, 17, 19, 20},      /* minor */
    {0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21},      /* major */
    {0, 2, 3, 5, 7, 9, 10, 12, 14, 15, 17, 19, 21},      /* dorian */
    {0, 1, 3, 5, 7, 8, 10, 12, 13, 15, 17, 19, 20},      /* phrygian */
    {0, 3, 5, 7, 10, 12, 15, 17, 19, 22, 24, 27, 29},    /* minor pentatonic */
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12},          /* chromatic */
};
static const uint8_t scale_count[NUM_SCALES] = {8, 8, 8, 8, 6, 13};
static const uint8_t proba_of[4] = {100, 75, 50, 25};
static const uint8_t vel_of[4]   = {SEQ_VEL_SOFT, SEQ_VEL_MEDIUM, SEQ_VEL_NORMAL, SEQ_VEL_ACCENT};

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
    uint8_t flags; /* F_FX, F_GROUP, F_HOLD */
    uint8_t cc;    /* Mute : CC du toggle ; FX : CC ON/OFF */
    uint8_t knob[NUM_KNOBS]; /* FX : CC des 3 parametres ; Toggle de page : knob[0] = couleur allumee propre, OWN_NONE = commune */
    uint8_t own;   /* Toggle de page : couleur eteinte propre, OWN_NONE = celle de la page */
} key_cfg_t;

typedef struct __attribute__((packed)) {
    uint8_t   magic, layout, channel, page_count;
    uint8_t   page_color[MAX_PAGES];
    uint8_t   active_color; /* touches Toggle de page allumees (sauf couleur propre) */
    uint8_t   mute_off, mute_on; /* touches Toggle de la rangee 1 */
    uint8_t   push[NUM_KNOBS];
    uint8_t   reserved;
    key_cfg_t key[NUM_SLOTS];
    char      name[NAME_LEN]; /* nom affiche par le configurateur, ASCII 32..126, complete par des 0 */
    uint8_t   seq_pool[EECONFIG_USER_DATA_SIZE - V14_SIZE]; /* v1.5: the sequences, see above */
} knobix_cfg_t;

_Static_assert(sizeof(knobix_cfg_t) == EECONFIG_USER_DATA_SIZE, "taille des reglages");
/* QMK core settings (eeprom_core_t, 37 bytes at the pinned QMK commit) come first in the logical EEPROM */
_Static_assert(37 + EECONFIG_USER_DATA_SIZE <= WEAR_LEVELING_LOGICAL_SIZE, "settings do not fit in the emulated EEPROM");

static knobix_cfg_t cfg, staging;
static uint16_t     seq_at[NUM_SEQS]; /* offset of each sequence of cfg in the pool */
static uint8_t      seq_total;        /* sequences in cfg */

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
    c->active_color = 1;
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

/* checks the sequence pool of c; fills at[] with the offset of each sequence. Number of sequences, -1 if invalid. */
static int8_t seq_index(const knobix_cfg_t *c, uint16_t *at) {
    const uint8_t *p   = c->seq_pool;
    uint16_t       pos = 0, max = sizeof(c->seq_pool);
    int8_t         n   = 0;
    for (uint16_t i = 0; i < max; i++) {
        if (p[i] > 127) return -1;
    }
    while (pos + 2 <= max) {
        uint16_t size = p[pos] | (uint16_t)p[pos + 1] << 7;
        if (size == 0) return n;
        if (n >= NUM_SEQS || size < SEQ_HEAD || pos + size > max) return -1;
        const uint8_t *r = p + pos;
        for (uint8_t i = 0; i < SEQ_NAME_LEN; i++) {
            if (r[2 + i] != 0 && r[2 + i] < 32) return -1;
        }
        uint8_t len = r[18], bars = r[19];
        if (r[14] > SQF_ALL || len < 1 || len > SEQ_MAX_LEN || bars < 1 || bars > SEQ_MAX_BARS) return -1;
        if (r[20] < 50 || r[20] > 75 || r[21] < 1 || r[21] > 100 || r[24] > 16) return -1;
        uint8_t stride = (r[14] & SQF_COND) ? 4 : 3;
        if (size != SEQ_HEAD + bars * 2 + (uint16_t)bars * len * stride) return -1;
        if (stride == 4) {
            for (uint16_t i = 0; i < (uint16_t)bars * len; i++) {
                uint8_t c = r[SEQ_HEAD + bars * 2 + i * 4 + 3];
                if (c && ((c >> 3) < 1 || (c & 7) > (c >> 3) || c > 0x3F)) return -1;
            }
        }
        for (uint8_t b = 0; b < bars; b++) {
            const uint8_t *bb = r + SEQ_HEAD + b * 2;
            if (bb[0] > 11 || (bb[1] & 7) >= NUM_SCALES || (bb[1] >> 3) > 5) return -1;
        }
        if (at) at[n] = pos;
        n++;
        pos += size;
    }
    return pos == max ? n : -1;
}

static void seq_reindex(void) {
    int8_t n  = seq_index(&cfg, seq_at);
    seq_total = n > 0 ? n : 0;
}

static bool cfg_valid(const knobix_cfg_t *c) {
    if (c->magic != CFG_MAGIC || c->layout != CFG_LAYOUT || c->channel > 15) return false;
    if (c->page_count < 1 || c->page_count > MAX_PAGES) return false;
    for (uint8_t p = 0; p < MAX_PAGES; p++) {
        if (c->page_color[p] >= NUM_COLORS) return false;
    }
    if (c->active_color >= NUM_COLORS || c->mute_off >= NUM_COLORS || c->mute_on >= NUM_COLORS) return false;
    for (uint8_t n = 0; n < NUM_KNOBS; n++) {
        if (c->push[n] > PUSH_GROUP) return false;
    }
    for (uint8_t i = 0; i < NUM_SLOTS; i++) {
        const key_cfg_t *k = &c->key[i];
        if (k->cc > 127) return false;
        if (k->flags == F_PAGE) {
            if (i < 4 || c->key[i - (i - 4) % KEYS_PER_PAGE].flags != F_PAGE || k->knob[0] > 15) return false;
        } else if (c->key[i < 4 ? i : i - (i - 4) % KEYS_PER_PAGE].flags == F_PAGE) {
            return false; /* a page is a Sequencer page as a whole */
        } else if (k->flags == F_SEQ) {
            if (k->knob[0] > 15 || k->own >= NUM_COLORS) return false; /* cc past the last sequence = no sequence */
        } else if ((k->flags & ~(F_FX | F_GROUP | F_HOLD)) || ((k->flags & F_HOLD) && !(k->flags & F_FX))) {
            return false;
        }
        if (k->own >= NUM_COLORS && k->own != OWN_NONE) return false;
        for (uint8_t n = 0; n < NUM_KNOBS; n++) {
            if (k->knob[n] > 127) return false;
        }
        if (!(k->flags & (F_FX | F_SEQ | F_PAGE)) && k->knob[0] >= NUM_COLORS && k->knob[0] != OWN_NONE) return false;
    }
    if (seq_index(c, NULL) < 0) return false;
    if (c->name[0] < 32 || c->name[0] > 126) return false;
    for (uint8_t i = 1; i < NAME_LEN; i++) {
        char ch = c->name[i];
        if (ch != 0 && (ch < 32 || ch > 126)) return false;
    }
    return true;
}

/* Reglages des layouts 1 a 3 (320 octets : 4 haut, 4 bas, 5 pages x 8, nom en 304) -> layout 4.
 * La rangee du bas est recopiee sur chaque page, avec ses couleurs Playing/Muted comme couleurs propres. */
static void migrate_old(knobix_cfg_t *c, const uint8_t *old) {
    const key_cfg_t *ok     = (const key_cfg_t *)(old + 16);
    uint8_t          layout = old[1];
    memset(c, 0, sizeof(*c)); /* also empties the sequences */
    memcpy(c, old, 16);
    c->layout = CFG_LAYOUT;
    if (layout == 1) {
        memcpy(c->name, "Knobix", 6);
    } else {
        memcpy(c->name, old + OLD_SIZE - NAME_LEN, NAME_LEN);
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
static uint8_t  key_down[16];    /* Hold FX slot pressed by each key, NO_SEL = none (the page can change while it is held) */
static bool     held[NUM_SLOTS]; /* Hold FX switched on by its key */
static uint32_t edit_time;       /* last use of the selected Hold FX */

static bool     startup_sent = false;
static bool     usb_seen     = false;
static uint16_t usb_seen_time;

static inline bool is_fx(uint8_t slot) {
    return cfg.key[slot].flags & F_FX;
}

static inline bool is_seq(uint8_t slot) {
    return cfg.key[slot].flags == F_SEQ;
}

static inline bool is_page(uint8_t slot) {
    return cfg.key[slot].flags == F_PAGE;
}

/* the slot that plays the sequence of page p */
static inline uint8_t page_head(uint8_t p) {
    return 4 + p * KEYS_PER_PAGE;
}

/* can play a sequence: a Sequencer key, or the first slot of a Sequencer page */
static inline bool plays(uint8_t slot) {
    return is_seq(slot) || (is_page(slot) && (slot - 4) % KEYS_PER_PAGE == 0);
}

static inline bool is_toggle(uint8_t slot) {
    return !(cfg.key[slot].flags & (F_FX | F_SEQ | F_PAGE));
}

static inline bool is_hold(uint8_t slot) {
    return (cfg.key[slot].flags & (F_FX | F_HOLD)) == (F_FX | F_HOLD);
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

/* ---- FX in Hold mode (v1.5) ------------------------------------------ */
static void hold_pressed(uint8_t key, uint8_t slot) {
    key_down[key] = slot; /* hold_task sends ON */
    selected      = slot; /* the knobs edit it */
}

static void hold_released(uint8_t key) {
    uint8_t slot = key_down[key];
    if (slot == NO_SEL) return;
    key_down[key] = NO_SEL;
    held[slot]    = false; /* hold_task sends OFF, unless the group keeps it on */
    if (selected == slot) edit_time = timer_read32();
}

/* a Hold FX is ON while its key is held or its group is active, OFF otherwise */
static void hold_task(void) {
    for (uint8_t i = 0; i < 16; i++) {
        uint8_t s = key_down[i];
        if (s != NO_SEL) held[s] = true;
    }
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (!is_hold(s)) continue;
        bool want = held[s] || (group_active && in_group(s) && slot_used(s));
        if (want != on[s]) {
            on[s] = want;
            send_state(cfg.key[s].cc, want, FX_PULSE_MODE);
        }
    }
    if (selected != NO_SEL && is_hold(selected)) {
        if (held[selected]) {
            edit_time = timer_read32();
        } else if (timer_elapsed32(edit_time) >= HOLD_EDIT_MS) {
            selected = NO_SEL; /* back to red */
        }
    }
}

static void mute_pressed(uint8_t slot) {
    on[slot] = !on[slot];
    /* les autres touches Toggle du meme CC (autres pages) suivent */
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (s != slot && slot_used(s) && is_toggle(s) && cfg.key[s].cc == cfg.key[slot].cc) on[s] = on[slot];
    }
    send_state(cfg.key[slot].cc, on[slot], MUTE_PULSE_MODE);
}

/* ---- Sequencer (v1.5) ------------------------------------------------- */
enum { SQ_IDLE, SQ_WAIT, SQ_PLAY, SQ_STOP_AT_BAR, SQ_TAIL }; /* TAIL: played once, last notes still sounding */

static bool     clk_running = false;
static int32_t  clk_count   = -1;   /* MIDI clocks since song position 0; the first clock after Start is 0 */
static uint32_t clk_time;           /* time of the last clock */
static uint16_t clk_period = 21;    /* ms between clocks, smoothed (21 ms = 119 BPM) */
static bool     clk_seen   = false; /* a clock arrived since power-up */

static uint8_t  sq_state[NUM_SLOTS];
static uint8_t  sq_idx[NUM_SLOTS];     /* next step to play */
static uint32_t sq_base[NUM_SLOTS];    /* sub-tick of step 0 of the current loop */
static uint32_t sq_next[NUM_SLOTS];    /* sub-tick of the next step */
static uint8_t  sq_notes[NUM_SLOTS][CHORD_MAX]; /* sounding notes */
static uint8_t  sq_count[NUM_SLOTS];   /* how many, 0 = silent */
static uint8_t  sq_note_ch[NUM_SLOTS]; /* their channel */
static uint32_t sq_off[NUM_SLOTS];     /* sub-tick of its note off */
static bool     sq_hold[NUM_SLOTS];    /* slide: held until the next note starts */
static uint8_t  sq_loop[NUM_SLOTS];    /* passes of the sequence since it started, for the conditions */
static uint32_t rnd_state = 0x4B4E4258;

static uint8_t rnd100(void) {
    rnd_state ^= rnd_state << 13;
    rnd_state ^= rnd_state >> 17;
    rnd_state ^= rnd_state << 5;
    return rnd_state % 100;
}

/* record of the key's sequence, NULL if the key has no sequence */
static const uint8_t *seq_of(uint8_t slot) {
    uint8_t q = cfg.key[slot].cc;
    return q < seq_total ? cfg.seq_pool + seq_at[q] : NULL;
}

static inline uint8_t seq_steps(const uint8_t *r) {
    return r[18] * r[19]; /* steps per bar x bars */
}

static inline const uint8_t *seq_step(const uint8_t *r, uint8_t idx) {
    return r + SEQ_HEAD + r[19] * 2 + (uint16_t)idx * ((r[14] & SQF_COND) ? 4 : 3);
}

/* the step holds notes, muted or not */
static inline bool step_on(const uint8_t *st) {
    return st[0] || (st[1] & 0x3F);
}

static inline bool step_sounds(const uint8_t *st) {
    return step_on(st) && !(st[1] & STEP_MUTED);
}

static inline uint16_t step_mask(const uint8_t *st) {
    return st[0] | (uint16_t)(st[1] & 0x3F) << 7;
}

/* launch settings of a Sequencer key; unknown values = defaults */
static inline uint8_t launch_of(uint8_t slot) {
    uint8_t l = cfg.key[slot].knob[1];
    return (l > LCH_ALL || (l & LCH_START_MASK) > LCH_NOW) ? 0 : l;
}

/* condition of step st on pass loop */
static bool step_cond(const uint8_t *r, const uint8_t *st, uint8_t loop) {
    if (!(r[14] & SQF_COND) || !st[3]) return true;
    uint8_t a = st[3] & 7, b = (st[3] >> 3) + 1;
    return loop % b == a;
}

/* current position in sub-ticks: last clock + interpolation, never past the next clock */
static uint32_t now_sub(void) {
    if (clk_count < 0) return 0;
    uint32_t frac = (uint32_t)timer_elapsed32(clk_time) * SUB_PER_CLOCK / clk_period;
    if (frac > SUB_PER_CLOCK - 1) frac = SUB_PER_CLOCK - 1;
    return (uint32_t)clk_count * SUB_PER_CLOCK + frac;
}

/* time of step idx: every second 16th of a bar is delayed by the swing (50 % straight .. 75 % = dotted) */
static uint32_t step_time(const uint8_t *r, uint32_t base, uint8_t idx) {
    uint32_t t = base + (uint32_t)idx * SUB_PER_STEP;
    if ((idx % r[18]) & 1) t += (uint32_t)(r[20] - 50) * 2 * SUB_PER_STEP / 100;
    return t;
}

/* notes recorded on the pads just before their step: heard already, so the step leaves them out once */
static uint8_t skip_slot, skip_step, skip_n, skip_notes[CHORD_MAX];

static void sq_note_off(uint8_t slot) {
    for (uint8_t i = 0; i < sq_count[slot]; i++) {
        midi_send_noteoff(&midi_device, sq_note_ch[slot], sq_notes[slot][i], 0);
    }
    sq_count[slot] = 0;
    sq_hold[slot]  = false;
}

static bool has_note(const uint8_t *list, uint8_t n, uint8_t note) {
    for (uint8_t i = 0; i < n; i++) {
        if (list[i] == note) return true;
    }
    return false;
}

/* notes of step idx, from the lowest degree: 12 x (octave + 1) + root + row + 12 x step octave, like the editor */
static uint8_t step_notes(const uint8_t *r, uint8_t idx, uint8_t *out) {
    const uint8_t *st    = seq_step(r, idx);
    const uint8_t *bar   = r + SEQ_HEAD + (idx / r[18]) * 2;
    uint8_t        scale = bar[1] & 7, oct = bar[1] >> 3;
    uint16_t       mask  = step_mask(st);
    int16_t        shift = (st[2] & STF_OCT_UP) ? 12 : (st[2] & STF_OCT_DOWN) ? -12 : 0;
    uint8_t        n     = 0;
    for (uint8_t d = 0; d < 13 && n < CHORD_MAX; d++) {
        if (!(mask & (1u << d))) continue;
        uint8_t row  = scale_rows[scale][d];
        int16_t note = 12 * (oct + 1) + bar[0] + row + shift;
        if (note < 0) note = 0;
        if (note > 127) note = 127;
        if (!has_note(out, n, note)) out[n++] = note;
    }
    return n;
}

static void sq_end(uint8_t slot) {
    sq_note_off(slot);
    if (sq_state[slot] != SQ_IDLE && slot == skip_slot) skip_n = 0;
    sq_state[slot] = SQ_IDLE;
}

static void sq_start(uint8_t slot, uint32_t at) {
    sq_state[slot] = SQ_PLAY;
    sq_loop[slot]  = 0;
    sq_idx[slot]   = 0;
    sq_base[slot]  = at;
    sq_next[slot]  = at;
}

/* plays step sq_idx (time sq_next) and moves to the next one */
static void sq_trigger(uint8_t slot) {
    const uint8_t *r = seq_of(slot);
    if (!r) {
        sq_end(slot);
        return;
    }
    uint8_t total = seq_steps(r);
    if (sq_idx[slot] >= total) { /* sequence shortened while playing */
        sq_base[slot] = sq_next[slot];
        sq_idx[slot]  = 0;
    }
    const uint8_t *st   = seq_step(r, sq_idx[slot]);
    uint32_t       t    = sq_next[slot];
    uint8_t        ch   = cfg.key[slot].knob[0];
    uint8_t        pr   = proba_of[(st[2] >> STF_PROBA_SHIFT) & 3];
    bool           play = step_sounds(st) && step_cond(r, st, sq_loop[slot]) && (pr >= 100 || rnd100() < pr);
    uint8_t        notes[CHORD_MAX];
    uint8_t        n = play ? step_notes(r, sq_idx[slot], notes) : 0;
    if (skip_n && slot == skip_slot && sq_idx[slot] == skip_step) {
        uint8_t kept = 0;
        for (uint8_t i = 0; i < n; i++) {
            if (!has_note(skip_notes, skip_n, notes[i])) notes[kept++] = notes[i];
        }
        n      = kept;
        skip_n = 0;
        if (!n) play = false;
    }
    if (play) {
        uint8_t vel = vel_of[((st[2] & STF_VEL_LOW) ? 0 : 2) + (st[2] & STF_ACCENT)];
        if (sq_count[slot] && sq_hold[slot] && sq_note_ch[slot] == ch) {
            /* slide from the held notes: new notes first, then release the old ones (legato);
             * a note in both keeps sounding */
            for (uint8_t i = 0; i < n; i++) {
                if (!has_note(sq_notes[slot], sq_count[slot], notes[i])) midi_send_noteon(&midi_device, ch, notes[i], vel);
            }
            for (uint8_t i = 0; i < sq_count[slot]; i++) {
                if (!has_note(notes, n, sq_notes[slot][i])) midi_send_noteoff(&midi_device, ch, sq_notes[slot][i], 0);
            }
        } else {
            sq_note_off(slot);
            for (uint8_t i = 0; i < n; i++) midi_send_noteon(&midi_device, ch, notes[i], vel);
        }
        memcpy(sq_notes[slot], notes, n);
        sq_count[slot]   = n;
        sq_note_ch[slot] = ch;
    }
    /* next step */
    sq_idx[slot]++;
    bool last = false;
    if (sq_idx[slot] >= total) {
        sq_idx[slot] = 0;
        sq_base[slot] += (uint32_t)total * SUB_PER_STEP;
        sq_loop[slot]++;
        if (launch_of(slot) & LCH_ONCE) last = true;
    }
    sq_next[slot] = step_time(r, sq_base[slot], sq_idx[slot]);
    if (last) {
        sq_state[slot] = SQ_TAIL; /* no more steps: the notes end, then the key goes idle */
        if (!play && !sq_count[slot]) sq_end(slot);
        if (sq_hold[slot]) sq_off[slot] = sq_next[slot];
    }
    if (play) {
        if (!last && (st[2] & STF_SLIDE) && step_sounds(seq_step(r, sq_idx[slot]))) {
            sq_hold[slot] = true;
            sq_off[slot]  = sq_next[slot];
        } else {
            uint32_t g    = (uint32_t)r[21] * SUB_PER_STEP / 100;
            sq_hold[slot] = false;
            sq_off[slot]  = t + (g ? g : 1);
        }
    }
}

static void sq_run(uint8_t slot, uint32_t now) {
    if (sq_state[slot] == SQ_TAIL) {
        if (!sq_count[slot] || sq_off[slot] <= now) sq_end(slot);
        return;
    }
    for (uint8_t guard = 0; guard < 8; guard++) {
        bool due_on = sq_next[slot] <= now;
        if (sq_count[slot] && sq_off[slot] <= now && !(sq_hold[slot] && due_on)) {
            sq_note_off(slot);
            continue;
        }
        if (!due_on) return;
        sq_trigger(slot);
        if (sq_state[slot] == SQ_IDLE || sq_state[slot] == SQ_TAIL) return;
    }
}

static void seq_task(void) {
    if (!clk_running || clk_count < 0) return;
    uint32_t now = now_sub();
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (sq_state[s] == SQ_PLAY || sq_state[s] == SQ_STOP_AT_BAR || sq_state[s] == SQ_TAIL) sq_run(s, now);
    }
}

/* on each clock: keys stopping at the bar end, waiting keys start on their bar, beat or clock */
static void seq_clock(void) {
    uint32_t at  = (uint32_t)clk_count * SUB_PER_CLOCK;
    bool     bar = clk_count % CLOCKS_PER_BAR == 0, beat = clk_count % (CLOCKS_PER_BAR / 4) == 0;
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (sq_state[s] == SQ_STOP_AT_BAR) {
            if (bar) sq_end(s);
        } else if (sq_state[s] == SQ_WAIT) {
            uint8_t when = launch_of(s) & LCH_START_MASK;
            if (!(bar || (beat && when == LCH_BEAT) || when == LCH_NOW)) continue;
            if (slot_used(s) && plays(s) && seq_of(s)) {
                sq_start(s, at);
            } else {
                sq_state[s] = SQ_IDLE;
            }
        }
    }
}

static void seq_stop_all(bool keep_waiting) {
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (sq_state[s] == SQ_WAIT && keep_waiting) continue;
        sq_end(s);
    }
}

static void seq_follow(void);

static void realtime_cb(MidiDevice *device, uint8_t b) {
    switch (b) {
        case 0xF8: { /* clock */
            uint32_t t = timer_read32();
            if (clk_seen) {
                uint32_t e = timer_elapsed32(clk_time);
                if (e >= 5 && e <= 200) clk_period = (uint16_t)((clk_period * 3 + e + 2) / 4);
            }
            clk_seen = true;
            clk_time = t;
            if (!clk_running) return;
            clk_count++;
            seq_clock();
            seq_task();
            break;
        }
        case 0xFA: /* start: song position 0, the next clock is the first beat of bar 1 */
            seq_stop_all(true);
            clk_count   = -1;
            clk_running = true;
            seq_follow();
            break;
        case 0xFB: /* continue */
            clk_running = true;
            seq_follow();
            break;
        case 0xFC: /* stop */
            clk_running = false;
            seq_stop_all(true);
            break;
        default:
            break;
    }
}

static void songpos_cb(MidiDevice *device, uint8_t b0, uint8_t lsb, uint8_t msb) {
    /* position in 16ths (6 clocks); the next clock lands on it */
    clk_count = (int32_t)(lsb | ((uint16_t)msb << 7)) * CLOCKS_PER_STEP - 1;
}

/* A page and a key with the same sequence share one playback: the slot that plays it, else slot itself.
 * (Two keys with the same sequence stay independent, for example on two channels.) */
static uint8_t player_of(uint8_t slot) {
    if (sq_state[slot] != SQ_IDLE) return slot;
    for (uint8_t s = 4; s < NUM_SLOTS; s++) {
        if (sq_state[s] != SQ_IDLE && (is_page(s) || is_page(slot)) && cfg.key[s].cc == cfg.key[slot].cc) return s;
    }
    if (is_page(slot)) {
        for (uint8_t s = 0; s < 4; s++) {
            if (sq_state[s] != SQ_IDLE && cfg.key[s].cc == cfg.key[slot].cc) return s;
        }
    }
    return slot;
}

/* an idle key gets ready: sends its Program Change, then waits for its bar, beat or clock */
static bool seq_arm(uint8_t slot) {
    const uint8_t *r = seq_of(slot);
    if (!r) return false;
    uint8_t ch = cfg.key[slot].knob[0];
    if (r[14] & SQF_PC) {
        if (r[14] & SQF_MSB) midi_send_cc(&midi_device, ch, 0, r[15]);
        if (r[14] & SQF_LSB) midi_send_cc(&midi_device, ch, 32, r[16]);
        midi_send_programchange(&midi_device, ch, r[17]);
    }
    rnd_state ^= timer_read32();
    if (!rnd_state) rnd_state = 1;
    sq_state[slot] = SQ_WAIT;
    return true;
}

/* the clock master starts: so do the sequences set to follow it */
static void seq_follow(void) {
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (slot_used(s) && plays(s) && (launch_of(s) & LCH_FOLLOW) && sq_state[player_of(s)] == SQ_IDLE) seq_arm(s);
    }
}

static void seq_pressed(uint8_t slot) {
    slot = player_of(slot);
    switch (sq_state[slot]) {
        case SQ_IDLE:
            if (!seq_arm(slot)) return;
            if ((launch_of(slot) & LCH_START_MASK) == LCH_NOW && clk_running && clk_count >= 0) {
                sq_start(slot, now_sub()); /* now: from the first step, at once */
                seq_task();
            }
            break;
        case SQ_WAIT: sq_state[slot] = SQ_IDLE; break;
        case SQ_PLAY:
            if (launch_of(slot) & LCH_STOP_NOW) sq_end(slot);
            else sq_state[slot] = SQ_STOP_AT_BAR;
            break;
        case SQ_STOP_AT_BAR: sq_state[slot] = SQ_PLAY; break;
        case SQ_TAIL: sq_end(slot); break;
    }
}

/* ---- Groupe -------------------------------------------------------- */
static void group_toggle(void) {
    if (!group_active) {
        for (uint8_t s = 0; s < NUM_SLOTS; s++) {
            if (slot_used(s) && in_group(s) && !is_hold(s) && !on[s]) {
                on[s] = true;
                send_state(cfg.key[s].cc, true, FX_PULSE_MODE);
            }
        }
        group_active = true;
    } else {
        for (uint8_t s = 0; s < NUM_SLOTS; s++) {
            if (slot_used(s) && in_group(s) && !is_hold(s) && on[s]) {
                fx_turn_off(s);
            }
        }
        group_active = false;
    }
    hold_task(); /* the Hold FX of the group follow */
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

/* Writes the settings in small blocks. QMK copies each block on the stack (2 KB in all), so the 2000 bytes must not go
 * in one call; and unchanged blocks are skipped, so a small edit is written fast and without erasing the flash. */
#define SAVE_BLOCK 32
static void save_cfg(void) {
    for (uint16_t off = 0; off < sizeof(cfg); off += SAVE_BLOCK) {
        uint16_t len = sizeof(cfg) - off;
        if (len > SAVE_BLOCK) len = SAVE_BLOCK;
        eeconfig_update_user_datablock((const uint8_t *)&cfg + off, off, len);
    }
}

/* ---- Sequencer page --------------------------------------------------
 * All 16 keys show one bar of the page's sequence, step 1 at the top left. The record in cfg.seq_pool is changed in
 * place, so the configurator and the keys work on the same bytes. Kept in RAM until a double click on the big knob. */
enum { OV_NONE, OV_BARS, OV_LEN, OV_CHANCE, OV_OCT, OV_NOTE, OV_FULL, OV_PAD_OCT, OV_PAD_VEL, OV_ROOT, OV_SEQ_OCT };

static uint16_t sp_down;       /* steps held, bit = key */
static uint16_t sp_keep;       /* of these, placed or changed since the press: the release leaves them */
static uint32_t sp_at[16];     /* time of the press */
static uint16_t sp_deleted;    /* steps deleted since their press, kept in sp_trash until the next one */
static uint8_t  sp_trash[16][4];
static uint8_t  sp_last;       /* last step pressed: the one you hear */
static uint8_t  sp_bar;        /* bar shown */
static bool     sp_pads;       /* Pads: the keys play the notes of the scale. Steps otherwise */
static bool     sp_rec;        /* Pads: what is played goes into the sequence */
static int8_t   pad_octs[MAX_PAGES];       /* octaves added to the one of the bar shown */
static uint8_t  pad_vels[MAX_PAGES] = {2, 2, 2, 2, 2};       /* velocity level 0..3 */
#define pad_oct pad_octs[page] /* kept for each page until Knobix is unplugged */
#define pad_vel pad_vels[page]
static uint16_t pad_on;        /* pads sounding, bit = key */
static uint8_t  pad_note[16], pad_ch[16];
static uint8_t  sp_new[3];     /* a new step takes the last note edited: degrees, velocity and octave */
static bool     big_down, big_used, big_click;
static int8_t   big_dir;       /* pressed and turned: direction of the last click of the knob, 0 = none yet */
static uint8_t  big_rec;       /* this press switched the recording: 1 = Steps, 2 = Pads, 3 = recording before it */
static uint32_t big_at;        /* press, then release of the first click */
static uint8_t  ov, pv_count, pv_ch, pv_notes[CHORD_MAX];
static uint32_t ov_time, pv_time, saved_time;
static bool     saved_blink;
static bool     ed_linked, ed_stale; /* an editor said HELLO; it has not read the last change yet */
static bool     ed_view;             /* tell the editor what the page shows */
static uint8_t  ed_flags;            /* to tell the editor: 1 = changed, 2 = saved */

/* the page's sequence with all its bars and 16 steps per bar: what a shorter length or fewer bars hide comes back */
static uint8_t grid_seq = NO_SEL, grid_bars;
static uint8_t grid_bar[SEQ_MAX_BARS][2], grid_step[SEQ_MAX_BARS][SEQ_MAX_LEN][4];

static inline bool on_seq_page(void) {
    return is_page(page_head(page));
}

static void pads_off(void) {
    for (uint8_t k = 0; k < 16; k++) {
        if (pad_on & (1u << k)) midi_send_noteoff(&midi_device, pad_ch[k], pad_note[k], 0);
    }
    pad_on = 0;
}

static void sp_enter(void) {
    pads_off();
    sp_rec  = false;
    sp_pads = false; /* a page always opens in Steps */
    sp_down = sp_keep = 0;
    sp_bar    = 0;
    sp_new[0] = 1; /* root note, normal velocity */
    sp_new[1] = sp_new[2] = 0;
    big_down = big_click = false;
    ov = OV_NONE;
}

static void overlay(uint8_t what) {
    ov      = what;
    ov_time = timer_read32();
}

static void sp_edited(void) {
    staging  = cfg; /* the editor's work buffer follows; what it was writing is refused at APPLY */
    ed_stale = true;
    ed_flags |= 1;
}

static void preview_end(void) {
    for (uint8_t i = 0; i < pv_count; i++) midi_send_noteoff(&midi_device, pv_ch, pv_notes[i], 0);
    pv_count = 0;
}

static uint8_t *sp_seq(void) {
    uint8_t *r = (uint8_t *)seq_of(page_head(page));
    if (r && sp_bar >= r[19]) sp_bar = r[19] - 1; /* the editor removed bars */
    return r;
}

static uint8_t *sp_step(uint8_t *r, uint8_t key) {
    return key < r[18] ? (uint8_t *)seq_step(r, sp_bar * r[18] + key) : NULL;
}

static uint8_t step_level(const uint8_t *st) {
    return ((st[2] & STF_VEL_LOW) ? 0 : 2) + (st[2] & STF_ACCENT);
}

static int8_t step_oct(const uint8_t *st) {
    return (st[2] & STF_OCT_UP) ? 1 : (st[2] & STF_OCT_DOWN) ? -1 : 0;
}

static void set_oct(uint8_t *st, int8_t o) {
    st[2] = (st[2] & ~(STF_OCT_UP | STF_OCT_DOWN)) | (o > 0 ? STF_OCT_UP : o < 0 ? STF_OCT_DOWN : 0);
}

/* sends the step's notes at once, for PREVIEW_MS */
static void preview_step(const uint8_t *r, uint8_t key) {
    const uint8_t *st = seq_step(r, sp_bar * r[18] + key);
    preview_end();
    pv_ch    = cfg.key[page_head(page)].knob[0];
    pv_count = step_notes(r, sp_bar * r[18] + key, pv_notes);
    pv_time  = timer_read32();
    for (uint8_t i = 0; i < pv_count; i++) midi_send_noteon(&midi_device, pv_ch, pv_notes[i], vel_of[step_level(st)]);
}

static uint8_t bar_rows(const uint8_t *r) {
    return scale_count[r[SEQ_HEAD + sp_bar * 2 + 1] & 7];
}

/* one note if the sequence has no chords */
static uint16_t fit_degrees(const uint8_t *r, uint16_t mask) {
    if (!(r[14] & SQF_CHORD)) mask &= -mask;
    return mask;
}

/* The notes of a step as places in the scale: 0 = the root in the bar's octave, 7 = the next root (7-note scales),
 * negative = below. A step stores 13 rows and an octave shift, so it holds places from -1 octave to +1 octave + 12 rows. */
static uint8_t step_get(const uint8_t *st, uint8_t rows, int8_t *a) {
    uint16_t mask = step_mask(st);
    uint8_t  n    = 0;
    for (uint8_t d = 0; d < 13; d++) {
        if (mask & (1u << d)) a[n++] = d + step_oct(st) * (rows - 1);
    }
    return n;
}

enum { FIT_FOLDED, FIT_WIDE, FIT_OCTAVE };

/* the octave shift that holds these places: FIT_OCTAVE = within the rows the editor always shows */
static uint8_t step_fit(uint8_t rows, const int8_t *a, uint8_t n, int8_t *oct) {
    int8_t per = rows - 1, min = 127, max = -128;
    for (uint8_t i = 0; i < n; i++) {
        if (a[i] < min) min = a[i];
        if (a[i] > max) max = a[i];
    }
    for (uint8_t fit = FIT_OCTAVE; fit > FIT_FOLDED; fit--) {
        for (uint8_t t = 0; t < 3; t++) {
            int8_t o = t == 2 ? 1 : -t; /* 0, -1, 1 */
            if (min >= o * per && max - o * per <= (fit == FIT_OCTAVE ? per : 12)) {
                *oct = o;
                return fit;
            }
        }
    }
    *oct = min < 0 ? -1 : min >= per ? 1 : 0;
    return FIT_FOLDED;
}

/* stores them; the ones out of reach are moved by octaves */
static void step_put(uint8_t *st, uint8_t rows, const int8_t *a, uint8_t n) {
    int8_t   o, per = rows - 1;
    uint16_t mask = 0;
    step_fit(rows, a, n, &o);
    for (uint8_t i = 0; i < n; i++) {
        int8_t d = a[i] - o * per;
        while (d < 0) d += per;
        while (d > 12) d -= per;
        mask |= 1u << d;
    }
    st[0] = mask & 0x7F;
    st[1] = (st[1] & STEP_MUTED) | mask >> 7;
    set_oct(st, o);
}

/* one degree up or down, through the octaves. False at the end of the range. */
static bool step_shift(uint8_t *st, uint8_t rows, bool up) {
    int8_t  a[13], o;
    uint8_t n = step_get(st, rows, a);
    for (uint8_t i = 0; i < n; i++) a[i] += up ? 1 : -1;
    uint8_t fit = step_fit(rows, a, n, &o);
    if (fit == FIT_FOLDED || (fit == FIT_WIDE && n == 1 && up)) return false;
    step_put(st, rows, a, n);
    return true;
}

/* ---- Pads: the scale of the bar shown, lowest note at the bottom left ---- */
static uint8_t pad_index(uint8_t key) {
    return (3 - key / 4) * 4 + key % 4;
}

/* note of a pad with the octave shift oct, -1 = out of the MIDI range */
static int16_t pad_pitch(const uint8_t *r, uint8_t key, int8_t oct) {
    const uint8_t *bar = r + SEQ_HEAD + sp_bar * 2;
    uint8_t        per = bar_rows(r) - 1, n = pad_index(key);
    int16_t        p   = 12 * ((bar[1] >> 3) + 1 + oct + n / per) + bar[0] + scale_rows[bar[1] & 7][n % per];
    return p >= 0 && p <= 127 ? p : -1;
}

static void sp_mode(void) {
    big_click = false;
    sp_pads   = !sp_pads;
    sp_rec    = false;
    ov        = OV_NONE;
}

/* time of step i from step 0, in sub-ticks; i can be just before or after the sequence */
static int32_t rec_step_time(const uint8_t *r, int16_t i, uint8_t total) {
    int32_t t = (int32_t)i * SUB_PER_STEP;
    if (((i + total) % total % r[18]) & 1) t += (r[20] - 50) * 2 * SUB_PER_STEP / 100;
    return t;
}

/* adds a note played on the pads to the nearest step of the running sequence */
static void rec_note(uint8_t *r, uint8_t pitch) {
    uint8_t slot = player_of(page_head(page)), state = sq_state[slot], total = seq_steps(r), idx = 0;
    bool    early = true; /* its step comes just after: it must not sound a second time */
    if (!clk_running || clk_count < 0) return;
    uint32_t now = now_sub();
    if (state == SQ_WAIT) { /* just before the first bar: the first step */
        uint16_t bar = CLOCKS_PER_BAR * SUB_PER_CLOCK;
        if ((launch_of(slot) & LCH_START_MASK) != LCH_BAR || now % bar < bar - SUB_PER_STEP / 2) return;
    } else if (state == SQ_PLAY || state == SQ_STOP_AT_BAR) {
        int32_t rel  = (int32_t)(now - sq_base[slot]), gap = INT32_MAX;
        int16_t near = 0, i0 = (rel + SUB_PER_STEP) / SUB_PER_STEP - 1; /* rel is never below one step before the start */
        for (int16_t i = i0 - 1; i <= i0 + 1; i++) {
            int32_t d = rec_step_time(r, i, total) - rel;
            if (d < 0) d = -d;
            if (d < gap) {
                gap  = d;
                near = i;
            }
        }
        idx   = (near + total) % total;
        early = idx == sq_idx[slot] && sq_base[slot] + rec_step_time(r, near, total) == sq_next[slot];
    } else {
        return;
    }
    uint8_t       *st   = (uint8_t *)seq_step(r, idx);
    const uint8_t *bar  = r + SEQ_HEAD + (idx / r[18]) * 2; /* the scale of that bar */
    uint8_t        rows = scale_count[bar[1] & 7], n;
    int8_t         a[14];
    if (!step_sounds(st)) { /* what was muted is replaced: the step holds what you hear */
        st[0] = st[1] = st[2] = 0;
        if (r[14] & SQF_COND) st[3] = 0;
    }
    n = step_get(st, rows, a);
    int16_t semi = pitch - 12 * ((bar[1] >> 3) + 1) - bar[0];
    int8_t  o = 0, d = rows - 2;
    for (; semi < 0; semi += 12) o--;
    for (; semi > 11; semi -= 12) o++;
    while (scale_rows[bar[1] & 7][d] > semi) d--;
    a[n++] = d + o * (rows - 1);
    step_put(st, rows, a, n);
    st[2] = (st[2] & ~(STF_ACCENT | STF_VEL_LOW)) | (pad_vel & 1) | (pad_vel < 2 ? STF_VEL_LOW : 0);
    if (st[0] & (st[0] - 1) || st[1] & (st[1] - 1) || (st[0] && st[1])) r[14] |= SQF_CHORD;
    if (early) {
        if (skip_slot != slot || skip_step != idx) skip_n = 0;
        skip_slot = slot;
        skip_step = idx;
        if (skip_n < CHORD_MAX) skip_notes[skip_n++] = pitch;
    }
    sp_edited();
}

static void pad_press(const uint8_t *r, uint8_t key) {
    int16_t p = pad_pitch(r, key, pad_oct);
    if (p < 0) return;
    preview_end();
    pad_note[key] = p;
    pad_ch[key]   = cfg.key[page_head(page)].knob[0];
    pad_on |= 1u << key;
    sp_down |= 1u << key;
    midi_send_noteon(&midi_device, pad_ch[key], p, vel_of[pad_vel]);
    if (sp_rec) rec_note((uint8_t *)r, p);
    /* the next new step takes this note */
    int8_t a  = pad_index(key) + pad_oct * (bar_rows(r) - 1);
    sp_new[2] = (pad_vel & 1) | (pad_vel < 2 ? STF_VEL_LOW : 0);
    step_put(sp_new, bar_rows(r), &a, 1);
}

/* moves all the bars by a number of semitones: the sequence and the pads change key together */
static void seq_shift(uint8_t *r, int8_t semitones) {
    for (uint8_t pass = 0; pass < 2; pass++) {
        for (uint8_t b = 0; b < r[19]; b++) {
            uint8_t *bar = r + SEQ_HEAD + b * 2;
            int8_t   key = (bar[1] >> 3) * 12 + bar[0] + semitones;
            if (key < 0 || key > 71) return; /* first pass: one bar cannot move, none does */
            if (pass) {
                bar[0] = key % 12;
                bar[1] = (bar[1] & 7) | (key / 12) << 3;
            }
        }
    }
    grid_seq = NO_SEL; /* bars hidden by a shorter sequence would keep the old key */
    sp_edited();
    if (sq_state[player_of(page_head(page))] == SQ_PLAY) return; /* heard with the sequence */
    int16_t p = pad_pitch(r, 12, pad_oct);
    if (p < 0) return;
    preview_end();
    pv_ch       = cfg.key[page_head(page)].knob[0];
    pv_notes[0] = p;
    pv_count    = 1;
    pv_time     = timer_read32();
    midi_send_noteon(&midi_device, pv_ch, p, vel_of[pad_vel]);
}

/* big knob pressed and turned, no step held: the whole sequence moves by an octave. The first click of the knob in a
 * direction does nothing: pushing the knob often turns it a little. Never records: undoes it if 1 s went by before. */
static void seq_octave_turn(uint8_t *r, bool up) {
    int8_t dir = up ? 1 : -1;
    if (big_dir != dir) {
        big_dir = dir;
        return;
    }
    big_used = true;
    if (big_rec) {
        sp_rec  = big_rec == 3;
        sp_pads = big_rec != 1;
        if (big_rec != 3 && sq_state[player_of(page_head(page))] == SQ_WAIT) seq_pressed(page_head(page));
        big_rec = 0;
    }
    overlay(OV_SEQ_OCT);
    seq_shift(r, up ? 12 : -12);
}

/* the big knob also turns a little when it is released */
static inline bool big_settling(void) {
    return timer_elapsed32(big_at) < (big_click ? DOUBLE_TAP_MS : KNOB_SETTLE_MS);
}

static void pads_turn(uint8_t *r, uint8_t knob, bool up) {
    if (knob == 0) {
        overlay(OV_PAD_OCT);
        if (pad_oct == (up ? 2 : -2)) return;
        int8_t o = pad_oct + (up ? 1 : -1);
        if (pad_pitch(r, 12, o) >= 0) pad_oct = o; /* key 12 = the lowest pad */
    } else if (knob == 1) {
        overlay(OV_PAD_VEL);
        if (pad_vel != (up ? 3 : 0)) pad_vel += up ? 1 : -1;
    } else if (!big_settling()) {
        overlay(OV_ROOT);
        seq_shift(r, up ? 1 : -1);
    }
}

static void sp_key(uint8_t key) {
    if (big_click && !big_down) sp_mode(); /* a key right after the click: it was a single one */
    if (big_down && !sp_down) { /* big knob held + any key: play / stop */
        big_used = true;
        seq_pressed(page_head(page));
        return;
    }
    uint8_t *r  = sp_seq();
    if (sp_pads) {
        if (r) pad_press(r, key);
        return;
    }
    uint8_t *st = r ? sp_step(r, key) : NULL;
    if (!st) return;
    sp_down |= 1u << key;
    sp_keep &= ~(1u << key);
    sp_deleted &= ~(1u << key);
    sp_at[key] = timer_read32();
    sp_last    = key;
    if (!step_on(st)) {
        uint16_t mask = fit_degrees(r, sp_new[0] | (uint16_t)sp_new[1] << 7);
        st[0] = mask & 0x7F;
        st[1] = mask >> 7;
        st[2] = sp_new[2];
        if (r[14] & SQF_COND) st[3] = 0;
        sp_keep |= 1u << key;
        sp_edited();
        preview_step(r, key);
    }
}

static void sp_key_up(uint8_t key) {
    uint16_t bit  = 1u << key;
    bool     keep = (sp_keep & bit) || timer_elapsed32(sp_at[key]) >= STEP_TAP_MS;
    sp_down &= ~bit;
    if (pad_on & bit) {
        pad_on &= ~bit;
        midi_send_noteoff(&midi_device, pad_ch[key], pad_note[key], 0);
        return;
    }
    if (keep) return;
    uint8_t *r  = sp_seq();
    uint8_t *st = r ? sp_step(r, key) : NULL;
    if (!st || !step_on(st)) return;
    st[1] ^= STEP_MUTED;
    sp_edited();
    uint8_t state = sq_state[player_of(page_head(page))];
    if (step_sounds(st) && (state == SQ_IDLE || state == SQ_WAIT)) preview_step(r, key); /* else heard with the sequence */
}

/* small knob clicked while steps are held: deletes them; clicked again before the release: they come back */
static void sp_delete(void) {
    uint8_t *r = sp_seq();
    if (!r || sp_pads) return;
    uint8_t  w    = (r[14] & SQF_COND) ? 4 : 3;
    uint16_t full = 0;
    for (uint8_t k = 0; k < 16; k++) {
        const uint8_t *st = (sp_down & (1u << k)) ? sp_step(r, k) : NULL;
        if (st && step_on(st)) full |= 1u << k;
    }
    if (!full && !(sp_deleted & sp_down)) return;
    for (uint8_t k = 0; k < 16; k++) {
        uint16_t bit = 1u << k;
        uint8_t *st  = (sp_down & bit) ? sp_step(r, k) : NULL;
        if (!st) continue;
        sp_keep |= bit;
        if (full & bit) {
            memcpy(sp_trash[k], st, w);
            memset(st, 0, w);
            sp_deleted |= bit;
        } else if (!full && (sp_deleted & bit)) {
            memcpy(st, sp_trash[k], w);
            sp_deleted &= ~bit;
        }
    }
    preview_end();
    ov = OV_NONE;
    sp_edited();
}

/* the knobs while steps are held: note, velocity, octave or (big knob pressed) chance */
static void sp_turn_steps(uint8_t *r, uint8_t knob, bool up) {
    bool    chance = knob == 2 && big_down, changed = false;
    uint8_t rows   = bar_rows(r);
    for (uint8_t k = 0; k < 16; k++) {
        uint8_t *st = (sp_down & (1u << k)) ? sp_step(r, k) : NULL;
        if (!st || !step_on(st)) continue;
        sp_keep |= 1u << k;
        if (knob == 0) {
            uint16_t mask = fit_degrees(r, step_mask(st));
            st[0] = mask & 0x7F;
            st[1] = (st[1] & STEP_MUTED) | mask >> 7;
            changed |= step_shift(st, rows, up);
        } else if (knob == 1) {
            uint8_t l = step_level(st);
            if (l == (up ? 3 : 0)) continue;
            l += up ? 1 : -1;
            st[2]   = (st[2] & ~(STF_ACCENT | STF_VEL_LOW)) | (l & 1) | (l < 2 ? STF_VEL_LOW : 0);
            changed = true;
        } else if (chance) {
            uint8_t p = (st[2] >> STF_PROBA_SHIFT) & 3; /* 0 = 100 % */
            if (p == (up ? 0 : 3)) continue;
            p += up ? -1 : 1;
            st[2]   = (st[2] & ~(3 << STF_PROBA_SHIFT)) | p << STF_PROBA_SHIFT;
            changed = true;
        } else {
            int8_t o = step_oct(st);
            if (o == (up ? 1 : -1)) continue;
            set_oct(st, o + (up ? 1 : -1));
            changed = true;
        }
    }
    overlay(knob == 0 ? OV_NOTE : knob == 1 ? OV_NONE : chance ? OV_CHANCE : OV_OCT);
    uint8_t *st = (sp_down & (1u << sp_last)) ? sp_step(r, sp_last) : NULL;
    if (changed) sp_edited();
    if (!changed || chance || !st || !step_on(st)) return;
    memcpy(sp_new, st, 3);
    sp_new[1] &= ~STEP_MUTED;
    sp_new[2] &= STF_ACCENT | STF_VEL_LOW | STF_OCT_UP | STF_OCT_DOWN;
    preview_step(r, sp_last);
}

/* gives the sequence another number of bars or steps per bar. False if the memory is full. */
static bool sp_resize(uint8_t *r, uint8_t bars, uint8_t len) {
    uint8_t  q = cfg.key[page_head(page)].cc, w = (r[14] & SQF_COND) ? 4 : 3;
    uint16_t old  = r[0] | (uint16_t)r[1] << 7;
    uint16_t size = SEQ_HEAD + bars * 2 + (uint16_t)bars * len * w;
    uint8_t *last = cfg.seq_pool + seq_at[seq_total - 1];
    uint16_t used = seq_at[seq_total - 1] + (last[0] | (uint16_t)last[1] << 7), total = used - old + size;
    if (total > sizeof(cfg.seq_pool) || total == sizeof(cfg.seq_pool) - 1) return false; /* the end mark takes 2 bytes */
    if (grid_seq != q) {
        memset(grid_step, 0, sizeof(grid_step));
        grid_seq  = q;
        grid_bars = 0;
    }
    for (uint8_t b = 0; b < r[19]; b++) {
        memcpy(grid_bar[b], r + SEQ_HEAD + b * 2, 2);
        for (uint8_t i = 0; i < r[18]; i++) memcpy(grid_step[b][i], seq_step(r, b * r[18] + i), w);
    }
    if (grid_bars < r[19]) grid_bars = r[19];
    for (; grid_bars < bars; grid_bars++) memcpy(grid_bar[grid_bars], grid_bar[grid_bars - 1], 2); /* new bar: same root, scale, octave */
    memmove(r + size, r + old, used - seq_at[q] - old);
    if (total < used) memset(cfg.seq_pool + total, 0, used - total);
    r[0]  = size & 0x7F;
    r[1]  = size >> 7;
    r[18] = len;
    r[19] = bars;
    for (uint8_t b = 0; b < bars; b++) {
        memcpy(r + SEQ_HEAD + b * 2, grid_bar[b], 2);
        for (uint8_t i = 0; i < len; i++) memcpy((uint8_t *)seq_step(r, b * len + i), grid_step[b][i], w);
    }
    seq_reindex();
    sp_edited();
    return true;
}

static void sp_turn(uint8_t knob, bool up) {
    uint8_t *r = sp_seq();
    if (!r) return;
    if (knob == 2 && big_down && (sp_pads || !sp_down)) {
        seq_octave_turn(r, up);
        return;
    }
    if (sp_pads) {
        pads_turn(r, knob, up);
        return;
    }
    if (sp_down) {
        sp_turn_steps(r, knob, up);
        return;
    }
    uint8_t bars = r[19], len = r[18];
    if (knob == 0) {
        if (up ? sp_bar + 1 < bars : sp_bar > 0) sp_bar += up ? 1 : -1;
        overlay(OV_BARS);
        return;
    }
    if (knob == 1) {
        overlay(OV_BARS);
        if (bars == (up ? SEQ_MAX_BARS : 1)) return;
        bars += up ? 1 : -1;
    } else {
        if (big_settling()) return;
        overlay(OV_LEN);
        if (len == (up ? SEQ_MAX_LEN : 1)) return;
        len += up ? 1 : -1;
    }
    if (!sp_resize(r, bars, len)) overlay(OV_FULL);
    sp_seq(); /* keeps the bar shown inside the sequence */
}

/* big knob held for RECORD_HOLD_MS: records what the pads play, and starts the sequence if it does not run */
static void sp_record(void) {
    if (!sp_seq()) return;
    ov      = OV_NONE;
    big_rec = sp_rec ? 3 : sp_pads ? 2 : 1;
    if (sp_rec) {
        sp_rec = false;
        return;
    }
    sp_pads = sp_rec = true;
    uint8_t state = sq_state[player_of(page_head(page))];
    if (state == SQ_IDLE || state == SQ_STOP_AT_BAR) seq_pressed(page_head(page));
}

/* click of the big knob: once = Steps or Pads, twice = save, held = play / stop with any key, chance while a step is held */
static void sp_big(bool down) {
    if (down) {
        big_down = true;
        big_dir  = 0;
        big_rec  = 0;
        big_used = sp_down != 0;
        if (!big_used && big_click && timer_elapsed32(big_at) < DOUBLE_TAP_MS) {
            big_used = true;
            save_cfg();
            saved_blink = true;
            saved_time  = timer_read32();
            ed_flags |= 2;
        }
        big_click = false;
        big_at    = timer_read32();
    } else if (big_down) {
        big_down  = false;
        big_click = !big_used && timer_elapsed32(big_at) < DOUBLE_TAP_MS;
        big_at    = timer_read32();
    }
}

static void sp_task(void) {
    if (pv_count && timer_elapsed32(pv_time) >= PREVIEW_MS) preview_end();
    if (big_down && !big_used && timer_elapsed32(big_at) >= RECORD_HOLD_MS) {
        big_used = true;
        sp_record();
    }
    if (sp_rec && sq_state[player_of(page_head(page))] == SQ_IDLE) sp_rec = false; /* the sequence ended or the clock stopped */
    if (big_click && !big_down && timer_elapsed32(big_at) >= DOUBLE_TAP_MS) sp_mode(); /* no second click */
    if (ov && timer_elapsed32(ov_time) >= OVERLAY_MS) ov = OV_NONE;
    if (saved_blink && timer_elapsed32(saved_time) >= SAVE_BLINKS * SAVE_BLINK_MS) saved_blink = false;
}

/* ---- Pages --------------------------------------------------------- */
static void page_step(bool next) {
    uint8_t n = cfg.page_count;
    page      = next ? (page + 1) % n : (page + n - 1) % n;
    sp_enter();
}

static void push_pressed(uint8_t knob) {
    if (on_seq_page()) {
        if (knob == 2) {
            sp_big(true);
        } else if (sp_down) {
            sp_delete();
        } else {
            /* always a way out of the page, whatever the knobs do elsewhere */
            page_step(cfg.push[knob] == PUSH_NEXT || (cfg.push[knob] != PUSH_PREV && knob == 1));
        }
        return;
    }
    switch (cfg.push[knob]) {
        case PUSH_PREV: page_step(false); break;
        case PUSH_NEXT: page_step(true); break;
        case PUSH_GROUP: group_toggle(); break;
        default: break;
    }
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (keycode >= KX_K0 && keycode <= KX_K15) {
        if (record->event.pressed && on_seq_page()) {
            sp_key(keycode - KX_K0);
        } else if (record->event.pressed) {
            uint8_t slot = slot_for_key(keycode - KX_K0);
            if (is_hold(slot)) {
                hold_pressed(keycode - KX_K0, slot);
                hold_task(); /* ON at once */
            } else if (is_fx(slot)) {
                fx_pressed(slot);
            } else if (is_seq(slot)) {
                seq_pressed(slot);
            } else {
                mute_pressed(slot);
            }
        } else if (sp_down & (1u << (keycode - KX_K0))) {
            sp_key_up(keycode - KX_K0);
        } else {
            hold_released(keycode - KX_K0);
            hold_task(); /* OFF at once */
        }
        return false;
    }
    if (keycode >= KX_PUSH0 && keycode <= KX_PUSH2) {
        if (record->event.pressed) {
            push_pressed(keycode - KX_PUSH0);
        } else if (keycode == KX_PUSH2) {
            sp_big(false);
        }
        return false;
    }
    return true;
}

bool encoder_update_user(uint8_t index, bool clockwise) {
    if (index >= NUM_KNOBS) return false;
    bool reverse = index == 0 ? ENC_REVERSE_0 : (index == 1 ? ENC_REVERSE_1 : ENC_REVERSE_2);
    bool up      = reverse ? !clockwise : clockwise;
    if (on_seq_page()) {
        sp_turn(index, up);
        return false;
    }
    if (group_active && cfg.push[index] == PUSH_GROUP) {
        group_turn(index, up);
        return false;
    }
    if (selected == NO_SEL || !is_fx(selected)) {
        return false;
    }
    edit_time = timer_read32(); /* a Hold FX stays blue while it is edited */
    bump(selected, index, up, step_for(index));
    return false;
}

/* ---- Application d'une nouvelle config ------------------------------ */
static void apply_staging(void) {
    uint8_t was_page = page;
    bool    was_seq  = on_seq_page();
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (is_fx(s) && ((staging.key[s].flags ^ cfg.key[s].flags) & (F_FX | F_HOLD))) {
            /* On/Off <-> Hold, or no longer an FX: start again from OFF */
            if (on[s]) send_state(cfg.key[s].cc, false, FX_PULSE_MODE);
            on[s] = held[s] = waiting_second[s] = false;
            if (selected == s) selected = NO_SEL;
            for (uint8_t i = 0; i < 16; i++) {
                if (key_down[i] == s) key_down[i] = NO_SEL;
            }
        } else if (is_hold(s) && on[s] && staging.key[s].cc != cfg.key[s].cc) {
            send_state(cfg.key[s].cc, false, FX_PULSE_MODE); /* CC changed while ON: hold_task sends the new one */
            on[s] = false;
        }
        if ((staging.key[s].flags & (F_FX | F_SEQ | F_PAGE)) != (cfg.key[s].flags & (F_FX | F_SEQ | F_PAGE)) ||
            (plays(s) && (staging.key[s].cc != cfg.key[s].cc || staging.key[s].knob[0] != cfg.key[s].knob[0]))) {
            sq_end(s); /* Sequencer key changed (action, sequence or channel): stop it */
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
    seq_reindex(); /* a sequence edited while it plays goes on from the same step */
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        if (sq_state[s] != SQ_IDLE && (!slot_used(s) || !seq_of(s))) sq_end(s);
    }
    if (page >= cfg.page_count) page = 0;
    grid_seq = NO_SEL; /* the editor may have changed the sequence */
    if (page != was_page || on_seq_page() != was_seq) sp_enter();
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
            staging   = cfg;
            ed_linked = true;
            ed_stale  = false;
            out[0]  = FW_MAJOR;
            out[1]  = FW_MINOR;
            out[2]  = CFG_LAYOUT;
            out[3]  = sizeof(knobix_cfg_t) & 0x7F;
            out[4]  = sizeof(knobix_cfg_t) >> 7;
            out[5]  = FEATURES;
            sx_reply(0x41, out, 6);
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
            if (off == 0) {
                ed_stale = false;
                ed_view  = true;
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
            if (!ed_stale && cfg_valid(&staging)) {
                apply_staging();
                out[0] = 0;
            } else {
                staging = cfg;
                out[0]  = 1;
            }
            sx_reply(0x44, out, 1);
            break;
        case 0x05: /* SAVE */
            save_cfg();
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

/* tells the editor about changes made on the keys, at most every ED_NOTIFY_MS */
static void ed_task(void) {
    static uint32_t last;
    static uint8_t  told[4];
    uint8_t         view[4] = {page, sp_pads, sp_bar, pad_oct + 2};
    if (ed_linked && on_seq_page() && (ed_view || memcmp(view, told, 4)) && timer_elapsed32(last) >= ED_NOTIFY_MS) {
        last    = timer_read32();
        ed_view = false;
        memcpy(told, view, 4);
        sx_reply(0x47, view, 4);
        return;
    }
    if (!ed_flags || timer_elapsed32(last) < ED_NOTIFY_MS) return;
    last = timer_read32();
    if (ed_linked) sx_reply(0x46, &ed_flags, 1);
    ed_flags = 0;
}

/* ---- Demarrage ----------------------------------------------------- */
/* Holding the top left key while plugging in opens the bootloader. QMK also erases the settings there: keep them,
 * so that they survive a firmware update (invalid settings still fall back to the factory ones, see cfg_valid). */
void bootmagic_reset_eeprom(void) {}

void keyboard_post_init_user(void) {
    if (eeconfig_is_user_datablock_valid()) {
        eeconfig_read_user_datablock(&cfg, 0, sizeof(cfg));
        if (cfg.magic == CFG_MAGIC && cfg.layout >= 1 && cfg.layout <= 3) {
            static uint8_t old[OLD_SIZE];
            memcpy(old, &cfg, OLD_SIZE);
            migrate_old(&cfg, old);
        } else if (cfg.magic == CFG_MAGIC && (cfg.layout == 4 || cfg.layout == 5)) {
            /* v1.4 settings and v1.5 test builds: same first 416 bytes, the sequences are not kept */
            memset((uint8_t *)&cfg + V14_SIZE, 0, sizeof(cfg) - V14_SIZE);
            cfg.layout = CFG_LAYOUT;
        }
    }
    if (!cfg_valid(&cfg)) {
        knobix_defaults(&cfg);
    }
    seq_reindex();
    staging = cfg;
    for (uint8_t s = 0; s < NUM_SLOTS; s++) {
        for (uint8_t k = 0; k < NUM_KNOBS; k++) {
            enc_value[s][k] = ENC_START_VALUE;
        }
    }
    memset(key_down, NO_SEL, sizeof(key_down));
    sp_enter();
    midi_register_sysex_callback(&midi_device, sysex_cb);
    midi_register_realtime_callback(&midi_device, realtime_cb);
    midi_register_songposition_callback(&midi_device, songpos_cb);
    /* fond noir : seules nos couleurs s'affichent */
    rgb_matrix_enable_noeeprom();
    rgb_matrix_mode_noeeprom(RGB_MATRIX_SOLID_COLOR);
    rgb_matrix_sethsv_noeeprom(0, 0, 0);
}

void housekeeping_task_user(void) {
    hold_task();
    seq_task(); /* notes between two MIDI clocks (gate, swing) */
    sp_task();
    ed_task();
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

static void set_all_rgb(uint8_t r, uint8_t g, uint8_t b) {
    for (uint8_t i = 0; i < 16; i++) set_key_rgb(i / 4, i % 4, r, g, b);
}

/* LEDs of a Sequencer page, and the blinks after a save. False: the page is a control page. */
static bool sp_leds(void) {
    static const uint8_t level_of[4] = {30, 80, 150, 255}; /* brighter = louder */
    if (saved_blink) {
        if (timer_elapsed32(saved_time) % SAVE_BLINK_MS < SAVE_BLINK_MS / 2) set_all_rgb(COLOR_SAVED);
        else set_all_rgb(0, 0, 0);
        return true;
    }
    if (!on_seq_page()) return false;
    uint8_t *r = sp_seq();
    if (!r || ov == OV_FULL) { /* no sequence on the page: faint red; memory full: red flashes */
        if (!r) set_all_rgb(20, 0, 0);
        else if ((timer_elapsed32(ov_time) / 150) & 1) set_all_rgb(0, 0, 0);
        else set_all_rgb(COLOR_REFUSED);
        return true;
    }
    uint8_t color = cfg.page_color[page];
    if (color >= 8) color = 4; /* faint white and off cannot show 4 levels */
    const uint8_t *c   = palette[color];
    uint8_t        len = r[18], shown = ov;
    uint8_t        p     = player_of(page_head(page)), state = sq_state[p];
    bool           beat  = clk_running && clk_count >= 0 ? (clk_count % 24) < 12 : (timer_read32() / SEQ_NO_CLOCK_BLINK_MS) & 1;
    const uint8_t *cur = sp_step(r, sp_last);
    if (sp_pads) {
        uint8_t n = ov == OV_PAD_OCT ? pad_oct + 3 : ov == OV_PAD_VEL ? pad_vel + 1 : ov == OV_SEQ_OCT ? (r[SEQ_HEAD + sp_bar * 2 + 1] >> 3) + 1 : 0, per = bar_rows(r) - 1;
        for (uint8_t i = 0; i < 16; i++) {
            uint8_t row = i / 4, col = i % 4;
            int16_t note = pad_pitch(r, i, pad_oct);
            if (ov == OV_ROOT) { /* C to B on the first 12 keys, the root in white, the sharps dark */
                uint8_t root = r[SEQ_HEAD + sp_bar * 2];
                if (i == root) set_key_rgb(row, col, COLOR_STEP_PLAYING);
                else if (i < 12 && !((1u << i) & 0x54A)) set_key_rgb(row, col, c[0] / 5, c[1] / 5, c[2] / 5);
                else set_key_rgb(row, col, 0, 0, 0);
            } else if (n) { /* octave (3 of 5 = as set in the configurator) or velocity as a row of lit keys */
                if (i < n) set_key_rgb(row, col, c[0], c[1], c[2]);
                else set_key_rgb(row, col, 0, 0, 0);
            } else if (note < 0) {
                set_key_rgb(row, col, 0, 0, 0);
            } else if ((pad_on & (1u << i)) || has_note(sq_notes[p], sq_count[p], note)) { /* played by hand or by the sequence */
                set_key_rgb(row, col, COLOR_STEP_PLAYING);
            } else if (pad_index(i) % per == 0 && sp_rec) { /* recording: the root keys are red and beat with the clock */
                if (beat) set_key_rgb(row, col, COLOR_REC);
                else set_key_rgb(row, col, COLOR_REC_DIM);
            } else if (pad_index(i) % per == 0) {
                set_key_rgb(row, col, c[0], c[1], c[2]);
            } else if (state == SQ_WAIT && beat) {
                set_key_rgb(row, col, 60, 0, 0);
            } else {
                set_key_rgb(row, col, c[0] / 5, c[1] / 5, c[2] / 5);
            }
        }
        return true;
    }
    if (shown >= OV_CHANCE && shown <= OV_NOTE && (!cur || !step_on(cur))) shown = OV_NONE;
    if (shown == OV_NOTE) { /* the notes of the scale, lowest at the bottom left */
        uint8_t  per  = bar_rows(r) - 1;
        uint16_t mask = cur[0] | (uint16_t)cur[1] << 7;
        for (uint8_t i = 0; i < 16; i++) {
            uint8_t n = (3 - i / 4) * 4 + i % 4;
            if (n < 13 && (mask & (1u << n))) set_key_rgb(i / 4, i % 4, COLOR_STEP_PLAYING);
            else if (n % per == 0) set_key_rgb(i / 4, i % 4, c[0] / 3, c[1] / 3, c[2] / 3);
            else set_key_rgb(i / 4, i % 4, COLOR_STEP_EMPTY);
        }
        return true;
    }
    if (shown) { /* a value as a row of lit keys; the bar shown is white */
        uint8_t n = shown == OV_BARS ? r[19] : shown == OV_LEN ? len : shown == OV_SEQ_OCT ? (r[SEQ_HEAD + sp_bar * 2 + 1] >> 3) + 1 : shown == OV_OCT ? step_oct(cur) + 2 : 4 - ((cur[2] >> STF_PROBA_SHIFT) & 3);
        for (uint8_t i = 0; i < 16; i++) {
            if (shown == OV_BARS && i == sp_bar) set_key_rgb(i / 4, i % 4, COLOR_STEP_PLAYING);
            else if (i < n) set_key_rgb(i / 4, i % 4, c[0], c[1], c[2]);
            else set_key_rgb(i / 4, i % 4, 0, 0, 0);
        }
        return true;
    }
    uint16_t playing = 0xFFFF;
    if (state == SQ_PLAY || state == SQ_STOP_AT_BAR) playing = (sq_idx[p] ? sq_idx[p] : seq_steps(r)) - 1;
    for (uint8_t i = 0; i < 16; i++) {
        uint8_t        row = i / 4, col = i % 4;
        const uint8_t *st  = sp_step(r, i);
        if (!st) {
            set_key_rgb(row, col, 0, 0, 0);
        } else if (playing == sp_bar * len + i) {
            if (state == SQ_PLAY) set_key_rgb(row, col, COLOR_STEP_PLAYING);
            else set_key_rgb(row, col, COLOR_STEP_LAST_BAR);
        } else if (step_on(st) && !step_sounds(st)) {
            set_key_rgb(row, col, COLOR_STEP_MUTED);
        } else if (step_on(st)) {
            uint8_t l = level_of[step_level(st)];
            set_key_rgb(row, col, c[0] * l / 255, c[1] * l / 255, c[2] * l / 255);
        } else if (state == SQ_WAIT && beat) { /* waiting for its bar: the empty steps blink red */
            set_key_rgb(row, col, 60, 0, 0);
        } else {
            set_key_rgb(row, col, COLOR_STEP_EMPTY);
        }
    }
    return true;
}

bool rgb_matrix_indicators_user(void) {
    if (sp_leds()) return false;
    for (uint8_t i = 0; i < 16; i++) {
        uint8_t row = i / 4, col = i % 4;
        uint8_t s   = slot_for_key(i);
        if (is_seq(s)) {
            uint8_t c = cfg.key[s].own < NUM_COLORS ? cfg.key[s].own : 0;
            bool    beat;
            if (clk_running && clk_count >= 0) {
                beat = (clk_count % 24) < 12; /* on during the first half of each beat */
            } else {
                beat = (timer_read32() / SEQ_NO_CLOCK_BLINK_MS) & 1;
            }
            switch (sq_state[player_of(s)]) {
                case SQ_WAIT:
                    if (beat) set_key_rgb(row, col, COLOR_SEQ_WAIT);
                    else set_key_rgb(row, col, 0, 0, 0);
                    break;
                case SQ_PLAY:
                case SQ_TAIL:
                    if (beat) set_key_palette(row, col, c);
                    else set_key_rgb(row, col, 0, 0, 0);
                    break;
                case SQ_STOP_AT_BAR:
                    if (beat) set_key_palette(row, col, c);
                    else set_key_rgb(row, col, COLOR_SEQ_WAIT);
                    break;
                default:
                    set_key_rgb(row, col, palette[c][0] / SEQ_IDLE_DIM, palette[c][1] / SEQ_IDLE_DIM, palette[c][2] / SEQ_IDLE_DIM);
                    break;
            }
        } else if (is_hold(s)) {
            if (held[s]) {
                set_key_rgb(row, col, COLOR_FX_ON);
            } else if (selected == s) {
                set_key_rgb(row, col, COLOR_FX_SELECTED);
            } else if (on[s]) { /* by the group */
                set_key_rgb(row, col, COLOR_FX_ON);
            } else {
                set_key_rgb(row, col, COLOR_FX_OFF);
            }
        } else if (is_fx(s)) {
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
            set_key_palette(row, col, act != OWN_NONE ? act : cfg.active_color);
        } else {
            uint8_t own = cfg.key[s].own;
            set_key_palette(row, col, own != OWN_NONE ? own : cfg.page_color[page]);
        }
    }
    return false;
}
