// The console: a small site for this Mac only. It shows the Kindle, sends it things to read, and has
// the todo. helper.mjs gives it `kindle`, which knows the line.
import fs from 'node:fs'
import http from 'node:http'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import zlib from 'node:zlib'
import { read } from './reads.mjs'

const HERE = path.dirname(fileURLToPath(import.meta.url))
const FILES = {
    '/': ['console.html', 'text/html'], '/console.js': ['console.js', 'text/javascript'],
    '/todo': ['todo.html', 'text/html'], '/todo.js': ['todo.js', 'text/javascript'], '/app.css': ['app.css', 'text/css'],
}
const MAX_FILE = 200 << 20
const BOOK = /\.(epub|mobi|azw3|fb2|prc)$/i
const QUICK = 'Quick reads/'
const W = 600
const H = 800

/** The Kindle's screen as a PNG, from the runs of src/fb.h. */
export function png(runs) {
    const px = Buffer.alloc(W * H, 255)
    for (let i = 0, at = 0; i < runs.length && at < px.length; ) {
        const b = runs[i++]
        let n = (b & 15) + 1
        if (n === 16) (n = runs[i] | (runs[i + 1] << 8)), (i += 2)
        px.fill((b >> 4) * 17, at, (at += n))
    }
    const rows = Buffer.alloc((W + 1) * H)
    for (let y = 0; y < H; y++) px.copy(rows, y * (W + 1) + 1, y * W, (y + 1) * W)
    const chunk = (kind, data) => {
        const body = Buffer.concat([Buffer.from(kind), data])
        const out = Buffer.alloc(body.length + 8)
        out.writeUInt32BE(data.length)
        body.copy(out, 4)
        out.writeUInt32BE(zlib.crc32(body), body.length + 4)
        return out
    }
    const head = Buffer.from([0, 0, 0, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0])
    head.writeUInt32BE(W, 0), head.writeUInt32BE(H, 4)
    return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', head), chunk('IDAT', zlib.deflateSync(rows, { level: 1 })), chunk('IEND', Buffer.alloc(0))])
}

/** It listens on this Mac's own address, so no other device can open it. */
export function serve(todo, port, kindle) {
    // Another website open in the browser can reach localhost too. The Host check stops one that points
    // its own name here, and the Origin check stops one that posts something.
    const hosts = [`localhost:${port}`, `127.0.0.1:${port}`]
    const news = new Set()
    const state = () => JSON.stringify({ ...todo.data, kindle: kindle.state() })
    let soon
    const tell = () => {
        clearTimeout(soon) // several changes at once are one piece of news
        soon = setTimeout(() => news.forEach((r) => r.write(`data: ${state()}\n\n`)), 30)
    }
    todo.changed.add(tell)

    async function body(req, max) {
        const parts = []
        let size = 0
        for await (const part of req) {
            if ((size += part.length) > max) throw Object.assign(new Error('it is too big'), { refused: true })
            parts.push(part)
        }
        return Buffer.concat(parts)
    }

    const posts = {
        '/change': async (req) => void todo.change(JSON.parse(await body(req, 20_000))),
        '/kindle': async (req) => void (await kindle.ask(JSON.parse(await body(req, 2000)))),
        // A file as it is, its name in the address.
        '/send': async (req, url) => {
            const given = url.searchParams.get('name') ?? ''
            const { name, bytes } = await read('file', given, await body(req, MAX_FILE))
            const book = BOOK.test(given) // a book stays with the books; the rest is something to read once
            await kindle.send(book ? name : QUICK + name, bytes, url.searchParams.has('open'))
            return { name }
        },
        '/read': async (req) => {
            const { url, text, title, open } = JSON.parse(await body(req, 5 << 20))
            const { name, bytes } = await (url ? read('url', String(url)) : read('text', String(text ?? ''), title ? String(title) : undefined))
            await kindle.send(QUICK + name, bytes, open)
            return { name }
        },
    }

    const server = http.createServer(async (req, res) => {
        const end = (code, text = '', type = 'text/plain') => {
            res.writeHead(code, {
                'Content-Type': type.startsWith('image/') ? type : `${type}; charset=utf-8`, 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff',
                'Cross-Origin-Resource-Policy': 'same-origin',
                'Content-Security-Policy': "default-src 'none'; script-src 'self'; connect-src 'self'; img-src 'self' data: blob:; " +
                    "style-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'",
            })
            res.end(text)
        }
        if (!hosts.includes(req.headers.host)) return end(403, 'not here')
        if (!URL.canParse(req.url, `http://${req.headers.host}`)) return end(400, 'not an address')
        const url = new URL(req.url, `http://${req.headers.host}`)
        // A browser says when it asks for another website. That one may link to our pages and nothing more.
        const stranger = !['same-origin', 'none', undefined].includes(req.headers['sec-fetch-site'])
        try {
            if (req.method === 'GET') {
                if (stranger && req.headers['sec-fetch-mode'] !== 'navigate') return end(403, 'not from this page')
                if (FILES[url.pathname]) return end(200, fs.readFileSync(path.join(HERE, FILES[url.pathname][0])), FILES[url.pathname][1])
                if (url.pathname === '/screen.png') return end(200, png(await kindle.shot()), 'image/png')
                if (url.pathname === '/state') return end(200, state(), 'application/json')
                if (url.pathname === '/news') {
                    res.writeHead(200, { 'Content-Type': 'text/event-stream', 'Cache-Control': 'no-store' })
                    res.write(`data: ${state()}\n\n`)
                    news.add(res)
                    return res.on('close', () => news.delete(res))
                }
            }
            if (req.method !== 'POST' || !posts[url.pathname]) return end(404, 'nothing here')
            if (!hosts.some((h) => req.headers.origin === `http://${h}`)) return end(403, 'not from this page')
            const answer = await posts[url.pathname](req, url)
            return answer ? end(200, JSON.stringify(answer), 'application/json') : end(204)
        } catch (e) {
            end(e.refused || e instanceof SyntaxError ? 400 : 500, e.message)
        }
    })
    server.listen(port, '127.0.0.1')
    return { server, tell }
}
