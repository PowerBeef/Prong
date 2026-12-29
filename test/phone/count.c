// A plugin for QEMU that counts the instructions a program's main thread carries out between two markers. A marker is
// kill(pid, 0), which does nothing else. Each one writes the number since the last to the file named with out=.
#include <qemu-plugin.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;
enum { Kill = 129, Main = 0 };
static qemu_plugin_u64 count;
static FILE* out;

static void translated(struct qemu_plugin_tb* block, void* user) {
  qemu_plugin_register_vcpu_tb_exec_inline_per_vcpu(block, QEMU_PLUGIN_INLINE_ADD_U64, count, qemu_plugin_tb_n_insns(block));
}

static void called(unsigned thread, int64_t number, uint64_t pid, uint64_t signal, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8, void* user) {
  if (number != Kill || signal || thread != Main) return;
  fprintf(out, "%lu\n", (unsigned long)qemu_plugin_u64_get(count, Main));
  fflush(out);
  qemu_plugin_u64_set(count, Main, 0);
}

QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t* info, int argc, char** argv) {
  for (int k = 0; k < argc; k++) if (!strncmp(argv[k], "out=", 4)) out = fopen(argv[k] + 4, "w");
  if (!out) return 1;
  count = qemu_plugin_scoreboard_u64(qemu_plugin_scoreboard_new(sizeof(uint64_t)));
  qemu_plugin_register_vcpu_tb_trans_cb(id, translated, NULL);
  qemu_plugin_register_vcpu_syscall_cb(id, called, NULL);
  return 0;
}
