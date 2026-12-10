/* Nuked CQM
 * Copyright (C) 2026 Nuke.YKT
 *
 * This file is part of Nuked CQM.
 *
 * Nuked CQM is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as
 * published by the Free Software Foundation, either version 2.1
 * of the License, or (at your option) any later version.
 *
 * Nuked CQM is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with Nuked CQM. If not, see <https://www.gnu.org/licenses/>.

 *  Nuked CQM emulator.
 *  Thanks:
 *      Wohlstand:
 *          Sending CQM chips
 *      org(ogamespec):
 *          Deroute tool
 *
 * Local bit-identical performance changes by Falcosoft, December 2026.
 * Register decoding/pitch/routing caches and exact envelope fast paths.
 * All 48 slot states and the original noise/pipeline scheduling are retained.
 *
 * version: 0.9 beta
 */

#include <string.h>
#include "cqm.h"

#define RSM_FRAC    10

/* Last five columns: channel, operator, key bit, 4-op mask, primary. */
static const uint8_t regaccess[48][14] = {
    {0x00, 0xc0, 0xa0, 0xb0, 0x20, 0x00, 0x40, 0x60, 0x80, 0, 0, 0, 1, 1},
    {0x10, 0xc0, 0xa0, 0xb0, 0x30, 0x10, 0x50, 0x70, 0x90, 0, 1, 0, 1, 1},
    {0x06, 0xc6, 0xa0, 0xb0, 0x26, 0x06, 0x46, 0x66, 0x86, 0, 2, 0, 1, 1},
    {0x16, 0xc6, 0xa0, 0xb0, 0x36, 0x16, 0x56, 0x76, 0x96, 0, 3, 0, 1, 1},
    {0x02, 0xc2, 0xa2, 0xb2, 0x22, 0x02, 0x42, 0x62, 0x82, 1, 0, 1, 2, 1},
    {0x12, 0xc2, 0xa2, 0xb2, 0x32, 0x12, 0x52, 0x72, 0x92, 1, 1, 1, 2, 1},
    {0x08, 0xc8, 0xa2, 0xb2, 0x28, 0x08, 0x48, 0x68, 0x88, 1, 2, 1, 2, 1},
    {0x18, 0xc8, 0xa2, 0xb2, 0x38, 0x18, 0x58, 0x78, 0x98, 1, 3, 1, 2, 1},
    {0x04, 0xc4, 0xa4, 0xb4, 0x24, 0x04, 0x44, 0x64, 0x84, 2, 0, 2, 4, 1},
    {0x14, 0xc4, 0xa4, 0xb4, 0x34, 0x14, 0x54, 0x74, 0x94, 2, 1, 2, 4, 1},
    {0x0a, 0xca, 0xa4, 0xb4, 0x2a, 0x0a, 0x4a, 0x6a, 0x8a, 2, 2, 2, 4, 1},
    {0x1a, 0xca, 0xa4, 0xb4, 0x3a, 0x1a, 0x5a, 0x7a, 0x9a, 2, 3, 2, 4, 1},
    {0x06, 0xc6, 0xa6, 0xb6, 0x26, 0x06, 0x46, 0x66, 0x86, 3, 0, 3, 1, 0},
    {0x16, 0xc6, 0xa6, 0xb6, 0x36, 0x16, 0x56, 0x76, 0x96, 3, 1, 3, 1, 0},
    {0x08, 0xc8, 0xa8, 0xb8, 0x28, 0x08, 0x48, 0x68, 0x88, 4, 0, 4, 2, 0},
    {0x18, 0xc8, 0xa8, 0xb8, 0x38, 0x18, 0x58, 0x78, 0x98, 4, 1, 4, 2, 0},
    {0x0a, 0xca, 0xaa, 0xba, 0x2a, 0x0a, 0x4a, 0x6a, 0x8a, 5, 0, 5, 4, 0},
    {0x1a, 0xca, 0xaa, 0xba, 0x3a, 0x1a, 0x5a, 0x7a, 0x9a, 5, 1, 5, 4, 0},
    {0x0c, 0xcc, 0xac, 0xbc, 0x2c, 0x0c, 0x4c, 0x6c, 0x8c, 6, 0, 6, 0, 0},
    {0x1c, 0xcc, 0xac, 0xbc, 0x3c, 0x1c, 0x5c, 0x7c, 0x9c, 6, 1, 6, 0, 0},
    {0x0e, 0xce, 0xae, 0xbe, 0x2e, 0x0e, 0x4e, 0x6e, 0x8e, 7, 0, 7, 0, 0},
    {0x1e, 0xce, 0xae, 0xbe, 0x3e, 0x1e, 0x5e, 0x7e, 0x9e, 7, 1, 8, 0, 0},
    {0xd0, 0xe8, 0xe4, 0xe6, 0xd4, 0xd0, 0xd8, 0xdc, 0xe0, 8, 0, 9, 0, 0},
    {0xd2, 0xe8, 0xe4, 0xe6, 0xd6, 0xd2, 0xda, 0xde, 0xe2, 8, 1, 10, 0, 0},
    {0x01, 0xc1, 0xa1, 0xb1, 0x21, 0x01, 0x41, 0x61, 0x81, 9, 0, 11, 8, 1},
    {0x11, 0xc1, 0xa1, 0xb1, 0x31, 0x11, 0x51, 0x71, 0x91, 9, 1, 11, 8, 1},
    {0x07, 0xc7, 0xa1, 0xb1, 0x27, 0x07, 0x47, 0x67, 0x87, 9, 2, 11, 8, 1},
    {0x17, 0xc7, 0xa1, 0xb1, 0x37, 0x17, 0x57, 0x77, 0x97, 9, 3, 11, 8, 1},
    {0x03, 0xc3, 0xa3, 0xb3, 0x23, 0x03, 0x43, 0x63, 0x83, 10, 0, 12, 16, 1},
    {0x13, 0xc3, 0xa3, 0xb3, 0x33, 0x13, 0x53, 0x73, 0x93, 10, 1, 12, 16, 1},
    {0x09, 0xc9, 0xa3, 0xb3, 0x29, 0x09, 0x49, 0x69, 0x89, 10, 2, 12, 16, 1},
    {0x19, 0xc9, 0xa3, 0xb3, 0x39, 0x19, 0x59, 0x79, 0x99, 10, 3, 12, 16, 1},
    {0x05, 0xc5, 0xa5, 0xb5, 0x25, 0x05, 0x45, 0x65, 0x85, 11, 0, 13, 32, 1},
    {0x15, 0xc5, 0xa5, 0xb5, 0x35, 0x15, 0x55, 0x75, 0x95, 11, 1, 13, 32, 1},
    {0x0b, 0xcb, 0xa5, 0xb5, 0x2b, 0x0b, 0x4b, 0x6b, 0x8b, 11, 2, 13, 32, 1},
    {0x1b, 0xcb, 0xa5, 0xb5, 0x3b, 0x1b, 0x5b, 0x7b, 0x9b, 11, 3, 13, 32, 1},
    {0x07, 0xc7, 0xa7, 0xb7, 0x27, 0x07, 0x47, 0x67, 0x87, 12, 0, 14, 8, 0},
    {0x17, 0xc7, 0xa7, 0xb7, 0x37, 0x17, 0x57, 0x77, 0x97, 12, 1, 14, 8, 0},
    {0x09, 0xc9, 0xa9, 0xb9, 0x29, 0x09, 0x49, 0x69, 0x89, 13, 0, 15, 16, 0},
    {0x19, 0xc9, 0xa9, 0xb9, 0x39, 0x19, 0x59, 0x79, 0x99, 13, 1, 15, 16, 0},
    {0x0b, 0xcb, 0xab, 0xbb, 0x2b, 0x0b, 0x4b, 0x6b, 0x8b, 14, 0, 16, 32, 0},
    {0x1b, 0xcb, 0xab, 0xbb, 0x3b, 0x1b, 0x5b, 0x7b, 0x9b, 14, 1, 16, 32, 0},
    {0x0d, 0xcd, 0xad, 0xbd, 0x2d, 0x0d, 0x4d, 0x6d, 0x8d, 15, 0, 17, 0, 0},
    {0x1d, 0xcd, 0xad, 0xbd, 0x3d, 0x1d, 0x5d, 0x7d, 0x9d, 15, 1, 17, 0, 0},
    {0x0f, 0xcf, 0xaf, 0xbf, 0x2f, 0x0f, 0x4f, 0x6f, 0x8f, 16, 0, 18, 0, 0},
    {0x1f, 0xcf, 0xaf, 0xbf, 0x3f, 0x1f, 0x5f, 0x7f, 0x9f, 16, 1, 18, 0, 0},
    {0xd1, 0xe9, 0xe5, 0xe7, 0xd5, 0xd1, 0xd9, 0xdd, 0xe1, 17, 0, 19, 0, 0},
    {0xd3, 0xe9, 0xe5, 0xe7, 0xd7, 0xd3, 0xdb, 0xdf, 0xe3, 17, 1, 19, 0, 0}
};

