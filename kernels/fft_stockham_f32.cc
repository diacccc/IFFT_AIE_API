#include <aie_api/aie.hpp>
#include <aie_api/aie_adf.hpp>
#include <cstdint>

// using cint16 = aie::cint16;

#ifndef DEBUG_STAGE
#define DEBUG_STAGE 4
#endif

static inline void copy256(const cint16 *in, cint16 *out) {
  for (int i = 0; i < 256; ++i) out[i] = in[i];
}

extern "C" {
void zero_f32(int16_t* output) {
  for (int i = 0; i < 512; ++i) output[i] = 0;
}

  void fft_stockham_f32(int16_t *__restrict input,
                                 int16_t *__restrict output) {
  
  
  constexpr unsigned        n = 128;
  constexpr unsigned shift_tw = 15;
  constexpr unsigned    shift = 15;
  constexpr bool          inv = false;
  alignas(aie::vector_decl_align) static cint16 tw1    [] = {{ 32767,      0}};
  alignas(aie::vector_decl_align) static cint16 tw2    [] = {{ 32767,      0}, {     0, -32768}};
  alignas(aie::vector_decl_align) static cint16 tw4    [] = {{ 32767,      0}, { 23170, -23170}};
  alignas(aie::vector_decl_align) static cint16 tw2_4  [] = {{ 32767,      0}, {-23170, -23170}};
  alignas(aie::vector_decl_align) static cint16 tw8    [] = {{ 32767,      0}, { 30273, -12539}, { 23170, -23170}, { 12539, -30273},
                                                            {     0, -32768}, {-12539, -30273}, {-23170, -23170}, {-30273, -12539}};
  alignas(aie::vector_decl_align) static cint16 tw16   [] = {{ 32767,      0}, { 32138,  -6392}, { 30273, -12539}, { 27245, -18204},
                                                            { 23170, -23170}, { 18204, -27245}, { 12539, -30273}, {  6392, -32138}};
  alignas(aie::vector_decl_align) static cint16 tw8_16 [] = {{ 32767,      0}, { 27245, -18204}, { 12539, -30273}, { -6392, -32138},
                                                            {-23170, -23170}, {-32138,  -6392}, {-30273,  12539}, {-18204,  27245}};
  alignas(aie::vector_decl_align) static cint16 tw32   [] = {{ 32767,      0}, { 32610,  -3211}, { 32138,  -6392}, { 31357,  -9512},
                                                            { 30273, -12539}, { 28898, -15446}, { 27245, -18204}, { 25330, -20787},
                                                            { 23170, -23170}, { 20787, -25330}, { 18204, -27245}, { 15446, -28898},
                                                            { 12539, -30273}, {  9512, -31357}, {  6392, -32138}, {  3211, -32610},
                                                            {     0, -32768}, { -3211, -32610}, { -6392, -32138}, { -9512, -31357},
                                                            {-12539, -30273}, {-15446, -28898}, {-18204, -27245}, {-20787, -25330},
                                                            {-23170, -23170}, {-25330, -20787}, {-27245, -18204}, {-28898, -15446},
                                                            {-30273, -12539}, {-31357,  -9512}, {-32138,  -6392}, {-32610,  -3211}};
  alignas(aie::vector_decl_align) static cint16 tw64   [] = {{ 32767,      0}, { 32728,  -1607}, { 32610,  -3211}, { 32413,  -4808},
                                                            { 32138,  -6392}, { 31785,  -7961}, { 31357,  -9512}, { 30852, -11039},
                                                            { 30273, -12539}, { 29621, -14010}, { 28898, -15446}, { 28106, -16846},
                                                            { 27245, -18204}, { 26319, -19519}, { 25330, -20787}, { 24279, -22005},
                                                            { 23170, -23170}, { 22005, -24279}, { 20787, -25330}, { 19519, -26319},
                                                            { 18204, -27245}, { 16846, -28106}, { 15446, -28898}, { 14010, -29621},
                                                            { 12539, -30273}, { 11039, -30852}, {  9512, -31357}, {  7961, -31785},
                                                            {  6392, -32138}, {  4808, -32413}, {  3211, -32610}, {  1607, -32728}};
  alignas(aie::vector_decl_align) static cint16 tw32_64[] = {{ 32767,      0}, { 32413,  -4808}, { 31357,  -9512}, { 29621, -14010},
                                                            { 27245, -18204}, { 24279, -22005}, { 20787, -25330}, { 16846, -28106},
                                                            { 12539, -30273}, {  7961, -31785}, {  3211, -32610}, { -1607, -32728},
                                                            { -6392, -32138}, {-11039, -30852}, {-15446, -28898}, {-19519, -26319},
                                                            {-23170, -23170}, {-26319, -19519}, {-28898, -15446}, {-30852, -11039},
                                                            {-32138,  -6392}, {-32728,  -1607}, {-32610,   3211}, {-31785,   7961},
                                                            {-30273,  12539}, {-28106,  16846}, {-25330,  20787}, {-22005,  24279},
                                                            {-18204,  27245}, {-14010,  29621}, { -9512,  31357}, { -4808,  32413}};
  aie::set_rounding(aie::rounding_mode::positive_inf);
  aie::set_saturation(aie::saturation_mode::saturate);

  for (int b = 0; b < 20; ++b) chess_prepare_for_pipelining chess_loop_range(20, 20) {
    auto *x  = reinterpret_cast<cint16 *>(input + b * n * 2);
    auto *y  = reinterpret_cast<cint16 *>(output + b * n * 2);
    aie::fft_dit_r2_stage<64>(x,   tw1,                 n, shift_tw, shift, inv, x);
    aie::fft_dit_r4_stage<16>(x, tw2,   tw4,   tw2_4,   n, shift_tw, shift, inv, y);
    aie::fft_dit_r4_stage<4> (y,   tw8,   tw16,  tw8_16,  n, shift_tw, shift, inv, x);
    aie::fft_dit_r4_stage<1> (x, tw32,  tw64,  tw32_64, n, shift_tw, shift, inv, y);
  }
}
}