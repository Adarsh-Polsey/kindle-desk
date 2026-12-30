// Turns a web page, Markdown or plain text into a small EPUB for KOReader. Only what a book needs is
// kept: scripts, forms, styles and everything else on a page are left behind.
import { Readability } from '@mozilla/readability'
import { strToU8, zipSync } from 'fflate'
import { parseHTML } from 'linkedom'
import { marked } from 'marked'
import { execFile } from 'node:child_process'
import crypto from 'node:crypto'
import dns from 'node:dns'
import fs from 'node:fs'
import http from 'node:http'
import https from 'node:https'
import net from 'node:net'
import os from 'node:os'
import path from 'node:path'
import { pipeline } from 'node:stream'
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads'
import zlib from 'node:zlib'

const MAX_PAGE = 10 << 20
const MAX_PICTURE = 15 << 20
const MAX_PICTURES = 40
const KEEP = new Set('p h1 h2 h3 h4 h5 h6 ul ol li dl dt dd blockquote pre code em strong b i u s sub sup a br hr table thead tbody tr th td figure figcaption'.split(' '))
const EMPTY = new Set(['br', 'hr', 'img'])
const DROP = new Set('script style noscript template iframe object embed form button input select textarea svg canvas video audio nav'.split(' '))
export const AS_IT_IS = ['.epub', '.pdf', '.txt', '.html', '.htm', '.fb2', '.mobi', '.azw3', '.prc', '.djvu', '.cbz', '.docx', '.rtf', '.png', '.jpg', '.jpeg']

const refuse = (why) => {
    throw Object.assign(new Error(why), { refused: true })
}
const xml = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]).replace(/[\u0000-\u0008\u000b\u000c\u000e-\u001f\ufffe\uffff]/g, '')