static const uint8_t regmap[512] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x20, 0x22, 0x24, 0x30, 0x32, 0x34, 0xff, 0xff, 0x26, 0x28, 0x2a, 0x36, 0x38, 0x3a, 0xff, 0xff,
    0x2c, 0x2e, 0xd4, 0x3c, 0x3e, 0xd6, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x40, 0x42, 0x44, 0x50, 0x52, 0x54, 0xff, 0xff, 0x46, 0x48, 0x4a, 0x56, 0x58, 0x5a, 0xff, 0xff,
    0x4c, 0x4e, 0xd8, 0x5c, 0x5e, 0xda, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x60, 0x62, 0x64, 0x70, 0x72, 0x74, 0xff, 0xff, 0x66, 0x68, 0x6a, 0x76, 0x78, 0x7a, 0xff, 0xff,
    0x6c, 0x6e, 0xdc, 0x7c, 0x7e, 0xde, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x80, 0x82, 0x84, 0x90, 0x92, 0x94, 0xff, 0xff, 0x86, 0x88, 0x8a, 0x96, 0x98, 0x9a, 0xff, 0xff,
    0x8c, 0x8e, 0xe0, 0x9c, 0x9e, 0xe2, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xa0, 0xa2, 0xa4, 0xa6, 0xa8, 0xaa, 0xac, 0xae, 0xe4, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xb0, 0xb2, 0xb4, 0xb6, 0xb8, 0xba, 0xbc, 0xbe, 0xe6, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xc0, 0xc2, 0xc4, 0xc6, 0xc8, 0xca, 0xcc, 0xce, 0xe8, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x02, 0x04, 0x10, 0x12, 0x14, 0xff, 0xff, 0x06, 0x08, 0x0a, 0x16, 0x18, 0x1a, 0xff, 0xff,
    0x0c, 0x0e, 0xd0, 0x1c, 0x1e, 0xd2, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x21, 0x23, 0x25, 0x31, 0x33, 0x35, 0xff, 0xff, 0x27, 0x29, 0x2b, 0x37, 0x39, 0x3b, 0xff, 0xff,
    0x2d, 0x2f, 0xd5, 0x3d, 0x3f, 0xd7, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x41, 0x43, 0x45, 0x51, 0x53, 0x55, 0xff, 0xff, 0x47, 0x49, 0x4b, 0x57, 0x59, 0x5b, 0xff, 0xff,
    0x4d, 0x4f, 0xd9, 0x5d, 0x5f, 0xdb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x61, 0x63, 0x65, 0x71, 0x73, 0x75, 0xff, 0xff, 0x67, 0x69, 0x6b, 0x77, 0x79, 0x7b, 0xff, 0xff,
    0x6d, 0x6f, 0xdd, 0x7d, 0x7f, 0xdf, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x81, 0x83, 0x85, 0x91, 0x93, 0x95, 0xff, 0xff, 0x87, 0x89, 0x8b, 0x97, 0x99, 0x9b, 0xff, 0xff,
    0x8d, 0x8f, 0xe1, 0x9d, 0x9f, 0xe3, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xa1, 0xa3, 0xa5, 0xa7, 0xa9, 0xab, 0xad, 0xaf, 0xe5, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xb1, 0xb3, 0xb5, 0xb7, 0xb9, 0xbb, 0xbd, 0xbf, 0xe7, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xc1, 0xc3, 0xc5, 0xc7, 0xc9, 0xcb, 0xcd, 0xcf, 0xe9, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x01, 0x03, 0x05, 0x11, 0x13, 0x15, 0xff, 0xff, 0x07, 0x09, 0x0b, 0x17, 0x19, 0x1b, 0xff, 0xff,
    0x0d, 0x0f, 0xd1, 0x1d, 0x1f, 0xd3, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};

