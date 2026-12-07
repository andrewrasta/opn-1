/* SPDX-License-Identifier: GPL-3.0-only
 * SMK-37 port: Copyright (C) 2026 M. Geisler (genkigenki/makkuro)
 * Ported to the M-Vave SMK-37 by andrii.tsyhanok (ra5ta). */
/* OPN-1 on the M-Vave SMK-37 (BOARD_SMK37; SMK37.md). The FM-1's panel keeps its jobs (the middle 27 keys, the 14
 * buttons by printed name, the knobs: platform.c); this file adds what the SMK has more. Included by opn1.c; main
 * loop only.
 *
 *   keys        all 37, C3..C6 at OCTAVE 0 (keybed 5..31 are the FM-1's F3..G5, so the FM-1's keys stay where they
 *               are; C3-E3 and G#5-C6 extend the range). Velocity comes from the unit's factory calibration curves
 *               (USRTRIM 0xC1000, or defaults).
 *   pads        the 16 white keys F3..G5 with velocity and RGB feedback in OPN-1's screen colours (operator colours on
 *               OPERATOR / ENVELOPES, part / kit colours on play pages, reading order on SETUP / DRUMS / SEQ).
 *   faders      four banks, FADER BANK cycles A..D with soft takeover:
 *                 A: Operator 1..4 Level (TL)
 *                 B: Operator 1..4 Attack (AR)
 *                 C: Operator 1..4 Decay (D1R)
 *                 D: Operator 1..4 Release (RR)
 *   wheels      pitch = pitch bend (+-2 semitones default, or GLOBAL bend range); mod = vibrato depth
 *   < >         page back / forward (SOUND .. SETUP)
 *   KNOB BANK   tap: HOME (SOUND page); held: PANEL CHECK diagnostic screen
 */
#include "smk_wheel.h"

static uint32_t smk_bank;                       /* FADER BANK: 0=Level, 1=Attack, 2=Decay, 3=Release */
static uint8_t smk_fad_last[4] = {0xFF, 0xFF, 0xFF, 0xFF};
static uint8_t smk_ext_note[FM1_NKEY];          /* the note an outer key started (+1; 0 = none) */
static int32_t smk_bend;                        /* last pitch bend (-8192..8191); smk_mod is above vibrato() */
static char smk_msg_buf[32];                    /* dynamic status line in the header */
static uint32_t smk_kb_t0;                      /* when KNOB BANK was pressed */
static uint8_t smk_kb_check;                    /* 1: KNOB BANK held long enough to open PANEL CHECK */

static void smk_say(const char *s)
{
    char *d = smk_msg_buf;
    put_str(&d, s);
    msg = smk_msg_buf;
    msg_until = fm1_ms + 1500u;
    dirty |= 1u;
}

static uint32_t smk_note_vel(uint32_t key_idx)
{
    uint32_t v = key_idx < FM1_NKEY ? fm1_in.key_vel[key_idx] : 0u;
    return v ? v : key_vel;
}

/* ---- the outer keys (C3-E3, G#5-C6): routed through key_down / key_up with velocity */
static void smk_outer(uint32_t sel, uint32_t base)
{
    int32_t e;
    while ((e = smk_extkey_take()) >= 0) {
        uint32_t kk = ((uint32_t)e >> 8) % FM1_NKEY, vel = (uint32_t)e & 0x7Fu;
        if (vel) {
            int32_t nt = (int32_t)base + (int32_t)kk - (int32_t)SMK_KEY_F3;
            if (smk_ext_note[kk] || nt < 0 || nt > 127) continue;
            smk_ext_note[kk] = (uint8_t)(nt + 1);
            key_down(sel, (uint32_t)nt, vel);
        } else if (smk_ext_note[kk]) {
            uint32_t n = smk_ext_note[kk] - 1u;
            smk_ext_note[kk] = 0;
            key_up(n);
        }
    }
}

