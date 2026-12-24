#pragma once
#include <algorithm>
#include <cstdint>
#include <emmintrin.h>
namespace retro {
// One pixel over another, straight alpha, all three channels at once. The same sums in the same order as the long
// way (Performance.cpp keeps the long way and checks), because the interface is right to the pixel and stays so.
// alpha is over 0 and at most 1.
inline __m128 inkOf(std::uint32_t c){const __m128i zero=_mm_setzero_si128();return _mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128(int(c&0xffffffu)),zero),zero));}
inline std::uint32_t inkOver(std::uint32_t d,__m128 ink,float alpha){
 const float below=float(d>>24)/255.f*(1-alpha),out=alpha+below;
 const __m128 sum=_mm_add_ps(_mm_mul_ps(ink,_mm_set1_ps(alpha)),_mm_mul_ps(inkOf(d),_mm_set1_ps(below)));
 const __m128 tone=_mm_add_ps(_mm_min_ps(_mm_max_ps(_mm_div_ps(sum,_mm_set1_ps(std::max(out,1e-4f))),_mm_setzero_ps()),_mm_set1_ps(255.f)),_mm_set1_ps(.5f));
 const __m128i whole=_mm_cvttps_epi32(tone),packed=_mm_packus_epi16(_mm_packs_epi32(whole,whole),whole);
 return (std::uint32_t(out*255.f+.5f)<<24)|(std::uint32_t(_mm_cvtsi128_si32(packed))&0xffffffu);
}
}
