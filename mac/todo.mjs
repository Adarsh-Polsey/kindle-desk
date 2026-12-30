// The todo, shared by this Mac and the Kindle and by nobody else. It is one JSON file. The
// page (todo.html, todo.js) is part of the console (site.mjs); the Kindle gets its lines through helper.mjs.
import fs from 'node:fs'
import path from 'node:path'

const COLORS = ['#5E6AD2', '#26B5A0', '#F2994A', '#E5689B', '#4EA7FC', '#D9A13B', '#4CB782', '#9B8AFB']
const PRIORITIES = [1, 2, 3, 4, 0] // urgent first, none last
const DAY = 24 * 3600 * 1000
const FOR_KINDLE = 60
const STATES = { o: { done: false, inProgress: false }, p: { done: false, inProgress: true }, d: { done: true, inProgress: false } }

const refuse = (why) => {
    throw Object.assign(new Error(why), { refused: true })
}
const line = (v, max, what) => {
    const s = typeof v === 'string' ? v.replace(/\s+/g, ' ').trim() : ''
    return s && s.length <= max ? s : refuse(`${what} must be 1 to ${max} characters`)
}

/** Where a task stands: where it was put, or else in progress first, then by priority and list. Small is high. */
export function placeOf(task, lists) {
    if (typeof task.place === 'number') return task.place
    return (task.inProgress ? -1e7 : 0) + PRIORITIES.indexOf(task.priority) * 1e6 + lists.findIndex((l) => l.id === task.list) * 1e4 + task.id
}

export class Todo {
    constructor(file) {
        this.file = file
        this.changed = new Set() // called after every change
        this.heard = new Map() // the key of a task typed on the Kindle -> its id here, or 0 when it is none
        this.data = fs.existsSync(file)
            ? JSON.parse(fs.readFileSync(file, 'utf8')) // a damaged file stops us, rather than being replaced by an empty one
            : { next: 1, tasks: [], lists: [{ id: 1, name: 'Work', color: COLORS[0] }, { id: 2, name: 'Personal', color: COLORS[1] }] }
    }