enum {
    eg_state_attack = 3,
    eg_state_decay = 2,
    eg_state_sustain = 1,
    eg_state_release = 0
};

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
static inline int doshifter(int x, int shift)
{
    if (shift > 12)
        return x << (shift - 12);
    return x >> (12 - shift);
}
#else
#   define doshifter(x, shift) ((shift) > 12 ? ((x) << ((shift) - 12)) : ((x) >> (12 - (shift))))
#endif

/* Register-derived pitch arithmetic, using the reference's integer rounding. */
static int CQM_PhaseIncrement(int fnum, int block, int multi, int vibrato)
{
    static const int shift1[16] = {0,1,2,2,3,3,3,4,4,4,4,4,4,4,5,5};
    static const int shift2[16] = {0,0,0,1,0,1,2,-1,0,1,2,2,3,3,-1,-1};
    int value, shift, result;
    if (vibrato < 0)
    {
        value = fnum << 8;
        if (block == 0)
            value &= ~256;
        shift = block + 2;
    }
    else
    {
        value = (fnum & 0x380) << 1;
        shift = block + vibrato;
    }
    result = doshifter(value, shift + shift1[multi]);
    if (shift2[multi])
    {
        int second = shift2[multi];
        if (second < 0)
            result -= doshifter(value, shift - second);
        else
            result += doshifter(value, shift + second);
    }
    return result;
}

