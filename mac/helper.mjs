#!/usr/bin/env node
// Runs on the Mac and does for the Kindle what it cannot: it brings Claude's sessions, folders to start
// Claude in and the todo, and serves the console (site.mjs), which sends it things to read (reads.mjs)
// and passes on what is typed there.
//
// The Mac dials the Kindle (src/link.h has the line's rules); nothing on the network can dial the
// Mac. The Kindle can ask only a few things: "start N", N being a line of `start` in settings.json,
// "view ID", to see one session's screen, "todo ID STATE", to tick a task, put it in progress or delete it,
// "todonew KEY TITLE", to add one, and "todomove ID AFTER". There is no way to send a command, to type to Claude or
// to approve something.
import { execFile } from 'node:child_process'
import crypto from 'node:crypto'
import dgram from 'node:dgram'
import fs from 'node:fs'
import net from 'node:net'
import os from 'node:os'
import path from 'node:path'
import { pathToFileURL } from 'node:url'
import { serve } from './site.mjs'
import { Todo } from './todo.mjs'

const MAGIC = Buffer.from('KDL1')
const LABEL = Buffer.from('kindle-desk link 1')
const HELLO = 20
const TAG = 16
const MAX_TEXT = 32 * 1024
const HOUR = 3600 * 1000
const PIECE = 20 * 1024
const KEYS = /^(up|down|left|right|enter|esc|back|pgup|pgdn|home|turn|[\x20-\x7e])$/ // src/ui.h, ui_type
const BUTTONS = [29, 102, 103, 104, 105, 106, 108, 109, 139, 158, 191, 193, 194] // src/keys.h

// --- The encrypted line ---------------------------------------------------------------------------

/** One side of the line, on a connected socket. `onText` gets each message that is really from the other side. */
export class Line {
    constructor(socket, key, onText, asKindle = false) { // the tests also play the Kindle, which speaks first
        Object.assign(this, { socket, key, onText, asKindle, buf: Buffer.alloc(0), in: 0, out: 0 })
        this.random = crypto.randomBytes(16)
        if (asKindle) socket.write(Buffer.concat([MAGIC, this.random]))
        socket.on('data', (d) => {
            try {
                this.#take(d)
            } catch (e) {
                socket.destroy(e)
            }
        })
    }

    #take(data) {
        this.buf = Buffer.concat([this.buf, data])
        if (!this.outKey) {
            if (this.buf.length < HELLO) return
            if (!this.buf.subarray(0, 4).equals(MAGIC)) throw new Error('not a Kindle of ours')
            const theirs = this.buf.subarray(4, HELLO)
            const [first, second] = this.asKindle ? [this.random, theirs] : [theirs, this.random]
            const both = crypto.createHash('blake2b512').update(Buffer.concat([this.key, LABEL, first, second])).digest()
            const [toKindle, toMac] = [both.subarray(0, 32), both.subarray(32)]
            this.outKey = this.asKindle ? toMac : toKindle
            this.inKey = this.asKindle ? toKindle : toMac
            this.buf = this.buf.subarray(HELLO)
            if (!this.asKindle) this.socket.write(Buffer.concat([MAGIC, this.random]))
            this.onKeys?.()
        }
        while (this.buf.length >= 4) {
            const n = this.buf.readUInt32BE(0)
            if (n > MAX_TEXT) throw new Error('message too long')
            if (this.buf.length < 4 + n + TAG) return
            const d = crypto.createDecipheriv('chacha20-poly1305', this.inKey, nonce(this.in++), { authTagLength: TAG })
            d.setAAD(this.buf.subarray(0, 4), { plaintextLength: n })
            d.setAuthTag(this.buf.subarray(4 + n, 4 + n + TAG))
            const text = Buffer.concat([d.update(this.buf.subarray(4, 4 + n)), d.final()]) // throws when it is not theirs
            this.buf = this.buf.subarray(4 + n + TAG)
            this.onText(text.toString('utf8'))
        }
    }

    send(text) {
        const plain = Buffer.from(text, 'utf8')
        const head = Buffer.alloc(4)
        head.writeUInt32BE(plain.length)
        const c = crypto.createCipheriv('chacha20-poly1305', this.outKey, nonce(this.out++), { authTagLength: TAG })
        c.setAAD(head, { plaintextLength: plain.length })
        this.socket.write(Buffer.concat([head, c.update(plain), c.final(), c.getAuthTag()]))
    }
}

