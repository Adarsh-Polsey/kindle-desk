// The Mac helper against the host build of the Kindle's program, with stand-ins for claude and tmux:
//   ./build.sh host && node test/mac_test.mjs
import { spawn, execFileSync } from 'node:child_process'
import crypto from 'node:crypto'
import dgram from 'node:dgram'
import dns from 'node:dns'
import fs from 'node:fs'
import http from 'node:http'
import net from 'node:net'
import os from 'node:os'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import zlib from 'node:zlib'
import { strFromU8, unzipSync } from '../mac/node_modules/fflate/esm/index.mjs'
import { fileName, fromFile, fromText, fromUrl, get, isNear, limit, picture, read } from '../mac/reads.mjs'
import { png, serve } from '../mac/site.mjs'
import { Todo } from '../mac/todo.mjs'
import { Line, drawable, fit, loadSettings, pageText, plain, start, statusOf } from '../mac/helper.mjs'

const ROOT = path.dirname(path.dirname(fileURLToPath(import.meta.url)))
const DIR = fs.mkdtempSync(path.join(os.tmpdir(), 'kmac-'))
const [LINK, ANNOUNCE] = [19111, 19112]
const [HOME, UP, LEFT, RIGHT, DOWN, BACK, PRESS] = [102, 103, 105, 106, 108, 158, 194]
const HOUR = 3600e3
let failed = 0
const check = (name, ok, detail) => {
    console.log(`${ok ? 'PASS' : 'FAIL'} ${name}`, ok ? '' : (detail ?? ''))
    failed += !ok
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
async function until(test, ms = 6000) {
    for (const end = Date.now() + ms; Date.now() < end; await sleep(40)) if (await test()) return true
    return false
}
const file = (name, text, mode) => {
    const p = path.join(DIR, name)
    fs.writeFileSync(p, text, { mode })
    return p
}

// --- The words
const now = Date.now()
const s = (o) => ({ pid: 5, status: 'idle', cwd: '/x/website', name: 'A', since: now - HOUR, ...o })
check('a permission prompt needs you', statusOf(s({ status: 'waiting' }), now) === '!needs you')
check('a blocked background job needs you, at first', statusOf(s({ state: 'blocked', since: now - HOUR / 3 }), now) === '!needs you' && statusOf(s({ state: 'blocked' }), now) === 'your turn' && statusOf(s({ state: 'blocked', since: now - 13 * HOUR }), now) === 'idle')
check('a permission prompt needs you however long', statusOf(s({ status: 'waiting', since: now - 30 * HOUR }), now) === '!needs you')
check('busy is working', statusOf(s({ status: 'busy' }), now) === 'working')
check('idle is your turn, and after half a day just idle',
    statusOf(s({}), now) === 'your turn' && statusOf(s({ since: now - 13 * HOUR }), now) === 'idle')
check('a finished job is done', statusOf(s({ state: 'completed' }), now) === 'done' && statusOf(s({ state: 'failed' }), now) === 'failed')
check('text becomes plain ASCII', plain('“Fix”\tthe café — ₹50… 🎉\n') === '"Fix"the cafe - Rs 50...', JSON.stringify(plain('“Fix”\tthe café — ₹50… 🎉\n')))
const page = pageText([s({ name: 'old', since: now - 2 * HOUR }), s({ name: 'new' }), s({ status: 'busy', name: '' }), s({ status: 'waiting', name: 'ask' })],
    [{ label: 'f', note: 'starting' }], now)
check('the page is in order: needs you, working, newest first', page ===
    'home\t!1 needs you, 1 working\nclaude\t!needs you\task\twebsite\t5\nclaude\tworking\twebsite\twebsite\t5\n' +
    'claude\tyour turn\tnew\twebsite\t5\nclaude\tyour turn\told\twebsite\t5\nstart\tf\tstarting', page)
check('two that need you', pageText([s({ status: 'waiting' }), s({ status: 'waiting' })], [], now).startsWith('home\t!2 need you\n'))
check('nothing running', pageText([], [], now) === 'home\tnothing running')

check('symbols the font lacks get a close match', drawable('⏺ ok ⎿ ₹5 ⚠️ 漢\r') === '● ok └ Rs 5 ⚠ ?', drawable('⏺ ok ⎿ ₹5 ⚠️ 漢\r'))
const wide = fit(['─'.repeat(209), '', '', '  ' + 'word '.repeat(40), 'left' + ' '.repeat(150) + 'right', 'x'.repeat(200), '╭' + '─'.repeat(207) + '╮', '', ''].join('\n'))
check('a wide screen fits', wide.every((l) => l.length <= 78) && wide[0] === '─'.repeat(78) && wide[1] === '' && wide[2].startsWith('  word') &&
    wide[3].startsWith('  word') && wide.includes('left  right') && wide.at(-1) !== '', wide.join('\n'))
check('no word is lost in wrapping', wide.join(' ').match(/word/g).length === 40)

// --- The todo
const todoFile = path.join(DIR, 'todo/todo.json')
const refused = (todo, c) => {
    const was = JSON.stringify(todo.data)
    try {
        todo.change(c)
    } catch (e) {
        return e.refused && JSON.stringify(todo.data) === was
    }
}
{
    const todo = new Todo(todoFile)
    for (const [title, list, priority] of [['Low one', 1, 4], ['No priority', 1, 0], ['Urgent\n  one', 2, 1], ['High', 1, 2], ['Later', 2, 0]]) todo.change({ do: 'add', title, list, priority })
    todo.change({ do: 'set', id: 5, state: 'p' })
    todo.change({ do: 'set', id: 1, state: 'd' })
    const lines = 'todos\ntodo\tp0\tLater\tPersonal\t5\ntodo\to1\tUrgent one\tPersonal\t3\ntodo\to2\tHigh\tWork\t4\ntodo\to0\tNo priority\tWork\t2\ntodo\td4\tLow one\tWork\t1'
    check('the Kindle gets the todo in order', todo.forKindle(Date.now(), plain) === lines, todo.forKindle(Date.now(), plain))
    check('a done task leaves the Kindle after a day', !todo.forKindle(Date.now() + 25 * HOUR, plain).includes('Low one'))
    check('the todo is kept', new Todo(todoFile).forKindle(Date.now(), plain) === lines && (fs.statSync(todoFile).mode & 0o777) === 0o600)
    check('changes that make no sense are refused', [{ do: 'add', title: ' ', list: 1 }, { do: 'add', title: 'x', list: 9 }, { do: 'add', title: 'x'.repeat(201), list: 1 },
        { do: 'set', id: 99, state: 'd' }, { do: 'set', id: 1, state: 'x' }, { do: 'set', id: 1, title: 'ok', priority: 9 }, { do: 'deleteList', id: 1 }, { do: 'drop' }].every((c) => refused(todo, c)))
    { // moving, on a list of its own
        const own = new Todo(path.join(DIR, 'todo/moves.json'))
        for (const [title, priority] of [['A', 1], ['B', 1], ['C', 2], ['D', 0], ['E', 3]]) own.change({ do: 'add', title, list: 1, priority })
        own.change({ do: 'set', id: 5, state: 'd' })
        const order = () => own.open().map((t) => t.title).join('')
        const seen = [order()]
        for (const [id, after] of [[4, 0], [1, 3], [3, 4], [3, 4], [2, 1]]) {
            own.change({ do: 'move', id, after })
            seen.push(order())
        }
        check('a task goes where it is put', seen.join() === 'ABCD,DABC,DBCA,DCBA,DCBA,DCAB', seen.join())
        check('and nowhere that makes no sense', [{ do: 'move', id: 99, after: 0 }, { do: 'move', id: 1, after: 99 }, { do: 'move', id: 5, after: 1 }, { do: 'move', id: 1, after: 5 }].every((c) => refused(own, c)) && order() === 'DCAB')
        own.change({ do: 'set', id: 2, priority: 4 })
        own.change({ do: 'set', id: 1, state: 'p' })
        own.change({ do: 'set', id: 3, note: 'x' })
        check('another state or priority gives it a new place', order() === 'ADCB', order())
        check('the order is kept', new Todo(path.join(DIR, 'todo/moves.json')).open().map((t) => t.title).join('') === order())
    }
    { // what goes wrong between the two
        const own = new Todo(path.join(DIR, 'todo/typed.json'))
        const has = (late = 0) => own.forKindle(Date.now() + late, plain).split('\n').filter((l) => l.startsWith('has'))
        own.addTyped('n1', 'Milk #pers')
        own.addTyped('n1', 'Milk #pers')
        check('a task typed on the Kindle is there once, in its list', own.data.tasks.length === 1 && own.data.tasks[0].list === 2 && has().join() === 'has\tn1\t1')
        own.addTyped('n2', ' ')
        check('one that is no task is given back, or it would come for ever', own.data.tasks.length === 1 && has().includes('has\tn2\t0'))
        const later = new Todo(own.file)
        later.data.tasks[0].createdAt = new Date(Date.now() - 48 * HOUR).toISOString()
        later.addTyped('n1', 'Milk #pers')
        check('one that is sent again days later is answered', later.data.tasks.length === 1 && later.forKindle(Date.now(), plain).includes('has\tn1\t1'))
        const kept = own.file
        own.file = '/dev/null/todo.json'
        let threw = 0
        for (const f of [() => own.change({ do: 'add', title: 'Lost', list: 1 }), () => own.addTyped('n3', 'Lost')]) try { f() } catch { threw++ }
        own.file = kept
        check('what cannot be saved is not there either', threw === 2 && own.data.tasks.length === 1 && !has().some((l) => l.includes('n3')))
        for (let i = 0; i < 70; i++) own.change({ do: 'add', title: 'Task ' + i, list: 1 })
        const lines = own.forKindle(Date.now(), plain).split('\n')
        check('open tasks beyond the first 60 are only named', lines.filter((l) => l.startsWith('todo\t')).length === 60 && lines.filter((l) => /^also\t\d+$/.test(l)).length === 11)
    }
    todo.change({ do: 'addList', name: 'Home' })
    todo.change({ do: 'renameList', id: 3, name: 'House' })
    todo.change({ do: 'deleteList', id: 3 })
    todo.change({ do: 'delete', id: 1 })
    check('lists come and go', todo.data.lists.map((l) => l.name).join() === 'Work,Personal' && todo.data.tasks.length === 4)

    const asked = []
    const page = serve(todo, 19114, { state: () => ({ here: false }), ask: (q) => asked.push(q), send: async (name, bytes, open) => asked.push([name, bytes.length, open]) })
    await until(() => page.server.listening)
    const ask = (method, url, headers, body) => new Promise((resolve) => {
        const r = http.request({ host: '127.0.0.1', port: 19114, method, path: url, headers }, (res) => {
            let text = ''
            res.on('data', (d) => (text += d)), res.on('end', () => resolve({ code: res.statusCode, text }))
        })
        r.end(body)
    })
    const [host, origin] = ['localhost:19114', 'http://localhost:19114']
    const add = JSON.stringify({ do: 'add', title: 'From the page', list: 1 })
    const opens = await Promise.all(['/', '/todo', '/console.js', '/todo.js', '/app.css'].map((u) => ask('GET', u, { host })))
    check('nothing on a page comes from elsewhere', opens.slice(0, 2).every((r) => !/(src|href)="https?:/.test(r.text)))
    check('the console and the todo open', opens.every((r) => r.code === 200) && opens[0].text.includes('<title>Kindle</title>') && opens[1].text.includes('<title>Todo</title>'))
    check('a quick task finds its list', (await ask('POST', '/change', { host, origin }, '{"do":"quick","text":"Ring Ma #pers"}')).code === 204 && todo.data.tasks.at(-1).title === 'Ring Ma' && todo.data.tasks.at(-1).list === 2)
    todo.change({ do: 'delete', id: todo.data.tasks.at(-1).id })
    check('the menu can ask how things are', JSON.parse((await ask('GET', '/state', { host })).text).kindle.here === false && (await ask('GET', '/state', { host: 'evil.example' })).code === 403)
    check('no other file does', (await ask('GET', '/todo.mjs', { host })).code === 404 && (await ask('GET', '/../settings.json', { host })).code === 404)
    check('a site that points its name here is refused', (await ask('GET', '/', { host: 'evil.example' })).code === 403 && (await ask('GET', '/news', { host: 'evil.example:19114' })).code === 403)
    check('an address that is none is refused, and stops nothing', (await ask('GET', '//', { host })).code === 400 && (await ask('GET', '/state', { host })).code === 200)
    const other = (more) => ({ host, 'sec-fetch-site': 'cross-site', ...more })
    check('another site cannot ask for a picture, but may link here', (await ask('GET', '/screen.png', other({ 'sec-fetch-mode': 'no-cors' }))).code === 403 && (await ask('GET', '/', other({ 'sec-fetch-mode': 'navigate' }))).code === 200)
    check('a change from another site is refused', (await ask('POST', '/change', { host, origin: 'https://evil.example' }, add)).code === 403 && (await ask('POST', '/change', { host }, add)).code === 403)
    check('a change from the page is saved', (await ask('POST', '/change', { host, origin }, add)).code === 204 && new Todo(todoFile).data.tasks.at(-1).title === 'From the page')
    check('nor can another site send or press anything', (await Promise.all(['/kindle', '/send?name=a.txt', '/read'].map((u) => ask('POST', u, { host, origin: 'https://evil.example' }, '{"do":"key","code":102}')))).every((r) => r.code === 403) && !asked.length)
    check('the page can send a file', (await ask('POST', '/send?name=Notes%20%231.md&open', { host, origin }, '# Notes #1\n\nHello')).code === 200 && asked[0][0] === 'Quick reads/Notes #1.epub' && asked[0][2] === true, asked)
    const exe = await ask('POST', '/send?name=run.exe', { host, origin }, 'MZ')
    check('but not something nobody can read', exe.code === 400 && exe.text === 'the Kindle cannot open .exe', exe)
    check('a broken one is refused', (await ask('POST', '/change', { host, origin }, '{')).code === 400)
    const lan = Object.values(os.networkInterfaces()).flat().find((i) => i.family === 'IPv4' && !i.internal)?.address
    check('other devices cannot open it', !lan || await new Promise((resolve) => net.connect(19114, lan).on('connect', () => resolve(false)).on('error', () => resolve(true))))
    page.server.close()
}

// --- Things to read
{
    const text = (book, file = 'book/text.xhtml') => strFromU8(unzipSync(book.bytes)[file])
    const site = http.createServer((req, res) => {
        const send = (type, body, code = 200) => (res.writeHead(code, { 'Content-Type': type }), res.end(body))
        if (req.url === '/a') return send('text/html; charset=utf-8', `<html><head><title>Slow screens | Site</title><meta property="og:title" content="Slow screens"><script>alert(1)</script></head><body><nav><a href="/x">Menu item</a></nav>
            <article><h1>Slow screens</h1><p onclick="x()">${'E-ink keeps its picture without power, which is why a page can stay up for weeks. '.repeat(5)}</p><h2>Ghosts &amp; flashes</h2><script>steal()</script><style>p{}</style>
            <p>${'A flash clears what is left of the last page. '.repeat(6)}<a href="/more">Read <b>more</b></a> or <a href="javascript:bad()">not</a>.</p><img src="/pic.png" alt="A &quot;screen&quot;"><img data-src="/gone.png" alt="gone"><iframe src="/ad"></iframe></article></body></html>`)
        if (req.url === '/pic.png') return send('image/png', png(Buffer.from([0x0f, 0xff, 0x7f, 0xff, 0xff, 0x7f])))
        if (req.url === '/doc') return send('application/pdf', '%PDF-1.4 hello')
        if (req.url === '/empty') return send('text/html', '<html><body><p>Hi</p></body></html>')
        if (req.url === '/deep') return send('text/html', '<div>'.repeat(200_000) + 'x')
        if (req.url === '/caf%E9') return send('application/pdf', '%PDF-1.4 hello')
        if (req.url === '/go') return res.writeHead(302, { Location: '/packed' }), res.end()
        if (req.url === '/raw') return res.writeHead(302, { Location: Buffer.from('/café').toString('latin1') }), res.end()
        if (req.url === '/caf%C3%A9') return send('text/plain', 'Coffee')
        if (req.url === '/round') return res.writeHead(302, { Location: '/round' }), res.end()
        if (req.url === '/packed') return res.writeHead(200, { 'Content-Type': 'text/plain', 'Content-Encoding': 'gzip' }), res.end(zlib.gzipSync('Packed words'))
        send('text/plain', 'no', 404)
    })
    await new Promise((r) => site.listen(19116, '127.0.0.1', r))
    const at = 'http://127.0.0.1:19116'
    const book = await fromUrl(at + '/a')
    const page = text(book)
    check('a web page becomes a book with its title', book.name === 'Slow screens.epub' && page.includes('<h1 id="top">Slow screens</h1>') && page.includes('Ghosts &amp; flashes'), page.slice(0, 600))
    check('without scripts, menus or handlers', !/script|alert|steal|onclick|Menu item|iframe|javascript|p\{\}/.test(page), page)
    check('links point at the site', page.includes(`<a href="${at}/more">Read <b>more</b></a>`) || page.includes('Read <b>more</b>'), page)
    const mac = process.platform === 'darwin' // its sips makes the pictures; elsewhere there are none
    check('with the picture it could get, and no hole for the other', !mac || Object.keys(unzipSync(book.bytes)).filter((n) => n.includes('/img/')).join() === 'book/img/1.jpg' && (page.match(/<img /g) ?? []).length === 1, Object.keys(unzipSync(book.bytes)))
    check('and a table of contents', text(book, 'book/toc.ncx').includes('Ghosts &amp; flashes'))
    const pdf = await fromUrl(at + '/doc')
    check('a PDF address gives the PDF', pdf.name === 'doc.pdf' && pdf.bytes.toString().startsWith('%PDF'), pdf.name)
    const why = (p) => p.then(() => 'taken', (e) => (e.refused ? e.message : 'crash: ' + e.message))
    check('a page that is gone says so', (await why(fromUrl(at + '/nope'))) === 'the page answered 404')
    check('it is followed to another address, and unpacked', (await fromUrl(at + '/go')).bytes.toString() === 'Packed words' && (await why(fromUrl(at + '/round'))) === 'the page only sends us on')
    check('also to one with letters as they are', (await fromUrl(at + '/raw')).bytes.toString() === 'Coffee')
    check('an address in no known letters still has a name', (await fromUrl(at + '/caf%E9')).name === 'caf%E9.pdf', (await fromUrl(at + '/caf%E9')).name)
    const own = 'it leads into your own network'
    check('a stranger\'s page cannot reach this Mac or its network', (await Promise.all([at + '/doc', 'http://localhost:19116/doc', 'http://[::1]:19116/doc', 'http://10.0.0.1/', 'file:///etc/hosts'].map((u) => why(get(u, 1e6, '*/*', false))))).every((w) => w === own))
    const lookup = dns.lookup
    dns.lookup = (host, options, done) => lookup('127.0.0.1', options, done) // whoever has the name decides where it leads
    check('nor does a name of theirs that leads there', (await why(fromUrl('http://near.example:19116/doc'))) === own)
    dns.lookup = lookup
    check('our own network is known when we see it', ['127.0.0.1', '10.1.2.3', '192.168.1.9', '172.20.0.1', '169.254.1.1', '0.0.0.0', '::1', 'fe80::1', 'fd00::1', '::ffff:127.0.0.1'].every(isNear) && !['1.1.1.1', '172.32.0.1', '2606:4700::1111'].some(isNear))
    const wide = (w, h) => { // black, one bit a dot: a small file, however large the picture
        const chunk = (kind, data) => { const b = Buffer.concat([Buffer.from(kind), data]), o = Buffer.alloc(b.length + 8); o.writeUInt32BE(data.length), b.copy(o, 4), o.writeUInt32BE(zlib.crc32(b), b.length + 4); return o }
        const head = Buffer.from([0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0])
        head.writeUInt32BE(w, 0), head.writeUInt32BE(h, 4)
        return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', head), chunk('IDAT', zlib.deflateSync(Buffer.alloc((Math.ceil(w / 8) + 1) * h))), chunk('IEND', Buffer.alloc(0))])
    }
    check('a picture that would fill the memory is left out', !mac || ((await picture(wide(2000, 1000)))?.length > 100 && (await picture(wide(12000, 12000))) === null))
    const tmp = process.env.TMPDIR
    process.env.TMPDIR = '/nowhere'
    check('a full disk only costs the pictures', (await picture(wide(20, 20))) === null)
    tmp ? (process.env.TMPDIR = tmp) : delete process.env.TMPDIR
    check('no picture stays behind', !fs.readdirSync(os.tmpdir()).some((f) => f.startsWith('kread-') && Date.now() - fs.statSync(path.join(os.tmpdir(), f)).mtimeMs < 20_000))
    limit.ms = 3000
    const trap = await why(read('url', at + '/deep'))
    check('a page made to hang the reader only stops itself', trap === 'it took too long' || trap === 'that page could not be read', trap)
    limit.ms = 45_000
    const md = await fromFile('Trip plan.md', Buffer.from('---\ntags: x\n---\n# Trip *plan*\n\n- one\n- two\n\n| a | b |\n|---|---|\n| 1 | 2 |\n\n```\nx < y\n```\n<script>alert(1)</script>'))
    check('Markdown becomes a book', md.name === 'Trip plan.epub' && /<li>one<\/li>/.test(text(md)) && text(md).includes('<td>1</td>') && text(md).includes('x &lt; y') && !/alert|tags: x/.test(text(md)), text(md))
    check('its heading is not there twice', text(md).match(/Trip plan<\/h1>/g).length === 1)
    check('pasted text is named after its first line', (await fromText('Call the bank\n\nAbout the loan.')).name === 'Call the bank.epub')
    check('names suit the Kindle', fileName('../a/b: "c"? \u2014 caf\u00e9.', '.epub') === 'a b c - cafe.epub' && fileName('\u65e5\u672c', '.pdf') === 'Untitled.pdf', fileName('../a/b: "c"? \u2014 caf\u00e9.', '.epub'))
    site.close(), site.closeAllConnections()
}

// --- Stand-ins
const hex = crypto.randomBytes(32).toString('hex')
const key32 = Buffer.from(hex, 'hex')
const keyFile = file('key', hex + '\n')
const sessions = path.join(DIR, 'sessions')
fs.mkdirSync(sessions)
for (const d of ['one', 'two', 'a/web', 'b/web']) fs.mkdirSync(path.join(DIR, d), { recursive: true })
const agents = (list) => {
    file('agents.json', JSON.stringify(list))
    fs.writeFileSync(path.join(sessions, '1.json'), JSON.stringify({ statusUpdatedAt: now, tmux: 'kindle-two:@1.%1', bridgeSessionId: 'x' }))
}
agents([{ pid: 9, cwd: '/x/one', name: 'First', status: 'busy' }])
const claude = file('claude', `#!/bin/sh\ncat "${DIR}/agents.json"\n`, 0o755)
const tmux = file('tmux', `#!/bin/sh
for a in "$@"; do printf '%s|' "$a"; done >>"${DIR}/tmux.log"; echo >>"${DIR}/tmux.log"
case "$1" in
capture-pane) cat "${DIR}/pane.txt" ;;
list-sessions) cat "${DIR}/tmux.list" 2>/dev/null ;;
has-session) grep -q "^\${3#=}	" "${DIR}/tmux.list" 2>/dev/null ;;
new-session) printf '%s\\t%s\\n' "$4" "$(date +%s)" >>"${DIR}/tmux.list" ;;
esac`, 0o755)
const settings = file('settings.json', JSON.stringify({
    start: ['one', 'two', 'a/web', 'b/web', 'gone'].map((d) => path.join(DIR, d)), kindle: ['127.0.0.1'], port: LINK, announcePort: ANNOUNCE, consolePort: 19115, bar: false, todo: todoFile,
    claude, tmux, sessions, projects: path.join(DIR, 'projects'), key: keyFile, place: path.join(DIR, 'address') }))
const tmuxLog = () => (fs.existsSync(path.join(DIR, 'tmux.log')) ? fs.readFileSync(path.join(DIR, 'tmux.log'), 'utf8') : '').split('\n')

const config = loadSettings(settings)
check('settings may be short, or missing', loadSettings(file('short.json', '{"start": []}')).kindle.join() === '192.168.15.244' && loadSettings(path.join(DIR, 'none.json')).kindle.length === 1)
check('and a mistake in them is named', ['{"start": [],}', '{"kindle": "192.168.15.244"}'].every((t) => { try { loadSettings(file('wrong.json', t)) } catch (e) { return e.message.includes('wrong.json') } }))
check('folders with the same name are told apart', config.start.map((f) => f.label).join() === 'one,two,a/web,b/web,gone')
check('a folder that is not on the list is refused', (await start(config, 6)) === 'no such folder' && (await start(config, 0)) === 'no such folder')
check('a folder that is gone is refused', (await start(config, 5)) === 'the folder is gone')
check('neither reached tmux', !tmuxLog().some((l) => l.startsWith('new-session')))

fs.mkdirSync(path.join(DIR, 'books'))
// --- The Kindle and the helper
const children = []
function launch(name, cmd, args, env) {
    const out = fs.openSync(path.join(DIR, name + '.log'), 'a')
    const p = spawn(cmd, args, { env: { ...process.env, ...env }, stdio: ['ignore', out, out] })
    children.push(p)
    p.text = () => fs.readFileSync(path.join(DIR, name + '.log'), 'latin1')
    p.says = (words, n = 1, ms) => until(() => p.text().split(words).length > n, ms)
    return p
}
process.on('exit', () => children.forEach((c) => c.kill('SIGKILL')))
process.on('SIGTERM', () => process.exit(1))
const fb = file('fb', Buffer.alloc(600 * 800))
execFileSync('mkfifo', [path.join(DIR, 'keys')])
const kindle = launch('kindle', path.join(ROOT, 'build/desk-host'), [], {
    DESK_FB: fb, DESK_KEYS: path.join(DIR, 'keys'), DESK_NAME: 'Sam',
    DESK_LINK_PORT: String(LINK), DESK_ANNOUNCE_PORT: '0', DESK_KEY_FILE: keyFile, DESK_TODO: path.join(DIR, 'todo-copy'),
    DESK_BOOKS: path.join(DIR, 'books'), DESK_SCORES: path.join(DIR, 'scores'), DESK_FOCUS: path.join(DIR, 'focus'), DESK_LOOK: path.join(DIR, 'look'), DESK_REMIND: path.join(DIR, 'reminders'), DESK_BATTERY: file('battery', '73%\n') })
await kindle.says('ready')
const keys = fs.openSync(path.join(DIR, 'keys'), 'w')
const press = (code) => {
    const e = Buffer.alloc(32)
    e.writeUInt16LE(1, 8), e.writeUInt16LE(code, 10), e.writeInt32LE(1, 12)
    fs.writeSync(keys, e)
}
const screen = () => fs.readFileSync(fb)
const shot = (name) => fs.writeFileSync(path.join(DIR, name + '.pgm'), Buffer.concat([Buffer.from('P5 600 800 255\n'), screen().map((v) => 255 - v)]))

// Strangers
const talk = (bytes, onHello) => new Promise((resolve) => {
    const c = net.connect(LINK, '127.0.0.1')
    let got = Buffer.alloc(0)
    c.on('connect', () => bytes && c.write(bytes))
    c.on('data', (d) => { got = Buffer.concat([got, d]); onHello?.(c, got) })
    c.on('error', () => {})
    c.on('close', () => resolve(got))
})
const alone = screen()
const said = await talk(Buffer.from('GET / HTTP/1.0\r\nHost: kindle\r\n\r\n'))
check('a stranger learns nothing and is refused', said.length === 20 && said.subarray(0, 4).toString() === 'KDL1', said)
const wrong = await new Promise((resolve) => {
    const c = net.connect(LINK, '127.0.0.1')
    const l = new Line(c, crypto.randomBytes(32), () => resolve('answered'))
    l.onKeys = () => l.send('time\t1\nhome\t!hacked')
    c.on('error', () => {}), c.on('close', () => resolve('refused'))
})
check('the wrong key is refused', wrong === 'refused' && screen().equals(alone))

// A message sent twice
const replay = await new Promise((resolve) => {
    const c = net.connect(LINK, '127.0.0.1')
    const l = new Line(c, key32, (text) => {
        if (text === 'ok') c.write(frame) // the same bytes again
    })
    let frame
    const write = c.write.bind(c)
    l.onKeys = () => {
        c.write = (b) => { frame = b; return write(b) }
        l.send('time\t1')
        c.write = write
    }
    c.on('error', () => {}), c.on('close', () => resolve(true))
})
check('a message sent twice ends the line', replay && (await kindle.says('mac gone')))

const helper = launch('helper', process.execPath, [path.join(ROOT, 'mac/helper.mjs'), settings])
check('the helper finds the Kindle', (await helper.says('Kindle here')) && (await kindle.says('mac here', 2)))
check('Home shows the news', await until(() => !screen().equals(alone)))
await sleep(300)
shot('home')
const second = launch('second', process.execPath, [path.join(ROOT, 'mac/helper.mjs'), settings])
check('a second helper steps back', (await second.says('another helper')) && helper.exitCode === null)
await talk(Buffer.from('KDL1' + 'x'.repeat(16) + '\0\0\0\x01' + 'y'.repeat(17)))
check('a stranger does not cut off the Mac', !kindle.text().split('mac here')[2].includes('mac gone'))

press(RIGHT), press(RIGHT), press(RIGHT), press(PRESS)
await kindle.says('screen Claude')
await sleep(300)
let before = screen()
agents([{ pid: 9, cwd: '/x/one', sessionId: 'abc', name: 'First', status: 'busy' }, { pid: 1, cwd: '/x/two', name: 'Second', status: 'waiting' }])
check('a new session shows within 2 s', await until(() => !screen().equals(before), 2000))
await sleep(300)
shot('dash')
// Inside a session: the first is in tmux, the second is not
file('pane.txt', '⏺ Reading 3 files\n' + '─'.repeat(209) + '\n❯ \n')
press(UP) // the choice stayed with the first session when the second one took the top
await sleep(300)
before = screen()
press(PRESS)
check('Press shows its terminal', (await until(() => !screen().equals(before))) && tmuxLog().includes('capture-pane|-p|-t|%1|'), tmuxLog().join('\n'))
await sleep(500)
shot('live')
before = screen()
file('pane.txt', '⏺ Reading 4 files\n' + '─'.repeat(209) + '\n❯ \n')
check('and follows it', await until(() => !screen().equals(before), 4000))
const record = path.join(DIR, 'projects/-x-one')
fs.mkdirSync(record, { recursive: true })
const says = (text, more) => JSON.stringify({ type: 'assistant', message: { content: [{ type: 'text', text }] }, ...more }) + '\n'
fs.writeFileSync(path.join(record, 'abc.jsonl'), says('An older reply') + says('**All done.** Next: `ship` it.') + says('from a helper', { isSidechain: true }) +
    JSON.stringify({ type: 'user', message: { content: 'x'.repeat(2 << 20) } }) + '\n{"type":"assistant","mess')
press(BACK)
await sleep(300)
const list = screen()
press(DOWN)
await until(() => !screen().equals(list))
press(PRESS)
await sleep(700)
shot('reply')
press(BACK)
press(UP)
check('Back returns to the list', await until(() => screen().equals(list)))

press(RIGHT), press(DOWN)
await sleep(300)
before = screen()
press(PRESS)
check('Press starts Claude in that folder, with Remote Control', await until(() => tmuxLog().includes(
    ['new-session', '-d', '-s', 'kindle-two', '-x', '78', '-y', '28', '-c', path.join(DIR, 'two'), '/bin/zsh', '-lic',
        'exec "$0" --remote-control "$1"', claude, 'two', ''].join('|'))), tmuxLog().join('\n'))
check('the page says so', (await helper.says('start 2: started')) && (await until(() => !screen().equals(before))))
await sleep(300)
shot('start')
await sleep(3000)
press(PRESS)
check('a second press does not start another', (await helper.says('start 2: already running')) &&
    tmuxLog().filter((l) => l.startsWith('new-session')).length === 1)

// The todo, with the task in progress on top
const saved = () => JSON.parse(fs.readFileSync(todoFile)).tasks
press(HOME), press(LEFT), press(LEFT), press(PRESS)
await kindle.says('screen Todo')
await sleep(400)
shot('todo')
press(PRESS)
check('a tick on the Kindle reaches the Mac', await until(() => saved().find((t) => t.id === 5).done))
const post = (c) => fetch('http://localhost:19115/change', { method: 'POST', body: JSON.stringify(c), headers: { origin: 'http://localhost:19115' } })
await sleep(400)
before = screen()
check('a new task on the Mac reaches the Kindle', (await post({ do: 'add', title: 'Water the plants', list: 2, priority: 1 })).ok && await until(() => !screen().equals(before), 2000))
await sleep(300)
shot('todo-added')

// --- The console
const web = 'http://localhost:19115'
const news = async () => {
    const r = await fetch(web + '/news')
    const reader = r.body.getReader()
    let text = ''
    while (!text.includes('\n\n')) text += Buffer.from((await reader.read()).value).toString('utf8')
    await reader.cancel()
    return JSON.parse(text.slice(6)).kindle
}
const tell = (url, body) => fetch(web + url, { method: 'POST', headers: { origin: web }, body: typeof body === 'string' ? body : JSON.stringify(body) })
const key = (code) => tell('/kindle', { do: 'key', code })
const books = path.join(DIR, 'books')
check('the console knows how the Kindle is', await until(async () => { const k = await news(); return k.here && k.battery === 73 && k.screen === 'Todo' && k.free > 0 }), JSON.stringify(await news()))
const seen = Buffer.from(await (await fetch(web + '/screen.png')).arrayBuffer())
fs.writeFileSync(path.join(DIR, 'screen.png'), seen)
{
    const px = zlib.inflateSync(seen.subarray(41, seen.length - 16)) // our own PNG: one IDAT after a fixed head
    let off = 0
    for (let y = 0; y < 800; y++) for (let x = 0; x < 600; x++) off = Math.max(off, Math.abs(px[y * 601 + 1 + x] - (255 - screen()[y * 600 + x])))
    check('and shows its screen, true to 16 greys', px.length === 601 * 800 && off < 17, off)
}
await key(102)
check('its buttons work from there', await until(async () => (await news()).screen === 'Home'))
check('only real buttons', (await key(116)).status === 400 && (await tell('/kindle', { do: 'reboot' })).status === 400)

const big = crypto.randomBytes(300_000)
check('a file arrives whole', (await tell('/send?name=A%20big%20one.pdf', big.toString('latin1'))).ok)
const sentFile = await fetch(web + '/send?name=Real%20book.epub', { method: 'POST', headers: { origin: web }, body: big })
check('a book goes with the books, byte for byte', sentFile.ok && fs.readFileSync(path.join(books, 'Real book.epub')).equals(big))
check('and other things under Quick reads', fs.existsSync(path.join(books, 'Quick reads/A big one.pdf')))
const pasted = await (await tell('/read', { text: '# From the Mac\n\nHello Kindle.' })).json()
check('pasted text too', pasted.name === 'From the Mac.epub' && fs.existsSync(path.join(books, 'Quick reads/From the Mac.epub')))
check('the console lists them', await until(async () => (await news()).files.map((f) => f.name).sort().join() === 'Quick reads/A big one.pdf,Quick reads/From the Mac.epub,Real book.epub'), JSON.stringify((await news()).files))
fs.writeFileSync(path.join(DIR, 'outside.txt'), 'keep me')
check('it cannot delete what is not listed', (await tell('/kindle', { do: 'delete', name: '../outside.txt' })).status === 400 && fs.existsSync(path.join(DIR, 'outside.txt')))
fs.mkdirSync(path.join(books, 'Real book.sdr'))
fs.writeFileSync(path.join(books, 'Real book.sdr/metadata.epub.lua'), 'x')
await tell('/kindle', { do: 'delete', name: 'Real book.epub' })
check('deleting takes the notes along', await until(() => !fs.existsSync(path.join(books, 'Real book.epub')) && !fs.existsSync(path.join(books, 'Real book.sdr'))))

// --- A keyboard, by way of the console
const type = async (...keys) => { for (const k of keys) await tell('/kindle', { do: 'type', key: k }) }
await type('d')
check('a letter opens the Dock', await until(async () => (await news()).screen === 'Dock'))
await sleep(300)
shot('dock')
await tell('/kindle', { do: 'focus' })
check('the Mac starts the focus timer', await until(async () => { const k = await news(); return k.focus === 'work' && k.minutes === 25 }))
await tell('/kindle', { do: 'focus', stop: true })
check('and stops it', await until(async () => (await news()).focus === 'off'))
check('a reminder from the Mac', (await tell('/kindle', { do: 'remind', text: 'Tea in 10m' })).ok && (await news()).reminders[0].title === 'Tea' && Math.abs((await news()).reminders[0].at - Date.now() - 600e3) < 5000, JSON.stringify((await news()).reminders))
const vague = await tell('/kindle', { do: 'remind', text: 'Tea' })
check('one without a time is explained', vague.status === 400 && (await vague.text()).includes('no time in it'))
await tell('/kindle', { do: 'unremind', number: (await news()).reminders[0].number })
check('and it can be taken away', await until(async () => (await news()).reminders.length === 0))
{ // a task: its reminder from the Mac, then moved and deleted on the Kindle
    const open = () => new Todo(todoFile).open()
    await tell('/change', { do: 'add', title: 'First', list: 1, priority: 1 })
    await tell('/change', { do: 'add', title: 'Second', list: 1, priority: 1 })
    const [first, second] = open().filter((t) => ['First', 'Second'].includes(t.title))
    await tell('/change', { do: 'move', id: second.id, after: 0 })
    await tell('/change', { do: 'move', id: first.id, after: 0 })
    await sleep(700) // the list has to be there
    check('the Mac reminds of a task', (await tell('/kindle', { do: 'remindtask', id: first.id, minutes: 90 })).ok && await until(async () => { const r = (await news()).reminders; return r.length === 1 && r[0].task === first.id && r[0].title === 'First' && Math.abs(r[0].at - Date.now() - 5400e3) < 65e3 }), JSON.stringify((await news()).reminders))
    check('and takes it away', (await tell('/kindle', { do: 'remindtask', id: first.id, minutes: 0 })).ok && await until(async () => (await news()).reminders.length === 0))
    for (const key of ['h', 't', 'm', 'down', 'down', 'down', 'down', 'enter', 'down', 'enter']) await tell('/kindle', { do: 'type', key })
    check('a move on the Kindle reaches the Mac', await until(() => open()[0].id === second.id && open()[1].id === first.id), JSON.stringify(open().map((t) => t.title)))
    await sleep(700)
    for (const key of ['left', 'left']) await tell('/kindle', { do: 'type', key })
    check('so does a deletion', await until(() => !open().some((t) => t.id === first.id)) && open().some((t) => t.id === second.id), JSON.stringify(open().map((t) => t.title)))
    await tell('/change', { do: 'delete', id: second.id })
    await sleep(500)
}
check('only keys, not words', (await tell('/kindle', { do: 'type', key: 'rm -rf' })).status === 400 && (await tell('/kindle', { do: 'type', key: 'a\nkey\t102' })).status === 400)
await type('n', ...'Buy milk #pers', 'enter')
check('a task typed on the Kindle lands in the right list', await until(() => saved().some((t) => t.title === 'Buy milk' && t.list === 2)), JSON.stringify(saved().at(-1)))
await sleep(500)
check('once', saved().filter((t) => t.title === 'Buy milk').length === 1)
await type('esc')
await sleep(400)
shot('typed')

// Without Claude Code, and with a Kindle that says what it likes
{
    const fake = net.createServer((c) => {
        const l = new Line(c, key32, (text) => {
            if (text === 'shot') l.send(`shot\t40000\t20480\n${Buffer.alloc(100).toString('base64')}`) // the second piece, never the first
            if (!text.startsWith('time')) return
            l.send(l.twice ? 'ok' : 'ready')
            if (!l.twice) l.send(`now\t87\t0\t900\tHome | bash=/bin/sh param1=-c\t192.168.1.9\t0\toff\t25`), l.send('todonew n1  '), l.send('todonew n2 Real one')
            l.twice = true
        }, true)
    })
    await new Promise((r) => fake.listen(19121, '127.0.0.1', r))
    const alone = file('alone.json', JSON.stringify({ port: 19121, announcePort: 19122, consolePort: 19125, bar: false, kindle: ['127.0.0.1'], key: keyFile,
        todo: path.join(DIR, 'todo/alone.json'), place: path.join(DIR, 'address-alone'), claude: '/nowhere/claude', tmux: '/nowhere/tmux', sessions: '/nowhere/sessions' }))
    const copy = path.join(DIR, 'Kindle Desk.app/Contents/Resources') // it runs from a copy, as the installed one does
    execFileSync('sh', [path.join(ROOT, 'mac/helper.sh'), 'pack', copy])
    const h = launch('alone', process.execPath, [path.join(copy, 'helper.mjs'), alone])
    check('the helper runs without Claude Code', (await h.says('Kindle here')) && h.exitCode === null, h.text())
    const state = async () => JSON.parse(await (await fetch('http://localhost:19125/state')).text())
    const pages = await Promise.all(['', 'console.js', 'app.css', 'todo', 'todo.js'].map(async (p) => (await fetch('http://localhost:19125/' + p)).status))
    check('the copy in the app has every page', pages.every((p) => p === 200), pages.join(' '))
    check('a screen that is no word does not reach the menu', await until(async () => (await state()).kindle.battery === 87) && (await state()).kindle.screen === '', JSON.stringify((await state()).kindle))
    check('a blank task stops nothing, and the next one arrives', await until(async () => (await state()).tasks.some((t) => t.title === 'Real one')) && (await state()).tasks.length === 1, h.text())
    await Promise.race([fetch('http://localhost:19125/screen.png').catch(() => {}), sleep(500)])
    check('nor does half a picture', h.exitCode === null && (await state()).kindle.here, h.text())
    h.kill(), fake.close()
}

before = screen()
helper.kill()
check('the Kindle notices that the Mac is gone, and the todo stays', (await kindle.says('mac gone', 2)) && (await sleep(300), screen().equals(before)))
shot('asleep')

press(UP), press(UP), press(UP), press(UP)
await sleep(200)
const first = saved().find((t) => t.id === 3) // the urgent one on top
press(PRESS)
await sleep(500)
check('a tick with the Mac away waits', !first.done && fs.readFileSync(path.join(DIR, 'todo-copy'), 'latin1').includes('waiting\td\t3'), fs.readFileSync(path.join(DIR, 'todo-copy'), 'latin1'))

// Found by its announcement, while the address in the settings leads nowhere and never answers.
const lost = file('lost.json', JSON.stringify({ ...JSON.parse(fs.readFileSync(settings)), kindle: ['10.255.255.1'], place: path.join(DIR, 'address-new') }))
const finder = launch('finder', process.execPath, [path.join(ROOT, 'mac/helper.mjs'), lost])
await finder.says('helper ready')
const shout = dgram.createSocket('udp4')
check('the helper hears "here I am" at once', await until(async () => {
    shout.send(`KDL1 here ${LINK}`, ANNOUNCE, '127.0.0.1')
    await sleep(400)
    return finder.text().includes('Kindle here, 127.0.0.1')
}, 3000), finder.text())
shout.close()
finder.kill()
await until(() => finder.signalCode || finder.exitCode !== null)
fs.writeFileSync(path.join(DIR, 'address-new'), '127.0.0.1\n')
const back = launch('back', process.execPath, [path.join(ROOT, 'mac/helper.mjs'), lost])
check('without a broadcast, it tries the address it knew', await back.says('Kindle here, 127.0.0.1', 1, 4000), back.text())
check('and arrives when the Mac is back', await until(() => saved().find((t) => t.id === 3).done) && await until(() => !fs.readFileSync(path.join(DIR, 'todo-copy'), 'latin1').includes('waiting')))

// The Kindle does not trust names, even from its own Mac
back.kill()
await until(() => back.exitCode !== null || back.signalCode)
const bad = await new Promise((resolve) => {
    const c = net.connect(LINK, '127.0.0.1')
    const said = []
    const l = new Line(c, key32, (text) => {
        if (text.startsWith('filebad')) said.push(text.split('\t')[2])
        if (said.length === 6) (c.destroy(), resolve(said))
    })
    l.onKeys = () => {
        l.send('time\t' + Date.now())
        for (const name of ['../up.epub', '/etc/x.epub', '.hidden.epub', 'a/b/c.epub', 'run.sh', 'x/../y.epub']) l.send(`file\t${name}\t3\t0\nYWJj`)
        l.send('rm\t../outside.txt')
    }
    setTimeout(() => resolve(said), 4000)
})
check('names that lead out of the books are refused', bad.length === 6 && bad.every((w) => w === 'not a name for a book') && fs.existsSync(path.join(DIR, 'outside.txt')) && !fs.existsSync(path.join(DIR, 'up.epub')), bad)

kindle.kill('SIGTERM')
check('the Kindle stops cleanly, no undefined behaviour',
    (await until(() => kindle.exitCode === 0)) && kindle.text().includes('stopped') && !kindle.text().includes('runtime error'), kindle.text())
console.log(`pictures in ${DIR}\n${failed} failed`)
process.exit(failed ? 1 : 0)
