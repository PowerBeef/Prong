#pragma once
// WebAssembly code generator with the subset of the sljit interface that ares' recompilers use.
// Each generated ares block becomes one WebAssembly function (i32,i32,i32)->().
#include <stdint.h>
#include <vector>
#include <type_traits>
#include <smmintrin.h>
#define SLJIT 1
typedef int32_t sljit_s32; typedef uint32_t sljit_u32; typedef int64_t sljit_sw; typedef uint64_t sljit_uw;
struct sljit_label { int id; };
struct sljit_jump { int id; };
#define SLJIT_NUMBER_OF_REGISTERS 16
#define SLJIT_R(i) (1 + (i))
#define SLJIT_S(i) (SLJIT_NUMBER_OF_REGISTERS - (i))
#define SLJIT_FR(i) (1 + (i))
#define SLJIT_R0 1
#define SLJIT_R1 2
#define SLJIT_R2 3
#define SLJIT_R3 4
#define SLJIT_S0 SLJIT_S(0)
#define SLJIT_RETURN_REG SLJIT_R0
#define SLJIT_IMM 0x7f
#define SLJIT_MEM 0x80
#define SLJIT_MEM0() SLJIT_MEM
#define SLJIT_MEM1(r) (SLJIT_MEM | (r))
#define SLJIT_MEM2(r1, r2) (SLJIT_MEM | (r1) | ((r2) << 8))
#define SLJIT_EXTRACT_REG(x) ((x) & 0x3f)
#define SLJIT_IS_MEM(x) ((x) & SLJIT_MEM)
#define SLJIT_32 0x100
#define SLJIT_SET_Z 0x200
#define SLJIT_SET(t) ((t) << 10)
enum { SLJIT_EQUAL, SLJIT_NOT_EQUAL, SLJIT_LESS, SLJIT_GREATER_EQUAL, SLJIT_GREATER, SLJIT_LESS_EQUAL, SLJIT_SIG_LESS, SLJIT_SIG_GREATER_EQUAL,
  SLJIT_SIG_GREATER, SLJIT_SIG_LESS_EQUAL, SLJIT_OVERFLOW, SLJIT_NOT_OVERFLOW, SLJIT_CARRY, SLJIT_NOT_CARRY,
  SLJIT_F_EQUAL = 16, SLJIT_F_NOT_EQUAL, SLJIT_F_LESS, SLJIT_F_GREATER_EQUAL, SLJIT_F_GREATER, SLJIT_F_LESS_EQUAL, SLJIT_UNORDERED, SLJIT_ORDERED,
  SLJIT_ORDERED_EQUAL, SLJIT_UNORDERED_OR_NOT_EQUAL, SLJIT_ORDERED_LESS, SLJIT_UNORDERED_OR_GREATER_EQUAL, SLJIT_ORDERED_GREATER, SLJIT_UNORDERED_OR_LESS_EQUAL,
  SLJIT_UNORDERED_OR_EQUAL, SLJIT_ORDERED_NOT_EQUAL, SLJIT_UNORDERED_OR_LESS, SLJIT_ORDERED_GREATER_EQUAL, SLJIT_UNORDERED_OR_GREATER, SLJIT_ORDERED_LESS_EQUAL,
  SLJIT_JUMP = 40, SLJIT_CALL, SLJIT_CALL_REG_ARG };