function nonce(count) {
    const n = Buffer.alloc(12)
    n.writeBigUInt64LE(BigInt(count))
    return n
}

// --- What the Kindle shows ------------------------------------------------------------------------

const ORDER = ['!needs you', 'working', 'your turn', 'done', 'idle']

/** One word for a session. `status` is what its terminal does now; `state` is only there for background jobs. */
export function statusOf(session, now) {
    if (session.status === 'waiting') return '!needs you' // a permission prompt: it cannot go on
    // A background job that asked something. After a while that is an open question, no emergency.
    if (session.state === 'blocked' && now - (session.since ?? now) < HOUR / 2) return '!needs you'
    if (session.status === 'busy') return 'working'
    if (session.state && !['working', 'blocked'].includes(session.state)) return session.state === 'completed' ? 'done' : session.state
    return now - (session.since ?? now) > 12 * HOUR ? 'idle' : 'your turn'
}

/** What the Kindle calls a session. A background job that has ended has no process any more. */
const keyOf = (s) => String(s.pid ?? s.id)

/** The Kindle draws plain ASCII, one line, no tabs. */
export function plain(s, max = 78) {
    return s
        .replace(/[\u2018\u2019]/g, "'")
        .replace(/[\u201c\u201d]/g, '"')
        .replace(/[\u2013\u2014]/g, '-')
        .replace(/\u2026/g, '...')
        .replace(/\u20b9/g, 'Rs ')
        .normalize('NFKD')
        .replace(/[^\x20-\x7e]/g, '')
        .replace(/ +/g, ' ')
        .trim()
        .slice(0, max)
}

export function pageText(sessions, folders, now) {
    const rows = sessions
        .map((s) => ({ status: statusOf(s, now), name: plain(s.name || path.basename(s.cwd)), folder: plain(path.basename(s.cwd), 40), id: keyOf(s), since: s.since ?? 0 }))
        .sort((a, b) => rank(a.status) - rank(b.status) || b.since - a.since)
    const counts = ORDER.slice(0, 3)
        .map((status) => [rows.filter((r) => r.status === status).length, status])
        .filter(([n]) => n > 0)
        .slice(0, 2)
    const urgent = counts[0]?.[1][0] === '!'
    const line = counts.map(([n, status]) => `${n} ${n > 1 && status === '!needs you' ? 'need you' : status.replace('!', '')}`).join(', ')
    return [
        `home\t${urgent ? '!' : ''}${line || 'nothing running'}`,
        ...rows.slice(0, 32).map((r) => `claude\t${r.status}\t${r.name}\t${r.folder}\t${r.id}`),
        ...folders.map((f) => `start\t${f.label}\t${f.note}`),
    ].join('\n')
}

function rank(status) {
    const i = ORDER.indexOf(status)
    return i < 0 ? 3 : i // a state we do not know yet, such as a failed job
}

// --- Inside one session, as src/view.h wants it ---------------------------------------------------

const COLS = 78
const LINES = 140
const LOOKS_LIKE = { '❯': '>', '∷': ':', '⏺': '●', '⎿': '└', '✻': '✶', '✽': '✶', '✳': '✶', '✢': '✶', '☐': '□', '☒': '■', '✔': '✓', '✘': '✗', '⏵': '▶', '⏸': '=', '⏹': '■', '◐': '◕', '↳': '└', '⧉': '□', '₹': 'Rs ', '\u00a0': ' ', '\t': '    ' }
const DRAWABLE = /[\x20-\x7e\u00a1-\u017f\u2010-\u2027\u2190-\u2193\u2500-\u25ff⚠⚡✓✕✗✶❮❯➔➜➝➞\n]/u

/** Only characters the Kindle's font has, each one cell wide. */
export function drawable(text) {
    return [...text.replace(/\r/g, '').replace(/[\ufe00-\ufe0f\u200b-\u200d\u{1f3fb}-\u{1f3ff}]/gu, '')]
        .map((c) => LOOKS_LIKE[c] ?? (DRAWABLE.test(c) ? c : '?'))
        .join('')
}

