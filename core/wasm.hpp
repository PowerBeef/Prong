// What the translators for the two processors share: writing WebAssembly by hand, byte by byte.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace wasm {

using Bytes = std::vector<u8>;
inline auto leb(Bytes& o, u64 v) -> void { do { u8 b = v & 127; v >>= 7; if(v) b |= 128; o.push_back(b); } while(v); }
inline auto sleb(Bytes& o, s64 v) -> void { for(;;) { u8 b = v & 127; v >>= 7; if(v == 0 && !(b & 64) || v == -1 && b & 64) { o.push_back(b); return; } o.push_back(b | 128); } }

enum : u8 { I32 = 0x7f, I64 = 0x7e, F32 = 0x7d, F64 = 0x7c, V128 = 0x7b, Void = 0x40 };
enum : u8 {
  block_ = 0x02, loop_ = 0x03, if_ = 0x04, else_ = 0x05, end_ = 0x0b, br = 0x0c, br_if = 0x0d, br_table = 0x0e, return_ = 0x0f, call_ = 0x10, call_indirect, return_call_indirect = 0x13, drop_ = 0x1a,
  i32_load = 0x28, i64_load = 0x29, i32_load8_s = 0x2c, i32_load8_u, i32_load16_s, i32_load16_u, i64_load8_s = 0x30, i64_load8_u, i64_load16_s, i64_load16_u, i64_load32_s, i64_load32_u,
  i32_store = 0x36, i64_store = 0x37, i32_store8 = 0x3a, i32_store16, i64_store8 = 0x3c, i64_store16, i64_store32,
  i32_eqz = 0x45, i32_eq, i32_ne, i32_lt_s, i32_lt_u, i32_gt_s, i32_gt_u, i32_le_s, i32_le_u, i32_ge_s, i32_ge_u,
  i64_eqz = 0x50, i64_eq, i64_ne, i64_lt_s, i64_lt_u, i64_gt_s, i64_gt_u, i64_le_s, i64_le_u, i64_ge_s, i64_ge_u,
  i32_add = 0x6a, i32_sub, i32_mul, i32_and = 0x71, i32_or, i32_xor, i32_shl, i32_shr_s, i32_shr_u, i32_rotl, i32_rotr,
  i64_add = 0x7c, i64_sub, i64_mul, i64_div_s, i64_div_u, i64_rem_s, i64_rem_u, i64_and, i64_or, i64_xor, i64_shl, i64_shr_s, i64_shr_u, i64_rotl,
  i32_wrap = 0xa7, i64_extend_s = 0xac, i64_extend_u = 0xad, i32_extend8_s = 0xc0, i32_extend16_s, i64_extend32_s = 0xc4,
};
//Numbers with a decimal point.
enum : u8 {
  f32_load = 0x2a, f32_store = 0x38, f32_eq = 0x5b, f32_ne, f32_lt, f32_gt, f32_le, f32_ge,
  f32_abs = 0x8b, f32_neg, f32_ceil, f32_floor, f32_trunc, f32_nearest, f32_sqrt, f32_add, f32_sub, f32_mul, f32_div,
  i32_trunc_f32 = 0xa8, i32_trunc_f64 = 0xaa, f32_convert_i32 = 0xb2, f32_demote = 0xb6, f64_convert_i32, f64_promote = 0xbb,
  i32_reinterpret, i64_reinterpret, f32_reinterpret, f64_reinterpret,
};
//The same instruction for 64-bit numbers.
constexpr auto wider(u8 o) -> u8 { return o < f32_eq ? o + 1 : o < f32_abs ? o + 6 : o + 14; }
//after the prefix 0xfd
enum : u8 {
  v128_load = 0, v128_store = 11, v128_const, i8x16_shuffle, i8x16_swizzle, i8x16_splat, i16x8_splat, i32x4_splat,
  i8x16_extract_u = 22, i8x16_replace, i16x8_extract_s, i16x8_extract_u, i16x8_replace,
  i16x8_eq = 45, i16x8_ne, i16x8_lt_s, i16x8_lt_u, i16x8_gt_s, i16x8_gt_u, i16x8_le_s, i16x8_le_u, i16x8_ge_s, i16x8_ge_u,
  v128_not = 77, v128_and, v128_andnot, v128_or, v128_xor, v128_bitselect,
  v128_load8_lane = 84, v128_load16_lane, v128_load32_lane, v128_load64_lane, v128_store8_lane, v128_store16_lane, v128_store32_lane, v128_store64_lane, v128_load32_zero, v128_load64_zero,
  i8x16_bitmask = 100, i8x16_narrow_s, i16x8_q15mulr = 130, i16x8_narrow_s = 133, i16x8_narrow_u, i16x8_shl = 139, i16x8_shr_s, i16x8_shr_u,
  i16x8_add, i16x8_add_sat_s, i16x8_add_sat_u, i16x8_sub, i16x8_sub_sat_s, i16x8_sub_sat_u, i16x8_mul = 149, i16x8_min_s, i16x8_min_u, i16x8_max_s, i16x8_max_u,
  i32x4_extend_low_s = 167, i32x4_extend_high_s, i32x4_extend_low_u, i32x4_extend_high_u, i32x4_shl, i32x4_shr_s, i32x4_shr_u, i32x4_add = 174, i32x4_sub = 177, i32x4_mul = 181,
  i32x4_extmul_low_s = 188, i32x4_extmul_high_s, i32x4_extmul_low_u, i32x4_extmul_high_u,
};

