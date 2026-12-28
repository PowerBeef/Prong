// Optional: keeps Prong working without a connection, once it has been opened from a web address.
// The stored copy answers at once, whatever the network is doing. Behind it the page is fetched again, and a newer
// one is there the next time.
const Cache = 'prong-1',
  home = new URL(new URL(self.location).searchParams.get('page') || './', self.registration.scope),
  Patience = 20000;
const keep = page =>
  caches.open(Cache).then(c => c.put(home.href, new Response(page, { headers: { 'content-type': 'text/html; charset=utf-8' } })));
async function latest() {
  // all of the page, or an error once nothing has arrived for 20 seconds
  const stop = new AbortController();
  let timer;
  const wait = () => {
    clearTimeout(timer);
    timer = setTimeout(() => stop.abort(), Patience);
  };
  try {
    wait();
    const r = await fetch(home.href, { cache: 'no-cache', signal: stop.signal });
    if (!r.ok) throw new Error('status ' + r.status);
    const reader = r.body.getReader(),
      parts = [];
    let size = 0;
    for (;;) {
      wait();
      const { done, value } = await reader.read();
      if (done) break;
      parts.push(value);
      size += value.length;
    }
    const page = new Uint8Array(size);
    let at = 0;
    for (const p of parts) {
      page.set(p, at);
      at += p.length;
    }
    return page;
  } finally {
    clearTimeout(timer);
  }
}
async function refresh(shown, client) {
  // "shown" is what the player sees now
  const page = await latest(),
    old = new Uint8Array(await shown);
  if (page.length == old.length && page.every((b, i) => b == old[i])) return;
  await keep(page);
  const one = client && (await self.clients.get(client));
  for (const c of one ? [one] : await self.clients.matchAll({ type: 'window' })) c.postMessage('newer');
}
self.addEventListener('install', e => {
  e.waitUntil(
    latest()
      .then(keep)
      .then(() => self.skipWaiting())
  );
});
// The page asks for the newest version, and says which one it is.
self.addEventListener('message', e => {
  if (!e.data?.refresh) return;
  const answer = refreshed => e.source.postMessage({ refreshed });
  e.waitUntil(
    latest().then(
      async page => {
        await keep(page);
        answer(new TextDecoder().decode(page).includes(`"page": "${e.data.refresh}"`) ? 'same' : 'newer');
      },
      () => answer('failed')
    )
  );
});
self.addEventListener('activate', e => {
  e.waitUntil(
    caches
      .keys()
      .then(k => Promise.all(k.filter(n => n != Cache).map(n => caches.delete(n))))
      .then(() => self.clients.claim())
  );
});
self.addEventListener('fetch', e => {
  const u = new URL(e.request.url);
  if (
    e.request.mode != 'navigate' ||
    u.origin != home.origin ||
    (u.pathname != home.pathname && u.pathname != home.pathname + 'index.html')
  )
    return;
  let told;
  e.waitUntil(new Promise(done => (told = done)));
  e.respondWith(
    caches
      .match(home.href)
      .catch(() => null)
      .then(kept => {
        if (!kept) {
          told();
          return fetch(e.request);
        }
        told(refresh(kept.clone().arrayBuffer(), e.resultingClientId).catch(() => {}));
        return kept;
      })
  );
});