#define SLJIT_SET_LESS SLJIT_SET(SLJIT_LESS)
#define SLJIT_SET_GREATER_EQUAL SLJIT_SET(SLJIT_LESS)
#define SLJIT_SET_GREATER SLJIT_SET(SLJIT_GREATER)
#define SLJIT_SET_LESS_EQUAL SLJIT_SET(SLJIT_GREATER)
#define SLJIT_SET_SIG_LESS SLJIT_SET(SLJIT_SIG_LESS)
#define SLJIT_SET_SIG_GREATER_EQUAL SLJIT_SET(SLJIT_SIG_LESS)
#define SLJIT_SET_SIG_GREATER SLJIT_SET(SLJIT_SIG_GREATER)
#define SLJIT_SET_SIG_LESS_EQUAL SLJIT_SET(SLJIT_SIG_GREATER)
#define SLJIT_SET_OVERFLOW SLJIT_SET(SLJIT_OVERFLOW)
#define SLJIT_SET_CARRY SLJIT_SET(SLJIT_CARRY)
#define SLJIT_SET_F_EQUAL SLJIT_SET(SLJIT_F_EQUAL)
#define SLJIT_SET_F_LESS SLJIT_SET(SLJIT_F_LESS)
#define SLJIT_SET_F_LESS_EQUAL SLJIT_SET(SLJIT_F_GREATER)
enum { SLJIT_OP_NONE, SLJIT_BREAKPOINT, SLJIT_LMUL_UW, SLJIT_LMUL_SW, SLJIT_DIVMOD_UW, SLJIT_DIVMOD_SW,
  SLJIT_MOV, SLJIT_MOV_U8, SLJIT_MOV_S8, SLJIT_MOV_U16, SLJIT_MOV_S16, SLJIT_MOV_U32, SLJIT_MOV_S32, SLJIT_REV, SLJIT_REV_U16, SLJIT_REV_S16, SLJIT_REV_U32,
  SLJIT_ADD, SLJIT_ADDC, SLJIT_SUB, SLJIT_SUBC, SLJIT_MUL, SLJIT_AND, SLJIT_OR, SLJIT_XOR, SLJIT_SHL, SLJIT_MSHL, SLJIT_LSHR, SLJIT_MLSHR, SLJIT_ASHR, SLJIT_MASHR, SLJIT_ROTL, SLJIT_ROTR,
  SLJIT_CMP_F64, SLJIT_NEG_F64, SLJIT_ABS_F64, SLJIT_CONV_F64_FROM_F32, SLJIT_CONV_SW_FROM_F64, SLJIT_CONV_S32_FROM_F64, SLJIT_CONV_F64_FROM_SW, SLJIT_CONV_F64_FROM_S32,
  SLJIT_ADD_F64, SLJIT_SUB_F64, SLJIT_MUL_F64, SLJIT_DIV_F64, SLJIT_COPY_TO_F64, SLJIT_COPY_FROM_F64, SLJIT_FSQRT_F64 };