//A function's code, and which way its branches usually go, as the browser wants to have it.
struct Code { Bytes body, hints; };
//The places of branches in the code, and 0 or 1.
using Hints = std::vector<std::pair<u32, u8>>;

//A module of functions, each exported under its number. All of them have type 0. `types` holds the types, `imports`
//the type of each function of the core that they call: number k is imported as "k". The memory comes as "m", the
//function table as "t". It says how large the memory is by now (it never shrinks), which saves the browser the check of
//every address that is known beforehand.
inline auto module(const Bytes& types, const Bytes& imports, const std::vector<Code>& functions) -> Bytes {
  Bytes m = {0, 'a', 's', 'm', 1, 0, 0, 0}, s;
  auto section = [&](u8 id) { m.push_back(id); leb(m, s.size()); m.insert(m.end(), s.begin(), s.end()); s.clear(); };
  auto name = [&](const std::string& n) { leb(s, n.size()); s.insert(s.end(), n.begin(), n.end()); };
  s = types; section(1);
  leb(s, imports.size() + 2);
  for(u32 k = 0; k < imports.size(); k++) { name("e"); name(std::to_string(k)); s.push_back(0); s.push_back(imports[k]); }
  name("e"); name("m"); s.push_back(2); s.push_back(0); leb(s, __builtin_wasm_memory_size(0));
  name("e"); name("t"); s.push_back(1); s.push_back(0x70); s.push_back(0); s.push_back(1); section(2);
  leb(s, functions.size()); for(auto& _ : functions) s.push_back(0); section(3);
  leb(s, functions.size()); for(u32 k = 0; k < functions.size(); k++) { name(std::to_string(k)); s.push_back(0); leb(s, imports.size() + k); } section(7);
  name("metadata.code.branch_hint"); leb(s, std::ranges::count_if(functions, [](auto& f) { return !f.hints.empty(); }));
  for(u32 k = 0; k < functions.size(); k++) if(auto& h = functions[k].hints; !h.empty()) leb(s, imports.size() + k), s.insert(s.end(), h.begin(), h.end());
  section(0);
  leb(s, functions.size()); for(auto& f : functions) { leb(s, f.body.size()); s.insert(s.end(), f.body.begin(), f.body.end()); } section(10);
  return m;
}

//The locals in front of a function's code.
inline auto assemble(const Bytes& locals, const Bytes& code, const Hints& hints) -> Code {
  Bytes body, groups, where; u32 runs = 0;
  for(u32 k = 0; k < locals.size();) { u32 m = k; while(m < locals.size() && locals[m] == locals[k]) m++; leb(groups, m - k); groups.push_back(locals[k]); runs++; k = m; }
  leb(body, runs); body.insert(body.end(), groups.begin(), groups.end());
  if(!hints.empty()) leb(where, hints.size());
  for(auto& [at, likely] : hints) leb(where, body.size() + at), where.push_back(1), where.push_back(likely);
  body.insert(body.end(), code.begin(), code.end());
  return {body, where};
}

//Functions of the core are named by their place in the function table.
template<typename F> auto number(F* f) -> u32 { return (u32)(uintptr_t)f; }

}

//Makes functions of a module and puts them into the table, at the places given or at new ones. In translate.cpp.
extern "C" void translate_install(const u8* module, u32 size, u32* slots, u32 count, const u32* helpers, u32 helperCount);
//Takes functions out of the table. Once nothing in it comes from a module any more, the browser can let go of that.
extern "C" void translate_drop(const u32* slots, u32 count);
