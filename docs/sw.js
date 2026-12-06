/* Service worker of the T-Echo configurator: keeps the page usable offline
 * (installed as an app on Android or a PC).
 *
 * - Files of this site (page, icons, fonts): network first, so an update of
 *   the page arrives as soon as there is internet; the cached copy when
 *   offline or when the network does not answer within 4 s.
 * - Everything else (GitHub API, firmware downloads) goes to the network.
 */
const CACHE = 't-echo-configurator-v3';
const FILES = ['./', './index.html', './manifest.webmanifest', './icon-192.png', './icon-512.png', './icon-maskable-512.png',
	'./fonts/inter-latin.woff2', './fonts/inter-latin-ext.woff2',
	'./fonts/space-grotesk-latin.woff2', './fonts/space-grotesk-latin-ext.woff2'];
const TIMEOUT_MS = 4000;

self.addEventListener('install', e => {
	e.waitUntil((async () => {
		const cache = await caches.open(CACHE);
		await cache.addAll(FILES);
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

self.addEventListener('fetch', e => {
	const req = e.request;
	if (req.method !== 'GET') return;
	const url = new URL(req.url);
	if (url.origin === self.location.origin) {
		e.respondWith(networkFirst(req));
	}
});
