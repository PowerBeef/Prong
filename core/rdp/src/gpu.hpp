#pragma once
#include <cstdint>

// Implemented in gpu.js. Offsets into the state buffer are in 32-bit words, RDRAM offsets in bytes.
extern "C"
{
void gpu_upload(uint32_t uniform_offset, uint32_t pages); // pages of RDRAM that are newer on the CPU (upload.wgsl)
// The last four say what the drawing in this pass can need at all (USED_... in web_buffers.h).
void gpu_pass(uint32_t uniform_offset, uint32_t tmem_update, uint32_t jobs, uint32_t bin_x, uint32_t bin_y, uint32_t bin_z,
              uint32_t shade_x, uint32_t shade_y, uint32_t raster, uint32_t blend, uint32_t textures, uint32_t target);
// Without a fetch_width, the memory of the picture is the same as the last time, and so is what the filter made from it.
void gpu_scanout(uint32_t uniform_offset, uint32_t fetch_width, uint32_t fetch_height, int32_t x, int32_t y, int32_t w, int32_t h,
                 uint32_t height, uint32_t field);
void gpu_blank();
void gpu_log_pages(uint32_t rdram_byte, uint32_t log_byte, uint32_t bytes, uint32_t restore); // RDRAM <-> undo log
void gpu_log_tmem(uint32_t slot, uint32_t restore);
void gpu_tmem(uint8_t *data, uint32_t write); // suspends when reading
// Hands over the data for everything recorded since the last call. The first fixed_bytes are always the same. What was recorded
// leaves with gpu_send(), at the latest when something new is recorded, so that copies made in between go along with it.
void gpu_submit(const void *state, uint32_t fixed_bytes, uint32_t state_bytes, const void *uniforms, uint32_t uniform_bytes);
void gpu_send();
// Starts bringing a range back before anybody asks, with the next gpu_send(). gpu_early then copies parts of it, and suspends only if it isn't here yet.
void gpu_prefetch(uint32_t slot, uint32_t first, uint32_t bytes);
void gpu_early(uint32_t slot, uint32_t first, uint32_t bytes, uint8_t *rdram, uint8_t *hidden);
void gpu_readback(uint32_t first, uint32_t bytes, uint8_t *rdram, uint8_t *hidden); // suspends until the data is here
}

namespace RDP
{
// Lookup tables at the front of the state buffer, which every device gets once (gpu.js).
constexpr uint32_t BlenderTableBase = 0;
constexpr uint32_t GammaTableBase = 0x8000 / 4;
constexpr uint32_t PerspectiveTableBase = 0xc400 / 4;
constexpr uint32_t DynamicBase = 0xc500 / 4;
constexpr uint32_t StateBytes = 4 << 20;
constexpr uint32_t UniformStride = 256;
constexpr uint32_t MaxUniforms = 256;
}
