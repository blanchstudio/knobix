/* Knobix v1.4 : Cybrix 16 -> controleur MIDI pour MPC Live 2, configurable par le Web
 * Les CC, couleurs, pages, actions des touches et des clics d'encodeur sont dans la
 * memoire du clavier et se reglent avec le configurateur Web (SysEx). Les valeurs
 * d'usine sont dans knobix_defaults() de keymap.c (v1.4 : rangee du bas par page, CC 28-31 sur toutes les pages).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

/* Settings in the emulated EEPROM (wear leveling).
 * v1.5: 416 bytes of settings + 12 sequences x 132 bytes = 2000 bytes, so the logical EEPROM grows
 * from 1 KB to 2 KB (4 KB of flash at the end of the chip; the firmware must stay under 52 KB on a 64 KB chip). */
#define WEAR_LEVELING_BACKING_SIZE 4096
#define WEAR_LEVELING_LOGICAL_SIZE 2048
#define EECONFIG_USER_DATA_SIZE 2000
#define EECONFIG_USER_DATA_VERSION 0x4B13

/* PC keyboard actions Knobix never uses (tap / hold keys, one shot keys, layers): more room for the firmware */
#define NO_ACTION_TAPPING
#define NO_ACTION_ONESHOT
#define NO_ACTION_LAYER

#define CC_ON 127
#define CC_OFF 0

/* 0 = niveau fixe (127 tant que ON, 0 a l'arret)
 * 1 = impulsion (127 puis 0 a chaque changement d'etat) */
#define FX_PULSE_MODE 0
#define MUTE_PULSE_MODE 0

/* Envoi de CC 0 a toutes les touches FX au demarrage, delai apres reconnaissance USB (ms) */
#define STARTUP_SEND_FX_OFF 1
#define STARTUP_DELAY_MS 1500

#define DOUBLE_TAP_MS 300 /* fenetre du double appui */

/* FX in Hold mode */
#define HOLD_EDIT_MS 30000  /* blue goes back to red after this time without use */

/* ---- Encodeurs ----------------------------------------------------- */
#define ENC_START_VALUE 64
#define ENC_FAST_MS 30 /* deux crans plus rapproches = rotation rapide */
#define ENC_FAST_STEP 4
/* Inverser le sens si tourner a droite fait baisser la valeur (par encodeur QMK).
 * Encodeur 2 = gros encodeur : inverse d'apres l'essai. */
#define ENC_REVERSE_0 0
#define ENC_REVERSE_1 0
#define ENC_REVERSE_2 1

/* ---- LED ----------------------------------------------------------- */
#define LED_LEVEL 160 /* luminosite globale 0..255 */
/* Couleurs fixes des touches FX */
#define COLOR_FX_OFF 255, 0, 0      /* rouge */
#define COLOR_FX_SELECTED 0, 0, 255 /* bleu */
#define COLOR_FX_ON 0, 255, 0       /* vert */

/* ---- Sequencer keys -------------------------------------------------- */
#define SEQ_VEL_SOFT 40    /* note velocities of the 4 levels of a step */
#define SEQ_VEL_MEDIUM 64
#define SEQ_VEL_NORMAL 88  /* a step without accent in the step sequencer */
#define SEQ_VEL_ACCENT 124 /* an accented step */
#define SEQ_NO_CLOCK_BLINK_MS 250 /* red blink half-period while waiting and no MIDI clock runs */
#define COLOR_SEQ_WAIT 255, 0, 0   /* red: waiting for the next bar */
#define SEQ_IDLE_DIM 4 /* idle Sequencer key = its colour divided by this */

/* ---- Sequencer page -------------------------------------------------- */
#define STEP_TAP_MS 300      /* a step held longer than this is not removed when its key is released */
#define PREVIEW_MS 200       /* length of the note sent when a step is placed or changed */
#define OVERLAY_MS 900       /* how long a value (bars, length, chance, note...) stays on the keys */
#define SAVE_BLINK_MS 500    /* saved: all the keys blink SAVE_BLINKS times, once every SAVE_BLINK_MS */
#define SAVE_BLINKS 3
#define ED_NOTIFY_MS 40
#define KNOB_SETTLE_MS 100   /* the big knob is ignored for this time after its release: it often turns a little */
#define RECORD_HOLD_MS 1000  /* big knob held: record on / off */
#define COLOR_REC 255, 0, 0
#define COLOR_REC_DIM 90, 0, 0
#define COLOR_STEP_EMPTY 8, 8, 8
#define COLOR_STEP_MUTED 60, 60, 60 /* grey: no page colour of a Sequencer page looks like it */
#define COLOR_STEP_PLAYING 255, 255, 255
#define COLOR_STEP_LAST_BAR 255, 0, 0 /* playing step while the sequence stops at the end of the bar */
#define COLOR_SAVED 255, 255, 255
#define COLOR_REFUSED 255, 0, 0
