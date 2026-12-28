#include <type_traits>
#include <string>
#include <unordered_map>
#include <vector>
#include <deque>
#include <algorithm>
#include <iterator>
#include <string.h>
#include <assert.h>
#include <math.h>
#include <emscripten.h>
#include "sljit.h"
using C = sljit_compiler; using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t; using s64 = int64_t; using s32 = int32_t;

// locals: 0-2 parameters, 3 dispatch state (i32), 4 zero flag, 5 other flag (i32), 6-7 i32 scratch,
// 8-23 general registers (i64), 24-27 i64 scratch, 28-31 float registers (i64 bits), 32-33 compare operands (f64), 34 v128
enum { L_STATE = 3, L_FZ = 4, L_FV = 5, L_T32 = 6, L_T32B = 7, L_REG = 8, L_T64 = 24, L_T64B = 25, L_FREG = 28, L_FA = 32, L_FB = 33, L_FR = 34, L_FS = 35, L_V = 36 };
enum : u8 { I32 = 0x7f, I64 = 0x7e, F32 = 0x7d, F64 = 0x7c, V128 = 0x7b };

static std::unordered_map<std::string, int> typeIds = {{"viii", 0}}; static std::vector<std::string> types = {"viii"};  // blocks themselves are of type 0
 static std::unordered_map<u32, std::string> signatures;
static int typeId(const std::string& s) { auto it = typeIds.find(s); if(it != typeIds.end()) return it->second; int id = types.size(); types.push_back(s); typeIds[s] = id; return id; }
static void leb(std::vector<u8>& o, u64 v) { do { u8 b = v & 127; v >>= 7; if(v) b |= 128; o.push_back(b); } while(v); }
static void sleb(std::vector<u8>& o, s64 v) { for(;;) { u8 b = v & 127; v >>= 7; if((v == 0 && !(b & 64)) || (v == -1 && (b & 64))) { o.push_back(b); return; } o.push_back(b | 128); } }
static inline void op(C* c, u8 b) { c->code.push_back(b); }
static void lget(C* c, int l) { op(c, 0x20); leb(c->code, l); }
static void lset(C* c, int l) { op(c, 0x21); leb(c->code, l); }
static void ltee(C* c, int l) { op(c, 0x22); leb(c->code, l); }
static void ci32(C* c, s32 v) { op(c, 0x41); sleb(c->code, v); }
static void ci64(C* c, s64 v) { op(c, 0x42); sleb(c->code, v); }
static inline int regLocal(int r) { return L_REG + r - 1; }

static bool isArg(int r) { return r <= SLJIT_S(0) && r >= SLJIT_S(2); }
static void getReg(C* c, int r) { if(isArg(r)) ci64(c, c->args[SLJIT_NUMBER_OF_REGISTERS - r]); else lget(c, regLocal(r)); }
// pushes an i32 base and returns the constant offset for the memory instruction
static u32 address(C* c, s32 m, sljit_sw w) {
  int r = SLJIT_EXTRACT_REG(m);
  if(int x = m >> 8 & 0x3f) { // base plus index register
    getReg(c, r); getReg(c, x); op(c, 0x7c); op(c, 0xa7); return (u32)w;
  }
  if(!r) { ci32(c, 0); return (u32)w; }
  if(isArg(r)) { ci32(c, 0); return (u32)(c->args[SLJIT_NUMBER_OF_REGISTERS - r] + w); }
  lget(c, regLocal(r)); op(c, 0xa7);
  if(w < 0) { ci32(c, (s32)w); op(c, 0x6a); return 0; }
  return (u32)w;
}
static void memarg(C* c, u32 offset) { op(c, 0); leb(c->code, offset); }

// push an operand, width in bits and signedness decide how memory is read. Result type is i64 if wide, else i32.
static void push(C* c, s32 s, sljit_sw w, bool wide, int bits, bool sign) {
  if(s == SLJIT_IMM) {
    s64 v = w;
    if(bits == 8) v = sign ? (s64)(int8_t)v : (s64)(u8)v; else if(bits == 16) v = sign ? (s64)(int16_t)v : (s64)(uint16_t)v; else if(bits == 32 && wide) v = sign ? (s64)(s32)v : (s64)(u32)v;
    if(wide) ci64(c, v); else ci32(c, (s32)v); return;
  }
  if(s & SLJIT_MEM) {
    u32 o = address(c, s, w);
    if(wide) op(c, bits == 64 ? 0x29 : bits == 32 ? (sign ? 0x34 : 0x35) : bits == 16 ? (sign ? 0x32 : 0x33) : (sign ? 0x30 : 0x31));
    else op(c, bits == 32 ? 0x28 : bits == 16 ? (sign ? 0x2e : 0x2f) : (sign ? 0x2c : 0x2d));
    memarg(c, o); return;
  }
  getReg(c, s);
  if(wide) {
    if(bits == 32) { if(sign) op(c, 0xc4); else { op(c, 0xa7); op(c, 0xad); } }
    else if(bits == 16) { if(sign) op(c, 0xc3); else { ci64(c, 0xffff); op(c, 0x83); } }
    else if(bits == 8) { if(sign) op(c, 0xc2); else { ci64(c, 0xff); op(c, 0x83); } }
  } else {
    op(c, 0xa7);
    if(bits == 16) { if(sign) op(c, 0xc1); else { ci32(c, 0xffff); op(c, 0x71); } }
    else if(bits == 8) { if(sign) op(c, 0xc0); else { ci32(c, 0xff); op(c, 0x71); } }
  }
}
static void push32(C* c, s32 s, sljit_sw w) { push(c, s, w, false, 32, false); }
static void push64(C* c, s32 s, sljit_sw w) { push(c, s, w, true, 64, false); }

