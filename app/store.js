// ---- storage: cartridges, saves, save states and settings live in this browser ----
const Store = {
  open() {
    return (this.db ??= new Promise((done, fail) => {
      const r = indexedDB.open('prong', 1);
      r.onupgradeneeded = () => {
        for (const name of ['games', 'roms', 'saves', 'states', 'kv']) r.result.createObjectStore(name);
      };
      r.onsuccess = () => {
        r.result.onclose = () => {
          this.db = null;
        };
        this.worked = true;
        done(r.result);
      };
      r.onerror = () => fail(r.error);
    }).catch(error => {
      this.db = null;
      if (!this.worked) this.memory ??= {};
      throw error;
    }));
  },
  async once(store, mode, work) {
    const db = await this.open();
    return new Promise((done, fail) => {
      const tx = db.transaction(store, mode),
        q = work(tx.objectStore(store));
      tx.oncomplete = () => done(q?.result);
      tx.onerror = tx.onabort = () => fail(tx.error || new Error('Storage is full.'));
    });
  },
  async run(store, mode, work) {
    try {
      try {
        return await this.once(store, mode, work);
      } catch (error) {
        if (this.memory || isFull(error)) throw error;
        this.db?.then(
          d => d.close(),
          () => {}
        );
        this.db = null;
        return await this.once(store, mode, work);
      } // iPhones can drop the connection while the page sleeps
    } catch (error) {
      // private windows without storage still work, until the page closes
      if (!this.memory) throw error;
      const m = ((this.memory ??= {})[store] ??= new Map()),
        fake = {
          get: k => ({ result: m.get(k) }),
          put: (v, k) => (m.set(k, v), {}),
          delete: k => (m.delete(k), {}),
          getAll: () => ({ result: [...m.values()] }),
          getAllKeys: () => ({ result: [...m.keys()] }),
        };
      return work(fake)?.result;
    }
  },
  get(store, key) {
    return this.run(store, 'readonly', s => s.get(key));
  },
  put(store, key, value) {
    return this.run(store, 'readwrite', s => s.put(value, key));
  },
  remove(store, key) {
    return this.run(store, 'readwrite', s => s.delete(key));
  },
  all(store) {
    return this.run(store, 'readonly', s => s.getAll());
  },
  keys(store) {
    return this.run(store, 'readonly', s => s.getAllKeys());
  },
  // Puts the automatic moment of a game away. "aside" first moves the one that is there to a second place. Both or neither.
  async moment(id, value, aside) {
    const auto = id + ':auto',
      put = s => {
        s.put(value, auto);
      };
    if (aside)
      try {
        return await this.run('states', 'readwrite', s => {
          const old = s.get(auto),
            go = () => {
              if (old.result) s.put(old.result, id + ':earlier');
              put(s);
            };
          if (old.readyState) old.onsuccess = go;
          else go();
        });
      } catch (error) {
        console.warn('one moment only', error);
      } // no room for two, or the old one can't be read: then the newest alone
    return this.run('states', 'readwrite', put);
  },
};
const isFull = error => /quota|\bfull\b|no space/i.test(`${error?.name} ${error?.message}`);

const settings = {
  shell: 'charcoal',
  dark: false,
  filter: 'sharp',
  trim: true,
  aspect: '4:3',
  volume: 1,
  expansion: true,
  touch: 'auto',
  size: 1,
  fade: 0.75,
  haptics: true,
  fixedStick: false,
  name: '',
  delay: 'auto',
  relay: '',
  pads: {},
  keys: {},
  layout: {},
  seen: {},
  async load() {
    try {
      Object.assign(this, await Store.get('kv', 'settings'));
    } catch {}
  },
  save() {
    const copy = {};
    for (const [k, v] of Object.entries(this)) if (typeof v != 'function') copy[k] = v;
    return Store.put('kv', 'settings', structuredClone(copy)).catch(() => {});
  },
};