/* The write FIFO is applied after generation. Rebuild on the next sample,
 * without changing when any register write becomes visible to synthesis. */
static void CQM_UpdateCache(cqm_t *chip)
{
    static const uint8_t ksl_shift[4] = { 0, 1, 2, 0 };
    static const uint8_t ksl_table[16][8] = {
        {0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 8, 16, 24, 32},
        {0, 0, 0, 4, 12, 20, 28, 36},
        {0, 0, 0, 8, 16, 24, 32, 40},
        {0, 0, 2, 10, 18, 26, 50, 58},
        {0, 0, 4, 12, 20, 28, 36, 44},
        {0, 0, 6, 14, 22, 30, 38, 46},
        {0, 0, 8, 16, 24, 32, 40, 48},
        {0, 1, 9, 17, 25, 33, 41, 49},
        {0, 2, 10, 18, 26, 34, 42, 50},
        {0, 3, 11, 19, 27, 35, 43, 51},
        {0, 4, 12, 20, 28, 36, 44, 52},
        {0, 5, 13, 21, 29, 37, 45, 53},
        {0, 6, 14, 22, 30, 38, 46, 54},
        {0, 7, 15, 23, 31, 39, 47, 55}
    };
    int idx;
    const int isrhy = (chip->rhy & 0x20) != 0;
    for (idx = 0; idx < 48; idx++)
    {
        const uint8_t *a = regaccess[idx];
        cqm_slot_cache *c = &chip->cache[idx];
        int ch = a[9], op = a[10], is4op = (chip->mode & a[12]) != 0;
        int fnum_hi = chip->regs[a[3]];
        int fnum = chip->regs[a[2]] | ((fnum_hi & 3) << 8);
        int block = (fnum_hi >> 2) & 7;
        int ksltl = chip->regs[a[6]], fb_con = chip->regs[a[1]];
        int fb = (fb_con >> 1) & 7;
        int ad = chip->regs[a[7]], sr = chip->regs[a[8]], state;
        int con_prev = op >= 2 ? (chip->regs[regaccess[idx - (op - 1)][1]] & 1) : 0;
        int multi;

        c->wf = chip->regs[a[0]] & 7;
        c->pmulti = chip->regs[a[4]];
        c->attenuation = (ksltl & 63) << 10;
        if (ksltl & 0xc0)
            c->attenuation += (ksl_table[fnum >> 6][block] << 10) >> ksl_shift[ksltl >> 6];

        /* The rhythm snare's multiplier comes from the preceding slot. */
        multi = (isrhy && ch == 7 && op == 1) ?
            (chip->regs[regaccess[idx - 1][4]] & 15) : (c->pmulti & 15);
        c->phase_inc = CQM_PhaseIncrement(fnum, block, multi, -1);
        for (state = 0; state < 3; state++)
            c->vib_inc[state] = CQM_PhaseIncrement(fnum, block, multi, state);

        c->sl = sr >> 4;
        if (c->sl == 15)
            c->sl = 28;
        c->sustain_env = ((31 - c->sl) << 12) | 0xfff;
        c->egt = (c->pmulti >> 5) & 1;
        c->attack_max = (ad >> 4) == 15;
        for (state = 0; state < 4; state++)
        {
            int rate = state == eg_state_attack ? (ad >> 4) :
                state == eg_state_decay ? (ad & 15) :
                state == eg_state_release ? (sr & 15) : 0;
            int sum = (rate << 2) + ((c->pmulti & 0x10) ?
                (((fnum >> 9) & 1) + (block << 1)) : (block >> 1));
            if (sum & 64)
                sum = 63;
            if (!rate)
                sum = 0;
            c->rate_sum[state] = sum;
            c->rate_inc[state] = ((sum & 3) << 13) | (rate ? (1 << 15) : 0);
            c->rate_shift[state] = (sum & 32) ? ((sum >> 2) & 7) : 0;
        }

        c->con = fb_con & 1;
        c->pan = (fb_con >> 4) & 3;
        c->modshift = op == 0 ? fb + 6 : 15;
        c->no_mod = (op == 0 && fb == 0) || (isrhy && (ch == 7 || ch == 8)) ||
            (c->con && (op == 1 || (op == 3 && con_prev))) ||
            (op == 2 && c->con && !con_prev);
        c->is4op2 = a[13] && is4op && op == 1;
        c->waveshift = 7 + (isrhy && ch >= 6 && ch < 9);
        switch (op)
        {
        case 0:
            c->dooutput = (isrhy && (ch == 7 || ch == 8)) ||
                (c->con && (a[13] || ((ch >= 6 && ch < 9) ?
                    !(isrhy && ch == 6) : !is4op)));
            break;
        case 1:
            c->dooutput = (ch >= 6 && ch < 9) || !is4op || (a[13] && !c->con);
            break;
        case 2:
            c->dooutput = is4op && c->con && con_prev;
            break;
        default:
            c->dooutput = is4op;
            break;
        }
    }
    chip->cache_dirty = 0;
}

