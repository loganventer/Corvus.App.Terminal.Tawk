import dns from 'node:dns/promises';
import net from 'node:net';

// Fetching a page for a link preview happens only when the user turned
// link previews on, and only for links they send. The limits keep a slow
// or huge page from holding the send, and addresses on this machine or its
// local network are refused, so a link cannot make tawk probe them.
const TIMEOUT_MS = 10000;
const PAGE_LIMIT = 1 << 20;
const IMAGE_LIMIT = 2 << 20;
const THUMB_SIDE = 192;
const MIN_SIDE = 48;

/** The meta tags a page names its picture in, best first. */
const IMAGE_PROPERTIES = ['og:image:secure_url', 'og:image', 'og:image:url', 'twitter:image', 'twitter:image:src'];
/** The link relations a page names its icon in, best first. */
const ICON_RELS = ['apple-touch-icon', 'apple-touch-icon-precomposed', 'icon', 'shortcut icon'];
/** Backgrounds a site tile is drawn on; the site's name picks one. */
const TILE_PALETTE = ['#1F6FB2', '#2E8B57', '#8E44AD', '#C0392B', '#D35400', '#16A085', '#34495E', '#B03A7A'];

function isPublic(address) {
    if (net.isIPv4(address)) {
        const [a, b] = address.split('.').map(Number);
        return !(a === 0 || a === 10 || a === 127 || (a === 169 && b === 254) || (a === 172 && b >= 16 && b <= 31)
                 || (a === 192 && b === 168) || (a === 100 && b >= 64 && b <= 127) || a >= 224);
    }
    const v6 = address.toLowerCase();
    return !(v6 === '::' || v6 === '::1' || v6.startsWith('fe80') || v6.startsWith('fc') || v6.startsWith('fd')
             || v6.startsWith('ff') || v6.startsWith('::ffff:'));
}

async function checkHost(url) {
    if (url.protocol !== 'https:') throw new Error('only https');
    const addresses = await dns.lookup(url.hostname, { all: true });
    if (!addresses.length || !addresses.every((a) => isPublic(a.address))) throw new Error('not a public address');
}

/** GETs an https URL (following up to three https redirects) and returns at most `limit` bytes. */
async function fetchLimited(target, limit, signal) {
    let url = new URL(target);
    for (let hop = 0; hop < 4; hop++) {
        await checkHost(url);
        const response = await fetch(url, { redirect: 'manual', signal, headers: { 'user-agent': 'Mozilla/5.0 (compatible; tawk link preview)' } });
        if (response.status >= 300 && response.status < 400 && response.headers.get('location')) {
            url = new URL(response.headers.get('location'), url);
            continue;
        }
        if (!response.ok || !response.body) throw new Error(`status ${response.status}`);
        const chunks = [];
        let size = 0;
        for await (const chunk of response.body) {
            size += chunk.length;
            if (size > limit) break;
            chunks.push(chunk);
        }
        return { data: Buffer.concat(chunks), type: response.headers.get('content-type') ?? '', url };
    }
    throw new Error('too many redirects');
}

const decode = (s) => s.replace(/&amp;/g, '&').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&#39;/g, "'");
const clip = (s, n) => [...s.replace(/\s+/g, ' ').trim()].slice(0, n).join('');

/** The icons a page links to, in the order of ICON_RELS. */
export function pageIcons(page) {
    const byRel = {};
    for (const tag of page.match(/<link\s[^>]*>/gis)?.slice(0, 200) ?? []) {
        const rel = tag.match(/rel\s*=\s*["']([^"']+)["']/i)?.[1]?.toLowerCase().split(/\s+/).join(' ');
        const href = tag.match(/href\s*=\s*["']([^"']+)["']/i)?.[1];
        if (rel && href && !(rel in byRel)) byRel[rel] = decode(href.trim());
    }
    return ICON_RELS.map((rel) => byRel[rel]).filter(Boolean);
}