// ---- bytes ----
// Everything here works on plain memory. Safari on iPhone can fail to read back a Blob that a page has just made
// ("The I/O read operation failed"), so none are used to hold or convert data.
const joined = (parts, n) => {
  const all = new Uint8Array(n);
  let at = 0;
  for (const p of parts) {
    const b = p instanceof Uint8Array ? p : new Uint8Array(p);
    all.set(b, at);
    at += b.length;
  }
  return all;
};
async function through(data, stream) {
  const w = stream.writable.getWriter(),
    r = stream.readable.getReader(),
    parts = [];
  let n = 0;
  const feed = (async () => {
    for (let i = 0; i < data.length; i += 262144) await w.write(data.slice(i, i + 262144));
    await w.close();
  })();
  feed.catch(() => {});
  for (;;) {
    const { done, value } = await r.read();
    if (done) break;
    parts.push(value);
    n += value.length;
  }
  await feed;
  return joined(parts, n);
}
const wait4 = ms => new Promise(r => setTimeout(r, ms));
// A picked file may still be on its way from an online drive, so it gets several tries, in several ways.
async function bytesOf(file) {
  const viaReader = () =>
    new Promise((done, fail) => {
      const r = new FileReader();
      r.onload = () => done(r.result);
      r.onerror = () => fail(r.error);
      r.readAsArrayBuffer(file);
    });
  const inPieces = async () => {
      const parts = [];
      for (let i = 0; i < file.size; i += 1048576) {
        let left = 3;
        for (;;) {
          try {
            parts.push(await file.slice(i, i + 1048576).arrayBuffer());
            break;
          } catch (error) {
            if (!--left) throw error;
            await wait4(250);
          }
        }
      }
      return joined(parts, file.size);
    },
    tried = [];
  for (const [name, wait, way] of [
    ['read', 0, () => file.arrayBuffer()],
    ['again', 500, () => file.arrayBuffer()],
    ['reader', 300, viaReader],
    ['pieces', 700, inPieces],
  ]) {
    await wait4(wait);
    try {
      const b = new Uint8Array(await way());
      if (b.length && b.length == file.size) return b;
      tried.push(`${name}: ${b.length} of ${file.size} bytes`);
    } catch (error) {
      tried.push(`${name}: ${error?.name || error}`);
    }
  }
  throw Object.assign(new Error(`Your device didn't hand over ${file.name}.`), { file, tried });
}