/** Fits text for a wide terminal into COLS: rules are cut, gaps closed, and the rest wrapped between words. */
export function fit(text) {
    const out = []
    for (const raw of drawable(text).split('\n')) {
        let line = raw.trimEnd()
        if (line.length > COLS && /^\s*[─━═╌]{20}/.test(line)) line = line.replace(/([─━═╌])\1+/g, (run, c) => c.repeat(Math.max(3, run.length - line.length + COLS))).slice(0, COLS)
        if (line.length > COLS) line = line.replace(/(\S) {3,}(?=\S)/g, '$1  ')
        if (!line && !out.at(-1)) continue // one empty line is enough
        const indent = ' '.repeat(Math.min(line.search(/\S|$/), 12))
        while (line.length > COLS) {
            const space = line.lastIndexOf(' ', COLS)
            const at = space > indent.length + COLS / 3 ? space : COLS
            out.push(line.slice(0, at).trimEnd())
            line = indent + line.slice(at).trimStart()
        }
        out.push(line)
    }
    while (out.length && !out.at(-1)) out.pop()
    return out
}

/** The last thing Claude said, from the end of the session's own record. */
function lastReply(config, session) {
    const file = path.join(config.projects, session.cwd.replace(/[^A-Za-z0-9]/g, '-'), `${session.sessionId}.jsonl`)
    const fd = fs.openSync(file, 'r')
    try {
        const size = fs.fstatSync(fd).size
        for (let back = 1 << 20; ; back *= 4) {
            const from = Math.max(0, size - back)
            const buf = Buffer.alloc(size - from)
            fs.readSync(fd, buf, 0, buf.length, from)
            for (const line of buf.toString('utf8').split('\n').slice(from ? 1 : 0).reverse()) {
                if (!line.includes('"assistant"')) continue
                let d
                try {
                    d = JSON.parse(line)
                } catch {
                    continue // still being written
                }
                if (d.type !== 'assistant' || d.isSidechain) continue
                const text = d.message.content.filter((b) => b.type === 'text').map((b) => b.text).join('\n').trim()
                if (text) return text.replace(/\*\*|`/g, '')
            }
            if (!from || back >= 16 << 20) return ''
        }
    } finally {
        fs.closeSync(fd)
    }
}

async function viewText(config, session, id) {
    const message = (kind, lines) => {
        const keep = kind === 'live' ? lines.slice(-LINES) : lines.slice(0, LINES)
        while (Buffer.byteLength(keep.join('\n')) > MAX_TEXT - 200) kind === 'live' ? keep.shift() : keep.pop()
        return `view\t${id}\t${kind}\n${keep.join('\n')}`
    }
    if (!session) return message('gone', ['This session has ended.'])
    const pane = /%\d+$/.exec(session.tmux ?? '')?.[0]
    if (pane) {
        const { ok, out } = await run(config.tmux, ['capture-pane', '-p', '-t', pane])
        if (ok) return message('live', fit(out))
    }
    try {
        return message('reply', fit(lastReply(config, session) || 'Nothing said yet.'))
    } catch (e) {
        return message('reply', ['No record of this session: ' + (e.code ?? e.message)])
    }
}

// --- The Mac --------------------------------------------------------------------------------------

export function loadSettings(file) {
    let s = { start: [], kindle: ['192.168.15.244'] } // the cable's address
    try {
        if (fs.existsSync(file)) s = { ...s, ...JSON.parse(fs.readFileSync(file, 'utf8')) }
    } catch (e) {
        throw new Error(`${file} is not good JSON: ${e.message}`)
    }
    for (const name of ['start', 'kindle']) {
        if (!Array.isArray(s[name]) || !s[name].every((v) => typeof v === 'string')) throw new Error(`"${name}" in ${file} must be a list of texts`)
    }
    const home = (p) => p.replace(/^~(?=\/)/, os.homedir())
    const names = s.start.map((p) => path.basename(p))
    return {
        port: 9101,
        announcePort: 9102,
        consolePort: 9103,
        claude: path.join(os.homedir(), '.local/bin/claude'),
        tmux: '/opt/homebrew/bin/tmux',
        shell: '/bin/zsh',
        sessions: path.join(os.homedir(), '.claude/sessions'),
        projects: path.join(os.homedir(), '.claude/projects'),
        jobs: path.join(os.homedir(), '.claude/jobs'),
        ...s,
        key: home(s.key ?? '~/.config/kindle-desk/key'),
        todo: home(s.todo ?? '~/.config/kindle-desk/todo.json'),
        place: home(s.place ?? '~/.config/kindle-desk/address'),
        start: s.start.map((p, i) => {
            const label = names.filter((n) => n === names[i]).length > 1 ? p.split('/').slice(-2).join('/') : names[i]
            return { dir: home(p), label: plain(label, 40), tmux: 'kindle-' + label.replace(/[^A-Za-z0-9-]/g, '-') }
        }),
    }
}

function run(file, args) {
    return new Promise((resolve) => {
        execFile(file, args, { timeout: 10_000, cwd: os.homedir(), maxBuffer: 4 << 20 }, (error, stdout, stderr) =>
            resolve({ ok: !error, out: stdout, error: error && (stderr.trim() || error.message) }),
        )
    })
}

/** Claude Code's own list, with two things only its session files say: since when, and which tmux pane. */
async function claudeSessions(config) {
    if (path.isAbsolute(config.claude) && !fs.existsSync(config.claude)) return [] // not everybody has it
    const { ok, out, error } = await run(config.claude, ['agents', '--json'])
    if (!ok) throw new Error(`claude agents: ${error}`)
    return JSON.parse(out).map((s) => {
        let own = {}
        try {
            own = JSON.parse(fs.readFileSync(path.join(config.sessions, `${s.pid}.json`), 'utf8'))
        } catch {} // it ended just now, or a later version keeps this elsewhere
        let since = own.statusUpdatedAt
        if (s.id) {
            try {
                since = Date.parse(JSON.parse(fs.readFileSync(path.join(config.jobs, s.id, 'state.json'), 'utf8')).updatedAt) || since
            } catch {}
        }
        return { ...s, since: since ?? s.startedAt, tmux: own.tmux, remote: !!own.bridgeSessionId }
    })
}

/** The note beside each folder, read from what is running and never remembered. */
async function folderNotes(config, sessions, now) {
    const { ok, out } = await run(config.tmux, ['list-sessions', '-F', '#{session_name}\t#{session_created}'])
    const created = new Map(ok ? out.trim().split('\n').map((l) => l.split('\t')) : [])
    return config.start.map((f) => {
        const at = created.get(f.tmux)
        const there = sessions.find((s) => s.tmux?.startsWith(f.tmux + ':'))
        const note = !at ? '' : there?.remote ? 'on your phone' : now - at * 1000 < 25_000 ? 'starting' : '!see the Mac'
        return { label: f.label, note }
    })
}

/** Starts Claude in folder n, in tmux and with Remote Control on. One per folder. */
export async function start(config, n) {
    const f = config.start[n - 1]
    if (!f) return 'no such folder'
    if (!fs.statSync(f.dir, { throwIfNoEntry: false })?.isDirectory()) return 'the folder is gone'
    if ((await run(config.tmux, ['has-session', '-t', `=${f.tmux}`])).ok) return 'already running'
    // A login shell, so Claude has the same PATH as in a terminal. The label is an argument, not code. In a
    // folder's name tmux would read a single # as the start of a format.
    const { ok, error } = await run(config.tmux, ['new-session', '-d', '-s', f.tmux, '-x', String(COLS), '-y', '28', '-c', f.dir.replaceAll('#', '##'),
        config.shell, '-lic', `exec "$0" --remote-control "$1"`, config.claude, f.label])
    return ok ? 'started' : error
}

// --- Keeping it going -----------------------------------------------------------------------------

function isPrivate(ip) {
    return net.isIPv4(ip) && /^(10\.|192\.168\.|172\.(1[6-9]|2\d|3[01])\.|127\.)/.test(ip)
}

/** The menu bar item (bar/kindle.1m.sh) looks once a minute; this makes it look now. */
function refreshBar() {
    execFile('/usr/bin/pgrep', ['-x', 'SwiftBar'], (none) => none || execFile('/usr/bin/open', ['-g', 'swiftbar://refreshplugin?name=kindle'], () => {}))
}

/** The time, and how many minutes east of UTC we are. */
const clock = () => `time\t${Date.now()}\t${-new Date().getTimezoneOffset()}`

const log = (...words) => console.log(new Date().toTimeString().slice(0, 8), ...words)

function main() {
    const config = loadSettings(process.argv[2] ?? path.join(os.homedir(), '.config/kindle-desk/settings.json'))
    const hex = fs.readFileSync(config.key, 'utf8').trim()
    if (!/^[0-9a-f]{64}$/.test(hex)) throw new Error(`${config.key} is not 64 hex characters`)
    const key = Buffer.from(hex, 'hex')

    let line = null // the Kindle, once it has proved itself
    const silent = new Map() // address -> why it did not answer, so that is said once
    const dialing = new Map() // address -> socket: side by side, so one that is dead does not hold up the others
    let last = fs.existsSync(config.place) ? fs.readFileSync(config.place, 'utf8').trim() : null // its Wi-Fi address, last we knew
    let shown = ''
    let startedAt = 0
    let problem = ''
    let busy = false
    let again = false
    let sessions = []
    let viewing = null // the session the Kindle has open
    let viewed = ''
    const todo = new Todo(config.todo)
    let now = {} // how the Kindle says it is
    let files = []
    let reminders = []
    let sending = null // the file that is on its way
    let waiting = {} // for the Kindle's answer: file, shot

    async function refresh(force) {
        if (!line) return
        if (busy) {
            again = true
            return
        }
        busy = true
        try {
            const now = Date.now()
            sessions = await claudeSessions(config)
            const text = pageText(sessions, await folderNotes(config, sessions, now), now) + `\n${todo.forKindle(now, plain)}`
            if (line && (force || text !== shown)) {
                shown = text
                line.send(`${clock()}\n${text}`)
            }
            problem = ''
        } catch (e) {
            if (e.message !== problem) log('cannot read the sessions:', (problem = e.message))
            shown = ''
            line?.send(`${clock()}\nhome\t!cannot read sessions\n${todo.forKindle(Date.now(), plain)}`) // so the line stays up
        }
        busy = false
        if (again) {
            again = false
            refresh()
        }
    }

    async function look() {
        const id = viewing
        if (!line || !id) return
        const text = await viewText(config, sessions.find((s) => keyOf(s) === id), id)
        if (line && viewing === id && text !== viewed) line.send((viewed = text))
    }

    // A word that the menu bar shows. SwiftBar runs what stands behind a "|", so nothing but letters may come through.
    const word = (s) => (/^[A-Za-z0-9 ]{1,20}$/.test(s ?? '') ? s : '')

    const refused = (why) => Object.assign(new Error(why), { refused: true })

    // --- What the Kindle sends

    function takeShot(text) {
        const [, total, offset, body] = /^shot\t(\d+)\t(\d+)\n(.*)$/s.exec(text) ?? []
        const w = waiting.shot
        if (!w || total === undefined) return
        if (offset === '0') w.parts = []
        if (!w.parts) return // the rest of a picture that nobody waits for any more
        w.parts.push(Buffer.from(body, 'base64'))
        const all = Buffer.concat(w.parts)
        if (all.length >= Number(total)) (waiting.shot = null), w.resolve(all)
    }

    function notify(title, text, sound) {
        if (config.bar === false) return
        execFile('/usr/bin/osascript', ['-e', 'on run a', '-e', 'display notification (item 2 of a) with title (item 1 of a) sound name (item 3 of a)', '-e', 'end run', '--', title, text, sound], () => {})
    }

    /** The Kindle has no speaker, so the Mac says when the focus timer changes. */
    function focusNews(was) {
        if (!was || was === now.focus || config.bar === false) return
        const words = was === 'work' && now.focus === 'break' ? [`Break, ${now.minutes} minutes`, 'Well done. Look away for a while.', 'Glass']
            : was === 'break' && now.focus === 'ready' ? ['Ready for the next round?', 'Press the centre button on the Kindle.', 'Submarine'] : null
        if (words) notify(...words)
        refreshBar()
    }

    function fromKindle(text) {
        const [kind, ...words] = text.split('\n', 1)[0].split('\t')
        if (kind === 'now') {
            const [battery, charging, free, screen, address, turned, focus, minutes] = words
            const was = now.focus
            now = { battery: Number(battery), charging: charging === '1', free: Number(free), screen: word(screen), address, turned: Number(turned), focus: word(focus), minutes: Number(minutes) }
            focusNews(was)
            if (address !== last && isPrivate(address ?? '')) fs.writeFileSync(config.place, (last = address) + '\n')
        } else if (kind === 'files') {
            files = text.split('\n').slice(1).map((l) => l.split('\t')).map(([name, size, at]) => ({ name, size: Number(size), at: Number(at) * 1000 }))
        } else if (kind === 'reminders') {
            reminders = text.split('\n').slice(1).map((l) => l.split('\t')).map(([at, title, task, number]) => ({ at: Number(at) * 1000, title, task: Number(task) || null, number: Number(number) }))
            waiting.remind?.resolve(true)
        } else if (kind === 'remindbad') {
            return waiting.remind?.reject(refused('there is no time in it. Try "Tea in 10m" or "Bank at 18:30"'))
        } else if (kind === 'due') {
            notify('Reminder', words[0], 'Ping')
            return
        } else if (kind === 'filegot') {
            return waiting.file?.resolve(Number(words[1]))
        } else if (kind === 'filebad') {
            return waiting.file?.reject(refused(words[1]))
        } else if (kind === 'shot') {
            return takeShot(text)
        } else {
            return
        }
        page.tell()
    }

    // --- What the console asks

    const answer = (what, ms) => new Promise((resolve, reject) => {
        const timer = setTimeout(() => reject(refused('the Kindle did not answer')), ms)
        const done = (f) => (v) => (clearTimeout(timer), f(v))
        waiting[what] = { resolve: done(resolve), reject: done(reject) }
    })
    const needKindle = () => line ?? (() => { throw refused('the Kindle is not connected') })()

    async function sendFile(name, bytes, open) {
        const to = needKindle()
        try {
            for (let at = 0; at < bytes.length; ) {
                if (line !== to) throw refused('the Kindle went away')
                const got = answer('file', 20_000)
                to.send(`file\t${name}\t${bytes.length}\t${at}\n${bytes.subarray(at, at + PIECE).toString('base64')}`)
                at = await got
                sending = { name, part: at / bytes.length }
                page.tell()
            }
            log('sent a file,', bytes.length, 'bytes')
            to.send('ls')
            if (open) to.send(`open\t${name}`)
        } finally {
            sending = null
            page.tell()
        }
    }

    let queue = Promise.resolve() // one file at a time
    let shot = null
    const kindle = {
        state: () => ({ here: !!line, ...(line && now), files, reminders, sending }),
        send(name, bytes, open) {
            needKindle()
            const mine = queue.then(() => sendFile(name, bytes, open))
            queue = mine.catch(() => {})
            return mine
        },
        shot() {
            const to = needKindle()
            shot ??= (to.send('shot'), answer('shot', 10_000)).finally(() => (shot = null)) // two pages looking are one question
            return shot
        },
        ask(q) {
            const to = needKindle()
            const known = files.some((f) => f.name === q.name)
            if (q.do === 'key' && BUTTONS.includes(q.code)) to.send(`key\t${q.code}`)
            else if (q.do === 'open' && known) to.send(`open\t${q.name}`)
            else if (q.do === 'delete' && known) to.send(`rm\t${q.name}`)
            else if (q.do === 'type' && KEYS.test(q.key)) to.send(`type\t${q.key}`)
            else if (q.do === 'remind' && typeof q.text === 'string' && /^[^\n\t]{1,120}$/.test(q.text)) {
                const taken = answer('remind', 5000)
                to.send(`remind\t${plain(q.text, 120)}`)
                return taken
            } else if (q.do === 'remindtask' && Number.isInteger(q.id) && Number.isInteger(q.minutes) && q.minutes >= 0 && q.minutes <= 60 * 24 * 60) {
                const taken = answer('remind', 5000)
                to.send(`remindtask\t${q.id}\t${q.minutes}`)
                return taken
            } else if (q.do === 'unremind' && Number.isInteger(q.number)) to.send(`unremind\t${q.number}`)
            else if (q.do === 'focus') to.send(q.stop ? 'focus\tstop' : 'focus')
            else throw refused('no such thing to do')
        },
    }

    async function onText(text) {
        if (/^(now|files|filegot|filebad|shot|reminders|due)[\t\n]/.test(text) || ['files', 'reminders', 'remindbad'].includes(text)) return fromKindle(text)
        const view = /^view(?: ([0-9a-f]{1,12}))?$/.exec(text)
        if (view) {
            viewing = view[1] ?? null
            viewed = ''
            return look()
        }
        const task = /^todo (\d{1,9}) ([opdx])$/.exec(text)
        if (task) {
            try {
                todo.change(task[2] === 'x' ? { do: 'delete', id: Number(task[1]) } : { do: 'set', id: Number(task[1]), state: task[2] })
            } catch (e) {
                if (!e.refused) log('todo:', e.message)
                refresh(true) // the task is gone: say so with the list as it is
            }
            return
        }
        const moved = /^todomove (\d{1,9}) (\d{1,9})$/.exec(text)
        if (moved) {
            try {
                todo.change({ do: 'move', id: Number(moved[1]), after: Number(moved[2]) })
            } catch {
                refresh(true)
            }
            return
        }
        const [, key, title] = /^todonew (n[0-9a-f]{1,10}) (.{1,80})$/.exec(text) ?? []
        if (key) {
            todo.addTyped(key, title)
            refresh(true)
            return
        }
        const n = /^start ([1-9]\d?)$/.exec(text)?.[1]
        if (!n) return
        if (Date.now() - startedAt < 3000) return log(`start ${n}: too soon after the last one`)
        startedAt = Date.now()
        log(`start ${n}:`, await start(config, Number(n)))
        refresh()
    }

    function dial(host) {
        if (line || dialing.has(host)) return
        const socket = net.connect({ host, port: config.port })
        dialing.set(host, socket)
        const patience = setTimeout(() => socket.destroy(), 8000)
        let heard = Date.now()
        const mine = new Line(socket, key, (text) => {
            heard = Date.now()
            if (line && line !== mine) return socket.destroy()
            if (!line) {
                clearTimeout(patience)
                line = mine
                for (const other of dialing.values()) if (other !== socket) other.destroy()
                silent.clear()
                log('Kindle here,', host)
                if (config.bar !== false) setTimeout(refreshBar, 1500) // when it has said how it is
                page.tell()
                line.send('ls')
                refresh(true)
            }
            onText(text).catch((e) => log('not done:', e.message))
        })
        mine.onKeys = () => mine.send(clock()) // proves us, and sets the clock
        const beat = setInterval(() => {
            if (line !== mine) return
            if (Date.now() - heard > 45_000) return socket.destroy()
            refresh(true)
        }, 20_000)
        socket.setNoDelay(true)
        socket.on('error', (e) => {
            if (silent.get(host) !== e.code) log(`${host} does not answer:`, e.code)
            silent.set(host, e.code)
        })
        socket.on('close', () => {
            clearTimeout(patience)
            clearInterval(beat)
            dialing.delete(host)
            if (line === mine) {
                line = null
                viewing = null
                now = {}
                for (const w of Object.values(waiting)) w?.reject(refused('the Kindle went away'))
                waiting = {}
                log('Kindle gone')
                if (config.bar !== false) refreshBar()
                page.tell()
            }
        })
    }

    // The Kindle says "here I am" every 5 s while it is alone, which finds it at a new address. Not every
    // Wi-Fi passes that on, so the addresses we know are tried as well. The port also keeps a second
    // helper out.
    const ears = dgram.createSocket('udp4')
    ears.on('message', (text, from) => {
        if (text.toString('latin1') === `KDL1 here ${config.port}` && isPrivate(from.address)) dial(from.address)
    })
    ears.on('error', (e) => {
        log(e.code === 'EADDRINUSE' ? 'another helper is running' : e.message)
        process.exit(1)
    })
    ears.bind(config.announcePort)

    const page = serve(todo, config.consolePort, kindle)
    page.server.on('error', (e) => log(`no console on port ${config.consolePort}:`, e.code))
    todo.changed.add(() => refresh())

    const knock = () => [last, ...config.kindle].filter((host) => isPrivate(host ?? '')).forEach(dial)
    setInterval(knock, 5000)
    knock()

    let soon
    const changed = () => {
        clearTimeout(soon)
        soon = setTimeout(refresh, 700)
    }
    let watching = false
    const watch = () => { // Claude Code may come later
        if (watching || !fs.existsSync(config.sessions)) return
        watching = true
        fs.watch(config.sessions, changed).on('error', () => (watching = false))
    }
    watch()
    setInterval(watch, 60_000)
    setInterval(() => Date.now() - startedAt < 40_000 && refresh(), 2000) // a start in progress
    setInterval(look, 3000)
    log('helper ready')
}

if (import.meta.url === pathToFileURL(fs.realpathSync(process.argv[1] ?? '/')).href) {
    try {
        main()
    } catch (e) {
        log('cannot start:', e.message)
        process.exit(1)
    }
}