/* Exact envelope scheduling masks, indexed by the low six counter bits. */
static const uint8_t cqm_eg_steps[64] = {
    0xff,0x80,0xc0,0x80,0xe0,0x80,0xc0,0x80,0xf0,0x80,0xc0,0x80,0xe0,0x80,0xc0,0x80,
    0xf8,0x80,0xc0,0x80,0xe0,0x80,0xc0,0x80,0xf0,0x80,0xc0,0x80,0xe0,0x80,0xc0,0x80,
    0xfc,0x80,0xc0,0x80,0xe0,0x80,0xc0,0x80,0xf0,0x80,0xc0,0x80,0xe0,0x80,0xc0,0x80,
    0xf8,0x80,0xc0,0x80,0xe0,0x80,0xc0,0x80,0xf0,0x80,0xc0,0x80,0xe0,0x80,0xc0,0x80,
};

void CQM_Generate(cqm_t* chip, int16_t* sample)
{
    int idx;
    int con = 0;
    int isrhy = (chip->rhy & 0x20) != 0;
    int accum[2] = { 0, 0 };
    const unsigned eg_steps = chip->oddeven ? cqm_eg_steps[chip->counter & 63] : 0;

    if (chip->cache_dirty)
        CQM_UpdateCache(chip);

    chip->okeyl = chip->keyl;
    chip->keyl = (chip->key[0] << 0);
    chip->keyl |= (chip->key[1] << 1);
    chip->keyl |= (chip->key[2] << 2);
    chip->keyl |= (chip->key[3] << 3);
    chip->keyl |= (chip->key[4] << 4);
    chip->keyl |= (chip->key[5] << 5);
    chip->keyl |= (chip->key[6] << 6);
    chip->keyl |= (chip->key[7] << 7);
    chip->keyl |= (chip->key[7] << 8);
    chip->keyl |= (chip->key[8] << 9);
    chip->keyl |= (chip->key[8] << 10);
    chip->keyl |= (chip->key[9] << 11);
    chip->keyl |= (chip->key[10] << 12);
    chip->keyl |= (chip->key[11] << 13);
    chip->keyl |= (chip->key[12] << 14);
    chip->keyl |= (chip->key[13] << 15);
    chip->keyl |= (chip->key[14] << 16);
    chip->keyl |= (chip->key[15] << 17);
    chip->keyl |= (chip->key[16] << 18);
    chip->keyl |= (chip->key[17] << 19);

    if (isrhy)
    {
        if (chip->rhy & 1)
            chip->keyl |= 1 << 7;
        if (chip->rhy & 2)
            chip->keyl |= 1 << 10;
        if (chip->rhy & 4)
            chip->keyl |= 1 << 9;
        if (chip->rhy & 8)
            chip->keyl |= 1 << 8;
        if (chip->rhy & 16)
            chip->keyl |= 1 << 6;
    }

    for (idx = 0; idx < 48; idx++)
    {
        int wave, key, kon;
        int pmulti, phase, modsub, modadd;


        const uint8_t* access = regaccess[idx];
        cqmslot_t* slot = &chip->slotz[idx];
        const cqm_slot_cache *cache = &chip->cache[idx];

        const int op = access[10];
        const int keybit = access[11];
        int32_t *modptr = chip->slotz[idx + (op == 0)].mod;

        key = (chip->keyl >> keybit) & 1;
        kon = key && !(chip->okeyl & (1 << keybit));

        if (kon)
        {
            modptr[0] = 0;
            modptr[1] = 0;
        }
        else if (op != 0)
            modptr[chip->oddeven ^ 1] = chip->wave_prev << 2;

        {
            int wf;
            int phase_in;
            int phase;
            int16_t mulb, mula;

            wf = cache->wf;
            phase = slot->phase >> 3;
            phase_in = phase;

            if (isrhy)
            {
                int nbit = chip->noise & 1;
                switch (idx)
                {
                    /* hh */
                    case 20:
                        phase_in = 0x1000 | (nbit << 13) | (chip->rhy_bit << 15);

                        chip->hh_bit1 = (slot->phase >> 12) & 1;
                        chip->hh_bit2 = (~(slot->phase >> 16) ^ (slot->phase >> 11)) & 1;
                        break;
                    /* sd */
                    case 21:
                        phase_in = (nbit << 14) | ((phase_in << 1) & 0x8000);
                        break;
                    /* tc */
                    case 23:
                    {
                        int b1 = (slot->phase >> 12) & 1;
                        int b2 = (slot->phase >> 14) & 1;

                        phase_in = (chip->rhy_bit << 15) | 0x2000;

                        chip->rhy_bit = !(
                            (!(b1 && b2 && chip->hh_bit1) && (b1 || b2 || chip->hh_bit1))
                            || chip->hh_bit2
                            );
                        break;
                    }
                }
            }

            mulb = 0;
            mula = 0;
            switch (wf)
            {
                case 0:
                    mulb = phase_in;
                    mula = mulb & 0x7fff;

                    if (!(phase_in & 0x8000))
                    {
                        mula ^= 0x7fff;
                    }
                    break;
                case 1:
                    mulb = phase_in;
                    mula = mulb ^ 0x8000;

                    if (!(phase_in & 0x8000))
                    {
                        mula = 0;
                    }
                    break;
                case 2:
                    mulb = phase_in;
                    mula = mulb ^ 0x8000;
                    break;
                case 3:
                    mulb = phase_in;
                    mula = mulb ^ 0x8000;

                    if (phase_in & 0x4000)
                    {
                        mula = 0;
                    }
                    break;
                case 4:
                    mulb = (phase_in << 1) & 0x7fff;

                    if (!(phase_in & 0x4000))
                    {
                        mulb |= 0x8000;
                    }

                    mula = mulb & 0x7fff;

                    if (phase_in & 0x4000)
                    {
                        mula ^= 0x7fff;
                    }

                    if (!(phase_in & 0x8000))
                    {
                        mula = 0;
                    }
                    break;
                case 5:
                    mulb = (phase_in << 1) & 0x7fff;

                    if (!(phase_in & 0x4000))
                    {
                        mulb |= 0x8000;
                    }

                    mula = mulb ^ 0x8000;

                    if (!(phase_in & 0x8000))
                    {
                        mula = 0;
                    }
                    break;
                case 6:
                    mulb = 0x3fff;
                    mula = mulb ^ 0x8000;
                    if (!(phase_in & 0x8000))
                    {
                        mula &= 0x7fff;
                    }
                    break;
                case 7:
                    mulb = phase_in & 0x3fff;

                    if (!(phase_in & 0x4000))
                    {
                        mulb |= 0xc000;
                    }

                    mula = mulb & 0x7fff;

                    if (!(phase_in & 0x4000))
                    {
                        mula ^= 0x7fff;
                    }

                    if (!((phase_in ^ (phase_in >> 1)) & 0x4000))
                    {
                        mula = 0;
                    }
                    break;
            }

            mulb >>= 2;
            if (mulb < 0)
                mulb++;

            wave = (mula * mulb) >> 12;
        }

        pmulti = cache->pmulti;

        {
            int gain, shift;
            int env = slot->env & 0x1ffff;
            env -= cache->attenuation;

            /* tremolo */
            if (pmulti & 0x80)
            {
                int trem = (chip->trem_cnt >> 1) & 15;
                if (chip->trem_cnt & 32)
                    trem ^= 15;
                if (chip->rhy & 0x80)
                    env -= trem << 9;
                else
                    env -= (trem >> 1) << 8;
            }

            if (env < 0)
                env = 0;

            gain = (env & 0x1fff) | 0x2000;
            shift = 15 - (env >> 13);
            gain = (gain << 1) >> shift;

            wave >>= 3;
            wave = (gain * wave) >> 10;
        }

        if (kon)
        {
            slot->mod[0] = slot->mod[1] = 0;
        }

        con = cache->con;

        phase = slot->phase;

        modsub = modptr[chip->oddeven ^ 1];
        modadd = modptr[chip->oddeven];

        if (cache->no_mod)
            modsub = modadd = 0;
        const int modshift = cache->modshift;
        modsub = doshifter(modsub, modshift);
        modadd = doshifter(modadd, modshift);
        if (op == 0)
        {
            phase += modsub;
            phase -= modadd;
        }
        else
        {
            phase -= modsub;
            phase += modadd;
        }

        phase += cache->phase_inc;
        if (pmulti & 0x40)
        {
            int add = ((chip->counter & 0x600) == 0x400) + ((chip->rhy & 0x40) != 0);
            if ((chip->counter >> 11) & 1)
                phase -= cache->vib_inc[add];
            else
                phase += cache->vib_inc[add];
        }

        if (kon)
        {
            slot->phase = 0x40000;
        }
        else
        {
            slot->phase = phase;
        }

        {
            int ratesum, ratemax, dostep, inc, of, slsub, slreach, nextstate;
            int state = (slot->env >> 17) & 3;
            int env = slot->env & 0x1ffff;
            const int sl = cache->sl;
            const int egt = cache->egt;
            // Release at zero and sustain have exact fixed envelope levels.
            // Preserve key-edge state transitions, without recalculating a
            // zero increment or a floor clamp for every native sample.
            if ((state == eg_state_release && env == 0) || state == eg_state_sustain)
            {
                nextstate = kon ? eg_state_attack :
                    (state == eg_state_sustain && key ? eg_state_sustain : eg_state_release);
                slot->env = env | (nextstate << 17);
            }
            else
            {
                ratesum = cache->rate_sum[state];
                ratemax = cache->attack_max;

                dostep = (ratesum & 32) || (eg_steps & (1u << (ratesum >> 2)));

                inc = 0;
                if (dostep)
                {
                    int shift;

                    inc = cache->rate_inc[state];
                    shift = cache->rate_shift[state];

                    if (state == eg_state_attack)
                    {
                        if ((env & 0x1c000) == 0x1c000)
                            shift++;
                        else
                            shift += 4;
                        if ((env & 0x10000) == 0 || (env & 0xe000) == 0xc000)
                            shift += 2;
                    }

                    inc = doshifter(inc, shift);
                }

                /* of = 0; Value is never read*/
                if (state == eg_state_attack)
                {
                    env += inc;
                    of = (env >> 17) & 1;
                }
                else
                {
                    env -= inc;
                    of = (env >> 17) & 1;
                    of = !of;
                }
                env &= 0x1ffff;

                slsub = sl << 12;


                slreach = !(((env + slsub) >> 17) & 1);

                if (slreach)
                {
                    if (state == eg_state_attack && (of || ratemax))
                        env = 0x1ffff;

                    if (state == eg_state_decay)
                        env = cache->sustain_env;

                    if (state == eg_state_release && !of)
                        env = 0;

                }
                else
                {
                    if (state == eg_state_attack && (of || ratemax))
                        env = 0x1ffff;

                    if (state == eg_state_decay && !of)
                        env = cache->sustain_env;

                    if (state == eg_state_release && !of)
                        env = 0;

                }

                nextstate = 0;
                if (kon)
                    nextstate = eg_state_attack;
                else
                {
                    if (state == eg_state_decay && egt && !of)
                        nextstate |= 1;

                    if ((state & 1) != 0 && ((state & 2) == 0 || !of) && key)
                        nextstate |= 1;

                    if (state == eg_state_attack && key)
                        nextstate |= 2;

                    if (slreach && egt && state == eg_state_decay)
                        nextstate |= 1;

                    if (!slreach && key && (state & 2) != 0 && of)
                        nextstate |= 2;
                }

                slot->env = env | (nextstate << 17);
            }
        }

        {

            if (chip->dooutput && !(chip->is4op2 && !con))
            {
                int sumwave = doshifter(chip->wavesample << 5, chip->waveshift);

                if (chip->wavepan & 1)
                    accum[0] += sumwave;
                if (chip->wavepan & 2)
                    accum[1] += sumwave;
            }

            chip->waveshift = cache->waveshift;
            chip->wave_prev = wave;
            chip->wavesample = wave >> 3;
            chip->wavepan = cache->pan;
            chip->is4op2 = cache->is4op2;
            chip->dooutput = cache->dooutput;
        }

        {
            /* FIXME: runs 13 times per slot on real chip */
            uint32_t bit = ((chip->noise >> 10) ^ (chip->noise >> 17)) & 1;
            chip->noise = (chip->noise << 1) | bit;
        }
    }

    chip->oddeven ^= 1;
    if (chip->oddeven == 0)
    {
        chip->counter++;

        chip->trem_cnt1 = (chip->trem_cnt1 + 1) % 3;
        if (chip->trem_cnt1 == 1)
        {
            chip->trem_cnt2 = (chip->trem_cnt2 + 1) % 5;
            if (chip->trem_cnt2 == 1)
            {
                chip->trem_cnt3 = (chip->trem_cnt3 + 1) % 7;
                if (chip->trem_cnt3 == 1)
                {
                    chip->trem_cnt++;
                }
            }
        }
    }

    accum[0] >>= 1;
    if (accum[0] < -32768)
        accum[0] = -32768;
    else if (accum[0] > 32767)
        accum[0] = 32767;

    accum[1] >>= 1;
    if (accum[1] < -32768)
        accum[1] = -32768;
    else if (accum[1] > 32767)
        accum[1] = 32767;

    sample[0] = (int16_t)accum[0];
    sample[1] = (int16_t)accum[1];

    {
        cqm_writebuf* writebuf;
        while ((writebuf = &chip->writebuf[chip->writebuf_cur]), writebuf->time <= chip->writebuf_samplecnt)
        {
            if (!(writebuf->reg & 0x200))
            {
                break;
            }
            writebuf->reg &= 0x1ff;
            CQM_WriteReg(chip, writebuf->reg, writebuf->data);
            chip->writebuf_cur = (chip->writebuf_cur + 1) % CQM_WRITEBUF_SIZE;
        }
        chip->writebuf_samplecnt++;
    }
}

