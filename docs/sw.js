// Optional: keeps Prong working without a connection, once it has been opened from a web address.
const Cache = 'prong-1', page = new URL(self.location).searchParams.get('page') || './';
self.addEventListener('install', e => { e.waitUntil(caches.open(Cache).then(c => c.add(page)).then(() => self.skipWaiting())); });
self.addEventListener('activate', e => { e.waitUntil(caches.keys().then(k => Promise.all(k.filter(n => n != Cache).map(n => caches.delete(n)))).then(() => self.clients.claim())); });
self.addEventListener('fetch', e => {
  if (e.request.mode != 'navigate') return;
  e.respondWith(fetch(e.request).then(r => { if (r.ok) { const copy = r.clone(); caches.open(Cache).then(c => c.put(page, copy)); } return r; }).catch(() => caches.match(page)));
});
