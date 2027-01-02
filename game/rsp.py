#!/usr/bin/env python3
"""A small assembler for the N64's signal processor (RSP).

rsp.py program.rsp program.h   writes the program and its data memory as C arrays, and the address of every label

One instruction per line, delay slots written out. Comments start with #. Names: "name = value" for numbers,
"name := $v05.e3" for registers. Vector elements: .q0-1, .h0-3, .e0-7. Loads and stores: lqv $v01, 16(a0)
"""
import hashlib
import json
import os
import re
import sys
import tempfile

GPR = {n: i for i, n in enumerate('zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra'.split())}
C0 = {n: i for i, n in enumerate('dma_spaddr dma_ramaddr dma_read dma_write sp_status dma_full dma_busy semaphore dp_start dp_end dp_current dp_status dp_clock dp_busy dp_pipe dp_tmem'.split())}
SHIFT = dict(sll=0, srl=2, sra=3)
SHIFTV = dict(sllv=4, srlv=6, srav=7)
THREE = dict(add=32, addu=33, sub=34, subu=35, **{'and': 36, 'or': 37}, xor=38, nor=39, slt=42, sltu=43)
IMM = dict(addi=8, addiu=9, slti=10, sltiu=11, andi=12, ori=13, xori=14)
MEM = dict(lb=32, lh=33, lw=35, lbu=36, lhu=37, sb=40, sh=41, sw=43)
VEC = dict(vmulf=0, vmulu=1, vmudl=4, vmudm=5, vmudn=6, vmudh=7, vmacf=8, vmacu=9, vmadl=12, vmadm=13, vmadn=14, vmadh=15, vadd=16, vsub=17,
           vabs=19, vaddc=20, vsubc=21, vsar=29, vlt=32, veq=33, vne=34, vge=35, vcl=36, vch=37, vcr=38, vmrg=39, vand=40, vnand=41, vor=42,
           vnor=43, vxor=44, vnxor=45)
ONE = dict(vrcp=48, vrcpl=49, vrcph=50, vmov=51, vrsq=52, vrsql=53, vrsqh=54)
LOAD = dict(lbv=(0, 1), lsv=(1, 2), llv=(2, 4), ldv=(3, 8), lqv=(4, 16), lrv=(5, 16), lpv=(6, 8), luv=(7, 8), lhv=(8, 16), ltv=(11, 16))
STORE = dict(sbv=(0, 1), ssv=(1, 2), slv=(2, 4), sdv=(3, 8), sqv=(4, 16), srv=(5, 16), spv=(6, 8), suv=(7, 8), shv=(8, 16), swv=(10, 16), stv=(11, 16))