#define SLJIT_DIVMOD_U32 (SLJIT_DIVMOD_UW | SLJIT_32)
#define SLJIT_DIVMOD_S32 (SLJIT_DIVMOD_SW | SLJIT_32)
#define SLJIT_MOV32 (SLJIT_MOV | SLJIT_32)
#define SLJIT_MOV32_U8 (SLJIT_MOV_U8 | SLJIT_32)
#define SLJIT_MOV32_S8 (SLJIT_MOV_S8 | SLJIT_32)
#define SLJIT_MOV32_U16 (SLJIT_MOV_U16 | SLJIT_32)
#define SLJIT_MOV32_S16 (SLJIT_MOV_S16 | SLJIT_32)
#define SLJIT_REV32_U16 (SLJIT_REV_U16 | SLJIT_32)
#define SLJIT_REV32_S16 (SLJIT_REV_S16 | SLJIT_32)
#define SLJIT_ADD32 (SLJIT_ADD | SLJIT_32)
#define SLJIT_ADDC32 (SLJIT_ADDC | SLJIT_32)
#define SLJIT_SUB32 (SLJIT_SUB | SLJIT_32)
#define SLJIT_SUBC32 (SLJIT_SUBC | SLJIT_32)
#define SLJIT_MUL32 (SLJIT_MUL | SLJIT_32)
#define SLJIT_AND32 (SLJIT_AND | SLJIT_32)
#define SLJIT_OR32 (SLJIT_OR | SLJIT_32)
#define SLJIT_XOR32 (SLJIT_XOR | SLJIT_32)
#define SLJIT_SHL32 (SLJIT_SHL | SLJIT_32)
#define SLJIT_MSHL32 (SLJIT_MSHL | SLJIT_32)
#define SLJIT_LSHR32 (SLJIT_LSHR | SLJIT_32)
#define SLJIT_MLSHR32 (SLJIT_MLSHR | SLJIT_32)
#define SLJIT_ASHR32 (SLJIT_ASHR | SLJIT_32)
#define SLJIT_MASHR32 (SLJIT_MASHR | SLJIT_32)
#define SLJIT_ROTL32 (SLJIT_ROTL | SLJIT_32)
#define SLJIT_ROTR32 (SLJIT_ROTR | SLJIT_32)
#define SLJIT_CMP_F32 (SLJIT_CMP_F64 | SLJIT_32)
#define SLJIT_NEG_F32 (SLJIT_NEG_F64 | SLJIT_32)
#define SLJIT_ABS_F32 (SLJIT_ABS_F64 | SLJIT_32)
#define SLJIT_FSQRT_F32 (SLJIT_FSQRT_F64 | SLJIT_32)
#define SLJIT_CONV_F32_FROM_F64 (SLJIT_CONV_F64_FROM_F32 | SLJIT_32)
#define SLJIT_CONV_SW_FROM_F32 (SLJIT_CONV_SW_FROM_F64 | SLJIT_32)
#define SLJIT_CONV_S32_FROM_F32 (SLJIT_CONV_S32_FROM_F64 | SLJIT_32)
#define SLJIT_CONV_F32_FROM_SW (SLJIT_CONV_F64_FROM_SW | SLJIT_32)
#define SLJIT_CONV_F32_FROM_S32 (SLJIT_CONV_F64_FROM_S32 | SLJIT_32)
#define SLJIT_ADD_F32 (SLJIT_ADD_F64 | SLJIT_32)
#define SLJIT_SUB_F32 (SLJIT_SUB_F64 | SLJIT_32)
#define SLJIT_MUL_F32 (SLJIT_MUL_F64 | SLJIT_32)
#define SLJIT_DIV_F32 (SLJIT_DIV_F64 | SLJIT_32)
#define SLJIT_COPY32_TO_F32 (SLJIT_COPY_TO_F64 | SLJIT_32)
#define SLJIT_COPY32_FROM_F32 (SLJIT_COPY_FROM_F64 | SLJIT_32)
#define SLJIT_ARG_TYPE_W 1
#define SLJIT_ARG_VALUE(t, i) 0
#define SLJIT_ARG_RETURN(t) 1
#define SLJIT_ENTER_FLOAT(n) 0
#define sljit_emit_enter(...) (void)0
#define SLJIT_TMP_DEST_VREG 0
#define SLJIT_SIMD_REG_128 0
#define SLJIT_SIMD_ELEM_8 0
#define SLJIT_SIMD_MEM_UNALIGNED 0
#define SLJIT_SIMD_LOAD 0
#define SLJIT_SIMD_STORE 1
#define SLJIT_FUNC_ADDR(x) ((sljit_sw)(x))