/* ---- FADER BANK, KNOB BANK, < > */
static void smk_buttons(uint32_t b, uint32_t rel)
{
    static const char *const BANK_MSG[4] = {
        "FADERS A: OP LEVEL", "FADERS B: OP ATTACK", "FADERS C: OP DECAY", "FADERS D: OP RELEASE"
    };
    if (b & (1u << BTN_FADER_BANK)) {
        uint32_t i;
        smk_bank = (smk_bank + 1u) & 3u;
        for (i = 0; i < 4u; i++) smk_fad_last[i] = 0xFF;   /* soft takeover on bank switch */
        smk_say(BANK_MSG[smk_bank]);
    }
    if (b & ((1u << BTN_LEFT) | (1u << BTN_RIGHT))) {
        if (mon) mon = 0;
        page = (uint8_t)((page + (b & (1u << BTN_RIGHT) ? 1u : NPAGE - 1u)) % NPAGE);
        dirty = BANDS_ALL;
    }
    if (b & (1u << BTN_KNOB_BANK)) {
        smk_kb_t0 = fm1_ms;
        smk_kb_check = 0;
    }
    if ((rel & (1u << BTN_KNOB_BANK)) && !smk_kb_check) {
        if (mon) mon = 0;
        page = PG_SOUND;
        dirty = BANDS_ALL;
    }
}

/* ---- the 4 faders: Operator 1..4 Level / Attack / Decay / Release with soft takeover */
static void smk_faders(uint32_t sel)
{
    static const char *const BSHORT[4] = {" LVL ", " ATK ", " DEC ", " REL "};
    uint32_t i, pn = sel < NPART ? sel : 0u;
    patch_t *p = &pt[pn].p;
    for (i = 0; i < 4u; i++) {
        uint32_t v = fm1_in.fader[i];
        op_t *o = &p->op[i];
        int32_t val;
        char buf[24], *q = buf;
        if (smk_fad_last[i] == 0xFF || fm1_in.frames < 200u) {
            smk_fad_last[i] = (uint8_t)v;
            continue;
        }
        if (v == smk_fad_last[i]) continue;
        smk_fad_last[i] = (uint8_t)v;
        if (smk_bank == 0u) {
            val = (int32_t)v;
            o->tl = (uint8_t)(127u - v);
        } else if (smk_bank == 1u) {
            val = ((int32_t)v * 31 + 63) / 127;
            o->ar = (uint8_t)val;
        } else if (smk_bank == 2u) {
            val = ((int32_t)v * 31 + 63) / 127;
            o->d1r = (uint8_t)val;
        } else {
            val = ((int32_t)v * 15 + 63) / 127;
            o->rr = (uint8_t)val;
        }
        op_sel = (uint8_t)i;
        part_sync(pn);
        put_str(&q, "OP");
        *q++ = (char)('1' + i);
        put_str(&q, BSHORT[smk_bank]);
        put_num(q, val, 0);
        smk_say(buf);
        dirty = BANDS_ALL;
    }
}

/* ---- pitch wheel (bend) and mod wheel (vibrato depth) */
static void smk_wheels(uint32_t sel)
{
    enum { DEAD = 12, MOD_LO = 485, MOD_HI = 615 };
    static smk_pw_t pw;
    static int32_t mlo, mhi, last_b = 0x7FFFFFFF, last_m = -1;
    int32_t m = fm1_in.wheel[1], mw, b;
    if (fm1_in.frames < 300u)
        return;
    if (!mhi) {
        mlo = m < MOD_LO ? m : MOD_LO;
        mhi = m > MOD_HI ? m : MOD_HI;
    }
    if (m < mlo) mlo = m;
    if (m > mhi) mhi = m;
    mw = mhi - m <= DEAD ? 0 : (mhi - m - DEAD) * 127 / (mhi - mlo - DEAD > 1 ? mhi - mlo - DEAD : 1);
    mw = mw < 0 ? 0 : mw > 127 ? 127 : mw;
    b = smk_pw_bend(&pw, fm1_in.wheel[0], fm1_ms);          /* -8192..+8192 */
    if (b > 8191) b = 8191;
    if (b < -8192) b = -8192;
    if (b != last_b) {
        last_b = b;
        smk_bend = b;
        if (sel < PANEL_PSG && midi_mode == MODE_PARTS && pt[sel].chan != CHAN_OFF) {
            uint32_t p;
            for (p = 0; p < NPART; p++)
                if (pt[p].chan == pt[sel].chan || pt[p].chan == CHAN_ALL || pt[sel].chan == CHAN_ALL)
                    part_bend_to(p, b);
        } else {
            part_bend(sel, b);
        }
    }
    if (mw != last_m) {
        last_m = mw;
        smk_mod = mw;
    }
}