void CQM_GenerateResampled(cqm_t* chip, int16_t* buf)
{
    while (chip->samplecnt >= chip->rateratio)
    {
        chip->oldsamples[0] = chip->samples[0];
        chip->oldsamples[1] = chip->samples[1];
        CQM_Generate(chip, chip->samples);
        chip->samplecnt -= chip->rateratio;
    }

    buf[0] = (int16_t)((chip->oldsamples[0] * (chip->rateratio - chip->samplecnt)
        + chip->samples[0] * chip->samplecnt) / chip->rateratio);
    buf[1] = (int16_t)((chip->oldsamples[1] * (chip->rateratio - chip->samplecnt)
        + chip->samples[1] * chip->samplecnt) / chip->rateratio);

    chip->samplecnt += 1 << RSM_FRAC;
}

void CQM_Reset(cqm_t* chip, uint32_t samplerate, uint32_t genrate)
{
    int i;
    memset(chip, 0, sizeof(cqm_t));

    for (i = 0; i < 18; i++)
    {
        chip->regs[regmap[0xc0 + (i % 9) + ((i / 9) << 8)]] = 0x30;
    }

    chip->counter = 0xfff;
    chip->trem_cnt = 0x3f;
    chip->noise = 0x3ffff;


    chip->rateratio = (samplerate << RSM_FRAC) / genrate;
    chip->cache_dirty = 1;
}