// a destination in memory needs its address below the value on the stack
static u32 before(C* c, s32 d, sljit_sw w) { return (d & SLJIT_MEM) ? address(c, d, w) : 0; }
static void after(C* c, s32 d, u32 o, bool wide, int bits) {
  if(d & SLJIT_MEM) {
    if(wide) op(c, bits == 64 ? 0x37 : bits == 32 ? 0x3e : bits == 16 ? 0x3d : 0x3c); else op(c, bits == 32 ? 0x36 : bits == 16 ? 0x3b : 0x3a);
    memarg(c, o); return;
  }
  if(!wide) op(c, 0xad);
  lset(c, regLocal(d));
}

// One block is translated after the other, thousands at a time when a game enters a new scene. So the buffers stay as
// large as the largest block needed, and labels and jumps, which are nothing but numbers, are made once and handed out again.
static C* resting = nullptr;
sljit_compiler* sljit_create_compiler(void*) {
  if(!resting) { auto c = new C; c->code.reserve(256 * 1024); c->items.reserve(8192); return c; }
  auto c = resting; resting = nullptr;
  c->code.clear(); c->items.clear(); c->jumpTarget.clear(); c->labels = 0; c->owner = c->inexact = c->weird = 0; c->segment = 0;
  return c;
}
void sljit_free_compiler(C* c) { if(resting) delete c; else resting = c; }
template<typename T> static T* numbered(int id) { static std::deque<T> all; while((int)all.size() <= id) all.push_back(T{(int)all.size()}); return &all[id]; }
static void cut(C* c) { if(c->code.size() > c->segment) { c->items.push_back({0, 0, 0, c->segment, (u32)c->code.size()}); c->segment = c->code.size(); } }
sljit_label* sljit_emit_label(C* c) {
  cut(c);
  if(!c->items.empty() && c->items.back().kind == 1) return numbered<sljit_label>(c->items.back().target);
  auto l = numbered<sljit_label>(c->labels++); c->items.push_back({1, 0, l->id, 0, 0}); return l;
}
static thread_local C* jumpOwner = nullptr;
static sljit_jump* addJump(C* c, int type) {
  cut(c); auto j = numbered<sljit_jump>(c->jumpTarget.size()); c->jumpTarget.push_back(-1); c->items.push_back({2, type, j->id, 0, 0}); jumpOwner = c; return j;
}
void sljit_set_label(sljit_jump* j, sljit_label* l) { jumpOwner->jumpTarget[j->id] = l->id; }

