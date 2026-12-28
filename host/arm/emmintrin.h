// The SSE2 operations the UI library's drawing loops use, for processors
// without them (Apple silicon, ARM Linux). In the include path there only.
#pragma once

typedef float __m128 __attribute__((__vector_size__(16)));
typedef long long __m128i __attribute__((__vector_size__(16)));

namespace zandex_sse {
typedef int Int4 __attribute__((__vector_size__(16)));
typedef float FloatU __attribute__((__vector_size__(16), __aligned__(1), __may_alias__));
typedef long long LongU __attribute__((__vector_size__(16), __aligned__(1), __may_alias__));
}

static inline __m128 _mm_set1_ps(float v) { return __m128 { v, v, v, v }; }
static inline __m128 _mm_set_ps(float d, float c, float b, float a) { return __m128 { a, b, c, d }; }
static inline __m128 _mm_add_ps(__m128 a, __m128 b) { return a + b; }
static inline __m128 _mm_sub_ps(__m128 a, __m128 b) { return a - b; }
static inline __m128 _mm_mul_ps(__m128 a, __m128 b) { return a * b; }
static inline __m128 _mm_cmpge_ps(__m128 a, __m128 b) { return (__m128)(a >= b); }
static inline __m128 _mm_cmple_ps(__m128 a, __m128 b) { return (__m128)(a <= b); }
static inline __m128 _mm_cmplt_ps(__m128 a, __m128 b) { return (__m128)(a < b); }
static inline __m128 _mm_and_ps(__m128 a, __m128 b) { return (__m128)((zandex_sse::Int4)a & (zandex_sse::Int4)b); }
static inline __m128 _mm_or_ps(__m128 a, __m128 b) { return (__m128)((zandex_sse::Int4)a | (zandex_sse::Int4)b); }
static inline __m128 _mm_andnot_ps(__m128 a, __m128 b) { return (__m128)(~(zandex_sse::Int4)a & (zandex_sse::Int4)b); }
static inline int _mm_movemask_ps(__m128 a) {
    const zandex_sse::Int4 v = (zandex_sse::Int4)a;
    return (v[0] < 0 ? 1 : 0) | (v[1] < 0 ? 2 : 0) | (v[2] < 0 ? 4 : 0) | (v[3] < 0 ? 8 : 0);
}

static inline __m128i _mm_set1_epi32(int v) { return (__m128i)(zandex_sse::Int4 { v, v, v, v }); }
static inline __m128i _mm_or_si128(__m128i a, __m128i b) { return a | b; }
static inline __m128i _mm_loadu_si128(const __m128i* p) { return *(const zandex_sse::LongU*)p; }
static inline void _mm_storeu_si128(__m128i* p, __m128i v) { *(zandex_sse::LongU*)p = v; }
