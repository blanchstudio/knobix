/* Knobix v1.4 : Cybrix 16 -> controleur MIDI pour MPC Live 2, configurable par le Web
 * Les CC, couleurs, pages, actions des touches et des clics d'encodeur sont dans la
 * memoire du clavier et se reglent avec le configurateur Web (SysEx). Les valeurs
 * d'usine sont dans knobix_defaults() de keymap.c (v1.4 : rangee du bas par page, CC 28-31 sur toutes les pages).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

/* Reglages sauvegardes dans l'EEPROM emulee (wear leveling, 1 Ko logique) */
#define EECONFIG_USER_DATA_SIZE 416
#define EECONFIG_USER_DATA_VERSION 0x4B13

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