static void negate(C* c) { op(c, 0x45); }
// push the i32 truth value of a condition
static void condition(C* c, int type) {
  type &= 0xff & ~SLJIT_32;
  if(type <= SLJIT_NOT_EQUAL) { lget(c, L_FZ); if(type & 1) negate(c); return; }
  if(type < SLJIT_F_EQUAL) { lget(c, L_FV); if(type & 1) negate(c); return; }
  auto cmp = [&](u8 o) { lget(c, L_FA); lget(c, L_FB); op(c, o); };
  switch(type & ~1) {   // f64: eq 61 ne 62 lt 63 gt 64 le 65 ge 66
  case SLJIT_F_EQUAL: case SLJIT_ORDERED_EQUAL: cmp(0x61); break;
  case SLJIT_F_LESS: case SLJIT_ORDERED_LESS: cmp(0x63); break;
  case SLJIT_F_GREATER: cmp(0x65); negate(c); break;           // so that "less or equal" is false for NaN
  case SLJIT_ORDERED_GREATER: cmp(0x64); break;
  case SLJIT_UNORDERED: lget(c, L_FA); lget(c, L_FA); op(c, 0x62); lget(c, L_FB); lget(c, L_FB); op(c, 0x62); op(c, 0x72); break;
  case SLJIT_UNORDERED_OR_EQUAL: cmp(0x63); cmp(0x64); op(c, 0x72); negate(c); break;
  case SLJIT_UNORDERED_OR_LESS: cmp(0x66); negate(c); break;
  case SLJIT_UNORDERED_OR_GREATER: cmp(0x65); negate(c); break;
  default: assert(!"condition");
  }
  if(type & 1) negate(c);
}
sljit_jump* sljit_emit_jump(C* c, s32 type) { if((type & 0xff) != SLJIT_JUMP) condition(c, type); return addJump(c, (type & 0xff) == SLJIT_JUMP ? 0 : 1); }
static u8 intCompare(int type, bool wide) {
  static const u8 t[] = {0x46, 0x47, 0x49, 0x4f, 0x4b, 0x4d, 0x48, 0x4e, 0x4a, 0x4c};
  return t[type] + (wide ? 0x0b : 0);
}
sljit_jump* sljit_emit_cmp(C* c, s32 type, s32 a, sljit_sw aw, s32 b, sljit_sw bw) {
  bool wide = !(type & SLJIT_32); type &= 0xff;
  if(wide) push64(c, a, aw), push64(c, b, bw); else push32(c, a, aw), push32(c, b, bw);
  op(c, intCompare(type, wide)); return addJump(c, 1);
}
static void fpush(C* c, s32 s, sljit_sw w, bool dbl) {  // pushes f32 or f64
  if(s & SLJIT_MEM) { u32 o = address(c, s, w); op(c, dbl ? 0x2b : 0x2a); memarg(c, o); return; }
  lget(c, L_FREG + s - 1); if(dbl) op(c, 0xbf); else { op(c, 0xa7); op(c, 0xbe); }
}
static void fstore(C* c, s32 d, u32 o, bool dbl) {
  if(d & SLJIT_MEM) { op(c, dbl ? 0x39 : 0x38); memarg(c, o); return; }
  if(dbl) op(c, 0xbd); else { op(c, 0xbc); op(c, 0xad); } lset(c, L_FREG + d - 1);
}
static void fcompare(C* c, bool dbl, s32 a, sljit_sw aw, s32 b, sljit_sw bw) {
  fpush(c, a, aw, dbl); if(!dbl) op(c, 0xbb); lset(c, L_FA); fpush(c, b, bw, dbl); if(!dbl) op(c, 0xbb); lset(c, L_FB);
}
sljit_jump* sljit_emit_fcmp(C* c, s32 type, s32 a, sljit_sw aw, s32 b, sljit_sw bw) { fcompare(c, !(type & SLJIT_32), a, aw, b, bw); condition(c, type); return addJump(c, 1); }
void sljit_emit_return_void(C* c) { op(c, 0x0f); cut(c); c->items.back().type = 1; }
static void callFunction(C* c, u32 f);
extern "C" u64 webjit_umulh(u64 a, u64 b) { return (unsigned __int128)a * b >> 64; }
extern "C" u64 webjit_smulh(s64 a, s64 b) { return (__int128)a * b >> 64; }
static bool fresh = true;
static void init() { if(!fresh) return; fresh = false; typeId("viii"); }
void sljit_emit_op0(C* c, s32 o) {
  bool wide = !(o & SLJIT_32); o &= 0xff; int r0 = regLocal(SLJIT_R0), r1 = regLocal(SLJIT_R1);
  if(o == SLJIT_BREAKPOINT) { op(c, 0x00); return; }
  if(o == SLJIT_LMUL_UW || o == SLJIT_LMUL_SW) {
    u32 f = (u32)(uintptr_t)(o == SLJIT_LMUL_UW ? (void*)webjit_umulh : (void*)webjit_smulh);
    lget(c, r0); lget(c, r1); ci32(c, f); op(c, 0x11); leb(c->code, typeId("lll")); op(c, 0); lset(c, L_T64);
    lget(c, r0); lget(c, r1); op(c, 0x7e); lset(c, r0); lget(c, L_T64); lset(c, r1); return;
  }
  bool sign = o == SLJIT_DIVMOD_SW;
  auto a = [&](int r) { lget(c, r); if(!wide) { if(sign) op(c, 0xc4); else { op(c, 0xa7); op(c, 0xad); } } };
  a(r0); a(r1); op(c, sign ? 0x7f : 0x80); lset(c, L_T64); a(r0); a(r1); op(c, sign ? 0x81 : 0x82); lset(c, r1); lget(c, L_T64); lset(c, r0);
  if(!wide) for(int r : {r0, r1}) { lget(c, r); op(c, 0xa7); op(c, 0xad); lset(c, r); }
}
void sljit_emit_op1(C* c, s32 o, s32 d, sljit_sw dw, s32 s, sljit_sw sw) {
  bool wide = !(o & SLJIT_32); int k = o & 0xff; int bits = wide ? 64 : 32; bool sign = false;
  switch(k) { case SLJIT_MOV: break; case SLJIT_MOV_U8: bits = 8; break; case SLJIT_MOV_S8: bits = 8; sign = true; break; case SLJIT_MOV_U16: case SLJIT_REV_U16: bits = 16; break;
    case SLJIT_MOV_S16: case SLJIT_REV_S16: bits = 16; sign = true; break; case SLJIT_MOV_U32: case SLJIT_REV_U32: bits = 32; break; case SLJIT_MOV_S32: bits = 32; sign = true; break; default: assert(!"op1"); }
  u32 at = before(c, d, dw);
  if(k == SLJIT_REV_U32) {
    push32(c, s, sw); ltee(c, L_T32); ci32(c, 8); op(c, 0x77); ci32(c, 0x00ff00ff); op(c, 0x71); lget(c, L_T32); ci32(c, 24); op(c, 0x77); ci32(c, 0xff00ff00); op(c, 0x71); op(c, 0x72);
    after(c, d, at, false, 32); return;
  }
  if(k == SLJIT_REV_U16 || k == SLJIT_REV_S16) {
    push(c, s, sw, false, 16, false); ltee(c, L_T32); ci32(c, 8); op(c, 0x74); lget(c, L_T32); ci32(c, 8); op(c, 0x76); op(c, 0x72);
    if(sign) op(c, 0xc1); else { ci32(c, 0xffff); op(c, 0x71); }
    after(c, d, at, false, (d & SLJIT_MEM) ? 16 : 32); return;
  }
  if(d & SLJIT_MEM) { // only the low bits matter
    if(s == SLJIT_IMM || !(s & SLJIT_MEM)) { if(wide) push64(c, s, sw); else push32(c, s, sw); } else push(c, s, sw, wide, bits, sign);
    after(c, d, at, wide, bits); return;
  }
  push(c, s, sw, wide, bits, sign); after(c, d, at, wide, 0);
}
static void arithmetic(C* c, s32 o, bool store, s32 d, sljit_sw dw, s32 a, sljit_sw aw, s32 b, sljit_sw bw) {
  bool wide = !(o & SLJIT_32); int k = o & 0xff; bool setZ = o & SLJIT_SET_Z; int setT = o >> 10; u8 w = wide ? 1 : 0;
  static const u8 table[][2] = {{0x6a,0x7c},{0,0},{0x6b,0x7d},{0,0},{0x6c,0x7e},{0x71,0x83},{0x72,0x84},{0x73,0x85},{0x74,0x86},{0x74,0x86},{0x76,0x88},{0x76,0x88},{0x75,0x87},{0x75,0x87},{0x77,0x89},{0x78,0x8a}};
  auto pa = [&] { if(wide) push64(c, a, aw); else push32(c, a, aw); }; auto pb = [&] { if(wide) push64(c, b, bw); else push32(c, b, bw); };
  assert(k != SLJIT_ADDC && k != SLJIT_SUBC);
  if(!setT && !setZ) { u32 at = before(c, d, dw); pa(); pb(); op(c, table[k - SLJIT_ADD][w]); after(c, d, at, wide, wide ? 64 : 32); return; }
  if(!store && k == SLJIT_SUB) {   // plain comparison
    if(setZ) { pa(); pb(); op(c, intCompare(SLJIT_EQUAL, wide)); lset(c, L_FZ); }
    if(setT && setT != SLJIT_OVERFLOW) { pa(); pb(); op(c, intCompare(setT == SLJIT_CARRY ? SLJIT_LESS : setT, wide)); lset(c, L_FV); return; }
    if(!setT) return;
  }
  if(!store && k == SLJIT_AND && setZ && !setT) { pa(); pb(); op(c, table[k - SLJIT_ADD][w]); op(c, wide ? 0x50 : 0x45); lset(c, L_FZ); return; }
  int ta = wide ? L_T64 : L_T32, tb = wide ? L_T64B : L_T32B, tr = wide ? L_T64 + 2 : L_T32;
  // operands are kept so that flags can be derived after the result
  pa(); lset(c, ta); pb(); lset(c, tb);
  auto result = [&] { lget(c, ta); lget(c, tb); op(c, table[k - SLJIT_ADD][w]); };
  if(setT) {
    if(k == SLJIT_SUB && setT != SLJIT_OVERFLOW) { lget(c, ta); lget(c, tb); op(c, intCompare(setT == SLJIT_CARRY ? SLJIT_LESS : setT, wide)); }
    else if(setT == SLJIT_CARRY && k == SLJIT_ADD) { result(); lget(c, ta); op(c, intCompare(SLJIT_LESS, wide)); }
    else if(setT == SLJIT_OVERFLOW && (k == SLJIT_ADD || k == SLJIT_SUB)) {
      // add: (a^r)&(b^r) < 0   sub: (a^b)&(a^r) < 0
      u8 x = wide ? 0x85 : 0x73, n = wide ? 0x83 : 0x71;
      lget(c, ta); if(k == SLJIT_ADD) result(); else lget(c, tb); op(c, x);
      if(k == SLJIT_ADD) lget(c, tb); else lget(c, ta); result(); op(c, x); op(c, n);
      if(wide) ci64(c, 0); else ci32(c, 0); op(c, intCompare(SLJIT_SIG_LESS, wide));
    } else assert(!"flags");
    lset(c, L_FV);
  }
  if(setZ) { result(); op(c, wide ? 0x50 : 0x45); lset(c, L_FZ); }
  if(store) { u32 at = before(c, d, dw); result(); after(c, d, at, wide, wide ? 64 : 32); }
  (void)tr;
}
void sljit_emit_op2(C* c, s32 o, s32 d, sljit_sw dw, s32 a, sljit_sw aw, s32 b, sljit_sw bw) { arithmetic(c, o, true, d, dw, a, aw, b, bw); }
void sljit_emit_op2u(C* c, s32 o, s32 a, sljit_sw aw, s32 b, sljit_sw bw) { arithmetic(c, o, false, 0, 0, a, aw, b, bw); }
void sljit_emit_op_flags(C* c, s32 o, s32 d, sljit_sw dw, s32 type) {
  bool wide = !(o & SLJIT_32); int k = o & 0xff; u32 at = before(c, d, dw);
  if(k != SLJIT_MOV) { if(wide) push64(c, d, dw); else push32(c, d, dw); }
  condition(c, type); if(wide) op(c, 0xad);
  if(k == SLJIT_AND) op(c, wide ? 0x83 : 0x71); if(k == SLJIT_OR) op(c, wide ? 0x84 : 0x72); if(k == SLJIT_XOR) op(c, wide ? 0x85 : 0x73);
  after(c, d, at, wide, wide ? 64 : 32);
}
void sljit_emit_select(C* c, s32 type, s32 d, s32 a, sljit_sw aw, s32 b) {
  bool wide = !(type & SLJIT_32);
  if(wide) push64(c, a, aw), push64(c, b, 0); else push32(c, a, aw), push32(c, b, 0);
  condition(c, type); op(c, 0x1b); after(c, d, 0, wide, 0);
}
void sljit_emit_fcopy(C* c, s32 o, s32 f, s32 r) {
  bool dbl = !(o & SLJIT_32); bool to = (o & 0xff) == SLJIT_COPY_TO_F64;
  lget(c, to ? regLocal(r) : L_FREG + f - 1); if(!dbl) { op(c, 0xa7); op(c, 0xad); } lset(c, to ? L_FREG + f - 1 : regLocal(r));
}
void webjit_fpu_flags(C* c, int i, int w) { c->inexact = i; c->weird = w; }
static bool productDiffers(double a, double b, double r);
extern "C" int webjit_inexact(double a, double b, double r) { return productDiffers(a, b, r); }
static void cf64(C* c, double v) { op(c, 0x44); u8 b[8]; memcpy(b, &v, 8); c->code.insert(c->code.end(), b, b + 8); }
// stack: i32 inexact. FR holds the result as f64. Leaves status bits in R3.
static void status(C* c, bool dbl) {
  lset(c, L_T32);
  lget(c, L_FR); op(c, 0x99); ltee(c, L_FS); cf64(c, dbl ? 0x1p-1022 : 0x1p-126); op(c, 0x64); lget(c, L_FS); cf64(c, INFINITY); op(c, 0x63); op(c, 0x71);
  lget(c, L_FS); cf64(c, 0); op(c, 0x61); lget(c, L_T32); negate(c); op(c, 0x71); op(c, 0x72); lset(c, L_T32B);
  lget(c, L_T32); ci32(c, c->inexact); op(c, 0x6c); ci32(c, c->weird); lget(c, L_T32B); op(c, 0x1b); op(c, 0xad); lset(c, regLocal(SLJIT_R3));
}
static void noStatus(C* c) { ci64(c, 0); lset(c, regLocal(SLJIT_R3)); }
static void onlyInexact(C* c) { ci32(c, c->inexact); op(c, 0x6c); op(c, 0xad); lset(c, regLocal(SLJIT_R3)); }
void webjit_fcvt(C* c, s32 d, s32 s, bool dbl, bool wide, int mode) {
  static const u8 round[] = {0x9e, 0x9d, 0x9b, 0x9c};
  fpush(c, s, 0, dbl); if(!dbl) op(c, 0xbb); ltee(c, L_FA); op(c, round[mode]); lset(c, L_FR);
  lget(c, L_FR); lget(c, L_FA); op(c, 0x62); ci32(c, c->inexact); op(c, 0x6c); ci32(c, c->weird);
  double lim = wide ? 0x1p63 : 0x1p31; lget(c, L_FR); cf64(c, -lim); op(c, 0x66); lget(c, L_FR); cf64(c, lim); op(c, 0x63); op(c, 0x71); op(c, 0x1b); op(c, 0xad); lset(c, regLocal(SLJIT_R3));
  lget(c, L_FR); op(c, 0xfc); op(c, wide ? 6 : 2); if(!wide) op(c, 0xad); lset(c, regLocal(d));
}
void sljit_emit_fop1(C* c, s32 o, s32 d, sljit_sw dw, s32 s, sljit_sw sw) {
  bool dbl = !(o & SLJIT_32); int k = o & 0xff;
  if(k == SLJIT_CMP_F64) { fcompare(c, dbl, d, dw, s, sw); int t = o >> 10; if(t) (void)t; return; }
  if(k == SLJIT_CONV_SW_FROM_F64 || k == SLJIT_CONV_S32_FROM_F64) {
    if(c->weird) { webjit_fcvt(c, d, s, dbl, k == SLJIT_CONV_SW_FROM_F64, 1); return; }
    bool w = k == SLJIT_CONV_SW_FROM_F64; u32 at = before(c, d, dw); fpush(c, s, sw, dbl); op(c, 0xfc); op(c, (w ? 4 : 0) + (dbl ? 2 : 0)); after(c, d, at, w, w ? 64 : 32); return;
  }
  u32 at = before(c, d, dw);
  switch(k) {
  case SLJIT_NEG_F64: fpush(c, s, sw, dbl); op(c, dbl ? 0x9a : 0x8c); break;
  case SLJIT_ABS_F64: fpush(c, s, sw, dbl); op(c, dbl ? 0x99 : 0x8b); break;
  case SLJIT_FSQRT_F64: fpush(c, s, sw, dbl); op(c, dbl ? 0x9f : 0x91); break;
  case SLJIT_CONV_F64_FROM_F32: fpush(c, s, sw, !dbl); op(c, dbl ? 0xbb : 0xb6); break;
  case SLJIT_CONV_F64_FROM_SW: push64(c, s, sw); op(c, dbl ? 0xb9 : 0xb4); break;
  case SLJIT_CONV_F64_FROM_S32: push32(c, s, sw); op(c, dbl ? 0xb7 : 0xb2); break;
  default: assert(!"fop1");
  }
  if(c->weird) { // the source is needed again to judge the result
    if(k == SLJIT_CONV_F64_FROM_SW || k == SLJIT_CONV_F64_FROM_S32) {
      if(!dbl) op(c, 0xbb); lset(c, L_FR); lget(c, L_FR); if(!dbl) op(c, 0xb6); fstore(c, d, at, dbl);
      lget(c, L_FR); op(c, 0xfc); op(c, 6); push(c, s, sw, true, k == SLJIT_CONV_F64_FROM_SW ? 64 : 32, true); op(c, 0x52); onlyInexact(c); return;
    }
    if(k == SLJIT_CONV_F64_FROM_F32 || k == SLJIT_FSQRT_F64) {
      bool from = k == SLJIT_CONV_F64_FROM_F32 ? !dbl : dbl;
      if(!dbl) op(c, 0xbb); lset(c, L_FR); fpush(c, s, sw, from); if(!from) op(c, 0xbb); lset(c, L_FA);
      lget(c, L_FR); if(!dbl) op(c, 0xb6); fstore(c, d, at, dbl);
      if(k == SLJIT_CONV_F64_FROM_F32) { if(dbl) { noStatus(c); return; } lget(c, L_FR); lget(c, L_FA); op(c, 0x62); }
      else if(!dbl) { lget(c, L_FR); lget(c, L_FR); op(c, 0xa2); lget(c, L_FA); op(c, 0x62); }
      else { lget(c, L_FR); lget(c, L_FR); lget(c, L_FA); ci32(c, (u32)(uintptr_t)webjit_inexact); op(c, 0x11); leb(c->code, typeId("iddd")); op(c, 0); }
      status(c, dbl); return;
    }
    fstore(c, d, at, dbl); noStatus(c); return;
  }
  fstore(c, d, at, dbl);
}
void sljit_emit_fop2(C* c, s32 o, s32 d, sljit_sw dw, s32 a, sljit_sw aw, s32 b, sljit_sw bw) {
  bool dbl = !(o & SLJIT_32);
  if(c->weird) {
    int k = o & 0xff; fcompare(c, dbl, a, aw, b, bw);   // operands as f64 in FA, FB
    fpush(c, a, aw, dbl); fpush(c, b, bw, dbl); op(c, (dbl ? 0xa0 : 0x92) + k - SLJIT_ADD_F64); fstore(c, d, 0, dbl);
    fpush(c, d, 0, dbl); if(!dbl) op(c, 0xbb); lset(c, L_FR);
    if(k == SLJIT_ADD_F64 || k == SLJIT_SUB_F64) { // S = A+B in double: exact exactly when S-A == B and S-B == A
      if(k == SLJIT_SUB_F64) { lget(c, L_FB); op(c, 0x9a); lset(c, L_FB); }
      if(!dbl) { lget(c, L_FA); lget(c, L_FB); op(c, 0xa0); lset(c, L_FS); } int S = dbl ? L_FR : L_FS;
      lget(c, S); lget(c, L_FA); op(c, 0xa1); lget(c, L_FB); op(c, 0x62); lget(c, S); lget(c, L_FB); op(c, 0xa1); lget(c, L_FA); op(c, 0x62); op(c, 0x72);
      if(!dbl) { lget(c, L_FS); lget(c, L_FR); op(c, 0x62); op(c, 0x72); }
    } else if(!dbl) { bool m = k == SLJIT_MUL_F64; lget(c, m ? L_FA : L_FR); lget(c, L_FB); op(c, 0xa2); lget(c, m ? L_FR : L_FA); op(c, 0x62); }
    else { bool m = k == SLJIT_MUL_F64; lget(c, m ? L_FA : L_FR); lget(c, L_FB); lget(c, m ? L_FR : L_FA); ci32(c, (u32)(uintptr_t)webjit_inexact); op(c, 0x11); leb(c->code, typeId("iddd")); op(c, 0); }
    status(c, dbl); return;
  }
  u32 at = before(c, d, dw); fpush(c, a, aw, dbl); fpush(c, b, bw, dbl); op(c, (dbl ? 0xa0 : 0x92) + (o & 0xff) - SLJIT_ADD_F64); fstore(c, d, at, dbl);
}
void sljit_emit_simd_mov(C* c, s32 type, s32, s32 m, sljit_sw mw) {
  u32 at = address(c, m, mw); if(type & SLJIT_SIMD_STORE) lget(c, L_V);
  op(c, 0xfd); leb(c->code, type & SLJIT_SIMD_STORE ? 11 : 0); memarg(c, at); if(!(type & SLJIT_SIMD_STORE)) lset(c, L_V);
}
void webjit_signature(u32 f, const char* s) { signatures.emplace(f, s); }
void sljit_emit_icall(C* c, s32, s32, s32, sljit_sw f) {
  init(); auto it = signatures.find((u32)f); assert(it != signatures.end()); auto& s = it->second; std::string t = s;
  for(auto& ch : t) if(ch == 'u') ch = 'i';
  for(size_t n = 1; n < s.size(); n++) { getReg(c, SLJIT_R(n - 1)); if(s[n] != 'l') op(c, 0xa7); }
  ci32(c, (u32)f); op(c, 0x11); leb(c->code, typeId(t)); op(c, 0);
  if(s[0] == 'l') lset(c, regLocal(SLJIT_R0)); else if(s[0] != 'v') { op(c, s[0] == 'i' ? 0xac : 0xad); lset(c, regLocal(SLJIT_R0)); }
}