void CQM_WriteReg(cqm_t* chip, uint16_t reg, uint8_t data)
{
    int regh = (reg >> 8) & 1;
    int index;
    chip->cache_dirty = 1;
    reg &= 0xff;

    if (regh && reg == 5)
    {
        chip->newm = data & 1;
        return;
    }

    regh &= chip->newm;

    index = regmap[(regh << 8) + reg];
    if (index != 0xff)
    {
        if (!chip->newm)
        {
            if ((reg & 0xf0) == 0xc0)
                data |= 0x30;
            if ((reg & 0xe0) == 0xe0)
                data &= 0xfb;
        }

        if ((reg & 0xf0) == 0xb0)
            chip->key[regh * 9 + (reg & 0xf)] = (data >> 5) & 1;

        chip->regs[index] = data;
        return;
    }

    if (!regh && reg == 0xbd)
    {
        chip->rhy = data;
        return;
    }

    if (regh && reg == 0x4)
    {
        chip->mode = data & 0x3f;
        return;
    }
}

void CQM_WriteRegBuffered(cqm_t* chip, uint16_t reg, uint8_t data)
{
    uint64_t time1, time2;
    cqm_writebuf* writebuf;
    uint32_t writebuf_last;

    writebuf_last = chip->writebuf_last;
    writebuf = &chip->writebuf[writebuf_last];

    if (writebuf->reg & 0x200)
    {
        CQM_WriteReg(chip, writebuf->reg & 0x1ff, writebuf->data);

        chip->writebuf_cur = (writebuf_last + 1) % CQM_WRITEBUF_SIZE;
        chip->writebuf_samplecnt = writebuf->time;
    }

    writebuf->reg = reg | 0x200;
    writebuf->data = data;
    time1 = chip->writebuf_lasttime + CQM_WRITEBUF_DELAY;
    time2 = chip->writebuf_samplecnt;

    if (time1 < time2)
    {
        time1 = time2;
    }

    writebuf->time = time1;
    chip->writebuf_lasttime = time1;
    chip->writebuf_last = (writebuf_last + 1) % CQM_WRITEBUF_SIZE;
}

void CQM_GenerateStream(cqm_t* chip, int16_t* sndptr, uint32_t numsamples)
{
    uint_fast32_t i;

    for (i = 0; i < numsamples; i++)
    {
        CQM_GenerateResampled(chip, sndptr);
        sndptr += 2;
    }
}