    #task(id) {
        return this.data.tasks.find((t) => t.id === id) ?? refuse('no such task')
    }

    #list(id) {
        return this.data.lists.find((l) => l.id === id) ?? refuse('no such list')
    }

    /** One change from the page or the Kindle. Throws, and changes nothing, when it makes no sense or cannot be kept. */
    change(c, key) {
        const before = this.data
        this.data = structuredClone(before)
        try {
            this.#apply(c, key)
            this.#save()
        } catch (e) {
            this.data = before
            throw e
        }
        for (const f of this.changed) f()
    }

    #apply(c, key) {
        const { tasks, lists } = this.data
        const now = new Date().toISOString()
        if (c.do === 'add') {
            const task = { title: line(c.title, 200, 'a title'), list: this.#list(c.list).id, priority: PRIORITIES.includes(c.priority) ? c.priority : 0 }
            tasks.push({ id: this.data.next++, ...task, done: false, inProgress: false, note: '', createdAt: now, key })
        } else if (c.do === 'quick') { // from a single line: "Call the bank #personal"
            this.#apply(this.fromLine(line(c.text, 240, 'a task')), key)
        } else if (c.do === 'set') {
            const t = this.#task(c.id)
            const to = {}
            if ('title' in c) to.title = line(c.title, 200, 'a title')
            if ('note' in c) to.note = typeof c.note === 'string' && c.note.length <= 5000 ? c.note.trim() : refuse('a note is at most 5000 characters')
            if ('list' in c) to.list = this.#list(c.list).id
            if ('priority' in c) to.priority = PRIORITIES.includes(c.priority) ? c.priority : refuse('no such priority')
            if ('state' in c) {
                const s = STATES[c.state] ?? refuse('no such state')
                Object.assign(to, s, { doneAt: s.done ? (t.doneAt ?? now) : undefined })
            }
            // A new state or priority gives it a new place, too.
            if ((to.priority ?? t.priority) !== t.priority || (to.inProgress ?? t.inProgress) !== t.inProgress) delete t.place
            Object.assign(t, to)
        } else if (c.do === 'move') { // right after another task, or to the top (0)
            const t = this.#task(c.id)
            const open = this.open().filter((o) => o !== t)
            const at = c.after ? open.indexOf(this.#task(c.after)) + 1 : 0
            if (t.done || (c.after && !at)) refuse('a done task has no place')
            const [before, after] = [open[at - 1], open[at]].map((o) => o && placeOf(o, lists))
            t.place = before === undefined ? (after ?? 0) - 1000 : after === undefined ? before + 1000 : (before + after) / 2
        } else if (c.do === 'delete') {
            tasks.splice(tasks.indexOf(this.#task(c.id)), 1)
        } else if (c.do === 'addList') {
            const id = Math.max(0, ...lists.map((l) => l.id)) + 1
            lists.push({ id, name: line(c.name, 40, 'a name'), color: COLORS[(id - 1) % COLORS.length] })
        } else if (c.do === 'renameList') {
            this.#list(c.id).name = line(c.name, 40, 'a name')
        } else if (c.do === 'deleteList') {
            const l = this.#list(c.id)
            if (tasks.some((t) => t.list === l.id)) refuse('the list still has tasks')
            if (lists.length === 1) refuse('keep one list')
            lists.splice(lists.indexOf(l), 1)
        } else {
            refuse('no such change')
        }
    }

    /** "Call the bank #personal" goes to the list that starts so; without one, to the first list. */
    fromLine(text) {
        const [, title, name] = /^(.*?)(?: #(\S+))?$/.exec(text)
        const { lists } = this.data
        const list = lists.find((l) => name && l.name.toLowerCase().startsWith(name.toLowerCase()))
        return { do: 'add', title: list ? title : text, list: (list ?? lists[0]).id, priority: 0 }
    }

    /** A task typed on the Kindle. It sends the task again until it hears of its key, so the same key adds nothing twice. */
    addTyped(key, text) {
        const known = () => this.data.tasks.find((t) => t.key === key)?.id
        if (!known()) {
            try {
                this.change({ do: 'quick', text }, key)
            } catch (e) {
                if (!e.refused) throw e // it could not be kept: the Kindle has it still, and sends it again
            }
        }
        this.heard.set(key, known() ?? 0)
    }

    #save() {
        fs.mkdirSync(path.dirname(this.file), { recursive: true })
        const tmp = this.file + '.new'
        fs.writeFileSync(tmp, JSON.stringify(this.data, null, 1), { mode: 0o600, flush: true })
        fs.renameSync(tmp, this.file) // so a crash leaves the old list or the new one, never half
    }

    /** The open tasks in their order. */
    open() {
        const { tasks, lists } = this.data
        return tasks.filter((t) => !t.done).sort((a, b) => placeOf(a, lists) - placeOf(b, lists) || a.id - b.id)
    }

    /** What the Kindle shows: the open tasks in their order, and what was done in the last day. */
    forKindle(now, plain) {
        const { tasks, lists } = this.data
        const open = this.open()
        const done = tasks.filter((t) => t.done && now - Date.parse(t.doneAt) < DAY).sort((a, b) => Date.parse(b.doneAt) - Date.parse(a.doneAt))
        const lineOf = (t) => {
            const state = t.done ? 'd' : t.inProgress ? 'p' : 'o'
            return `todo\t${state}${t.priority}\t${plain(t.title) || 'Task ' + t.id}\t${plain(lists.find((l) => l.id === t.list).name, 40)}\t${t.id}`
        }
        const typed = new Map([...tasks.filter((t) => t.key && now - Date.parse(t.createdAt) < DAY).map((t) => [t.key, t.id]), ...this.heard])
        const has = [...typed].map(([key, id]) => `has\t${key}\t${id}`)
        const beyond = open.slice(FOR_KINDLE, FOR_KINDLE + 800).map((t) => `also\t${t.id}`) // it keeps their reminders
        return ['todos', ...has, ...[...open, ...done].slice(0, FOR_KINDLE).map(lineOf), ...beyond].join('\n')
    }
}
