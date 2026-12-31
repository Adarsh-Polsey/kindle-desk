# Using it

| Button | Does |
| --- | --- |
| Pad on Home | chooses an icon; Up goes to the clock, where the centre opens the Dock |
| Up, down, centre | choose and open a row; on Todo, the centre ticks a task |
| Right on Todo | writes a new task or reminder with the keyboard on the screen |
| Left on Todo and Read | deletes: the first press asks, the second one does it |
| Left, right, page buttons | the other page of Claude; the page buttons also move through a session |
| Menu | on Home: Settings. On the Dock: turns the screen. On a task: a reminder, in progress, moving it. In a game: pauses. On Focus: stops the timer |
| Back | up one screen |
| Home | Home, from anywhere, books included |
| Keyboard | the last book at its page; again to go back |

## Todo and reminders

The list is sorted by what is in progress, then by priority. A task that you move keeps its place until its priority
changes, or it is started or stopped. The Kindle shows open tasks and what was done in the last day, up to 60.

A line that ends in a time becomes a reminder and not a task: "Tea in 10m", "Bank at 18:30", "Dentist tomorrow at
9". A task can have one too: Menu on it, then minutes, hours or days from now.

- In its last 30 minutes, a bell at the edge has the minutes left.
- When it rings: the centre means done, and Back brings it again in 10 minutes. For a task, done means the task
  too, and Menu only stops the reminder.
- When nobody answers on battery, the Kindle rests after 10 minutes and rings again 10 minutes later, three times.
  Then the reminder waits until you look.

While the Mac is away you can write 40 new tasks. They go to the Mac when it is back.

## Reading

The page buttons, left and right turn the page. The centre or Menu opens a menu: chapters, go to, text size,
thickness, letters, spacing, and turning the screen. A PDF also has how to show it. What you choose counts for
every book. Back goes to the list.

## Left alone

The Dock comes after 5 minutes, but never over a book, a session or a running game. On battery the Kindle sleeps after
an hour, until the power switch or a reminder wakes it. A book keeps its page meanwhile. It does not sleep while the
timer runs, over a half typed text, or while it charges. Settings has these times, Wi-Fi, and the length of Focus and of
a game session.

Slide the power switch to put it to sleep at once, and again to wake it. When something else wakes it and nobody presses
a button, it sleeps again after 2 minutes. On the charger the switch only darkens the screen.

The last row of Settings, pressed twice, goes to the Kindle's own reader. From there, KUAL → Start desk comes back.

## The top edge

It has only what cannot wait: the focus timer, a reminder that is near, and the number of Claude sessions that need
you. That last one goes once you have seen them on the Claude page.

## The console, http://localhost:9103

**Kindle Desk** in Applications opens it, and only your Mac can. It shows the Kindle's screen with working buttons and the books on it, and sends it:

- a web page, Markdown or pasted text, as a small EPUB with the article and its pictures
- EPUB, PDF, TXT, HTML, DOCX, FB2, MOBI, CBZ and pictures, as they are

**http://localhost:9103/todo** has the todo: `n` adds a task, and a click on a title opens its notes, priority, list
and reminder.

## The menu bar

| Shortcut | Does |
| --- | --- |
| Ctrl-Opt-K | types on the Kindle: a small window takes your keyboard while it is in front |
| Ctrl-Opt-N | a new task or reminder; `#name` at its end picks the list |
| Ctrl-Opt-F | starts, pauses or goes on with the focus timer |

It also sends what you copied, a file, or the page open in Brave. For another browser built on Chromium, change
`BROWSER` in `mac/bar/kindle.1m.sh` and run `mac/helper.sh install` again.

With a keyboard: arrows, Enter, Esc, Page Up and Down, Space for the next page. `r` `t` `f` `c` `g` `d` `s` open Read,
Todo, Focus, Claude, Games, the Dock and Settings. `h` is Home, `b` the last book, `m` Menu, `n` a new task.