class Assembler:
    def __init__(self, text):
        self.names, self.regs, self.labels = {}, {}, set()
        self.lines = []
        for n, line in enumerate(text.split('\n'), 1):
            line = line.split('#')[0].strip()
            while m := re.match(r'(\w+):(?!=)\s*', line):
                self.lines.append((n, 'label', m[1]))
                line = line[m.end():]
            if line:
                self.lines.append((n, 'code', line))
        for final in (False, True):
            self.final, self.code, self.data, self.section = final, [], bytearray(), 'text'
            for n, kind, line in self.lines:
                try:
                    if kind == 'label':
                        self.names[line] = len(self.code) * 4 + 0x1000 if self.section == 'text' else len(self.data)
                        if self.section == 'text':
                            self.labels.add(line)
                    else:
                        self.line(line)
                except Exception as error:
                    raise SystemExit(f'line {n}: {line}\n{type(error).__name__}: {error}')

    def value(self, text):
        text = re.sub(r'[A-Za-z_]\w*', lambda m: str(self.names[m[0]]) if m[0] in self.names else ('0' if not self.final else m[0]), text)
        return int(eval(text, {'__builtins__': {}}))

    def reg(self, name):
        name = self.regs.get(name, name)
        return GPR[name]

    def vreg(self, name, single=False):
        base, _, e = name.partition('.')
        whole = self.regs.get(base, base)
        if not e:
            whole, _, e = whole.partition('.')
        number = int(whole[2:]) if whole.startswith('$v') else None
        if number is None:
            raise ValueError('not a vector register: ' + name)
        element = {'': 0, 'q': 2, 'h': 4, 'e': 8}[e[:1]] + (int(e[1:]) if e else 0)
        if single:
            if not e.startswith('e'):
                raise ValueError('needs one element: ' + name)
            element -= 8
        return number, element

    def address(self, text):
        m = re.fullmatch(r'(.*?)\((\w+)\)', text)
        return (self.value(m[1]) if m[1].strip() else 0), self.reg(m[2])

    def emit(self, word):
        self.code.append(word & 0xffffffff)

    def i(self, op, rs, rt, imm):
        if self.final and not -32768 <= imm <= 65535:
            raise ValueError(f'{imm} does not fit')
        self.emit(op << 26 | rs << 21 | rt << 16 | imm & 0xffff)

    def branch(self, op, rs, rt, target):
        self.i(op, rs, rt, (self.value(target) - 0x1000 >> 2) - len(self.code) - 1)

    def line(self, line):
        if m := re.fullmatch(r'(\w+)\s*:=\s*(\S+)', line):
            self.regs[m[1]] = self.regs.get(m[2], m[2])
            return
        if m := re.fullmatch(r'(\w+)\s*=\s*(.+)', line):
            self.names[m[1]] = self.value(m[2])
            return
        op, _, rest = line.partition(' ')
        a = [x.strip() for x in rest.split(',')] if rest.strip() else []
        if op in ('.text', '.data'):
            self.section = op[1:]
        elif op in ('.half', '.word', '.byte'):
            size = {'.half': 2, '.word': 4, '.byte': 1}[op]
            for x in a:
                self.data += (self.value(x) & (1 << size * 8) - 1).to_bytes(size, 'big')
        elif op == '.space':
            self.data += bytes(self.value(a[0]))
        elif op == '.align':
            self.data += bytes(-len(self.data) % self.value(a[0]))
        elif op == 'nop':
            self.emit(0)
        elif op == 'break':
            self.emit(13)
        elif op in SHIFT:
            self.emit(self.reg(a[1]) << 16 | self.reg(a[0]) << 11 | self.value(a[2]) << 6 | SHIFT[op])
        elif op in SHIFTV:
            self.emit(self.reg(a[2]) << 21 | self.reg(a[1]) << 16 | self.reg(a[0]) << 11 | SHIFTV[op])
        elif op in THREE:
            self.emit(self.reg(a[1]) << 21 | self.reg(a[2]) << 16 | self.reg(a[0]) << 11 | THREE[op])
        elif op in IMM:
            self.i(IMM[op], self.reg(a[1]), self.reg(a[0]), self.value(a[2]))
        elif op == 'lui':
            self.i(15, 0, self.reg(a[0]), self.value(a[1]))
        elif op == 'li':
            self.i(9, 0, self.reg(a[0]), self.value(a[1]))
        elif op == 'move':
            self.emit(self.reg(a[1]) << 21 | self.reg(a[0]) << 11 | THREE['or'])
        elif op in MEM:
            offset, base = self.address(a[1])
            self.i(MEM[op], base, self.reg(a[0]), offset)
        elif op in ('beq', 'bne'):
            self.branch(4 if op == 'beq' else 5, self.reg(a[0]), self.reg(a[1]), a[2])
        elif op == 'b':
            self.branch(4, 0, 0, a[0])
        elif op in ('blez', 'bgtz'):
            self.branch(6 if op == 'blez' else 7, self.reg(a[0]), 0, a[1])
        elif op in ('bltz', 'bgez'):
            self.branch(1, self.reg(a[0]), int(op == 'bgez'), a[1])
        elif op in ('beqz', 'bnez'):
            self.branch(4 if op == 'beqz' else 5, self.reg(a[0]), 0, a[1])
        elif op in ('j', 'jal'):
            self.emit((2 if op == 'j' else 3) << 26 | (self.value(a[0]) & 0xfff) >> 2)
        elif op == 'jr':
            self.emit(self.reg(a[0]) << 21 | 8)
        elif op in ('mfc0', 'mtc0'):
            self.emit(16 << 26 | (4 if op == 'mtc0' else 0) << 21 | self.reg(a[0]) << 16 | C0[a[1]] << 11)
        elif op in ('mfc2', 'mtc2'):
            v, e = self.vreg(a[1], True)
            self.emit(18 << 26 | (4 if op == 'mtc2' else 0) << 21 | self.reg(a[0]) << 16 | v << 11 | e * 2 << 7)
        elif op in ('cfc2', 'ctc2'):
            self.emit(18 << 26 | (6 if op == 'ctc2' else 2) << 21 | self.reg(a[0]) << 16 | {'vco': 0, 'vcc': 1, 'vce': 2}[a[1]] << 11)
        elif op == 'vsar':
            self.emit(0x25 << 25 | {'hi': 8, 'md': 9, 'lo': 10}[a[1]] << 21 | self.vreg(a[0])[0] << 6 | VEC[op])
        elif op in VEC:
            if len(a) == 2:
                a.insert(0, a[0])
            (d, _), (s, _), (t, e) = (self.vreg(x) for x in a)
            self.emit(0x25 << 25 | e << 21 | t << 16 | s << 11 | d << 6 | VEC[op])
        elif op in ONE:
            (d, de), (t, e) = self.vreg(a[0], True), self.vreg(a[1], True)
            self.emit(0x25 << 25 | e + 8 << 21 | t << 16 | de << 11 | d << 6 | ONE[op])
        elif op in LOAD or op in STORE:
            code, scale = (LOAD if op in LOAD else STORE)[op]
            (v, e), (offset, base) = self.vreg(a[0]), self.address(a[1])
            if self.final and (offset % scale or not -64 <= offset // scale < 64):
                raise ValueError(f'{offset} is out of reach')
            self.emit((50 if op in LOAD else 58) << 26 | base << 21 | v << 16 | code << 11 | (e - 8 if e else 0) * 2 << 7 | offset // scale & 127)
        else:
            raise ValueError('unknown')


# ---- a better order ----
# The RSP starts up to two instructions a clock, one of them for vectors, and a result can be used four clocks later. Code
# that is written down step by step waits most of the time. This puts the instructions between two branches into an order
# that waits less and does the same.
ACC, VCO, VCC, DIV = 'acc', 'vco', 'vcc', 'div'
REGION = {19: 'out', 5: 'corners', 6: 'corners', 7: 'corners', 18: 'corners', 22: 'corners', 0: 'fixed', 28: 'indices', 16: 'commands', 8: 'table', 25: 'corners', 10: 'out', 11: 'spoken'}


class Op:
    def __init__(self, word, number):
        self.word, self.number = word, number
        self.reads, self.writes, self.memory, self.fence, self.chain = set(), set(), None, False, None
        self.load = self.store = self.vector = self.starts = self.adds = False
        op, rs, rt, rd = word >> 26, word >> 21 & 31, word >> 16 & 31, word >> 11 & 31
        if word == 0:
            return
        if op == 0:
            f = word & 63
            if f == 13:
                self.fence = True
            self.reads |= {rt} if f < 4 else {rs, rt}
            self.writes.add(rd)
        elif 8 <= op < 16:
            self.reads.add(rs)
            self.writes.add(rt)
        elif op in (32, 33, 35, 36, 37, 40, 41, 43):
            self.reads.add(rs)
            size = {0: 1, 1: 2, 3: 4}[op & 3]
            at = (word & 0xFFFF ^ 0x8000) - 0x8000
            self.memory = (rs, at, at + size)
            self.load = op < 40
            self.store = op >= 40
            (self.writes if op < 40 else self.reads).add(rt)
        elif op in (50, 58):
            self.reads.add(rs)
            size = {0: 1, 1: 2, 2: 4, 3: 8, 6: 8, 7: 8}.get(rd, 16)
            at = ((word & 127 ^ 64) - 64) * size
            self.memory = (rs, at, at + size)
            self.load, self.store = op == 50, op == 58
            v = f'v{rt}'
            self.reads.add(v) if op == 58 else self.writes.add(v)
            self.partial = op == 50
        elif op == 18 and not word >> 25 & 1:
            self.load = self.store = True
            if rs in (0, 4):
                v = f'v{rd}'
                self.reads.add(v if rs == 0 else rt)
                self.writes.add(rt if rs == 0 else v)
            else:
                name = [VCO, VCC, 'vce'][rd & 3]
                self.reads.add(name if rs == 2 else rt)
                self.writes.add(rt if rs == 2 else name)
        elif op == 18:
            self.vector = True
            f, vt, vs, vd = word & 63, rt, rd, word >> 6 & 31
            self.writes.add(f'v{vd}')
            if f >= 48:
                self.reads.add(f'v{vt}')
                if f != 51:
                    self.reads.add(DIV)
                    self.writes.add(DIV)
            elif f == 29:
                self.adds = True
            else:
                self.reads |= {f'v{vt}', f'v{vs}'}
                self.starts = f < 8
                self.adds = 8 <= f < 16
                if f in (20, 21):
                    self.writes.add(VCO)
                elif f in (16, 17):
                    self.reads.add(VCO)
                    self.writes.add(VCO)
                elif 32 <= f < 40:
                    self.reads |= {VCO} | ({VCC} if f > 35 else set())
                    self.writes |= {VCO, VCC}
        else:
            self.fence = True
        self.reads.discard(0)
        self.writes.discard(0)


def reorder(words, tries, seed):
    """The same instructions in a better order, and how many clocks they take now and then."""
    import random

    ops = [Op(w, i) for i, w in enumerate(words)]
    n = len(ops)
    after = [dict() for _ in ops]  # which have to wait for this one, and how long
    version, seen = {}, []
    chain = None
    for i, b in enumerate(ops):
        if b.vector:
            if b.adds and chain is not None:
                b.chain = chain
            elif b.starts:
                chain = b.chain = i
            else:
                chain = None
        if b.memory:
            b.memory += (version.get(b.memory[0], 0),)
        for a in seen:
            wait = None
            if a.fence or b.fence:
                wait = 1
            if a.writes & b.reads:
                wait = max(4 if (a.vector or a.word >> 26 == 50 or a.word >> 26 == 18 and a.word >> 21 & 31 == 4) else 3 if a.load else 1, wait or 0)
            elif a.writes & b.writes:
                wait = max(1, wait or 0)
            elif a.reads & b.writes:
                wait = max(0, wait or 0)
            if a.memory and b.memory and (a.store or b.store):
                ra, rb = (REGION.get(m[0], '?') for m in (a.memory, b.memory))
                apart = ra != rb and '?' not in (ra, rb)
                same = a.memory[0] == b.memory[0] and a.memory[3] == b.memory[3]
                if not apart and not (same and (a.memory[2] <= b.memory[1] or b.memory[2] <= a.memory[1])):
                    wait = max(1, wait or 0)
            if wait is not None:
                after[a.number][i] = wait
        for w in b.writes:
            version[w] = version.get(w, 0) + 1
        seen.append(b)
    chains = {}
    for o in ops:
        if o.chain is not None:
            chains.setdefault(o.chain, []).append(o.number)
    for members in chains.values():
        for a, b in zip(members, members[1:]):
            after[a][b] = max(after[a].get(b, 0), 1)
    for c, members in chains.items():  # a sum may only begin once everything that goes into it from outside is known
        inside = set(members)
        behind = set(members)  # what waits for a part of it
        for a in range(c, n):
            if a in behind:
                behind |= set(after[a])
        for a in range(members[-1]):
            if a not in behind and any(m in after[a] for m in inside):
                after[a].setdefault(c, 0)
    before = [0] * n
    for a in range(n):
        for b in after[a]:
            before[b] += 1
    height = [0] * n
    for a in reversed(range(n)):
        height[a] = max([w + height[b] for b, w in after[a].items()], default=1)

    def run(order=None):
        """Plays the clock. With an order it only measures it."""
        ready, count = {i: 0 for i in range(n) if not before[i]}, before[:]
        out, clock, loads, open_, left = [], 0, set(), None, {c: len(m) for c, m in chains.items()}
        while len(out) < n:
            slots = []
            for turn in range(2):
                best = None
                if order:
                    choice = [order[len(out)]]
                else:
                    choice = [i for i, t in ready.items() if t <= clock]
                for i in choice:
                    if i not in ready or ready[i] > clock:
                        continue
                    o = ops[i]
                    if slots and (o.vector == ops[slots[0]].vector or ops[slots[0]].writes & (o.reads | o.writes) & VREGS):
                        continue
                    if o.store and clock - 2 in loads:
                        continue
                    if o.vector and open_ is not None and o.chain != open_ and not order:
                        continue
                    rank = wish[i] + (3 if o.chain is not None and o.chain == open_ else 0)
                    if best is None or rank > best[0]:
                        best = (rank, i)
                if best is None:
                    break
                i = best[1]
                o = ops[i]
                slots.append(i)
                out.append(i)
                del ready[i]
                if o.load:
                    loads.add(clock)
                if o.chain is not None:
                    left[o.chain] -= 1
                    open_ = o.chain if left[o.chain] else None
                for b, w in after[i].items():
                    count[b] -= 1
                    late[b] = max(late.get(b, 0), clock + w)
                    if not count[b]:
                        ready[b] = late[b]
                if len(out) == n:
                    break
            clock += 1
            assert clock < 5000, 'the order has no end'
        return clock, out

    VREGS = {f'v{i}' for i in range(32)} | {VCO, VCC}
    late, wish = {}, height[:]
    first = run(order=list(range(n)))
    late = {}
    best = now = run()
    if first[0] < best[0]:
        best = first
    rng = random.Random(seed)
    keep = wish[:]
    for t in range(tries if n > 12 else 0):  # changes what goes first a little, and keeps what is not worse
        wish = keep[:]
        for _ in range(rng.choice((1, 1, 2, 3, 6))):
            wish[rng.randrange(n)] += rng.gauss(0, 8)
        late = {}
        r = run()
        if r[0] <= now[0] + (rng.random() < 0.03):
            keep, now = wish, r
        if r[0] < best[0]:
            best = r
    return [words[i] for i in best[1]], best[0], first[0]


def improve(made, tries=6000):
    """Every stretch between labels and branches for itself."""
    marks = {(at - 0x1000) // 4 for name, at in made.names.items() if name in made.labels}
    branch = lambda w: w >> 26 in (1, 2, 3, 4, 5, 6, 7) or (w >> 26 == 0 and w & 63 == 8)
    at, was, now = 0, 0, 0
    while at < len(made.code):
        end = at
        while end < len(made.code) and not branch(made.code[end]) and (end == at or end not in marks):
            end += 1
        if end - at > 3:
            made.code[at:end], a, b = reorder(made.code[at:end], tries, at)
            now, was = now + a, was + b
        at = end + 2 if end < len(made.code) and branch(made.code[end]) else max(end, at + 1)
    return was, now


if __name__ == '__main__':
    text = open(sys.argv[1]).read()
    made = Assembler(text)
    assert len(made.code) <= 1024 and len(made.data) <= 4096, 'too large'
    kept = os.path.join(tempfile.gettempdir(), 'rsp-' + hashlib.sha256((text + open(__file__).read()).encode()).hexdigest()[:16])
    if os.path.exists(kept):
        made.code, was, now = json.load(open(kept))
    else:
        was, now = improve(made)
        json.dump([made.code, was, now], open(kept, 'w'))
    words = [int.from_bytes(made.data[i:i + 4].ljust(4, b'\0'), 'big') for i in range(0, len(made.data), 4)]
    with open(sys.argv[2], 'w') as f:
        for name, list_ in (('rspText', made.code), ('rspData', words)):
            f.write(f'static const u32 {name}[{len(list_)}] __attribute__((aligned(16))) = {{{",".join(hex(w) for w in list_)}}};\n')
        for name, at in made.names.items():
            if name[0].isupper():
                f.write(f'#define RSP_{name} {hex(at)}\n')
    print(f'{sys.argv[1]}: {len(made.code)} of 1024 instructions, {len(made.data)} of 4096 bytes of data, {now} instead of {was} clocks')