/* ---- RGB pad LEDs and extra button LEDs */
static void smk_leds(uint32_t sel, uint32_t keys)
{
    static const uint8_t OP_RGB[4][3] = {
        {255, 74, 80}, {255, 210, 63}, {63, 208, 255}, {199, 139, 255}
    };
    uint32_t w;
    smk_pad_grid = (uint8_t)(sel == PANEL_DRUMS || page == PG_PARTS || mon);
    for (w = 0; w < 16u; w++) {
        uint32_t pad = SMK_PAD_OF_KEY(w), note_bit = 1u << SMK_WHITE_NOTE[w];
        uint32_t hit = (keys & note_bit) != 0u;
        uint8_t r = 24, g = 8, b = 10;
        if (hit) {
            r = 220; g = 255; b = 220;
        } else if (mon) {
            if (w < 10u && mon_now[w].key) {
                r = w < 6u ? 232 : 63;
                g = w < 6u ? 36 : 208;
                b = w < 6u ? 44 : 255;
            } else {
                r = 16; g = 16; b = 20;
            }
        } else if (page == PG_TONE || page == PG_ENV) {
            uint32_t grp = w / 4u, on = grp == op_sel;
            r = on ? OP_RGB[grp][0] : (uint8_t)(OP_RGB[grp][0] >> 3);
            g = on ? OP_RGB[grp][1] : (uint8_t)(OP_RGB[grp][1] >> 3);
            b = on ? OP_RGB[grp][2] : (uint8_t)(OP_RGB[grp][2] >> 3);
        } else if (sel == PANEL_DRUMS) {
            if (w < kit_n) { r = 140; g = 28; b = 20; }
            else { r = 12; g = 12; b = 16; }
        } else if (sel >= PANEL_PSG) {
            uint32_t root = (w % 7u == 0u || w % 7u == 4u);
            r = root ? 32 : 10; g = root ? 120 : 36; b = root ? 150 : 48;
        } else {
            uint32_t root = (w % 7u == 0u || w % 7u == 4u);
            r = root ? 140 : 42; g = root ? 22 : 8; b = root ? 28 : 12;
        }
        padled_set(pad, r, g, b);
    }
    fm1_led_key(BTN_FADER_BANK, smk_bank != 0u);
    fm1_led_key(BTN_KNOB_BANK, (fm1_in.buttons >> BTN_KNOB_BANK) & 1u);
    fm1_led_key(BTN_LEFT, 1);
    fm1_led_key(BTN_RIGHT, 1);
    padled_flush();
}

static void smk_poll(uint32_t sel, uint32_t base, uint32_t keys)
{
    smk_outer(sel, base);
    smk_faders(sel);
    smk_wheels(sel);
    smk_leds(sel, keys);
}

