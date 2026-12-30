-- SPDX-License-Identifier: AGPL-3.0-or-later
-- Copyright (C) 2026 Adarsh Polsey
-- KOReader draws the pages, and nothing else of it is ever seen. Goes in koreader/patches/, its own place for this.
--
--   Page buttons, left, right   turn the page
--   Centre, Menu                our menu: chapters, go to, text size, thickness, letters, spacing, which way up
--   Back, Home, Keyboard        close the book; desk knows which one it was, and what to show then
--
-- Its add-ons are not loaded, its menus have no button, and every book opens with the same look. desk.sh runs
-- the Wi-Fi, so KOReader must not switch it.

local Blitbuffer = require("ffi/blitbuffer")
local Device = require("device")
local Event = require("ui/event")
local Font = require("ui/font")
local Geom = require("ui/geometry")
local InputContainer = require("ui/widget/container/inputcontainer")
local TextWidget = require("ui/widget/textwidget")
local UIManager = require("ui/uimanager")
local Input, Screen = Device.input, Device.screen

local floor, max, min = math.floor, math.max, math.min
local BLACK, WHITE, GREY = Blitbuffer.COLOR_BLACK, Blitbuffer.COLOR_WHITE, Blitbuffer.gray(0.62)
local TEXT, BOLD = "kindle/jakarta_medium.ttf", "kindle/jakarta_extrabold.ttf"
local SIDE = 20 -- between the edge and the boxes

-- --- What can be chosen, for all books together --------------------------------------------------------

local SIZES = { 16, 18, 20, 22, 24, 27, 30, 34, 38 }
local FLOW = { 0.7, 0.8, 0.9, 1.0, 1.2, 1.4, 1.6, 1.9, 2.2 } -- the same for the text of a PDF
local LETTERS = { { "serif", "Noto Serif" }, { "sans", "Noto Sans" } }
local THICK = { { "thin", -0.75, 0.8 }, { "normal", 0, 1 }, { "thick", 1, 2 }, { "thicker", 2, 4 } } -- the last for a PDF
local SIDES = { [0] = "upright", "left side", "upside down", "right side" } -- as in settings.c
local SPACES = { { "tight", 90 }, { "normal", 105 }, { "wide", 125 } }
local FITS = { { "whole page", "page" }, { "full width", "contentwidth" }, { "only its text" } }

local look = G_reader_settings:readSetting("desk_look") or {}
for name, usual in pairs({ size = 4, thick = 2, letters = 1, space = 2, fit = 1 }) do
    look[name] = look[name] or usual
end
G_reader_settings:saveSetting("desk_look", look)

-- Home says which way the Kindle lies, in KOReader's numbers. Locked, so no book turns it back.
G_reader_settings:saveSetting("lock_rotation", true)
Screen:setRotationMode(tonumber(os.getenv("DESK_TURNED")) or 0)
G_reader_settings:saveSetting("notification_sources_to_show_mask", 0)
G_reader_settings:saveSetting("copt_h_page_margins", { 26, 26 })
G_reader_settings:saveSetting("copt_t_page_margin", 22)
G_reader_settings:saveSetting("copt_b_page_margin", 16)

-- Under the page only "15 / 557", on the right: our pills stand in the middle.
local ReaderFooter = require("apps/reader/modules/readerfooter")
local footer = {}
for name, value in pairs(ReaderFooter.default_settings) do
    footer[name] = value
end
for _, name in ipairs({ "time", "pages_left", "battery", "percentage", "book_time_to_read", "chapter_time_to_read" }) do
    footer[name] = false
end
footer.disable_progress_bar, footer.align, footer.page_progress = true, "right", true
G_reader_settings:saveSetting("footer", footer)
G_reader_settings:saveSetting("reader_footer_mode", 1)

-- A PDF turns page by page, and starts as it was last shown.
G_reader_settings:saveSetting("kopt_page_scroll", 0)
G_reader_settings:saveSetting("kopt_zoom_mode_genus", look.fit == 2 and 3 or 4)
G_reader_settings:saveSetting("kopt_zoom_mode_type", look.fit == 2 and 1 or 2)
G_reader_settings:saveSetting("kopt_text_wrap", look.fit == 3 and 1 or 0)
G_reader_settings:saveSetting("kopt_font_size", FLOW[look.size])
G_reader_settings:saveSetting("kopt_contrast", THICK[look.thick][3])