static bool productDiffers(double a, double b, double r) {
  auto split = [](double v, u64& m, int& e) { u64 x; memcpy(&x, &v, 8); e = x >> 52 & 2047; m = x & ((1ull << 52) - 1); if(e) m |= 1ull << 52; else e = 1; e -= 1075; };
  if(a == 0 || b == 0 || r == 0) return !((a == 0 || b == 0) && r == 0);
  u64 x, y, z; int i, j, k; split(a, x, i); split(b, y, j); split(r, z, k);
  unsigned __int128 p = (unsigned __int128)x * y; int s = k - i - j;
  if(s < 0 || s > 74) return true; return p != (unsigned __int128)z << s;
}
// ---- structuring: turn the linear code with labels into nested blocks ----
EM_JS(u32, webjit_instantiate, (const u8* p, u32 n, u32 reuse), {
  const m = new WebAssembly.Module(HEAPU8.subarray(p, p + n));
  const f = new WebAssembly.Instance(m, {e: {m: wasmMemory, t: wasmTable}}).exports.f;
  if(!reuse) { reuse = wasmTable.length; wasmTable.grow(1); }
  wasmTable.set(reuse, f); return reuse;
});
static std::vector<u32> live[2], spare, generation;
u32 webjit_modules = 0, webjit_bytes = 0, webjit_merges = 0;
// Function bodies that still sit in a module of their own, waiting to be merged.
struct Single { u32 slot, generation; std::vector<u8> body; }; static std::vector<Single> singles, merging;
static u32& generationOf(u32 slot) { if(generation.size() <= slot) generation.resize(slot + 256); return generation[slot]; }
void webjit_reset(int owner) { auto& l = live[owner]; for(u32 slot : l) generationOf(slot)++; spare.insert(spare.end(), l.begin(), l.end()); l.clear(); }
u32 webjit_live(int owner) { return live[owner].size(); }