/* ---- KNOB BANK held: the panel check screen */
static void smk_hex(char *s, uint32_t v, uint32_t n)
{
    uint32_t k;
    for (k = 0; k < n; k++) s[k] = "0123456789ABCDEF"[(v >> (4u * (n - 1u - k))) & 15u];
    s[n] = 0;
}
static int smk_check(void)
{
    static uint32_t on, t;
    static char ln[12][32];
    uint32_t i, k;
    char *p;
    if (!(fm1_in.buttons >> BTN_KNOB_BANK & 1u)) {
        if (on) { on = 0; dirty = BANDS_ALL; if (mon) mon_open(); }
        return 0;
    }
    if (!on && fm1_ms - smk_kb_t0 < 300u) return 0;
    smk_kb_check = 1;
    if (on && fm1_ms - t < 100u) return 1;
    on = 1;
    t = fm1_ms;
    for (i = 0; i < 12u; i++) ln[i][0] = 0;
    p = ln[0]; put_str(&p, "PANEL CHECK");
    p = ln[1]; put_str(&p, "FLASH "); smk_hex(p, smk_jedec, 6); p += 6;
    put_str(&p, smk_trim_ok ? " TRIM OK" : " TRIM DEFAULT");
    p = ln[2]; put_str(&p, "ADC "); p = put_num(p, (int32_t)(fm1_in.adc_ok % 100000u), 0);
    put_str(&p, " MISS "); p = put_num(p, (int32_t)(fm1_in.adc_miss % 10000u), 0);
    p = ln[3]; put_str(&p, "FADER");
    for (k = 0; k < 4u; k++) { *p++ = ' '; p = put_num(p, fm1_in.fader[k], 0); }
    put_str(&p, " BAT "); p = put_num(p, fm1_in.batt, 0);
    p = ln[4]; put_str(&p, "WHEEL "); p = put_num(p, fm1_in.wheel[0], 0); *p++ = ' '; p = put_num(p, fm1_in.wheel[1], 0);
    put_str(&p, " B"); p = put_num(p, smk_bend, 0); put_str(&p, " M"); p = put_num(p, smk_mod, 0);
    p = ln[5]; put_str(&p, "BTN "); smk_hex(p, fm1_in.buttons, 5); p += 5;
    for (k = 0; k < FM1_NKEY && !(fm1_in.keys >> k & 1u); k++) ;
    if (k < FM1_NKEY) { put_str(&p, " KEY "); p = put_num(p, (int32_t)k, 0); put_str(&p, " V"); p = put_num(p, fm1_in.key_vel[k], 0); }
    if (smk_store_cleared) { p = ln[6]; put_str(&p, "STORE: OTHER DATA CLEARED"); }
    p = ln[7]; put_str(&p, "PADS: READING - BASELINE");
    for (i = 0; i < 4u; i++) {
        p = ln[8 + i];
        p = put_num(p, (int32_t)(4u * i + 1u), 0); *p++ = '-'; p = put_num(p, (int32_t)(4u * i + 4u), 0); *p++ = ':';
        for (k = 4u * i; k < 4u * i + 4u; k++) {
            *p++ = ' ';
            p = put_num(p, (int32_t)fm1_in.pad_raw[k] - (int32_t)fm1_in.pad_base[k], 0);
        }
    }
    for (k = 0; k < 4u; k++) {
        cv_begin(240, 60, C_BLACK);
        for (i = 0; i < 3u; i++)
            cv_text(6, (int32_t)i * 19 + 2, &FONT_S, ln[3u * k + i], k == 0u && i == 0u ? C_ACC : C_WHITE);
        cv_blit(0, 60u * k);
    }
    return 1;
}

#ifdef DINGHY_HOST
static void host_dump(void)
{
    uint32_t p;
    const patch_t *pt0 = &pt[ui_sel < NPART ? ui_sel : 0].p;
    printf("%6u ms  PADS", fm1_ms);
    for (p = 0; p < 16u; p++) printf(" %06X", padled_rgb[p]);
    printf("\n%6u ms  VOICES", fm1_ms);
    for (p = 0; p < 6u; p++)
        if (fmc[p].on) printf(" %u:%u:%u", fmc[p].owner, fmc[p].note, fmc[p].vel);
    printf("\n%6u ms  STATE bank=%u page=%u sel=%u op=%u alg=%u fb=%u tl=%u,%u,%u,%u ar=%u,%u,%u,%u d1r=%u,%u,%u,%u rr=%u,%u,%u,%u bend=%d mod=%d master=%d\n",
           fm1_ms, smk_bank, page, ui_sel, op_sel, pt0->alg, pt0->fb,
           pt0->op[0].tl, pt0->op[1].tl, pt0->op[2].tl, pt0->op[3].tl,
           pt0->op[0].ar, pt0->op[1].ar, pt0->op[2].ar, pt0->op[3].ar,
           pt0->op[0].d1r, pt0->op[1].d1r, pt0->op[2].d1r, pt0->op[3].d1r,
           pt0->op[0].rr, pt0->op[1].rr, pt0->op[2].rr, pt0->op[3].rr,
           smk_bend, smk_mod, smk_master);
}
#endif
