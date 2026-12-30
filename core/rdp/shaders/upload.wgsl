// Brings the GPU's copy of RDRAM up to date with pages that the CPU has written. The data lies in the state buffer: for each
// page its 16 words and 2 words of hidden bits, and a list of the pages' numbers and where their data starts. One program
// for all of them, because a phone's GPU takes its time over every single copy.
struct Upload { list: u32, pages: u32 }
@group(0) @binding(7) var<uniform> upload: Upload;
@group(0) @binding(0) var<storage, read_write> vram: array<u32>;
@group(0) @binding(1) var<storage, read_write> hidden: array<u32>;
@group(0) @binding(3) var<storage, read> state: array<u32>;

@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3<u32>) {
  let n = id.x >> 4u; // four pages for each group
  let word = id.x & 15u;
  if (n >= upload.pages) { return; }
  let page = state[upload.list + n * 2u];
  let data = state[upload.list + n * 2u + 1u];
  vram[page * 16u + word] = state[data + word];
  if (word < 2u) { hidden[page * 2u + word] = state[data + 16u + word]; }
}
