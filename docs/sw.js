/* Service worker of the T-Echo configurator: keeps the page usable offline
 * (installed as an app on Android or a PC).
 *
 * - Files of this site: network first, so an update of the page arrives as
 *   soon as there is internet; the cached copy when offline or when the
 *   network does not answer within 4 s.
 * - Google Fonts: cached copy first (the page falls back to the system font
 *   if they are missing).
 * - Everything else (GitHub API, firmware downloads) goes to the network.
 */
const CACHE = 't-echo-configurator-v1';
const FILES = ['./', './index.html', './manifest.webmanifest', './icon-192.png', './icon-512.png'];
const FONT_CSS = 'https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600&family=Space+Grotesk:wght@500;600&display=swap';
const TIMEOUT_MS = 4000;

async function cacheFonts(cache) {
	try {
		const r = await fetch(FONT_CSS);
		if (!r.ok) return;
		const css = await r.clone().text();
		await cache.put(FONT_CSS, r);
		const urls = [...css.matchAll(/url\((https:\/\/fonts\.gstatic\.com\/[^)\s]+)\)/g)].map(m => m[1]);
		await Promise.all([...new Set(urls)].map(u =>
			fetch(u).then(res => (res.ok ? cache.put(u, res) : null)).catch(() => null)));
	} catch (e) {
		// fonts are optional
	}
}

self.addEventListener('install', e => {
	e.waitUntil((async () => {
		const cache = await caches.open(CACHE);
		await cache.addAll(FILES);
		await cacheFonts(cache);
		await self.skipWaiting();
	})());
});

self.addEventListener('activate', e => {
	e.waitUntil((async () => {
		for (const k of await caches.keys()) {
			if (k !== CACHE) await caches.delete(k);
		}
		await self.clients.claim();
	})());
});

function withTimeout(promise, ms) {
	return new Promise((resolve, reject) => {
		const t = setTimeout(() => reject(new Error('timeout')), ms);
		promise.then(v => { clearTimeout(t); resolve(v); }, err => { clearTimeout(t); reject(err); });
	});
}

async function networkFirst(req) {
	const cache = await caches.open(CACHE);
	const net = fetch(req).then(res => {
		if (res.ok) cache.put(req, res.clone());
		return res;
	});
	net.catch(() => {});
	try {
		return await withTimeout(net, TIMEOUT_MS);
	} catch (err) {
		const hit = (await cache.match(req, { ignoreSearch: true })) ||
			(req.mode === 'navigate' ? ((await cache.match('./')) || (await cache.match('./index.html'))) : undefined);
		return hit || net; // no copy: wait for the network, or fail as without this worker
	}
}

async function cacheFirst(req) {
	const cache = await caches.open(CACHE);
	const hit = await cache.match(req, { ignoreVary: true });
	if (hit) return hit;
	const res = await fetch(req);
	if (res.ok || res.type === 'opaque') cache.put(req, res.clone());
	return res;
}

self.addEventListener('fetch', e => {
	const req = e.request;
	if (req.method !== 'GET') return;
	const url = new URL(req.url);
	if (url.origin === self.location.origin) {
		e.respondWith(networkFirst(req));
	} else if (url.hostname === 'fonts.googleapis.com' || url.hostname === 'fonts.gstatic.com') {
		e.respondWith(cacheFirst(req));
	}
});