/** The title, description and pictures a page offers (preview images first, then icons), with the title and description meta as fallbacks. */
export function parseOpenGraph(page) {
    const values = {};
    for (const tag of page.match(/<meta\s[^>]*>/gis)?.slice(0, 200) ?? []) {
        const key = tag.match(/(?:property|name)\s*=\s*["']([^"']+)["']/i)?.[1]?.toLowerCase();
        const content = tag.match(/content\s*=\s*["']([^"']*)["']/i)?.[1];
        if (key && content !== undefined && !(key in values)) values[key] = decode(content.trim());
    }
    const title = values['og:title'] || values['twitter:title'] || decode(page.match(/<title[^>]*>(.*?)<\/title>/is)?.[1] ?? '');
    const description = values['og:description'] || values.description || '';
    const images = [...IMAGE_PROPERTIES.map((key) => values[key]).filter(Boolean), ...pageIcons(page)];
    return { title: clip(title, 200), description: clip(description, 400), images };
}

/** The link's host without a leading www. */
export function siteName(url) {
    return url.hostname.toLowerCase().replace(/^www\./, '');
}

/** The first letter or digit of the site's name, upper case. */
export function tileInitial(name) {
    return name.match(/[\p{L}\p{N}]/u)?.[0]?.toUpperCase() ?? '#';
}

/** The site's tile colour, picked from the palette by an FNV-1a hash of its name. */
export function tileColour(name) {
    let h = 0x811c9dc5;
    for (const byte of Buffer.from(name)) h = Math.imul(h ^ byte, 0x01000193) >>> 0;
    return TILE_PALETTE[h % TILE_PALETTE.length];
}

/** The thumbnail a link gets when its page offers no picture: the site's first letter in white on a colour of its own. */
async function siteTile(name) {
    const side = THUMB_SIDE;
    const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="${side}" height="${side}">`
        + `<rect width="100%" height="100%" fill="${tileColour(name)}"/>`
        + `<text x="50%" y="50%" dy="0.35em" text-anchor="middle" font-family="sans-serif" font-weight="bold" font-size="${Math.round(side * 0.55)}" fill="#FFFFFF">${tileInitial(name).replace(/[<>&]/g, '#')}</text></svg>`;
    try {
        const { default: sharp } = await import('sharp');
        return await sharp(Buffer.from(svg)).jpeg({ quality: 80 }).toBuffer();
    } catch {
        return undefined;
    }
}

/** A small JPEG of the middle square of an image, when sharp is installed. */
async function thumbnail(data) {
    try {
        const { default: sharp } = await import('sharp');
        const meta = await sharp(data).metadata();
        if (Math.min(meta.width ?? 0, meta.height ?? 0) < MIN_SIDE) return undefined;
        const out = await sharp(data).resize(THUMB_SIDE, THUMB_SIDE, { fit: 'cover' }).jpeg({ quality: 70 }).toBuffer();
        return out.length <= 60 * 1024 ? out : undefined;
    } catch {
        return undefined;
    }
}

/** The thumbnail of the first picture in the list that loads, decodes and is big enough to show. */
async function firstThumb(pageUrl, images, signal) {
    const tried = new Set();
    for (const image of images) {
        let ref;
        try { ref = new URL(image, pageUrl); } catch { continue; }
        if (ref.protocol !== 'https:' || tried.has(ref.href)) continue;
        tried.add(ref.href);
        try {
            const thumb = await thumbnail((await fetchLimited(ref.href, IMAGE_LIMIT, signal)).data);
            if (thumb) return thumb;
        } catch { /* try the next picture */ }
        if (signal.aborted) return undefined;
    }
    return undefined;
}

/**
 * Baileys' linkPreview for an https link, or null when the link is not one.
 * Every preview has a title and a thumbnail: when the page cannot be read,
 * says nothing about itself or offers no picture that decodes, the site's
 * name and a drawn tile stand in.
 */
export async function fetchLinkPreview(link) {
    let url;
    try { url = new URL(link); } catch { return null; }
    if (url.protocol !== 'https:' || !url.hostname) return null;
    const signal = AbortSignal.timeout(2 * TIMEOUT_MS);
    let og = { title: '', description: '', images: [] };
    let pageUrl = url;
    try {
        const page = await fetchLimited(link, PAGE_LIMIT, signal);
        if (/html/i.test(page.type)) {
            og = parseOpenGraph(page.data.toString('utf8'));
            pageUrl = page.url;
        }
    } catch { /* the site's name and tile stand in */ }
    const name = siteName(url);
    const preview = { 'canonical-url': link, 'matched-text': link, title: og.title || name, description: og.description };
    preview.jpegThumbnail = await firstThumb(pageUrl, [...og.images, '/apple-touch-icon.png'], signal) ?? await siteTile(name);
    return preview;
}