static std::vector<u8> webjit_module(const std::vector<const std::vector<u8>*>& bodies) {
  std::vector<u8> m = {0, 0x61, 0x73, 0x6d, 1, 0, 0, 0}, s;
  auto section = [&](u8 id) { m.push_back(id); leb(m, s.size()); m.insert(m.end(), s.begin(), s.end()); s.clear(); };
  auto vt = [](char t) -> u8 { return t == 'l' ? I64 : t == 'f' ? F32 : t == 'd' ? F64 : I32; };
  leb(s, types.size()); for(auto& t : types) { s.push_back(0x60); leb(s, t.size() - 1); for(size_t n = 1; n < t.size(); n++) s.push_back(vt(t[n])); if(t[0] == 'v') s.push_back(0); else { s.push_back(1); s.push_back(vt(t[0])); } } section(1);
  s = {2, 1, 'e', 1, 'm', 2, 0, 1, 1, 'e', 1, 't', 1, 0x70, 0, 1}; section(2);
  leb(s, bodies.size()); for(size_t n = 0; n < bodies.size(); n++) s.push_back(0); section(3);
  leb(s, bodies.size()); for(size_t n = 0; n < bodies.size(); n++) { auto name = "f" + (n ? std::to_string(n) : std::string()); leb(s, name.size()); s.insert(s.end(), name.begin(), name.end()); s.push_back(0); leb(s, n); } section(7);
  leb(s, bodies.size()); for(auto b : bodies) { leb(s, b->size()); s.insert(s.end(), b->begin(), b->end()); } section(10);
  return m;
}