/** A name the Kindle's drive takes (src/files.c checks it again). */
export function fileName(title, ext) {
    const s = title.normalize('NFKD').replace(/[\u2018\u2019]/g, "'").replace(/[\u2013\u2014]/g, '-').replace(/[^\x20-\x7e]/g, '').replace(/[\\/:*?"<>|]/g, ' ')
    return (s.replace(/\s+/g, ' ').replace(/^[ .]+/, '').slice(0, 80).replace(/[ .]+$/, '') || 'Untitled') + ext
}

// This Mac, its network, and what is no address of a website.
const NEAR = new net.BlockList()
for (const [ip, bits] of [['0.0.0.0', 8], ['10.0.0.0', 8], ['100.64.0.0', 10], ['127.0.0.0', 8], ['169.254.0.0', 16], ['172.16.0.0', 12], ['192.168.0.0', 16], ['224.0.0.0', 3]]) NEAR.addSubnet(ip, bits, 'ipv4')
for (const [ip, bits] of [['::', 127], ['fc00::', 7], ['fe80::', 10], ['ff00::', 8]]) NEAR.addSubnet(ip, bits, 'ipv6')
export const isNear = (ip) => NEAR.check(ip, net.isIPv6(ip) ? 'ipv6' : 'ipv4')

/** Looks a name up, and refuses one that leads to our own network. The connection goes to the very address that was checked. */
function farOnly(host, options, done) {
    dns.lookup(host, options, (e, found, family) => {
        const near = !e && [found].flat().some((a) => isNear(a.address ?? a))
        near ? done(Object.assign(new Error('it leads into your own network'), { refused: true })) : done(e, found, family)
    })
}

function ask(url, type, near) {
    return new Promise((resolve, reject) => {
        const literal = url.hostname.replace(/^\[|\]$/g, '')
        if (!/^https?:$/.test(url.protocol) || (!near && net.isIP(literal) && isNear(literal))) return reject(Object.assign(new Error('it leads into your own network'), { refused: true }))
        const get = url.protocol === 'https:' ? https.get : http.get
        get(url, {
            signal: AbortSignal.timeout(20_000), ...(!near && { lookup: farOnly }),
            headers: { 'User-Agent': 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15', Accept: type, 'Accept-Language': 'en', 'Accept-Encoding': 'gzip, br' },
        }, resolve).on('error', reject)
    })
}

/**
 * Fetches a page or a picture. A page is written by a stranger, who may name any address in it or send us on
 * to one, so only `near`, an address that was typed and is on our own network, may lead there.
 */
export async function get(address, max, type, near) {
    try {
        let url = new URL(address)
        for (let hop = 0; hop < 8; hop++) {
            const r = await ask(url, type, near)
            if ([301, 302, 303, 307, 308].includes(r.statusCode) && r.headers.location) {
                r.destroy()
                url = new URL(Buffer.from(r.headers.location, 'latin1').toString(), url) // some send é as it is
                continue
            }
            if (r.statusCode < 200 || r.statusCode > 299) {
                r.destroy()
                refuse(`the page answered ${r.statusCode}`)
            }
            const open = { gzip: zlib.createGunzip, br: zlib.createBrotliDecompress }[r.headers['content-encoding']]
            const body = open ? pipeline(r, open(), () => {}) : r
            const parts = []
            let size = 0
            for await (const part of body) {
                if ((size += part.length) > max) refuse('it is too big')
                parts.push(part)
            }
            return { bytes: Buffer.concat(parts), url: url.href, type: r.headers['content-type'] ?? '' }
        }
        refuse('the page only sends us on')
    } catch (e) {
        throw e.refused ? e : Object.assign(new Error(`the page did not answer (${e.code ?? e.name})`), { refused: true })
    }
}

const SIPS = '/usr/bin/sips'
const MAX_PIXELS = 40e6 // a small file can unfold to many gigabytes

/** Any picture macOS can open, as a JPEG that leaves room for text on the page. Null when it cannot. */
export async function picture(bytes, signal) {
    let dir
    const sips = (...args) => new Promise((ok, no) => execFile(SIPS, args, { timeout: 15_000, signal }, (e, out) => (e ? no(e) : ok(out))))
    try {
        dir = fs.mkdtempSync(path.join(os.tmpdir(), 'kread-'))
        const [from, to] = ['in', 'out.jpg'].map((f) => path.join(dir, f))
        fs.writeFileSync(from, bytes)
        const [w, h] = [...(await sips('-g', 'pixelWidth', '-g', 'pixelHeight', from)).matchAll(/pixel\w+: (\d+)/g)].map((m) => Number(m[1]))
        if (!(w * h > 0 && w * h <= MAX_PIXELS)) return null
        await sips('-s', 'format', 'jpeg', '-s', 'formatOptions', '75', '-Z', '520', from, '--out', to)
        return fs.readFileSync(to)
    } catch {
        return null
    } finally {
        if (dir) fs.rmSync(dir, { recursive: true, force: true })
    }
}

/** Does `work` for each of them, `most` at a time. */
async function each(items, most, work) {
    const left = [...items.entries()]
    await Promise.all(Array.from({ length: most }, async () => {
        for (let next; (next = left.shift()); ) await work(next[1], next[0])
    }))
}

function source(img) {
    const set = img.getAttribute('srcset') || img.getAttribute('data-srcset')
    const largest = set?.split(/,\s+/).map((s) => s.trim().split(/\s+/)).sort((a, b) => parseFloat(b[1] ?? 0) - parseFloat(a[1] ?? 0))[0]?.[0]
    const src = img.getAttribute('src')
    return (!src || src.startsWith('data:') ? img.getAttribute('data-src') || largest : src) || largest
}

/** Walks a page and writes clean XHTML. Pictures are only noted, and fetched afterwards. */
function clean(root, base) {
    const pictures = []
    const heads = []
    const walk = (node) => {
        if (node.nodeType === 3) return xml(node.textContent)
        if (node.nodeType !== 1) return ''
        const tag = node.localName.toLowerCase()
        if (DROP.has(tag)) return ''
        if (tag === 'img') {
            const src = source(node)
            if (!src || pictures.length >= MAX_PICTURES) return ''
            try {
                pictures.push(src.startsWith('data:') ? src : new URL(src, base).href)
            } catch {
                return ''
            }
            return `<img src="img/${pictures.length}.jpg" alt="${xml(node.getAttribute('alt') ?? '')}"/>`
        }
        const inner = [...node.childNodes].map(walk).join('')
        if (!KEEP.has(tag)) return inner
        if (EMPTY.has(tag)) return `<${tag}/>`
        let more = ''
        if (tag === 'a') {
            const href = node.getAttribute('href')
            if (!/^https?:/.test(href ?? '')) return inner
            more = ` href="${xml(href)}"`
        } else if (/^h[1-3]$/.test(tag) && node.textContent.trim()) {
            heads.push({ id: `h${heads.length + 1}`, text: node.textContent.replace(/\s+/g, ' ').trim() })
            more = ` id="${heads.at(-1).id}"`
        } else if (!inner.trim() && tag !== 'td' && tag !== 'th') {
            return ''
        }
        return `<${tag}${more}>${inner}</${tag}>`
    }
    return { body: [...root.childNodes].map(walk).join(''), pictures, heads }
}

async function epub({ title, by, root, base, near }) {
    const { body, pictures, heads } = clean(root, base)
    if (!body.replace(/<[^>]*>/g, '').trim() && !pictures.length) refuse('there is nothing to read in it')
    const files = {}
    await each(pictures, 4, async (src, i) => {
        try {
            const bytes = src.startsWith('data:') ? Buffer.from(src.slice(src.indexOf(',') + 1), /;base64,/.test(src.slice(0, 80)) ? 'base64' : 'utf8') : (await get(src, MAX_PICTURE, 'image/*', near)).bytes
            const jpg = await toJpeg(bytes)
            if (jpg) files[`img/${i + 1}.jpg`] = jpg
        } catch {} // a picture that is gone must not lose the text
    })
    const text = body.replace(/<img src="(img\/\d+\.jpg)"[^>]*\/>/g, (tag, src) => (files[src] ? tag : ''))
    const page = (inner, more = '') => `<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE html>\n<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><head><title>${xml(title)}</title><link rel="stylesheet" href="style.css"/>${more}</head><body>${inner}</body></html>`
    const id = crypto.createHash('sha256').update(title + text).digest('hex').slice(0, 32)
    const contents = [{ id: 'top', text: title }, ...heads.filter((h) => h.text !== title)]
    const zip = {
        mimetype: [strToU8('application/epub+zip'), { level: 0 }], // first and not packed, as EPUB asks
        'META-INF/container.xml': strToU8('<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="book/book.opf" media-type="application/oebps-package+xml"/></rootfiles></container>'),
        'book/book.opf': strToU8(`<?xml version="1.0" encoding="utf-8"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="id">kindle-desk-${id}</dc:identifier><dc:title>${xml(title)}</dc:title><dc:language>en</dc:language>${by ? `<dc:creator>${xml(by)}</dc:creator>` : ''}<meta property="dcterms:modified">${new Date().toISOString().slice(0, 19)}Z</meta></metadata><manifest><item id="text" href="text.xhtml" media-type="application/xhtml+xml"/><item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/><item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/><item id="css" href="style.css" media-type="text/css"/>${Object.keys(files).map((f, i) => `<item id="p${i}" href="${f}" media-type="image/jpeg"/>`).join('')}</manifest><spine toc="ncx"><itemref idref="text"/></spine></package>`),
        'book/nav.xhtml': strToU8(page(`<nav epub:type="toc"><ol>${contents.map((c) => `<li><a href="text.xhtml#${c.id}">${xml(c.text)}</a></li>`).join('')}</ol></nav>`)),
        'book/toc.ncx': strToU8(`<?xml version="1.0" encoding="utf-8"?><ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1"><head><meta name="dtb:uid" content="kindle-desk-${id}"/></head><docTitle><text>${xml(title)}</text></docTitle><navMap>${contents.map((c, i) => `<navPoint id="n${i}" playOrder="${i + 1}"><navLabel><text>${xml(c.text)}</text></navLabel><content src="text.xhtml#${c.id}"/></navPoint>`).join('')}</navMap></ncx>`),
        'book/style.css': strToU8('h1{font-size:1.5em;text-align:left}h2{font-size:1.25em;text-align:left}h3{font-size:1.1em;text-align:left}.by{color:#555;font-size:.85em}pre,code{font-family:monospace;font-size:.85em}pre{white-space:pre-wrap;border-left:2px solid #999;padding-left:.6em}blockquote{border-left:2px solid #999;margin-left:.4em;padding-left:.8em}figure{page-break-inside:auto;margin:.5em 0}img{max-width:100%}figcaption{font-size:.8em;color:#555}td,th{border:1px solid #999;padding:.2em .4em}'),
        'book/text.xhtml': strToU8(page(`<h1 id="top">${xml(title)}</h1>${by ? `<p class="by">${xml(by)}</p>` : ''}${text}`)),
    }
    for (const [name, bytes] of Object.entries(files)) zip['book/' + name] = [bytes, { level: 0 }]
    return { name: fileName(title, '.epub'), bytes: Buffer.from(zipSync(zip)) }
}

/** A web address: its article, or the file itself when it is a PDF or a book. */
export async function fromUrl(address) {
    let url
    try {
        url = new URL(/^https?:\/\//i.test(address) ? address : 'https://' + address)
    } catch {
        refuse('that is not a web address')
    }
    // Your own server may keep its pictures where it likes. It has to show in what was typed: whoever has a name on
    // the internet decides where it leads, and could answer differently each time.
    const host = url.hostname.replace(/^\[|\]$/g, '')
    const near = net.isIP(host) ? isNear(host) : /^[^.]+$|\.(local|localhost)$/i.test(host)
    const got = await get(url, 60 << 20, 'text/html,application/xhtml+xml,application/pdf,*/*;q=0.5', near)
    let last = new URL(got.url).pathname.split('/').pop()
    try {
        last = decodeURIComponent(last)
    } catch {} // not in UTF-8: then as it stands
    if (/^application\/(pdf|epub\+zip)/.test(got.type)) {
        const ext = got.type.includes('pdf') ? '.pdf' : '.epub'
        return { name: fileName(path.basename(last, path.extname(last)) || url.hostname, ext), bytes: got.bytes }
    }
    if (/^text\/(plain|markdown)/.test(got.type)) return fromFile(/\.(txt|md|markdown|mdown)$/i.test(last) ? last : (last || 'Untitled') + (got.type.includes('markdown') ? '.md' : '.txt'), got.bytes)
    if (!/html/.test(got.type) || got.bytes.length > MAX_PAGE) refuse('that is not a page to read')
    const charset = /charset=["']?([\w-]+)/i.exec(got.type)?.[1] ?? /<meta[^>]+charset=["']?([\w-]+)/i.exec(got.bytes.subarray(0, 4096).toString('latin1'))?.[1] ?? 'utf-8'
    let html
    try {
        html = new TextDecoder(charset).decode(got.bytes)
    } catch {
        html = got.bytes.toString('utf8')
    }
    const { document } = parseHTML(html)
    const article = new Readability(document, { charThreshold: 200 }).parse()
    if (!article?.content) refuse('no article found on that page')
    const { document: inner } = parseHTML(`<!doctype html><html><body>${article.content}</body></html>`)
    const site = article.siteName || new URL(got.url).hostname.replace(/^www\./, '')
    return epub({ title: (article.title || site).trim(), by: [article.byline?.trim(), site].filter(Boolean).join(', '), root: inner.body, base: got.url, near })
}

/** Text that was pasted. Markdown is welcome; its first heading or line becomes the title. */
export function fromText(text, title) {
    if (!text.trim()) refuse('there is nothing to read in it')
    const { document } = parseHTML(`<!doctype html><html><body>${marked.parse(text, { gfm: true, breaks: false })}</body></html>`)
    const h1 = document.querySelector('h1')
    const first = h1 ?? document.body.firstElementChild
    const name = title || first?.textContent.trim().replace(/\s+/g, ' ').slice(0, 80) || 'Note'
    if (h1 && (!title || h1.textContent.trim() === title)) h1.remove() // the book starts with it anyway
    return epub({ title: name, root: document.body, base: 'https://localhost/' })
}

export async function fromFile(name, bytes) {
    const ext = path.extname(name).toLowerCase()
    const base = path.basename(name, path.extname(name))
    if (['.md', '.markdown', '.mdown'].includes(ext)) {
        const text = bytes.toString('utf8').replace(/^\ufeff/, '').replace(/^---\n[\s\S]*?\n---\n/, '') // front matter
        return fromText(text, /^#\s+(.+)$/m.exec(text)?.[1].replace(/[*`]/g, '').trim() || base)
    }
    if (!AS_IT_IS.includes(ext)) refuse(`the Kindle cannot open ${ext || 'this kind of file'}`)
    if (!bytes.length) refuse('the file is empty')
    return { name: fileName(base, ext), bytes }
}

// --- In its own thread ----------------------------------------------------------------------------
// A page is written by a stranger. If one ever hangs or fills the memory, only this thread ends. macOS makes
// its pictures smaller in processes of their own, which this side starts: two at a time, and none that outlives us.

export const limit = { ms: 45_000 }

let turn = [Promise.resolve(), Promise.resolve()]
function inTurn(work) {
    const mine = turn[0].then(work)
    turn = [turn[1], mine.catch(() => {})]
    return mine
}

export function read(kind, ...args) {
    return new Promise((resolve, reject) => {
        const w = new Worker(new URL(import.meta.url), { workerData: { kind, args }, resourceLimits: { maxOldGenerationSizeMb: 512 } })
        const over = new AbortController()
        const end = (f, v) => {
            clearTimeout(timer)
            over.abort()
            w.terminate()
            f(v)
        }
        const timer = setTimeout(() => end(reject, Object.assign(new Error('it took too long'), { refused: true })), limit.ms)
        w.on('message', (m) => (m.picture ? inTurn(() => (over.signal.aborted ? null : picture(m.picture, over.signal))).then((jpg) => over.signal.aborted || w.postMessage({ id: m.id, jpg }))
            : m.why ? end(reject, Object.assign(new Error(m.why), { refused: true })) : end(resolve, { name: m.name, bytes: Buffer.from(m.bytes) })))
        w.on('error', (e) => end(reject, Object.assign(new Error('that page could not be read'), { refused: true, cause: e })))
    })
}

const asked = new Map()

/** From the thread, by way of the other side. */
function toJpeg(bytes) {
    if (isMainThread) return picture(bytes)
    return new Promise((resolve) => {
        asked.set(asked.size + 1, resolve)
        parentPort.postMessage({ picture: bytes, id: asked.size })
    })
}

if (!isMainThread && workerData?.kind) {
    parentPort.on('message', ({ id, jpg }) => asked.get(id)(jpg && Buffer.from(jpg)))
    const { kind, args } = workerData
    try {
        const { name, bytes } = await { url: fromUrl, text: fromText, file: (n, b) => fromFile(n, Buffer.from(b)) }[kind](...args)
        parentPort.postMessage({ name, bytes })
    } catch (e) {
        parentPort.postMessage({ why: e.refused ? e.message : 'that page could not be read' })
    }
}