// ---- cartridge files ----
const Cart = {
  // .z64 is the cartridge's own byte order; .v64 and .n64 are swapped dumps of the same data
  normalise(bytes) {
    const magic = (bytes[0] << 24) | (bytes[1] << 16) | (bytes[2] << 8) | bytes[3];
    if (magic >>> 0 == 0x37804012)
      for (let i = 0; i + 1 < bytes.length; i += 2) {
        const t = bytes[i];
        bytes[i] = bytes[i + 1];
        bytes[i + 1] = t;
      }
    else if (magic >>> 0 == 0x40123780)
      for (let i = 0; i + 3 < bytes.length; i += 4) {
        const a = bytes[i],
          b = bytes[i + 1];
        bytes[i] = bytes[i + 3];
        bytes[i + 1] = bytes[i + 2];
        bytes[i + 2] = b;
        bytes[i + 3] = a;
      }
    else if (magic >>> 0 != 0x80371240 && bytes[0] != 0x80) return null;
    return bytes;
  },
  async unzip(bytes) {
    const d = new DataView(bytes.buffer),
      out = [];
    let e = d.byteLength - 22;
    while (e >= 0 && d.getUint32(e, true) != 0x06054b50) e--;
    if (e < 0) throw new Error('This zip file is damaged.');
    let p = d.getUint32(e + 16, true);
    for (let n = d.getUint16(e + 10, true); n--;) {
      const method = d.getUint16(p + 10, true),
        packed = d.getUint32(p + 20, true),
        nameLength = d.getUint16(p + 28, true),
        name = new TextDecoder().decode(new Uint8Array(d.buffer, p + 46, nameLength)),
        at = d.getUint32(p + 42, true);
      p += 46 + nameLength + d.getUint16(p + 30, true) + d.getUint16(p + 32, true);
      if (!/\.(z64|n64|v64|rom|bin)$/i.test(name)) continue;
      const start = at + 30 + d.getUint16(at + 26, true) + d.getUint16(at + 28, true),
        part = new Uint8Array(d.buffer, start, packed);
      if (method != 0 && method != 8) throw new Error(`${name} uses a kind of compression this app can't open.`);
      out.push({ name: name.split('/').pop(), bytes: method ? await through(part, new DecompressionStream('deflate-raw')) : part.slice() });
    }
    return out;
  },
  async id(bytes) {
    if (crypto.subtle)
      return [...new Uint8Array(await crypto.subtle.digest('SHA-1', bytes))].map(b => b.toString(16).padStart(2, '0')).join('');
    let h = 2166136261;
    for (const b of bytes) h = Math.imul(h ^ b, 16777619);
    return 'f' + (h >>> 0).toString(16) + bytes.length.toString(16);
  },
  nameFrom(file, header) {
    // "Legend_of_Zelda__The_-_Majora_s_Mask__USA_.z64" -> "The Legend of Zelda - Majora's Mask"
    let n = file.replace(/\.\w+$/, '').replace(/\s*[\[(][^\])]*[\])]/g, '');
    if (n.includes('_')) n = n.replace(/(\w)_s(?=_|$)/g, "$1's").replace(/_/g, ' ');
    if (!/\s/.test(n)) n = n.replace(/-/g, ' ');
    n = n
      .replace(/\s{2,}(U|E|J|USA|Europe|Japan|World)\b.*$/, '')
      .replace(/\s(USA|Europe|Japan|World)(\s+Rev\s*\w+)?\s*$/i, '')
      .replace(/\s+Rev\s*[\dA-C]$/i, '')
      .replace(/^(.+?)(?:,\s*|\s{2,})(The|A|An)\b/, '$2 $1');
    return n.replace(/\s+/g, ' ').trim() || header || 'Untitled cartridge';
  },
  async add(file) {
    if (file.size > 67108864 * 4) throw new Error(`${file.name} is larger than any cartridge.`);
    const all = await bytesOf(file),
      files = /\.zip$/i.test(file.name) ? await this.unzip(all) : [{ name: file.name, bytes: all }],
      added = [];
    if (!files.length) throw new Error(`There is no cartridge file in ${file.name}.`);
    for (const { name, bytes: raw } of files) {
      if (raw.length > 67108864 + 4096) throw new Error(`${name} is larger than any cartridge.`);
      const bytes = this.normalise(raw);
      if (!bytes || bytes.length < 0x1000)
        throw new Error(`${name} is not a Nintendo 64 cartridge file. Use a .z64, .n64 or .v64 file, or a zip of one.`);
      const id = await this.id(bytes),
        old = await Store.get('games', id),
        header = String.fromCharCode(...bytes.subarray(0x20, 0x34))
          .replace(/[^\x20-\x7e]/g, '')
          .trim();
      const game = old || { id, name: this.nameFrom(name, header), title: header, size: bytes.length, added: Date.now(), played: 0 };
      await Store.put('roms', id, bytes);
      await Store.put('games', id, game);
      added.push(game);
    }
    navigator.storage?.persist?.().catch(() => {});
    return added;
  },
  async rom(id) {
    // earlier versions kept a Blob
    const kept = await Store.get('roms', id);
    if (!kept) throw new Error('The cartridge file is missing. Add it again.');
    if (!(kept instanceof Blob)) return kept.buffer;
    const bytes = await bytesOf(new File([kept], 'the cartridge')).catch(() => {
      throw new Error("The stored copy of this cartridge can't be read. Add its file again; the saves are still here.");
    });
    Store.put('roms', id, bytes).catch(() => {});
    return bytes.buffer;
  },
};