struct sljit_compiler {
  struct Item { uint8_t kind; int type; int target; uint32_t begin, end; };  // 0 code, 1 label, 2 jump
  std::vector<uint8_t> code;
  std::vector<Item> items;
  std::vector<sljit_label*> labels;
  std::vector<sljit_jump*> jumps;
  std::vector<int> jumpTarget;
  uint32_t args[3];           // the three arguments are fixed addresses, so they are folded into the code
  int owner = 0;
  int inexact = 0, weird = 0;   // when set, float instructions also leave status bits in R3
  uint32_t segment = 0;
  bool reachable = true;
  ~sljit_compiler() { for(auto p : labels) delete p; for(auto p : jumps) delete p; }
};
sljit_compiler* sljit_create_compiler(void*);
void sljit_free_compiler(sljit_compiler*);
uint32_t webjit_finish(sljit_compiler*);   // returns a function table index
uint32_t webjit_live(int owner);
void webjit_reset(int owner);              // forget the functions of one recompiler (0 CPU, 1 RSP)
void webjit_signature(uint32_t function, const char* sig);  // teach the call emitter a function's real type
void webjit_fpu_flags(sljit_compiler*, int inexact, int weird);
void webjit_fcvt(sljit_compiler*, sljit_s32 d, sljit_s32 s, bool srcDouble, bool dst64, int mode);  // 0 nearest 1 truncate 2 up 3 down
void sljit_set_label(sljit_jump*, sljit_label*);
sljit_label* sljit_emit_label(sljit_compiler*);
sljit_jump* sljit_emit_jump(sljit_compiler*, sljit_s32 type);
sljit_jump* sljit_emit_cmp(sljit_compiler*, sljit_s32 type, sljit_s32 a, sljit_sw aw, sljit_s32 b, sljit_sw bw);
sljit_jump* sljit_emit_fcmp(sljit_compiler*, sljit_s32 type, sljit_s32 a, sljit_sw aw, sljit_s32 b, sljit_sw bw);
void sljit_emit_return_void(sljit_compiler*);
void sljit_emit_op0(sljit_compiler*, sljit_s32 op);
void sljit_emit_op1(sljit_compiler*, sljit_s32 op, sljit_s32 d, sljit_sw dw, sljit_s32 s, sljit_sw sw);
void sljit_emit_op2(sljit_compiler*, sljit_s32 op, sljit_s32 d, sljit_sw dw, sljit_s32 a, sljit_sw aw, sljit_s32 b, sljit_sw bw);
void sljit_emit_op2u(sljit_compiler*, sljit_s32 op, sljit_s32 a, sljit_sw aw, sljit_s32 b, sljit_sw bw);
void sljit_emit_op_flags(sljit_compiler*, sljit_s32 op, sljit_s32 d, sljit_sw dw, sljit_s32 type);
void sljit_emit_select(sljit_compiler*, sljit_s32 type, sljit_s32 d, sljit_s32 a, sljit_sw aw, sljit_s32 b);
void sljit_emit_fcopy(sljit_compiler*, sljit_s32 op, sljit_s32 freg, sljit_s32 reg);
void sljit_emit_fop1(sljit_compiler*, sljit_s32 op, sljit_s32 d, sljit_sw dw, sljit_s32 s, sljit_sw sw);
void sljit_emit_fop2(sljit_compiler*, sljit_s32 op, sljit_s32 d, sljit_sw dw, sljit_s32 a, sljit_sw aw, sljit_s32 b, sljit_sw bw);
void sljit_emit_simd_mov(sljit_compiler*, sljit_s32 type, sljit_s32 v, sljit_s32 m, sljit_sw mw);
void sljit_emit_icall(sljit_compiler*, sljit_s32 type, sljit_s32 argtypes, sljit_s32 f, sljit_sw fw);

// signature of a C++ member function as WebAssembly sees it; lower case = unsigned/narrow result handling
namespace webjit {
  template<typename T> constexpr char typeCode() {
    if constexpr(std::is_void_v<T>) return 'v';
    else if constexpr(std::is_reference_v<T> || std::is_pointer_v<T>) return 'i';
    else { static_assert(std::is_scalar_v<T>, "generated code can only pass scalars");
      if constexpr(std::is_floating_point_v<T>) return sizeof(T) == 4 ? 'f' : 'd';
      else if constexpr(sizeof(T) == 8) return 'l';
      else return std::is_signed_v<T> ? 'i' : 'u'; }
  }
  template<typename R, typename... P> const char* signature() { static const char s[] = {typeCode<R>(), 'i', typeCode<P>()..., 0}; return s; }
}
