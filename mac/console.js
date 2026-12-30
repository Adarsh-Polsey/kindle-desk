// The console: the helper sends how the Kindle is after every change, and this draws it.
(() => {
    const $ = (id) => document.getElementById(id)
    const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c])
    const icon = (inner) => `<svg width="14" height="14" viewBox="0 0 14 14" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${inner}</svg>`
    const DEVICE = icon('<rect x="3" y="1.5" width="8" height="11" rx="1.8"/><path d="M6 10.3h2"/>')
    const TASKS = icon('<rect x="2" y="2" width="10" height="10" rx="2.5"/><path d="M4.8 7.1 6.3 8.6 9.3 5.5"/>')
    const QUICK = 'Quick reads/'
    let k = null // the Kindle
    let tasks = 0
    let confirm = null
    let busy = 0

    let toastTimer
    function toast(text) {
        $('toast').textContent = text
        $('toast').hidden = false
        clearTimeout(toastTimer)
        toastTimer = setTimeout(() => ($('toast').hidden = true), 4000)
    }

    async function post(url, body) {
        try {
            const r = await fetch(url, { method: 'POST', body: body instanceof Blob ? body : JSON.stringify(body) })
            if (r.ok) return r.status === 204 ? {} : await r.json()
            const why = await r.text()
            toast(why[0].toUpperCase() + why.slice(1))
        } catch {
            toast('The Mac helper is not running')
        }
        return null
    }

    const size = (n) => (n < 1024 ? `${n} B` : n < 1 << 20 ? `${Math.round(n / 1024)} KB` : `${(n / (1 << 20)).toFixed(1)} MB`)
    const when = (ms) => {
        const d = new Date(ms)
        const today = d.toDateString() === new Date().toDateString()
        return d.toLocaleString(undefined, today ? { hour: '2-digit', minute: '2-digit', hour12: false } : { day: 'numeric', month: 'short' })
    }

    function item(f) {
        const name = f.name.replace(/^.*\//, '')
        return `<div class="item"><span class="t" title="${esc(name)}">${esc(name.replace(/\.epub$/, ''))}</span><span class="m">${size(f.size)} · ${when(f.at)}</span>
            <span class="do"><button type="button" class="btn" data-open="${esc(f.name)}">Open</button><button type="button" class="btn warn" data-delete="${esc(f.name)}">${confirm === f.name ? 'Click again' : 'Delete'}</button></span></div>`
    }

    function render() {
        $('side').innerHTML = `<div class="ws"><span class="logo">K</span>Kindle</div>
            <div class="nav"><a href="/" aria-current="page"><span class="ico">${DEVICE}</span><span class="lab">Console</span></a><a href="/todo"><span class="ico">${TASKS}</span><span class="lab">Todo</span><span class="n">${tasks}</span></a></div>
            <div class="kindle${k.here ? ' here' : ''}"><i class="dot"></i>Kindle ${k.here ? 'connected' : 'away'}</div>`
        $('facts').innerHTML = k.here
            ? [`<span class="on">Connected</span>`, k.battery >= 0 && `<span>${k.battery}%${k.charging ? ', charging' : ''}</span>`, k.free && `<span>${k.free > 1024 ? (k.free / 1024).toFixed(1) + ' GB' : k.free + ' MB'} free</span>`,
                k.focus && k.focus !== 'off' && `<span class="on">${{ work: 'Focus', break: 'Break', paused: 'Focus paused', ready: 'Ready for the next round' }[k.focus]}${k.focus === 'ready' ? '' : `, ${k.minutes} min`}</span>`,
                k.screen && `<span>Showing ${esc(k.screen)}</span>`, k.address && `<span>${esc(k.address)}</span>`].filter(Boolean).join('')
            : '<span>Asleep or away. It must be on the same Wi-Fi, or on the cable.</span>'
        $('device').classList.toggle('away', !k.here)
        $('screen').dataset.turned = k.turned ?? 0
        document.querySelectorAll('.key').forEach((b) => (b.disabled = !k.here))
        $('typing').disabled = !k.here
        if (!k.here && typing) setTyping(false)
        $('go').disabled = !k.here || busy > 0
        $('sending').textContent = k.sending ? `Sending ${Math.round(k.sending.part * 100)}%` : busy ? 'Preparing' : ''

        $('reminders').innerHTML = (k.reminders ?? []).map((r) => `<div class="item"><span class="t">${esc(r.title)}</span><span class="m">${new Date(r.at).toLocaleString(undefined, { weekday: new Date(r.at).toDateString() === new Date().toDateString() ? undefined : 'short', hour: '2-digit', minute: '2-digit', hour12: false })}</span><span class="do"><button type="button" class="btn warn" data-unremind="${r.number}">Remove</button></span></div>`).join('')

        const newest = (a, b) => b.at - a.at
        const quick = k.files.filter((f) => f.name.startsWith(QUICK)).sort(newest)
        const books = k.files.filter((f) => !f.name.startsWith(QUICK)).sort(newest)
        $('files').innerHTML = `<h2>On the Kindle<span class="cnt">${k.files.length || ''}</span></h2>` +
            (quick.length ? `<div class="sub-h">Quick reads</div>${quick.map(item).join('')}` : '') +
            (books.length ? `<div class="sub-h">Books</div>${books.map(item).join('')}` : '') +
            (k.files.length ? '' : `<div class="in"><p>${k.here ? 'Nothing yet. Send it something to read.' : 'Shown when the Kindle is connected.'}</p></div>`)

    }

    // --- The screen: a new picture every few seconds while someone looks, and soon after a button
    let loading = false
    async function look() {
        if (!k?.here || loading || document.hidden) return
        loading = true
        try {
            const r = await fetch('/screen.png')
            if (r.ok) {
                const old = $('screen').src
                $('screen').src = URL.createObjectURL(await r.blob())
                if (old) URL.revokeObjectURL(old)
            }
        } catch {} // the next look tries again
        loading = false
    }
    setInterval(look, 3000)
    document.addEventListener('visibilitychange', look)

    // --- Sending
    async function send(jobs) {
        busy += jobs.length
        render()
        for (const job of jobs) {
            const done = await job()
            busy--
            if (done) toast(`${done.name.replace(/\.epub$/, '')} is on the Kindle`)
            render()
        }
    }
    const open = () => $('open').checked
    const sendFiles = (list) => send([...list].map((f, i, all) => () => post(`/send?name=${encodeURIComponent(f.name)}${open() && i === all.length - 1 ? '&open' : ''}`, f)))

    $('send').addEventListener('submit', async (e) => {
        e.preventDefault()
        const text = $('text').value.trim()
        if (!text) return $('text').focus()
        const url = /^(https?:\/\/\S+|[\w-]+(\.[\w-]+)+(\/\S*)?)$/i.test(text)
        await send([async () => {
            const done = await post('/read', { [url ? 'url' : 'text']: text, open: open() })
            if (done) $('text').value = ''
            return done
        }])
    })
    $('remind').addEventListener('submit', async (e) => {
        e.preventDefault()
        const text = $('remind-text').value.trim()
        if (text && (await post('/kindle', { do: 'remind', text }))) $('remind-text').value = ''
    })
    $('file').addEventListener('change', () => {
        sendFiles($('file').files)
        $('file').value = ''
    })
    // Anywhere on the page will do.
    const over = (on) => (e) => {
        e.preventDefault()
        $('drop').classList.toggle('over', on)
    }
    document.addEventListener('dragover', over(true))
    document.addEventListener('dragleave', over(false))
    document.addEventListener('drop', (e) => {
        over(false)(e)
        const text = e.dataTransfer.getData('text/uri-list') || e.dataTransfer.getData('text/plain')
        if (e.dataTransfer.files.length) sendFiles(e.dataTransfer.files)
        else if (text) $('text').value = text
    })

    document.addEventListener('click', async (e) => {
        const b = e.target.closest('button')
        if (!b) return
        if (b.dataset.key || b.dataset.type) {
            await post('/kindle', b.dataset.type ? { do: 'type', key: b.dataset.type } : { do: 'key', code: Number(b.dataset.key) })
            setTimeout(look, 500)
        } else if (b.dataset.unremind) {
            await post('/kindle', { do: 'unremind', number: Number(b.dataset.unremind) })
        } else if (b.dataset.open) {
            if (await post('/kindle', { do: 'open', name: b.dataset.open })) toast('Opening it on the Kindle')
        } else if (b.dataset.delete) {
            const name = b.dataset.delete
            if (confirm === name) {
                confirm = null
                await post('/kindle', { do: 'delete', name })
            } else {
                confirm = name
                setTimeout(() => confirm === name && ((confirm = null), render()), 3000)
            }
            render()
        }
    })

    // --- The keyboard. Off until asked, so that nothing typed here by habit ends up there.
    let typing = false
    const NAMES = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right', Enter: 'enter', Escape: 'esc', Backspace: 'back', PageUp: 'pgup', PageDown: 'pgdn', Home: 'home' }
    function setTyping(on) {
        typing = on
        $('typing').setAttribute('aria-pressed', on)
        $('typing').textContent = on ? 'Keyboard is on the Kindle. Stop' : 'Use my keyboard on the Kindle'
        $('device').classList.toggle('typing-on', on)
    }
    $('typing').addEventListener('click', () => {
        setTyping(!typing)
        $('typing').blur() // or Space and Enter would press it again
    })
    let line = Promise.resolve() // one after another, so letters keep their order
    let looking
    document.addEventListener('keydown', (e) => {
        if (!typing || e.metaKey || e.ctrlKey || e.altKey || e.target.matches('input,textarea')) return
        const key = NAMES[e.key] ?? (/^[\x20-\x7e]$/.test(e.key) ? e.key : null)
        if (!key) return
        e.preventDefault()
        line = line.then(() => post('/kindle', { do: 'type', key }))
        clearTimeout(looking)
        looking = setTimeout(look, 350)
    })

    const news = new EventSource('/news')
    news.onmessage = (e) => {
        const data = JSON.parse(e.data)
        const was = k
        k = data.kindle
        tasks = data.tasks.filter((t) => !t.done).length || ''
        render()
        if (!was?.here || was.screen !== k.screen) look()
    }
    news.onerror = () => {
        if (k) (k = { ...k, here: false }), render()
        else $('facts').textContent = 'The Mac helper is not running.'
    }
})()