// Merging: thousands of one-function modules are expensive for a phone, so the page collects them
// into larger ones between two fields. web_jit_merge() builds such a module, the page compiles it
// in the background and web_jit_merged() says which functions are still wanted.
static std::vector<u8> merged;
extern "C" EMSCRIPTEN_KEEPALIVE const u8* web_jit_merge(u32 minimum, u32 maximum) {
  std::erase_if(singles, [](auto& f) { return generationOf(f.slot) != f.generation; });
  if(singles.size() < minimum || !merging.empty()) return nullptr;
  size_t n = std::min<size_t>(singles.size(), maximum); std::vector<const std::vector<u8>*> bodies;
  merging.assign(std::make_move_iterator(singles.begin()), std::make_move_iterator(singles.begin() + n)); singles.erase(singles.begin(), singles.begin() + n);
  for(auto& f : merging) bodies.push_back(&f.body);
  merged = webjit_module(bodies); webjit_merges++; return merged.data();
}
extern "C" EMSCRIPTEN_KEEPALIVE u32 web_jit_merge_size(bool functions) { return functions ? merging.size() : merged.size(); }
extern "C" EMSCRIPTEN_KEEPALIVE u32 web_jit_merged(u32 n) { return n < merging.size() && generationOf(merging[n].slot) == merging[n].generation ? merging[n].slot : 0; }
extern "C" EMSCRIPTEN_KEEPALIVE void web_jit_merge_end() { merging.clear(); merged = {}; }