-- The same as .azw, which is the only name it knows.
require("document/documentregistry"):addProvider("azw3", "application/vnd.amazon.mobi8-ebook", require("document/credocument"), 90)

-- --- Nothing else of KOReader ----------------------------------------------------------------------------

local PluginLoader = require("pluginloader")
PluginLoader.enabled_plugins, PluginLoader.disabled_plugins = {}, {}

Device.isStartupScriptUpToDate = function() return true end

local NetworkMgr = require("ui/network/manager")
NetworkMgr.turnOffWifi = function() end
NetworkMgr.turnOnWifi = function() return false end

-- How many quarters the Kindle is turned to the left. desk counts so, too, and hears of a change.
local function side() return (4 - Screen:getRotationMode()) % 4 end

local function tell_side(quarters)
    local path = os.getenv("DESK_TURN_FILE")
    local f = path and io.open(path .. ".new", "w")
    if f then
        f:write(quarters)
        f:close()
        os.rename(path .. ".new", path)
    end
end

local leaving, turning = false, nil -- to which side, until the page is turned
local function leave()
    leaving = true
    if turning then
        tell_side(turning)
    end
    UIManager:broadcastEvent(Event:new("Exit")) -- saves the page and closes the book
    UIManager:scheduleIn(0.2, function() UIManager:quit(0) end) -- in case a dialog is still open
end
UIManager.event_handlers.DeskLeave = leave

-- Before any widget sees it, so Home works from everywhere. Keyboard + Home does nothing.
Input.event_map_adapter.Home = function(ev)
    Input.keyboard_toggle_tapped = nil
    if ev.value == 1 and not Input.modifiers.ScreenKB then
        return "DeskLeave"
    end
end

local ReaderUI = require("apps/reader/readerui")

-- Its signs in the corner: after a change it sets the rest of the book on its own.
require("apps/reader/modules/readerflipping").paintTo = function() end

-- It does this when a book does not open.
ReaderUI.showFileManager = function() UIManager:quit(3) end

-- The screen already says that it opens.
local show, open = ReaderUI.showReaderCoroutine, ReaderUI.doShowReader
ReaderUI.showReaderCoroutine = function(self, file, provider) return show(self, file, provider, true) end
ReaderUI.doShowReader = function(self, file, provider) return open(self, file, provider, false) end

-- What was once chosen for a single book makes way for the look of all books.
local ReaderConfig = require("apps/reader/modules/readerconfig")
local read_config = ReaderConfig.onReadSettings
ReaderConfig.onReadSettings = function(self, config)
    for name in pairs(config.data) do
        if name:match("^copt_") or name:match("^kopt_") or name:match("zoom_mode$") or name == "css" or name == "style_tweaks" then
            config.data[name] = nil
        end
    end
    return read_config(self, config)
end

local ReaderFont = require("apps/reader/modules/readerfont")
local read_font = ReaderFont.onReadSettings
ReaderFont.onReadSettings = function(self, config)
    config:saveSetting("font_face", LETTERS[look.letters][2])
    self.configurable.font_size = SIZES[look.size]
    self.configurable.line_spacing = SPACES[look.space][2]
    self.configurable.font_base_weight = THICK[look.thick][2]
    return read_font(self, config)
end

-- --- Drawing, as in icons.c ------------------------------------------------------------------------------

-- `y` is the middle of the line. Returns its width.
local function write(bb, words, size, bold, x, y, width, color, align)
    local line = TextWidget:new{ text = words, face = Font:getFace(bold and BOLD or TEXT, size), max_width = width, fgcolor = color, padding = 0 }
    local s = line:getSize()
    line:paintTo(bb, align == "right" and x - s.w or align == "center" and x - floor(s.w / 2) or x, y - floor(s.h / 2))
    line:free()
    return s.w
end

local function box(bb, y, high, name, value, on)
    local w = Screen:getWidth()
    if on then
        bb:paintRoundedRect(SIDE, y + 4, w - 2 * SIDE, high - 8, BLACK, 18)
    else
        bb:paintBorder(SIDE, y + 4, w - 2 * SIDE, high - 8, 2, BLACK, 18, true)
    end
    local middle = y + floor(high / 2)
    local used = write(bb, name, 26, on, SIDE + 24, middle, w - 2 * SIDE - 48, on and WHITE or BLACK)
    if value then
        write(bb, value, 22, false, w - SIDE - 24, middle, w - 2 * SIDE - 72 - used, on and WHITE or GREY, "right")
    end
