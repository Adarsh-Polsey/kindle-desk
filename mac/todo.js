// The todo page. The helper sends the whole list after every change (from here or the Kindle), and the
// page draws it again.
(() => {
    const PRI = { 1: 'Urgent', 2: 'High', 3: 'Medium', 4: 'Low', 0: 'No priority' }
    const ORDER = [1, 2, 3, 4, 0]
    const $ = (id) => document.getElementById(id)
    const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c])
    const svg = (size, inner) => `<svg width="${size}" height="${size}" viewBox="0 0 ${size} ${size}" aria-hidden="true">${inner}</svg>`
    const stroke = (d, w = 1.5) => `<path d="${d}" fill="none" stroke="currentColor" stroke-width="${w}" stroke-linecap="round" stroke-linejoin="round"/>`
    const ICON = {
        check: svg(10, stroke('M2 5.2 4.1 7.2 8 3', 1.6)),
        chev: svg(12, stroke('M3 4.5 6 7.5 9 4.5')),
        plus: svg(14, stroke('M7 2.5v9M2.5 7h9')),
        more: svg(14, '<path d="M3 7h.01M7 7h.01M11 7h.01" stroke="currentColor" stroke-width="2" stroke-linecap="round"/>'),
        all: svg(14, '<rect x="2" y="2" width="10" height="10" rx="2.5" fill="none" stroke="currentColor" stroke-width="1.4"/>' + stroke('M4.8 7.1 6.3 8.6 9.3 5.5', 1.4)),
        device: svg(14, '<rect x="3" y="1.5" width="8" height="11" rx="1.8" fill="none" stroke="currentColor" stroke-width="1.4"/>' + stroke('M6 10.3h2', 1.4)),
        bell: svg(14, stroke('M3 10.2h8M4.2 10V6.6a2.8 2.8 0 0 1 5.6 0V10M7 3.6V2.6M6.3 12h1.4', 1.3)),
        prog: svg(14, '<circle cx="7" cy="7" r="6" fill="none" stroke="var(--accent)" stroke-width="1.5"/><path d="M7 3.5a3.5 3.5 0 0 1 0 7z" fill="var(--accent)"/>'),
    }
    function priIcon(p) {
        if (p === 1) return svg(16, '<rect x="1.5" y="1.5" width="13" height="13" rx="3.5" fill="var(--pri-1)"/><path d="M8 4.6v4.1M8 11.1v.2" stroke="var(--bg)" stroke-width="1.8" stroke-linecap="round"/>')
        if (!p) return svg(16, '<path d="M2.5 8h2M7 8h2M11.5 8h2" stroke="var(--pri-0)" stroke-width="1.5" stroke-linecap="round"/>')
        return svg(16, [5, 8, 11].map((h, i) => `<rect x="${2 + i * 4.5}" y="${13 - h}" width="3" height="${h}" rx="1" fill="var(--pri-${i < 5 - p ? p : 'off'})"/>`).join(''))
    }

    const saved = JSON.parse(localStorage.getItem('todo') ?? '{}')
    const view = { list: null, group: 'list', hideDone: false, collapsed: {}, ...saved }
    const now = { open: null, adding: null, draft: null, newList: false, confirm: null, recent: new Set() }
    let data = null
    const keep = () => localStorage.setItem('todo', JSON.stringify(view))

    let toastTimer
    function toast(text) {
        $('toast').textContent = text
        $('toast').hidden = false
        clearTimeout(toastTimer)
        toastTimer = setTimeout(() => ($('toast').hidden = true), 3200)
    }

    async function change(c, url = '/change') {
        try {
            const r = await fetch(url, { method: 'POST', body: JSON.stringify(c) })
            if (r.ok) return true
            toast('Not saved: ' + (await r.text()))
        } catch {
            toast('Not saved: the Mac helper is not running')
        }
        return false
    }

    const task = (id) => data.tasks.find((t) => t.id === id)
    const list = (id) => data.lists.find((l) => l.id === id)
    // As todo.mjs, placeOf: where it was put, or else by priority and list.
    const place = (t) => t.place ?? (t.inProgress ? -1e7 : 0) + ORDER.indexOf(t.priority) * 1e6 + data.lists.indexOf(list(t.list)) * 1e4 + t.id
    const rank = (a, b) => place(a) - place(b) || a.id - b.id
    const bell = (t) => data.kindle.reminders?.find((r) => r.task === t.id)
    const when = (ms) => new Date(ms).toLocaleString(undefined, { weekday: new Date(ms).toDateString() === new Date().toDateString() ? undefined : 'short', hour: '2-digit', minute: '2-digit', hour12: false })
    const base = () => data.tasks.filter((t) => !view.list || t.list === view.list).sort(rank)

    function side() {
        const open = (l) => data.tasks.filter((t) => !t.done && (!l || t.list === l.id)).length
        $('side').innerHTML = `<div class="ws"><span class="logo">K</span>Kindle</div>
            <div class="nav"><a href="/"><span class="ico">${ICON.device}</span><span class="lab">Console</span></a><a href="/todo" aria-current="page"><span class="ico">${ICON.all}</span><span class="lab">Todo</span></a></div>
            <div class="nav"><div class="nav-h">Tasks</div><button type="button" data-act="all" aria-current="${!view.list}"><span class="ico"><i class="dot" data-color="var(--faint)"></i></span><span class="lab">All tasks</span><span class="n">${open()}</span></button></div>
            <div class="nav"><div class="nav-h">Lists</div>${data.lists.map((l) => `<button type="button" data-act="list" data-id="${l.id}" aria-current="${view.list === l.id}"><span class="ico"><i class="dot" data-color="${esc(l.color)}"></i></span><span class="lab">${esc(l.name)}</span><span class="n">${open(l)}</span></button>`).join('')}
            ${now.newList ? '<input id="new-list" maxlength="40" placeholder="List name" aria-label="List name">' : `<button type="button" class="new" data-act="newlist"><span class="ico">${ICON.plus}</span><span class="lab">New list</span></button>`}</div>
            <div class="kindle${data.kindle.here ? ' here' : ''}"><i class="dot"></i>Kindle ${data.kindle.here ? 'connected' : 'away'}</div>`
    }

    function hero() {
        const all = base()
        const done = all.filter((t) => t.done).length
        const next = all.find((t) => !t.done && !t.inProgress)
        const name = view.list ? list(view.list).name : 'Todo'
        $('crumb').innerHTML = `<span>Todo</span>${view.list ? `<span class="sep">›</span><span class="cur">${esc(name)}</span>` : ''}`
        $('hero').innerHTML = `<h1>${esc(name)}</h1>` +
            (all.length ? `<div class="meter"><span><b>${done}</b> of ${all.length} done</span><span class="bar"><i data-width="${Math.round((done / all.length) * 100)}"></i></span></div>` : '') +
            (next ? `<button type="button" class="next" data-act="jump" data-id="${next.id}"><span class="lbl">Next up</span><span>${esc(next.title)}</span></button>`
                : all.length && done === all.length ? '<div class="calm">All done here.</div>' : '')
        for (const g of ['list', 'priority']) $('g-' + g).setAttribute('aria-pressed', view.group === g)
        $('hide-done').setAttribute('aria-pressed', view.hideDone)
    }

    function row(t, section) {
        const l = list(t.list)
        const open = now.open === `${section}:${t.id}`
        const tag = `<span class="tag"><i class="dot" data-color="${esc(l.color)}"></i>${esc(l.name)}</span>`
        return `<div class="row${t.done ? ' done' : ''}${open ? ' open' : ''}" id="${section}-${t.id}">
            <span class="pri" title="${PRI[t.priority]}">${priIcon(t.priority)}</span><span class="rid">${t.id}</span>
            <button type="button" class="chk${t.inProgress ? ' prog' : ''}" role="checkbox" aria-checked="${t.done}" aria-label="${esc(t.title)}${t.inProgress ? ', in progress' : ''}" data-act="tick" data-id="${t.id}">${ICON.check}</button>
            <button type="button" class="ttl" data-act="open" data-id="${t.id}" data-section="${section}" aria-expanded="${open}">${esc(t.title)}</button>
            <span class="tags">${bell(t) ? `<span class="tag">${ICON.bell}${when(bell(t).at)}</span>` : ''}${t.inProgress && section !== 'prog' ? `<span class="tag prog">${ICON.prog}In progress</span>` : ''}${section === 'prog' || view.group === 'priority' ? tag : ''}</span></div>` +
            (open ? detail(t) : '')
    }

    function detail(t) {
        const done = t.done && new Date(t.doneAt).toLocaleDateString(undefined, { day: 'numeric', month: 'short' })
        return `<div class="detail">
            <input data-field="title" data-id="${t.id}" value="${esc(t.title)}" maxlength="200" aria-label="Title">
            <textarea data-field="note" data-id="${t.id}" maxlength="5000" placeholder="Notes" aria-label="Notes">${esc(t.note)}</textarea>
            <div class="prio" role="group" aria-label="Priority"><span class="lbl">Priority</span>${ORDER.map((p) => `<button type="button" data-act="priority" data-id="${t.id}" data-val="${p}" aria-pressed="${t.priority === p}">${priIcon(p)}${PRI[p]}</button>`).join('')}</div>
            <div class="prio" role="group" aria-label="List"><span class="lbl">List</span>${data.lists.map((l) => `<button type="button" data-act="move" data-id="${t.id}" data-val="${l.id}" aria-pressed="${t.list === l.id}"><i class="dot" data-color="${esc(l.color)}"></i>${esc(l.name)}</button>`).join('')}</div>
            ${t.done ? '' : `<form class="prio" data-remind="${t.id}"><span class="lbl">Remind</span><input type="number" id="remind-n" min="1" max="999" value="30" aria-label="How many"><select id="remind-unit" aria-label="Unit"><option value="1">minutes</option><option value="60">hours</option><option value="1440">days</option></select><button type="submit">Set</button>${bell(t) ? `<button type="button" data-act="unremind" data-id="${t.id}">${ICON.bell}${when(bell(t).at)}, take away</button>` : ''}</form>`}
            <div class="acts">${done ? `<span class="meta">Done ${done}</span>` : `<button type="button" class="btn${t.inProgress ? '' : ' primary'}" data-act="progress" data-id="${t.id}">${t.inProgress ? 'Remove from In progress' : 'Mark in progress'}</button>`}
            ${t.done ? '' : `<button type="button" class="btn" data-act="up" data-id="${t.id}">Move up</button><button type="button" class="btn" data-act="down" data-id="${t.id}">Move down</button>`}
            <button type="button" class="btn warn" data-act="delete" data-id="${t.id}">${now.confirm === t.id ? 'Click again to delete' : 'Delete'}</button></div></div>`
    }

    function addRow() {
        const d = now.draft
        const options = (items, on) => items.map(([v, name]) => `<option value="${v}"${v === on ? ' selected' : ''}>${esc(name)}</option>`).join('')
        return `<form class="addrow" id="add" autocomplete="off"><input id="add-title" value="${esc(d.title)}" placeholder="Task title" maxlength="200" aria-label="Task title">
            <select id="add-list" aria-label="List">${options(data.lists.map((l) => [l.id, l.name]), d.list)}</select>
            <select id="add-priority" aria-label="Priority">${options(ORDER.map((p) => [p, PRI[p]]), d.priority)}</select>
            <button type="submit" class="btn primary">Add</button><button type="button" class="btn" data-act="stop-adding">Close</button></form>`
    }

    function group(key, icon, name, items, empty) {
        const shut = !!view.collapsed[key]
        const shown = items.filter((t) => !view.hideDone || !t.done || now.recent.has(t.id))
        const own = key.startsWith('l') && list(Number(key.slice(1)))
        return `<div class="group"><div class="gh${key === 'prog' ? ' prog' : ''}" data-collapsed="${shut}">
            <button type="button" class="chev" data-act="fold" data-key="${key}" aria-expanded="${!shut}" aria-label="${shut ? 'Expand' : 'Collapse'} ${esc(name)}">${ICON.chev}</button>${icon}<span class="name">${esc(name)}</span>
            <span class="cnt">${key === 'prog' ? items.length : `${items.filter((t) => t.done).length} / ${items.length}`}</span>
            ${key === 'prog' ? '' : `<span class="end">${own ? `<button type="button" class="more" data-act="editlist" data-id="${own.id}" aria-label="Rename or delete ${esc(name)}">${ICON.more}</button>` : ''}<button type="button" class="add" data-act="add" data-key="${key}" aria-label="Add a task to ${esc(name)}">${ICON.plus}</button></span>`}</div>
            ${own && now.editList === own.id ? `<form class="addrow" id="edit-list" autocomplete="off"><input id="list-name" value="${esc(own.name)}" maxlength="40" aria-label="List name"><button type="submit" class="btn primary">Rename</button>${items.length ? '' : `<button type="button" class="btn warn" data-act="droplist" data-id="${own.id}">Delete list</button>`}<button type="button" class="btn" data-act="stop-editing">Close</button></form>` : ''}
            ${shut ? '' : (now.adding === key ? addRow() : '') + (shown.map((t) => row(t, key)).join('') || (now.adding === key ? '' : `<div class="empty">${empty}</div>`))}</div>`
    }

    function render() {
        if (!data) return
        if (view.list && !list(view.list)) view.list = null
        // What is being typed must survive news from the Kindle.
        const focus = document.activeElement
        const typing = focus?.matches('input,textarea,select') && { id: focus.id, field: focus.dataset.field, value: focus.value, at: focus.selectionStart }
        side()
        hero()
        const all = base()
        const lists = view.list ? [list(view.list)] : data.lists
        const groups = view.group === 'list'
            ? lists.map((l) => group('l' + l.id, `<i class="dot" data-color="${esc(l.color)}"></i>`, l.name, all.filter((t) => t.list === l.id), 'No tasks. Press + to add one.'))
            : ORDER.map((p) => [p, all.filter((t) => t.priority === p)]).filter(([p, items]) => items.length || now.adding === 'p' + p || (!p && !all.length))
                .map(([p, items]) => group('p' + p, `<span class="pri">${priIcon(p)}</span>`, PRI[p], items, 'No tasks. Press + to add one.'))
        $('list').innerHTML = group('prog', ICON.prog, 'In progress', all.filter((t) => t.inProgress), 'Nothing in progress. Open a task and choose Mark in progress.') + groups.join('')
        // Set here because the page's rules allow no inline styles from data.
        document.querySelectorAll('[data-color]').forEach((e) => (e.style.background = e.dataset.color))
        document.querySelectorAll('[data-width]').forEach((e) => (e.style.width = e.dataset.width + '%'))
        if (typing) {
            const same = typing.id ? $(typing.id) : typing.field && document.querySelector(`.detail [data-field="${typing.field}"]`)
            if (same) {
                same.value = typing.value
                same.focus()
                if (typing.at != null) same.setSelectionRange?.(typing.at, typing.at)
            }
        }
    }

    function add(key) {
        view.collapsed[key] = false
        now.adding = key
        now.draft = { title: '', list: key[0] === 'l' ? Number(key.slice(1)) : (view.list ?? data.lists[0].id), priority: key[0] === 'p' ? Number(key.slice(1)) : 0 }
        render()
        $('add-title').focus()
    }

    function shift(id, by) {
        const all = base().filter((t) => !t.done)
        const key = now.open.split(':')[0]
        const group = all.filter((t) => key === 'prog' ? t.inProgress : key[0] === 'l' ? t.list === Number(key.slice(1)) : t.priority === Number(key.slice(1)))
        const other = group[group.findIndex((t) => t.id === id) + by]
        if (!other) return
        const whole = data.tasks.filter((t) => !t.done).sort(rank).filter((t) => t.id !== id)
        const at = whole.indexOf(other) + (by > 0 ? 1 : 0)
        change({ do: 'move', id, after: at ? whole[at - 1].id : 0 })
    }

    const acts = {
        all: () => (view.list = null),
        list: (b) => (view.list = view.list === b.id ? null : b.id),
        group: (b) => ((view.group = b.val), (now.adding = null)),
        hidedone: () => (view.hideDone = !view.hideDone),
        fold: (b) => (view.collapsed[b.key] = !view.collapsed[b.key]),
        open: (b) => ((now.open = now.open === `${b.section}:${b.id}` ? null : `${b.section}:${b.id}`), (now.confirm = null)),
        'stop-adding': () => (now.adding = null),
        'stop-editing': () => (now.editList = null),
        tick(b) {
            const t = task(b.id)
            if (!t.done) {
                now.recent.add(t.id) // it stays in sight for a moment when done tasks are hidden
                setTimeout(() => (now.recent.delete(t.id), render()), 1400)
            }
            change({ do: 'set', id: t.id, state: t.done ? 'o' : 'd' })
        },
        progress: (b) => void change({ do: 'set', id: b.id, state: task(b.id).inProgress ? 'o' : 'p' }),
        priority: (b) => void change({ do: 'set', id: b.id, priority: Number(b.val) }),
        move: (b) => void change({ do: 'set', id: b.id, list: Number(b.val) }),
        delete(b) {
            if (now.confirm === b.id) return void change({ do: 'delete', id: b.id })
            now.confirm = b.id
            setTimeout(() => now.confirm === b.id && ((now.confirm = null), render()), 3000)
        },
        jump(b) {
            const key = view.group === 'list' ? 'l' + task(b.id).list : 'p' + task(b.id).priority
            view.collapsed[key] = false
            now.open = `${key}:${b.id}`
            render()
            $(`${key}-${b.id}`)?.scrollIntoView({ block: 'center', behavior: 'smooth' })
        },
        // Past the task before or after it in the group that is open.
        up: (b) => shift(b.id, -1),
        down: (b) => shift(b.id, 1),
        unremind: (b) => void change({ do: 'remindtask', id: b.id, minutes: 0 }, '/kindle'),
        add: (b) => add(b.key),
        newlist() {
            now.newList = true
            render()
            $('new-list').focus()
        },
        editlist(b) {
            now.editList = now.editList === b.id ? null : b.id
            render()
            $('list-name')?.focus()
        },
        droplist: (b) => void change({ do: 'deleteList', id: b.id }),
    }

    document.addEventListener('click', (e) => {
        const b = e.target.closest('[data-act]')
        if (!b || !data) return
        const { act, id, key, val, section } = b.dataset
        acts[act]({ id: Number(id), key, val, section })
        keep()
        render()
    })
    document.addEventListener('input', (e) => {
        if (e.target.id === 'add-title') now.draft.title = e.target.value
        if (e.target.id === 'add-list') now.draft.list = Number(e.target.value)
        if (e.target.id === 'add-priority') now.draft.priority = Number(e.target.value)
    })
    // Not on 'change': the page may have been drawn again while someone was typing.
    document.addEventListener('focusout', (e) => {
        const { field, id } = e.target.dataset ?? {}
        const t = field && task(Number(id))
        if (t && e.target.value.trim() !== t[field]) change({ do: 'set', id: t.id, [field]: e.target.value })
    })
    document.addEventListener('submit', async (e) => {
        e.preventDefault()
        if (e.target.id === 'add' && now.draft.title.trim()) {
            const { title, list, priority } = now.draft
            if (await change({ do: 'add', title, list, priority })) {
                now.draft.title = $('add-title').value = ''
                $('add-title').focus()
            }
        }
        if (e.target.dataset.remind) change({ do: 'remindtask', id: Number(e.target.dataset.remind), minutes: Math.round(Number($('remind-n').value) * Number($('remind-unit').value)) }, '/kindle')
        if (e.target.id === 'edit-list' && (await change({ do: 'renameList', id: now.editList, name: $('list-name').value }))) {
            now.editList = null
            render()
        }
    })
    document.addEventListener('keydown', async (e) => {
        const typing = e.target.matches('input,textarea,select')
        if (e.key === 'Escape') {
            if (e.target.dataset?.field) return e.target.blur()
            Object.assign(now, { adding: null, newList: false, editList: null })
            render()
        } else if (e.key === 'Enter' && e.target.id === 'new-list') {
            if (await change({ do: 'addList', name: e.target.value })) now.newList = false
            render()
        } else if (e.key === 'n' && !typing && !e.metaKey && !e.ctrlKey && data) {
            e.preventDefault()
            add(view.group === 'list' ? 'l' + (view.list ?? data.lists[0].id) : 'p0')
        }
    })

    const news = new EventSource('/news')
    news.onmessage = (e) => {
        data = JSON.parse(e.data)
        render()
    }
    news.onerror = () => data || ($('list').innerHTML = '<div class="state">The Mac helper is not running.</div>')
})()