// WebAssembly only knows nested blocks and loops, no jumps to anywhere. The code between two labels becomes a piece. Pieces that
// are jumped to are ordered so that nearly every jump goes forward, out of one of the blocks that all start at the beginning. What
// still goes back sets a state and restarts the one loop around everything. Everything here takes time in proportion to the size
// of the code: who jumps to a label is collected once, and pieces move within a linked list.
static void put(u8*& o, u32 v) { while(v > 127) *o++ = v | 128, v >>= 7; *o++ = v; }
static void putSigned(u8*& o, s32 v) { while(v < -64 || v > 63) *o++ = v | 128, v >>= 7; *o++ = v & 127; }
namespace layout {
  using Item = sljit_compiler::Item;
  struct Piece {
    u32 first, count;    // its items
    int label = -1;      // that it starts with
    int fall = -1;       // the label it runs into at its end, -2 for the end of the function
    bool ret = false;    // nothing but a return
    bool ends = false;   // with a jump or a return
  };
  static std::vector<Piece> pieces; static std::vector<Item> items;
  // for each label
  static std::vector<int> alias;       // the label that a jump to it really ends up at
  static std::vector<u8> returns;      // whether that is a return
  static std::vector<int> home;        // the piece that it starts
  static std::vector<u32> usersAt;     // where the pieces that go to it are in 'users'
  static std::vector<int> users;
  static std::vector<int> position;    // of its piece in the final order
  // for each piece
  static std::vector<int> previous, following, order; static std::vector<u64> rank;
  static std::vector<u8> forward, back; static std::vector<int> targetIndex, state;
  static std::vector<int> targets, table;
}
static u8* structure(C* c, u8* o) {
  using namespace layout; int labels = c->labels;
  pieces.clear(); items.clear(); pieces.push_back({0, 0}); home.assign(labels, -1);
  for(auto& i : c->items) {
    if(i.kind == 1) { if(!pieces.back().ends) pieces.back().fall = i.target; home[i.target] = pieces.size(); pieces.push_back({(u32)items.size(), 0, i.target}); continue; }
    auto& p = pieces.back(); if(p.ends) continue;          // unreachable
    items.push_back(i); p.count++;
    if(i.kind == 2 && !i.type) p.ends = true;
    if(i.kind == 0 && i.type) { p.ends = true; if(p.count == 1 && i.end - i.begin == 1) p.ret = true; }
  }
  if(!pieces.back().ends) pieces.back().fall = -2;
  int count = pieces.size(); auto target = [&](const Item& i) { return c->jumpTarget[i.target]; };
  // follow pieces that only jump elsewhere
  alias.assign(labels, -1); returns.assign(labels, 0);
  for(auto& p : pieces) if(p.label >= 0) {
    if(p.ret) returns[p.label] = 1;
    if(p.count == 1 && items[p.first].kind == 2 && !items[p.first].type) alias[p.label] = target(items[p.first]);
    if(!p.count && p.fall >= 0) alias[p.label] = p.fall;
  }
  auto resolve = [&](int l) { for(int n = 0; n < 64 && l >= 0 && alias[l] >= 0; n++) l = alias[l]; return l; };
  // who goes to each label
  auto everyUse = [&](auto f) {
    for(int n = 0; n < count; n++) { auto& p = pieces[n]; if(p.fall >= 0) f(p.fall, n); for(u32 k = p.first; k < p.first + p.count; k++) if(items[k].kind == 2 && target(items[k]) >= 0) f(target(items[k]), n); }
  };
  usersAt.assign(labels + 2, 0); everyUse([&](int l, int) { usersAt[l + 2]++; });
  for(int l = 0; l < labels; l++) usersAt[l + 2] += usersAt[l + 1];
  users.resize(usersAt[labels + 1]); everyUse([&](int l, int n) { users[usersAt[l + 1]++] = n; });
  // move out-of-line pieces that return to an earlier label right before that label, so the branch goes forward;
  // the rank says which of two pieces comes first
  constexpr u64 Gap = 1ull << 40; previous.resize(count); following.resize(count); rank.resize(count);
  for(int n = 0; n < count; n++) { previous[n] = n - 1; following[n] = n + 1 < count ? n + 1 : -1; rank[n] = Gap * (n + 1); }
  for(int n = 1; n < count; n++) {
    auto& p = pieces[n]; if(!p.ends || p.label < 0 || !p.count || items[p.first + p.count - 1].kind != 2) continue;
    bool simple = true; for(u32 k = p.first; k + 1 < p.first + p.count; k++) if(items[k].kind == 2 && !returns[resolve(target(items[k]))]) simple = false;
    if(!simple) continue;
    int goal = target(items[p.first + p.count - 1]), t = goal >= 0 ? home[goal] : -1; if(t <= 0 || t >= n) continue;
    if(pieces[previous[n]].fall == p.label) continue;      // something falls into it
    bool fine = true; for(u32 k = usersAt[p.label]; k < usersAt[p.label + 1]; k++) if(users[k] != n && rank[users[k]] >= rank[t]) fine = false;
    if(!fine) continue;                                    // a jump to it would go back instead
    int before = previous[n], after = following[n]; following[before] = after; if(after >= 0) previous[after] = before;
    before = previous[t]; if(rank[t] - rank[before] < 2) { u64 r = Gap; for(int m = 0; m >= 0; m = following[m], r += Gap) rank[m] = r; }
    rank[n] = rank[before] + (rank[t] - rank[before]) / 2; previous[n] = before; following[n] = t; following[before] = n; previous[t] = n;
  }
  order.clear(); for(int m = 0; m >= 0; m = following[m]) order.push_back(m);
  position.assign(labels, -1); for(int n = 0; n < count; n++) if(pieces[order[n]].label >= 0) position[pieces[order[n]].label] = n;
  // the pieces that need a block or the loop to be reached
  forward.assign(count, 0); back.assign(count, 0); bool loop = false;
  auto visit = [&](int n, int label) { label = resolve(label); if(returns[label]) return; int t = position[label]; if(t > n) forward[t] = 1; else { back[t] = 1; loop = true; } };
  for(int n = 0; n < count; n++) {
    auto& p = pieces[order[n]]; for(u32 k = p.first; k < p.first + p.count; k++) if(items[k].kind == 2) visit(n, target(items[k]));
    if(p.fall >= 0) { int l = resolve(p.fall); if(!returns[l] && position[l] != n + 1) visit(n, l); }
  }
  // block k wraps everything before the piece targets[k]
  targets.clear(); targetIndex.assign(count, -1); state.assign(count, 0); int states = 1;
  for(int n = 0; n < count; n++) if(forward[n] || back[n]) { targetIndex[n] = targets.size(); state[n] = states; if(back[n]) states++; targets.push_back(n); }
  if(loop) *o++ = 0x03, *o++ = 0x40;
  for(size_t k = 0; k < targets.size(); k++) *o++ = 0x02, *o++ = 0x40;
  u32 next = 0; // targets[next] is the innermost open block
  if(loop) {
    *o++ = 0x02; *o++ = 0x40; *o++ = 0x20; *o++ = L_STATE; *o++ = 0x0e; put(o, states);
    *o++ = 0; for(size_t k = 0; k < targets.size(); k++) if(back[targets[k]]) put(o, k + 1);
    *o++ = 0; *o++ = 0x0b;
  }
  auto branch = [&](int n, int label, bool cond) {
    label = resolve(label);
    if(returns[label]) { if(cond) *o++ = 0x04, *o++ = 0x40; *o++ = 0x0f; if(cond) *o++ = 0x0b; return; }
    int t = position[label]; if(t > n) { *o++ = cond ? 0x0d : 0x0c; put(o, targetIndex[t] - next); return; }
    if(cond) *o++ = 0x04, *o++ = 0x40;
    *o++ = 0x41; putSigned(o, state[t]); *o++ = 0x21; *o++ = L_STATE; *o++ = 0x0c; put(o, targets.size() - next + (cond ? 1 : 0)); // restarts the loop
    if(cond) *o++ = 0x0b;
  };
  for(int n = 0; n < count; n++) {
    while(next < targets.size() && targets[next] == n) { *o++ = 0x0b; next++; }
    auto& p = pieces[order[n]];
    for(u32 k = p.first; k < p.first + p.count; k++) {
      auto& i = items[k]; if(i.kind == 2) { branch(n, target(i), i.type); continue; }
      memcpy(o, c->code.data() + i.begin, i.end - i.begin); o += i.end - i.begin;
    }
    if(p.fall == -2) *o++ = 0x0f;
    else if(p.fall >= 0) { int l = resolve(p.fall); if(returns[l]) *o++ = 0x0f; else if(position[l] != n + 1) branch(n, l, false); }
  }
  while(next < targets.size()) { *o++ = 0x0b; next++; }
  if(loop) *o++ = 0x0b;
  *o++ = 0x0b; return o;
}

u32 webjit_finish(C* c) {
  init(); cut(c);
  static std::vector<u8> buffer;                           // large enough for whatever the layout adds to the code
  size_t most = c->code.size() + (c->items.size() + c->labels) * 16 + 64; if(buffer.size() < most) buffer.resize(most * 2);
  static const u8 locals[] = {5, 5, I32, 24, I64, 4, F64, 1, V128, 0, I32}; memcpy(buffer.data(), locals, sizeof locals);
  u8* end = structure(c, buffer.data() + sizeof locals); std::vector<u8> body(buffer.data(), end);
  auto m = webjit_module({&body});
  u32 reuse = 0; if(!spare.empty()) { reuse = spare.back(); spare.pop_back(); }
  u32 index = webjit_instantiate(m.data(), m.size(), reuse); live[c->owner].push_back(index); webjit_modules++; webjit_bytes += m.size();
  static size_t limit = 4096;  //without merging, bodies of blocks that are long gone would pile up
  if(singles.size() >= limit) { std::erase_if(singles, [](auto& f) { return generationOf(f.slot) != f.generation; }); limit = std::max<size_t>(4096, singles.size() * 2); }
  singles.push_back({index, ++generationOf(index), std::move(body)}); return index;
}