end

-- --- The menu, over the lower part of the page -----------------------------------------------------------

local function wrap(at, by, count) return (at - 1 + by) % count + 1 end

-- The page in the new look.
local function apply(ui)
    if ui.rolling then
        local font, doc = ui.font, ui.document
        font.font_face = LETTERS[look.letters][2]
        font.configurable.font_size = SIZES[look.size]
        font.configurable.line_spacing = SPACES[look.space][2]
        doc:setFontFace(font.font_face)
        doc:setFontSize(Screen:scaleBySize(font.configurable.font_size))
        doc:setInterlineSpacePercent(font.configurable.line_spacing)
        font.configurable.font_base_weight = THICK[look.thick][2]
        doc:setFontBaseWeight(font.configurable.font_base_weight)
        ui:handleEvent(Event:new("UpdatePos"))
        return
    end
    local options, flow = ui.document.configurable, look.fit == 3 and 1 or 0
    if options.text_wrap ~= flow then
        options.text_wrap = flow
        ui:handleEvent(Event:new("ReflowUpdated", flow))
    end
    if flow == 1 then
        options.font_size = FLOW[look.size]
        ui:handleEvent(Event:new("FontSizeUpdate", FLOW[look.size]))
    else
        ui:handleEvent(Event:new("SetZoomMode", FITS[look.fit][2]))
    end
    options.contrast = THICK[look.thick][3]
    ui:handleEvent(Event:new("GammaUpdate", options.contrast, true))
    UIManager:setDirty("all", "partial")
end

local Chapters

local Sheet = InputContainer:extend{ ui = nil }

function Sheet:init()
    self.key_events = {
        Up = { { "Up" } }, Down = { { "Down" } }, Left = { { "Left" } }, Right = { { "Right" } }, Press = { { "Press" } },
        Leave = { { { "Back", "Menu" } } }, DeskLeave = { { "ScreenKBPress" } },
    }
    local ui = self.ui
    self.pages, self.page = ui.document:getPageCount(), ui:getCurrentPage()
    self.percent = floor(self.page * 100 / max(self.pages, 1) + 0.5)
    self.target = self.percent
    ui.toc:fillToc()
    self.at = 1
    self.side = side()
    self.apply = function()
        local turns = self.side ~= side()
        self.waits = false
        if leaving then
            return
        end
        turning = nil
        if self.restyles then
            self.restyles = false
            apply(ui)
        end
        if turns then
            ui:handleEvent(Event:new("SetRotationMode", (4 - self.side) % 4))
            tell_side(self.side)
            self:fill()
        end
        if not self.closed then
            self.pages, self.page = ui.document:getPageCount(), ui:getCurrentPage()
            UIManager:setDirty(turns and "all" or self, turns and "full" or "ui", not turns and self.dimen or nil)
        end
    end
    self:fill()
end

