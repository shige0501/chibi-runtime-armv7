// Kernels for ARMv7 with NEON (cortex-a8). Each replaces the part of chibi-runtime of the same name; the results differ in the last digits.
// NEON on ARMv7 flushes subnormals to zero, so the compiler uses it for floats only with -ffast-math
#include <arm_neon.h>
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#define V float32x4_t
#define N(x) vdupq_n_f32(x)
typedef const float *restrict in;
typedef float *restrict out;

// Subtracts f * c. -ffast-math must not join the steps that take away a constant in parts
static inline V less(V x, V f, float c) { V r = vmlsq_f32(x, f, N(c)); __asm__("" : "+w"(r)); return r; }
static inline V rcp(V x) { V r = vrecpeq_f32(x); r = vmulq_f32(r, vrecpsq_f32(x, r)); return vmulq_f32(r, vrecpsq_f32(x, r)); }
static inline V root(V x) { // sqrt(x), x >= 0
    V a = vmaxq_f32(x, N(1e-30f)), r = vrsqrteq_f32(a);
    r = vmulq_f32(r, vrsqrtsq_f32(vmulq_f32(a, r), r)); r = vmulq_f32(r, vrsqrtsq_f32(vmulq_f32(a, r), r)); return vmulq_f32(x, r);
}
static inline int32x4_t nearest(V x) { return vcvtq_s32_f32(vaddq_f32(x, vbslq_f32(vdupq_n_u32(0x80000000u), x, N(0.5f)))); }
static inline V vexp(V x) {
    x = vminq_f32(N(88), vmaxq_f32(N(-87), x));
    int32x4_t n = nearest(vmulq_f32(x, N(1.44269504f))); V f = vcvtq_f32_s32(n);
    V r = less(less(x, f, 0.69314575f), f, 1.4286068e-6f), p = N(0.0013917f);
    p = vmlaq_f32(N(0.00833345f), p, r); p = vmlaq_f32(N(0.04166642f), p, r); p = vmlaq_f32(N(0.16666667f), p, r);
    p = vmlaq_f32(N(0.5f), p, r); p = vmlaq_f32(N(1), p, r); p = vmlaq_f32(N(1), p, r);
    return vreinterpretq_f32_s32(vaddq_s32(vreinterpretq_s32_f32(p), vshlq_n_s32(n, 23)));
}
static inline void vsincos(V x, V *s, V *c) {
    int32x4_t q = nearest(vmulq_f32(x, N(0.636619772f))); V f = vcvtq_f32_s32(q);
    V r = less(less(less(x, f, 1.5703125f), f, 4.837513e-4f), f, 7.54979e-8f), z = vmulq_f32(r, r);
    V a = vmlaq_f32(N(8.332161e-3f), z, N(-1.9515296e-4f)); a = vmlaq_f32(N(-1.6666655e-1f), a, z); a = vmlaq_f32(r, vmulq_f32(r, z), a);
    V b = vmlaq_f32(N(-1.3887316e-3f), z, N(2.4433157e-5f)); b = vmlaq_f32(N(4.1666646e-2f), b, z);
    b = vmlaq_f32(vmlsq_f32(N(1), z, N(0.5f)), vmulq_f32(z, z), b);
    uint32x4_t u = vreinterpretq_u32_s32(q), odd = vtstq_u32(u, vdupq_n_u32(1));
    uint32x4_t sn = vshlq_n_u32(vandq_u32(u, vdupq_n_u32(2)), 30), cn = vshlq_n_u32(vandq_u32(vaddq_u32(u, vdupq_n_u32(1)), vdupq_n_u32(2)), 30);
    *s = vreinterpretq_f32_u32(veorq_u32(vreinterpretq_u32_f32(vbslq_f32(odd, b, a)), sn));
    *c = vreinterpretq_f32_u32(veorq_u32(vreinterpretq_u32_f32(vbslq_f32(odd, a, b)), cn));
}
static inline V vln(V x) {
    int32x4_t b = vreinterpretq_s32_f32(x), e = vsubq_s32(vandq_s32(vshrq_n_s32(b, 23), vdupq_n_s32(255)), vdupq_n_s32(126));
    V m = vreinterpretq_f32_s32(vorrq_s32(vandq_s32(b, vdupq_n_s32(0x7fffff)), vdupq_n_s32(0x3f000000)));
    uint32x4_t small = vcltq_f32(m, N(0.70710678f)); e = vaddq_s32(e, vreinterpretq_s32_u32(small));
    m = vsubq_f32(vbslq_f32(small, vaddq_f32(m, m), m), N(1)); V z = vmulq_f32(m, m), y = N(7.0376836e-2f), f = vcvtq_f32_s32(e);
    static const float c[] = {-1.151461e-1f, 1.1676999e-1f, -1.2420141e-1f, 1.4249323e-1f, -1.6668058e-1f, 2.0000714e-1f, -2.4999994e-1f, 3.333333e-1f};
    for (int i = 0; i < 8; i++) y = vmlaq_f32(N(c[i]), y, m);
    y = vmulq_f32(vmulq_f32(y, m), z); y = vmlaq_f32(y, f, N(-2.1219444e-4f)); y = vmlsq_f32(y, z, N(0.5f));
    return vmlaq_f32(vaddq_f32(m, y), f, N(0.6933594f));
}
static inline float sum4(V x) { float32x2_t a = vadd_f32(vget_low_f32(x), vget_high_f32(x)); return vget_lane_f32(vpadd_f32(a, a), 0); }
static inline float max4(V x) { float32x2_t a = vmax_f32(vget_low_f32(x), vget_high_f32(x)); return vget_lane_f32(vpmax_f32(a, a), 0); }
// Four at a time; the rest is padded to four and goes through the same code
#define EACH(n, BODY) { size_t i = 0; for (; i + 4 <= (n); i += 4) { V v = vld1q_f32(x + i); BODY; vst1q_f32(x + i, v); } \
    if (i < (n)) { float t[4] = {0}; for (size_t j = i; j < (n); j++) t[j - i] = x[j]; V v = vld1q_f32(t); BODY; vst1q_f32(t, v); for (size_t j = i; j < (n); j++) x[j] = t[j - i]; } }

// Rounds the inputs to int8, 32 at a time, interleaving four rows in fours (the order of Rounded in integer.rs)
void chibi_round(in x, size_t rows, size_t inputs, int8_t *restrict values, out scale, out sum) {
    size_t blocks = inputs / 32;
    for (size_t r = 0; r < rows; r++) for (size_t b = 0; b < blocks; b++) {
        size_t q = r / 4, l = r % 4; const float *p = x + r * inputs + b * 32; V v[8], m = N(0), s = N(0);
        for (int h = 0; h < 8; h++) { v[h] = vld1q_f32(p + 4 * h); m = vmaxq_f32(m, vabsq_f32(v[h])); s = vaddq_f32(s, v[h]); }
        float top = max4(m); V inv = N(top > 0 ? 127.0f / top : 0);
        int32_t *o = (int32_t *)(values + ((q * inputs / 4 + b * 8) * 4 + l) * 4);
        for (int h = 0; h < 8; h += 2) {
            int16x8_t w = vcombine_s16(vqmovn_s32(nearest(vmulq_f32(v[h], inv))), vqmovn_s32(nearest(vmulq_f32(v[h + 1], inv))));
            int32x2_t d = vreinterpret_s32_s8(vqmovn_s16(w)); vst1_lane_s32(o + 4 * h, d, 0); vst1_lane_s32(o + 4 * h + 4, d, 1);
        }
        scale[(q * blocks + b) * 4 + l] = top / 127.0f; sum[(q * blocks + b) * 4 + l] = sum4(s);
    }
}
static inline V half4(uint32x4_t h) {
    V m = vmulq_f32(vreinterpretq_f32_u32(vshlq_n_u32(vandq_u32(h, vdupq_n_u32(0x7fff)), 13)), vreinterpretq_f32_u32(vdupq_n_u32(0x77800000)));
    return vreinterpretq_f32_u32(vorrq_u32(vreinterpretq_u32_f32(m), vshlq_n_u32(vandq_u32(h, vdupq_n_u32(0x8000)), 16)));
}
// Product with Q4_1 weights. The weights of four outputs are unpacked once (each group of 4 bytes twice in a row) and used for every row.
// The products of a block (8 groups) fit in 16 bits: 8 * 127 * 15 < 32768
void chibi_q4(const int8_t *restrict values, in scale, in sum, const uint8_t *restrict raw, const float *bias, size_t rows, size_t inputs, size_t outputs, out y) {
    enum { MOST = 64 }; int8_t tile[MOST * 256] __attribute__((aligned(64))); float sc[MOST][4] __attribute__((aligned(16))), mn[MOST][4] __attribute__((aligned(16)));
    size_t blocks = inputs / 32, size = blocks * 20, quads = (rows + 3) / 4; const uint8x16_t n4 = vdupq_n_u8(15);
    // 64 rows at a time, so that the inputs stay in L2
    for (size_t q0 = 0; q0 < quads; q0 += 16) for (size_t g = 0; g < outputs; g += 4) {
        size_t last = outputs - g < 4 ? outputs - g : 4; float base[4];
        for (size_t k = 0; k < 4; k++) base[k] = bias ? bias[g + (k < last ? k : last - 1)] : 0;
        for (size_t b0 = 0; b0 < blocks; b0 += MOST) {
            size_t bn = blocks - b0 < MOST ? blocks - b0 : MOST;
            for (size_t b = 0; b < bn; b++) {
                uint32_t hb[4];
                for (size_t k = 0; k < 4; k++) {
                    const uint8_t *w = raw + (g + (k < last ? k : last - 1)) * size + (b0 + b) * 20; __builtin_memcpy(&hb[k], w, 4);
                    uint8x16_t v = vld1q_u8(w + 4); uint32_t t[8]; vst1q_u32(t, vreinterpretq_u32_u8(vandq_u8(v, n4))); vst1q_u32(t + 4, vreinterpretq_u32_u8(vshrq_n_u8(v, 4)));
                    uint32_t *o = (uint32_t *)(tile + b * 256) + 2 * k; for (int h = 0; h < 8; h++) o[8 * h] = o[8 * h + 1] = t[h];
                }
                uint32x4_t h = vld1q_u32(hb); vst1q_f32(sc[b], half4(vandq_u32(h, vdupq_n_u32(0xffff)))); vst1q_f32(mn[b], half4(vshrq_n_u32(h, 16)));
            }
            for (size_t q = q0; q < quads && q < q0 + 16; q++) {
                float s[4][4]; V acc[4];
                if (b0 == 0) for (int k = 0; k < 4; k++) acc[k] = N(base[k]);
                else { for (size_t l = 0; l < 4; l++) for (size_t k = 0; k < 4; k++) s[k][l] = 4 * q + l < rows && k < last ? y[(4 * q + l) * outputs + g + k] : 0; for (int k = 0; k < 4; k++) acc[k] = vld1q_f32(s[k]); }
                const int8_t *x = values + (q * inputs + b0 * 32) * 4, *w = tile; const float *sp = scale + (q * blocks + b0) * 4, *mp = sum + (q * blocks + b0) * 4;
                for (size_t b = 0; b < bn; b++, sp += 4, mp += 4) {
                    int16x8_t l0, h0, l1, h1, l2, h2, l3, h3; __builtin_prefetch(x + 192); __builtin_prefetch(x + 256);
                    __asm__ volatile(
            "vld1.8 {d0-d1}, [%[x]]!\n vld1.8 {d4-d7}, [%[w]:64]!\n"
            "vmull.s8 %q[l0], d0, d4\n vmull.s8 %q[h0], d1, d4\n vmull.s8 %q[l1], d0, d5\n vmull.s8 %q[h1], d1, d5\n"
            "vmull.s8 %q[l2], d0, d6\n vmull.s8 %q[h2], d1, d6\n vmull.s8 %q[l3], d0, d7\n vmull.s8 %q[h3], d1, d7\n"
            "vld1.8 {d0-d1}, [%[x]]!\n vld1.8 {d4-d7}, [%[w]:64]!\n"
            "vmlal.s8 %q[l0], d0, d4\n vmlal.s8 %q[h0], d1, d4\n vmlal.s8 %q[l1], d0, d5\n vmlal.s8 %q[h1], d1, d5\n"
            "vmlal.s8 %q[l2], d0, d6\n vmlal.s8 %q[h2], d1, d6\n vmlal.s8 %q[l3], d0, d7\n vmlal.s8 %q[h3], d1, d7\n"
            "vld1.8 {d0-d1}, [%[x]]!\n vld1.8 {d4-d7}, [%[w]:64]!\n"
            "vmlal.s8 %q[l0], d0, d4\n vmlal.s8 %q[h0], d1, d4\n vmlal.s8 %q[l1], d0, d5\n vmlal.s8 %q[h1], d1, d5\n"
            "vmlal.s8 %q[l2], d0, d6\n vmlal.s8 %q[h2], d1, d6\n vmlal.s8 %q[l3], d0, d7\n vmlal.s8 %q[h3], d1, d7\n"
            "vld1.8 {d0-d1}, [%[x]]!\n vld1.8 {d4-d7}, [%[w]:64]!\n"
            "vmlal.s8 %q[l0], d0, d4\n vmlal.s8 %q[h0], d1, d4\n vmlal.s8 %q[l1], d0, d5\n vmlal.s8 %q[h1], d1, d5\n"
            "vmlal.s8 %q[l2], d0, d6\n vmlal.s8 %q[h2], d1, d6\n vmlal.s8 %q[l3], d0, d7\n vmlal.s8 %q[h3], d1, d7\n"
            "vld1.8 {d0-d1}, [%[x]]!\n vld1.8 {d4-d7}, [%[w]:64]!\n"
            "vmlal.s8 %q[l0], d0, d4\n vmlal.s8 %q[h0], d1, d4\n vmlal.s8 %q[l1], d0, d5\n vmlal.s8 %q[h1], d1, d5\n"
            "vmlal.s8 %q[l2], d0, d6\n vmlal.s8 %q[h2], d1, d6\n vmlal.s8 %q[l3], d0, d7\n vmlal.s8 %q[h3], d1, d7\n"
            "vld1.8 {d0-d1}, [%[x]]!\n vld1.8 {d4-d7}, [%[w]:64]!\n"
            "vmlal.s8 %q[l0], d0, d4\n vmlal.s8 %q[h0], d1, d4\n vmlal.s8 %q[l1], d0, d5\n vmlal.s8 %q[h1], d1, d5\n"
            "vmlal.s8 %q[l2], d0, d6\n vmlal.s8 %q[h2], d1, d6\n vmlal.s8 %q[l3], d0, d7\n vmlal.s8 %q[h3], d1, d7\n"
            "vld1.8 {d0-d1}, [%[x]]!\n vld1.8 {d4-d7}, [%[w]:64]!\n"
            "vmlal.s8 %q[l0], d0, d4\n vmlal.s8 %q[h0], d1, d4\n vmlal.s8 %q[l1], d0, d5\n vmlal.s8 %q[h1], d1, d5\n"
            "vmlal.s8 %q[l2], d0, d6\n vmlal.s8 %q[h2], d1, d6\n vmlal.s8 %q[l3], d0, d7\n vmlal.s8 %q[h3], d1, d7\n"
            "vld1.8 {d0-d1}, [%[x]]!\n vld1.8 {d4-d7}, [%[w]:64]!\n"
            "vmlal.s8 %q[l0], d0, d4\n vmlal.s8 %q[h0], d1, d4\n vmlal.s8 %q[l1], d0, d5\n vmlal.s8 %q[h1], d1, d5\n"
            "vmlal.s8 %q[l2], d0, d6\n vmlal.s8 %q[h2], d1, d6\n vmlal.s8 %q[l3], d0, d7\n vmlal.s8 %q[h3], d1, d7\n"
            : [x] "+r"(x), [w] "+r"(w), [l0] "=&w"(l0), [h0] "=&w"(h0), [l1] "=&w"(l1), [h1] "=&w"(h1), [l2] "=&w"(l2), [h2] "=&w"(h2), [l3] "=&w"(l3), [h3] "=&w"(h3)
            : : "q0", "q2", "q3", "memory");
                    V c = vld1q_f32(sc[b]), m = vld1q_f32(mn[b]), xs = vld1q_f32(sp), xm = vld1q_f32(mp);
#define ADD(k, half2, lane) { int32x4_t a = vpaddlq_s16(l##k), d = vpaddlq_s16(h##k); \
    int32x4_t p = vcombine_s32(vpadd_s32(vget_low_s32(a), vget_high_s32(a)), vpadd_s32(vget_low_s32(d), vget_high_s32(d))); \
    acc[k] = vmlaq_f32(acc[k], vmulq_lane_f32(xs, half2(c), lane), vcvtq_f32_s32(p)); acc[k] = vmlaq_lane_f32(acc[k], xm, half2(m), lane); }
                    ADD(0, vget_low_f32, 0) ADD(1, vget_low_f32, 1) ADD(2, vget_high_f32, 0) ADD(3, vget_high_f32, 1)
                }
                for (int k = 0; k < 4; k++) vst1q_f32(s[k], acc[k]);
                for (size_t l = 0; l < 4 && 4 * q + l < rows; l++) for (size_t k = 0; k < last; k++) y[(4 * q + l) * outputs + g + k] = s[k][l];
            }
        }
    }
}
// y[rows, width] += x[rows, inputs] · w[inputs, width], with strides xs, ws and ys
static void columns(in x, size_t xs, in w, size_t ws, size_t rows, size_t inputs, size_t width, out y, size_t ys) {
    size_t r = 0;
    for (; r + 4 <= rows; r += 4) {
        size_t o = 0; const float *x0 = x + r * xs, *x1 = x0 + xs, *x2 = x1 + xs, *x3 = x2 + xs;
        for (; o + 8 <= width; o += 8) {
            float *y0 = y + r * ys + o, *y1 = y0 + ys, *y2 = y1 + ys, *y3 = y2 + ys; const float *p = w + o; size_t i = 0;
            V a0 = vld1q_f32(y0), a1 = vld1q_f32(y0 + 4), b0 = vld1q_f32(y1), b1 = vld1q_f32(y1 + 4), c0 = vld1q_f32(y2), c1 = vld1q_f32(y2 + 4), d0 = vld1q_f32(y3), d1 = vld1q_f32(y3 + 4);
#define ROW(D, L) { V u = vld1q_f32(p), v = vld1q_f32(p + 4); p += ws; a0 = vmlaq_lane_f32(a0, u, D(A), L); a1 = vmlaq_lane_f32(a1, v, D(A), L); b0 = vmlaq_lane_f32(b0, u, D(B), L); b1 = vmlaq_lane_f32(b1, v, D(B), L); \
    c0 = vmlaq_lane_f32(c0, u, D(C), L); c1 = vmlaq_lane_f32(c1, v, D(C), L); d0 = vmlaq_lane_f32(d0, u, D(E), L); d1 = vmlaq_lane_f32(d1, v, D(E), L); }
            for (; i + 4 <= inputs; i += 4) { V A = vld1q_f32(x0 + i), B = vld1q_f32(x1 + i), C = vld1q_f32(x2 + i), E = vld1q_f32(x3 + i);
                ROW(vget_low_f32, 0) ROW(vget_low_f32, 1) ROW(vget_high_f32, 0) ROW(vget_high_f32, 1) }
            for (; i < inputs; i++) { V u = vld1q_f32(p), v = vld1q_f32(p + 4); p += ws; a0 = vmlaq_n_f32(a0, u, x0[i]); a1 = vmlaq_n_f32(a1, v, x0[i]); b0 = vmlaq_n_f32(b0, u, x1[i]); b1 = vmlaq_n_f32(b1, v, x1[i]);
                c0 = vmlaq_n_f32(c0, u, x2[i]); c1 = vmlaq_n_f32(c1, v, x2[i]); d0 = vmlaq_n_f32(d0, u, x3[i]); d1 = vmlaq_n_f32(d1, v, x3[i]); }
            vst1q_f32(y0, a0); vst1q_f32(y0 + 4, a1); vst1q_f32(y1, b0); vst1q_f32(y1 + 4, b1); vst1q_f32(y2, c0); vst1q_f32(y2 + 4, c1); vst1q_f32(y3, d0); vst1q_f32(y3 + 4, d1);
        }
        for (size_t a = 0; a < 4 && o < width; a++) for (size_t i = 0; i < inputs; i++) { float v = x[(r + a) * xs + i]; for (size_t j = o; j < width; j++) y[(r + a) * ys + j] += v * w[i * ws + j]; }
    }
    for (; r < rows; r++) for (size_t i = 0; i < inputs; i++) { float v = x[r * xs + i]; for (size_t j = 0; j < width; j++) y[r * ys + j] += v * w[i * ws + j]; }
}
// 4 rows x 8 columns. p: repacked weights, n: a multiple of 4. Left to the compiler, multiply-accumulate is split in two and values spill to memory, several times slower
static inline void core4x8(const float *x, size_t xs, const float *p, size_t n, float *y, size_t ys) {
    const float *a = x, *b = a + xs, *c = b + xs, *d = c + xs; float *y0 = y, *y1 = y0 + ys, *y2 = y1 + ys, *y3 = y2 + ys;
    __asm__ volatile(
            "vld1.32 {d16-d19}, [%[y0]]\n vld1.32 {d20-d23}, [%[y1]]\n vld1.32 {d24-d27}, [%[y2]]\n vld1.32 {d28-d31}, [%[y3]]\n"
            "1:\n vld1.32 {d0-d1}, [%[a]]!\n vld1.32 {d2-d3}, [%[b]]!\n vld1.32 {d4-d5}, [%[c]]!\n vld1.32 {d6-d7}, [%[d]]!\n pld [%[p], #256]\n pld [%[p], #320]\n"
            "vld1.32 {d8-d11}, [%[p]:128]!\n"
            "vmla.f32 q8, q4, d0[0]\n vmla.f32 q9, q5, d0[0]\n"
            "vmla.f32 q10, q4, d2[0]\n vmla.f32 q11, q5, d2[0]\n"
            "vmla.f32 q12, q4, d4[0]\n vmla.f32 q13, q5, d4[0]\n"
            "vmla.f32 q14, q4, d6[0]\n vmla.f32 q15, q5, d6[0]\n"
            "vld1.32 {d8-d11}, [%[p]:128]!\n"
            "vmla.f32 q8, q4, d0[1]\n vmla.f32 q9, q5, d0[1]\n"
            "vmla.f32 q10, q4, d2[1]\n vmla.f32 q11, q5, d2[1]\n"
            "vmla.f32 q12, q4, d4[1]\n vmla.f32 q13, q5, d4[1]\n"
            "vmla.f32 q14, q4, d6[1]\n vmla.f32 q15, q5, d6[1]\n"
            "vld1.32 {d8-d11}, [%[p]:128]!\n"
            "vmla.f32 q8, q4, d1[0]\n vmla.f32 q9, q5, d1[0]\n"
            "vmla.f32 q10, q4, d3[0]\n vmla.f32 q11, q5, d3[0]\n"
            "vmla.f32 q12, q4, d5[0]\n vmla.f32 q13, q5, d5[0]\n"
            "vmla.f32 q14, q4, d7[0]\n vmla.f32 q15, q5, d7[0]\n"
            "vld1.32 {d8-d11}, [%[p]:128]!\n"
            "vmla.f32 q8, q4, d1[1]\n vmla.f32 q9, q5, d1[1]\n"
            "vmla.f32 q10, q4, d3[1]\n vmla.f32 q11, q5, d3[1]\n"
            "vmla.f32 q12, q4, d5[1]\n vmla.f32 q13, q5, d5[1]\n"
            "vmla.f32 q14, q4, d7[1]\n vmla.f32 q15, q5, d7[1]\n"
            "subs %[n], %[n], #4\n bne 1b\n"
            "vst1.32 {d16-d19}, [%[y0]]\n vst1.32 {d20-d23}, [%[y1]]\n vst1.32 {d24-d27}, [%[y2]]\n vst1.32 {d28-d31}, [%[y3]]\n"
            : [a] "+r"(a), [b] "+r"(b), [c] "+r"(c), [d] "+r"(d), [p] "+r"(p), [n] "+r"(n) : [y0] "r"(y0), [y1] "r"(y1), [y2] "r"(y2), [y3] "r"(y3)
            : "q0", "q1", "q2", "q3", "q4", "q5", "q8", "q9", "q10", "q11", "q12", "q13", "q14", "q15", "cc", "memory");
}
// Large products repack the weights in tiles of 8 columns x 256 rows: reading them with a stride misses the cache and the TLB and is about 3 times slower
void chibi_columns(in x, size_t xs, in w, size_t ws, size_t rows, size_t inputs, size_t width, out y, size_t ys) {
    enum { SPAN = 256 }; float tile[SPAN * 8] __attribute__((aligned(64)));
    if (rows < 8) { columns(x, xs, w, ws, rows, inputs, width, y, ys); return; }
    size_t o = 0;
    for (; o + 8 <= width; o += 8) for (size_t i0 = 0; i0 < inputs; i0 += SPAN) {
        size_t n = inputs - i0 < SPAN ? inputs - i0 : SPAN; const float *p = w + i0 * ws + o;
        for (size_t i = 0; i < n; i++, p += ws) { vst1q_f32(tile + 8 * i, vld1q_f32(p)); vst1q_f32(tile + 8 * i + 4, vld1q_f32(p + 4)); }
        size_t m = n & ~3u, r = 0;
        if (m) for (; r + 4 <= rows; r += 4) core4x8(x + i0 + r * xs, xs, tile, m, y + r * ys + o, ys);
        if (r && m < n) columns(x + i0 + m, xs, tile + 8 * m, 8, r, n - m, 8, y + o, ys);
        if (r < rows) columns(x + i0 + r * xs, xs, tile, 8, rows - r, n, 8, y + r * ys + o, ys);
    }
    if (o < width) columns(x, xs, w + o, ws, rows, inputs, width - o, y + o, ys);
}
void chibi_layer_norm(out x, size_t rows, in w, in b, size_t n) {
    for (size_t r = 0; r < rows; r++, x += n) {
        float m = 0, v = 0; for (size_t i = 0; i < n; i++) m += x[i];
        m /= n; for (size_t i = 0; i < n; i++) v += (x[i] - m) * (x[i] - m);
        float s = 1 / sqrtf(v / n + 1e-5f); for (size_t i = 0; i < n; i++) x[i] = (x[i] - m) * s * w[i] + b[i];
    }
}
static inline V gelu4(V v) {
    V z = vmulq_f32(v, N(0.70710678f)), a = vabsq_f32(z), t = rcp(vmlaq_f32(N(1), a, N(0.3275911f))), p = vmlaq_f32(N(-1.4531521f), t, N(1.0614054f));
    p = vmlaq_f32(N(1.4214137f), p, t); p = vmlaq_f32(N(-0.28449674f), p, t); p = vmlaq_f32(N(0.2548296f), p, t);
    V e = vsubq_f32(N(1), vmulq_f32(vmulq_f32(t, p), vexp(vnegq_f32(vmulq_f32(a, a))))); e = vbslq_f32(vcltq_f32(v, N(0)), vnegq_f32(e), e);
    return vmulq_f32(vmulq_f32(v, N(0.5f)), vaddq_f32(N(1), e));
}
void chibi_gelu(out x, size_t n) { EACH(n, v = gelu4(v)) }
// exp for softmax: x <= 0, relative error about 4e-5; the smallest values become 0
static inline V vexp_fast(V x) {
    uint32x4_t live = vcgtq_f32(x, N(-40)); x = vmaxq_f32(x, N(-40));
    int32x4_t n = nearest(vmulq_f32(x, N(1.44269504f))); V r = vmlsq_f32(x, vcvtq_f32_s32(n), N(0.69314718f));
    V p = vmlaq_f32(N(0.16666667f), r, N(0.0418f)); p = vmlaq_f32(N(0.5f), p, r); p = vmlaq_f32(N(1), p, r); p = vmlaq_f32(N(1), p, r);
    return vreinterpretq_f32_u32(vandq_u32(live, vreinterpretq_u32_s32(vaddq_s32(vreinterpretq_s32_f32(p), vshlq_n_s32(n, 23)))));
}
void chibi_softmax(out x, size_t n, float scale) {
    float top = -1e30f, total = 0; size_t i = 0; V t = N(-1e30f), u = t, s = N(0), z = s, k = N(scale);
    for (; i + 8 <= n; i += 8) { t = vmaxq_f32(t, vld1q_f32(x + i)); u = vmaxq_f32(u, vld1q_f32(x + i + 4)); }
    for (; i < n; i++) top = x[i] > top ? x[i] : top;
    float m = max4(vmaxq_f32(t, u)); top = m > top ? m : top; V c = N(top);
    for (i = 0; i + 8 <= n; i += 8) {
        V a = vexp_fast(vmulq_f32(vsubq_f32(vld1q_f32(x + i), c), k)), b = vexp_fast(vmulq_f32(vsubq_f32(vld1q_f32(x + i + 4), c), k));
        s = vaddq_f32(s, a); z = vaddq_f32(z, b); vst1q_f32(x + i, a); vst1q_f32(x + i + 4, b);
    }
    for (; i < n; i++) { x[i] = vgetq_lane_f32(vexp(N((x[i] - top) * scale)), 0); total += x[i]; }
    total = 1 / (total + sum4(vaddq_f32(s, z))); for (i = 0; i < n; i++) x[i] *= total;
}
void chibi_mla(out y, in a, in b, size_t n) { for (size_t i = 0; i < n; i++) y[i] += a[i] * b[i]; }
void chibi_mla1(out y, in a, float b, size_t n) { for (size_t i = 0; i < n; i++) y[i] += a[i] * b; }
void chibi_butterfly(out ra, out ia, out rb, out ib, in c, in s, size_t n) {
    if (n < 4) { for (size_t k = 0; k < n; k++) { float x = rb[k] * c[k] - ib[k] * s[k], y = rb[k] * s[k] + ib[k] * c[k]; rb[k] = ra[k] - x; ib[k] = ia[k] - y; ra[k] += x; ia[k] += y; } return; }
    for (size_t k = 0; k < n; k += 4) {
        V r = vld1q_f32(rb + k), i = vld1q_f32(ib + k), cc = vld1q_f32(c + k), ss = vld1q_f32(s + k), p = vld1q_f32(ra + k), q = vld1q_f32(ia + k);
        V x = vmlsq_f32(vmulq_f32(r, cc), i, ss), y = vmlaq_f32(vmulq_f32(r, ss), i, cc);
        vst1q_f32(rb + k, vsubq_f32(p, x)); vst1q_f32(ib + k, vsubq_f32(q, y)); vst1q_f32(ra + k, vaddq_f32(p, x)); vst1q_f32(ia + k, vaddq_f32(q, y));
    }
}
static inline V rev(V x) { x = vrev64q_f32(x); return vcombine_f32(vget_high_f32(x), vget_low_f32(x)); }
// The per-frequency part of filter() in signal.rs, k = 1 .. size/2 - 1 (the ends are done in Rust). Returns where the remainder that does not fill four starts
size_t chibi_bins(out re, out im, in cr, in ci, const float *p0, const float *p1, size_t size) {
    size_t k = 1;
    for (; k + 4 <= size / 2; k += 4) {
        size_t m = size - k - 3; V h = N(0.5f);
        V rk = vld1q_f32(re + k), rm = rev(vld1q_f32(re + m)), ik = vld1q_f32(im + k), jm = rev(vld1q_f32(im + m));
        V ck = vld1q_f32(cr + k), cm = rev(vld1q_f32(cr + m)), dk = vld1q_f32(ci + k), dm = rev(vld1q_f32(ci + m)), g[2], t[2], a[2], b[2], o[2], u[2];
        a[0] = vmulq_f32(vaddq_f32(rk, rm), h); b[0] = vmulq_f32(vsubq_f32(ik, jm), h); a[1] = vmulq_f32(vaddq_f32(ik, jm), h); b[1] = vmulq_f32(vsubq_f32(rm, rk), h);
        g[0] = vmulq_f32(vaddq_f32(ck, cm), h); t[0] = vmulq_f32(vsubq_f32(dk, dm), h); g[1] = vmulq_f32(vaddq_f32(dk, dm), h); t[1] = vmulq_f32(vsubq_f32(cm, ck), h);
        if (p0) t[0] = vaddq_f32(t[0], vld1q_f32(p0 + k)); if (p1) t[1] = vaddq_f32(t[1], vld1q_f32(p1 + k));
        for (int j = 0; j < 2; j++) {
            V s, c, e = vexp(vminq_f32(N(6), vmaxq_f32(N(-14), g[j]))); vsincos(t[j], &s, &c); s = vmulq_f32(s, e); c = vmulq_f32(c, e);
            o[j] = vmlsq_f32(vmulq_f32(a[j], c), b[j], s); u[j] = vmlaq_f32(vmulq_f32(a[j], s), b[j], c);
        }
        vst1q_f32(re + k, vsubq_f32(o[0], u[1])); vst1q_f32(im + k, vnegq_f32(vaddq_f32(u[0], o[1])));
        vst1q_f32(re + m, rev(vaddq_f32(o[0], u[1]))); vst1q_f32(im + m, rev(vsubq_f32(u[0], o[1])));
    }
    return k;
}
// The frequencies of one frame, between a and b in log scale
void chibi_ramp(out f, size_t hop, float a, float b) { for (size_t j = 0; j < hop; j++) f[j] = a + (b - a) * j / hop; float *x = f; EACH(hop, v = vexp(v)) }
void chibi_pulse( /* n: a multiple of 4 */ out o, in within, in f, size_t n, float start, float top) {
    for (size_t i = 0; i + 4 <= n; i += 4) {
        V cy = vaddq_f32(vld1q_f32(within + i), N(start)), th = vmulq_f32(N(6.2831853f), vsubq_f32(cy, vcvtq_f32_s32(vcvtq_s32_f32(cy))));
        V h = vmaxq_f32(N(1), vmulq_f32(N(top), rcp(vld1q_f32(f + i)))), w = vcvtq_f32_s32(vcvtq_s32_f32(h)), s, c, below, core;
        vsincos(vmulq_f32(th, N(0.5f)), &below, &c); below = vaddq_f32(below, below);
        vsincos(vmulq_f32(vaddq_f32(w, N(0.5f)), th), &s, &c);
        core = vbslq_f32(vcltq_f32(vabsq_f32(below), N(1e-6f)), w, vsubq_f32(vmulq_f32(s, rcp(below)), N(0.5f)));
        vsincos(vmulq_f32(vaddq_f32(w, N(1)), th), &s, &c);
        vst1q_f32(o + i, vmulq_f32(vmlaq_f32(core, vsubq_f32(h, w), c), root(vmulq_f32(N(2), rcp(h)))));
    }
}
void chibi_gaussian(out o, size_t n, uint32_t seed) { // n: a multiple of 8
    static const uint32_t first[4] = {0, 1, 2, 3};
    for (size_t i = 0; i < n; i += 8) {
        V u[2]; uint32x4x2_t k; uint32x4_t e = vaddq_u32(vdupq_n_u32(i), vshlq_n_u32(vld1q_u32(first), 1)); k.val[0] = e; k.val[1] = vaddq_u32(e, vdupq_n_u32(1));
        for (int j = 0; j < 2; j++) {
            uint32x4_t s = vaddq_u32(vdupq_n_u32(seed + 0x9E3779B9u), vmulq_u32(vdupq_n_u32(0x6D2B79F5u), vaddq_u32(k.val[j], vdupq_n_u32(1))));
            uint32x4_t z = vmulq_u32(veorq_u32(s, vshrq_n_u32(s, 15)), vorrq_u32(s, vdupq_n_u32(1)));
            z = veorq_u32(z, vaddq_u32(z, vmulq_u32(veorq_u32(z, vshrq_n_u32(z, 7)), vorrq_u32(z, vdupq_n_u32(61)))));
            u[j] = vmulq_f32(vcvtq_f32_u32(vshrq_n_u32(veorq_u32(z, vshrq_n_u32(z, 14)), 8)), N(1.0f / 16777216));
        }
        V r = root(vmulq_f32(N(-2), vln(vsubq_f32(N(1), u[0])))), s, c; vsincos(vmulq_f32(N(6.2831853f), u[1]), &s, &c);
        float32x4x2_t p = {{vmulq_f32(r, c), vmulq_f32(r, s)}}; vst2q_f32(o + i, p);
    }
}