function Sheet:fill()
    local ui = self.ui
    local chapter = #ui.toc.toc > 0 and ui.toc:getTocTitleOfCurrentPage() or nil
    local function choice(name, list)
        return {
            value = function() return list[look[name]][1] end,
            by = function(by)
                look[name] = wrap(look[name], by, #list)
                self.restyles = true
                self:later()
            end,
        }
    end
    self.rows = {
        {
            name = "Go to", value = function() return self.target .. "%" end, hint = "Left, right: change     Press: go",
            by = function(by)
                self.target = max(0, min(100, by > 0 and floor(self.target / 5) * 5 + 5 or math.ceil(self.target / 5) * 5 - 5))
            end,
            press = function()
                UIManager:close(self)
                if self.target ~= self.percent then
                    ui:handleEvent(Event:new("GotoPercent", self.target))
                end
            end,
        },
    }
    if chapter then
        table.insert(self.rows, 1, { name = "Chapters", value = function() return chapter end, press = function()
            UIManager:close(self)
            UIManager:show(Chapters:new{ ui = ui }, "full")
        end })
    end
    local size = { name = "Text size", value = function() return tostring(look.size) end, by = function(by)
        look.size = max(1, min(#SIZES, look.size + by))
        self.restyles = true
        self:later()
    end }
    local thick = choice("thick", THICK)
    thick.name = "Thickness"
    if ui.rolling then
        table.insert(self.rows, size)
        table.insert(self.rows, thick)
        for _, r in ipairs({ { "Letters", "letters", LETTERS }, { "Spacing", "space", SPACES } }) do
            local row = choice(r[2], r[3])
            row.name = r[1]
            table.insert(self.rows, row)
        end
    else
        local row = choice("fit", FITS)
        row.name = "Show"
        local by = row.by
        row.by = function(way)
            by(way)
            self:fill()
            UIManager:setDirty("all", "ui") -- it is higher now, or lower
        end
        table.insert(self.rows, row)
        if look.fit == 3 then
            table.insert(self.rows, size)
        end
        table.insert(self.rows, thick)
    end
    table.insert(self.rows, { name = "Turn the screen", value = function() return SIDES[self.side] end, by = function(by)
        self.side = (self.side + by) % 4
        turning = self.side
        self:later()
    end })
    self.high = Screen:getWidth() > Screen:getHeight() and 50 or 60
    local h = #self.rows * self.high + 96
    self.dimen = Geom:new{ x = 0, y = Screen:getHeight() - h, w = Screen:getWidth(), h = h }
end

function Sheet:getSize() return self.dimen end

function Sheet:onShow()
    UIManager:setDirty(self, "ui", self.dimen)
    return true
end

function Sheet:onCloseWidget()
    UIManager:unschedule(self.apply)
    self.closed = true
    if self.waits then
        UIManager:nextTick(self.apply)
    end
    UIManager:setDirty(nil, "partial", self.dimen)
end

-- A whole book takes a moment to be set again, so not for every press.
function Sheet:later()
    self.waits = true
    UIManager:unschedule(self.apply)
    UIManager:scheduleIn(0.7, self.apply)
end

function Sheet:paintTo(bb)
    local d, row = self.dimen, self.rows[self.at]
    bb:paintRect(d.x, d.y, d.w, d.h, WHITE)
    bb:paintRect(d.x, d.y, d.w, 3, BLACK)
    -- Nothing at the very bottom: desk may have a pill there.
    write(bb, self.waits and "One moment" or ("Page %d of %d"):format(self.page, self.pages), 22, false, SIDE + 4, d.y + 32, d.w, GREY)
    for i, r in ipairs(self.rows) do
        box(bb, d.y + 56 + (i - 1) * self.high, self.high, r.name, r.value(), i == self.at)
    end
    write(bb, row.hint or row.by and "Left, right: change     Back: close" or "Press: open     Back: close", 20, false,
        d.w - SIDE - 4, d.y + 32, d.w - 240, GREY, "right")
end

function Sheet:drawn()
    UIManager:setDirty(self, "ui", self.dimen)
    return true
end

function Sheet:onUp() self.at = wrap(self.at, -1, #self.rows) return self:drawn() end
function Sheet:onDown() self.at = wrap(self.at, 1, #self.rows) return self:drawn() end
function Sheet:onLeft() return self:onBy(-1) end
function Sheet:onRight() return self:onBy(1) end
function Sheet:onBy(by)
    local row = self.rows[self.at]
    if row.by then
        row.by(by)
        return self:drawn()
    end
    return true
end
function Sheet:onPress()
    local row = self.rows[self.at]
    if row.press then
        row.press()
    else
        UIManager:close(self)
    end
    return true
end
function Sheet:onLeave() UIManager:close(self) return true end
function Sheet:onDeskLeave() leave() return true end

-- --- The chapters, over the whole screen -----------------------------------------------------------------

Chapters = InputContainer:extend{ ui = nil, high = 74, covers_fullscreen = true }

function Chapters:init()
    self.key_events = {
        Up = { { "Up" } }, Down = { { "Down" } }, Press = { { "Press" } }, Leave = { { { "Back", "Menu" } } },
        DeskLeave = { { "ScreenKBPress" } },
        Forward = { { { "Right", "RPgFwd", "LPgFwd" } } }, Backward = { { { "Left", "RPgBack", "LPgBack" } } },
    }
    self.toc = self.ui.toc.toc
    self.at = max(1, self.ui.toc:getTocIndexByPage(self.ui:getCurrentPage()) or 1)
    self.now = self.at
    self.dimen = Geom:new{ x = 0, y = 0, w = Screen:getWidth(), h = Screen:getHeight() }
    self.fits = floor((self.dimen.h - 120 - 50) / self.high)
end

function Chapters:getSize() return self.dimen end

function Chapters:onShow()
    UIManager:setDirty(self, "full")
    return true
end

function Chapters:onCloseWidget() UIManager:setDirty(nil, "full") end

function Chapters:paintTo(bb)
    local w, h = self.dimen.w, self.dimen.h
    bb:paintRect(0, 0, w, h, WHITE)
    write(bb, "Chapters", 48, true, 40, 64, w, BLACK)
    bb:paintRect(40, 108, w - 80, 2, BLACK)
    local first = floor((self.at - 1) / self.fits) * self.fits + 1
    for i = first, min(#self.toc, first + self.fits - 1) do
        local item, y, on = self.toc[i], 120 + (i - first) * self.high, i == self.at
        if on then
            bb:paintRoundedRect(SIDE, y + 4, w - 2 * SIDE, self.high - 8, BLACK, 18)
        end
        local x, middle, ink = 40 + min(item.depth - 1, 3) * 24, y + floor(self.high / 2), on and WHITE or BLACK
        local used = write(bb, tostring(item.page), 22, false, w - 40, middle, 120, on and WHITE or GREY, "right")
        write(bb, item.title ~= "" and item.title or "…", 26, on or i == self.now, x, middle, w - 40 - used - 20 - x, ink)
    end
    local pages = math.ceil(#self.toc / self.fits)
    local where = pages > 1 and ("     %d of %d"):format(floor((self.at - 1) / self.fits) + 1, pages) or ""
    write(bb, "Press: go     Back: close" .. where, 20, false, w - 40, 78, w - 320, GREY, "right")
end

function Chapters:move(by, wide)
    local to = max(1, min(#self.toc, self.at + by))
    local page = floor((to - 1) / self.fits) ~= floor((self.at - 1) / self.fits)
    self.at = to
    UIManager:setDirty(self, page and "partial" or "ui")
    return true
end

function Chapters:onUp() return self:move(-1) end
function Chapters:onDown() return self:move(1) end
function Chapters:onForward() return self:move(self.fits) end
function Chapters:onBackward() return self:move(-self.fits) end
function Chapters:onPress()
    local item, ui = self.toc[self.at], self.ui
    UIManager:close(self)
    if item.xpointer then
        ui:handleEvent(Event:new("GotoXPointer", item.xpointer))
    else
        ui:handleEvent(Event:new("GotoPage", item.page))
    end
    return true
end
function Chapters:onLeave() UIManager:close(self) return true end
function Chapters:onDeskLeave() leave() return true end

-- --- The buttons in a book -------------------------------------------------------------------------------

local init = ReaderUI.init
ReaderUI.init = function(self)
    init(self)
    for _, part in ipairs(self) do
        part.key_events = {}
    end
    self.key_events = {
        DeskNext = { { { "RPgFwd", "LPgFwd", "Right" } }, event = "GotoViewRel", args = 1 },
        DeskLast = { { { "RPgBack", "LPgBack", "Left" } }, event = "GotoViewRel", args = -1 },
        DeskMenu = { { { "Menu", "Press" } } },
        DeskLeave = { { { "Back", "ScreenKBPress" } } },
    }
end

ReaderUI.onDeskMenu = function(self)
    UIManager:show(Sheet:new{ ui = self })
    return true
end
ReaderUI.onDeskLeave = function()
    leave()
    return true
end

-- After the last page, for a moment. It takes no button.
local End = InputContainer:extend{ toast = true }

function End:init()
    local w, h = 170, 56
    self.dimen = Geom:new{ x = floor((Screen:getWidth() - w) / 2), y = Screen:getHeight() - h - 60, w = w, h = h }
    self.close = function() UIManager:close(self) end
end

function End:getSize() return self.dimen end

function End:onShow()
    UIManager:setDirty(self, "ui", self.dimen)
    UIManager:scheduleIn(3, self.close)
    return true
end

function End:onCloseWidget()
    UIManager:unschedule(self.close)
    UIManager:setDirty(nil, "ui", self.dimen)
end

function End:paintTo(bb)
    local d = self.dimen
    bb:paintRoundedRect(d.x, d.y, d.w, d.h, BLACK, 28)
    write(bb, "The end", 28, true, d.x + floor(d.w / 2), d.y + floor(d.h / 2), d.w, WHITE, "center")
end

local ReaderStatus = require("apps/reader/modules/readerstatus")
ReaderStatus.onEndOfBook = function()
    UIManager:show(End:new{})
    return true
end
