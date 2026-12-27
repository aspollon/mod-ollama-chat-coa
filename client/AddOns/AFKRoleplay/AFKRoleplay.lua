-- AFK Roleplay: roleplay sheets for players and bots. The realm (mod-ollama-chat-coa) keeps them and has the
-- language model write the bots'; this add-on asks for them over hidden "AFKRP" addon whispers to yourself.
local PREFIX = "AFKRP"
local de = GetLocale() == "deDE"
local L = de and {
  NA = "Name", TI = "Titel", AG = "Alter", HO = "Herkunft", AP = "Aussehen", PE = "Wesen", HI = "Geschichte", CU = "Gerade",
  mine = "Mein Bogen", save = "Speichern", cancel = "Abbrechen", writing = "Wird gerade geschrieben ... (das kann eine Minute dauern)",
  none = "Kein Rollenspielbogen.", gone = "Nicht in Reichweite oder offline.", failed = "Konnte nicht geschrieben werden. Versuch es später noch einmal.",
  busy = "Die Sprach-KI ist gerade ausgelastet. Versuch es gleich noch einmal.", asking = "Frage den Bogen ab ...",
  saved = "Dein Bogen ist gespeichert. Bots, die mit dir sprechen, kennen ihn jetzt.", edit = "Mein Rollenspielbogen",
  help = "/rp (Ziel) | /rp edit | /rp <Name> | /rp friends", nothing = "Du hast noch keinen Bogen. /rp edit legt ihn an.",
  smart = "SmartGen", smartTip = "Die KI schreibt einen Vorschlag. Was du selbst eingetragen hast, bleibt. Noch einmal klicken: neuer Vorschlag.",
  proposal = "Der Vorschlag ist da. Ändere, was du willst, und speichere.",
  friends = "Bekannte", nobody = "Noch kennt dich niemand näher.", stranger = "kennt deinen Namen nicht", bot = "Bot", npc = "NPC",
  bots = "Abenteurer", npcs = "Welt", offline = "Offline zeigen", search = "Suchen", online = "online", off = "offline", elsewhere = "Unterwegs",
  tiers = { "Fremder", "Bekannt", "Geschätzt", "Held" }, fame = "Ruf", noFame = "Hier kennt dich noch niemand.",
  ranks = { hostile = "Feindselig", unfriendly = "Abweisend", wary = "Misstrauisch", neutral = "Neutral", friendly = "Freundlich",
            trusted = "Vertraut", ["close friend"] = "Eng befreundet" },
} or {
  NA = "Name", TI = "Title", AG = "Age", HO = "Home", AP = "Looks", PE = "Manner", HI = "History", CU = "Right now",
  mine = "My sheet", save = "Save", cancel = "Cancel", writing = "Being written ... (this can take a minute)",
  none = "No roleplay sheet.", gone = "Out of reach or offline.", failed = "Could not be written. Try again later.",
  busy = "The language model is busy. Try again in a moment.", asking = "Asking for the sheet ...",
  saved = "Your sheet is saved. Bots who talk to you know it now.", edit = "My roleplay sheet",
  help = "/rp (target) | /rp edit | /rp <name> | /rp friends", nothing = "You have no sheet yet. /rp edit makes one.",
  smart = "SmartGen", smartTip = "The AI writes a draft. What you wrote yourself stays. Click again for a new draft.",
  proposal = "The draft is here. Change what you like and save.",
  friends = "Acquaintances", nobody = "Nobody knows you well yet.", stranger = "does not know your name", bot = "Bot", npc = "NPC",
  bots = "Adventurers", npcs = "World", offline = "Show offline", search = "Search", online = "online", off = "offline", elsewhere = "Elsewhere",
  tiers = { "Stranger", "Known", "Respected", "Hero" }, fame = "Renown", noFame = "Nobody here knows you yet.",
  ranks = { hostile = "Hostile", unfriendly = "Unfriendly", wary = "Wary", neutral = "Neutral", friendly = "Friendly",
            trusted = "Trusted", ["close friend"] = "Close friend" },
}
local FIELDS = { "NA", "TI", "AG", "HO", "AP", "PE", "HI", "CU" }
local MAX = { NA = 40, TI = 80, AG = 40, HO = 80, AP = 1200, PE = 1200, HI = 3000, CU = 300 }

local sheets, titles, buf, peeked = {}, {}, {}, {}
local queue = {}
local viewName
local function me() return (UnitName("player")) end
local function size(f, w, h) f:SetWidth(w); f:SetHeight(h) end
local function say(msg) DEFAULT_CHAT_FRAME:AddMessage("|cffd0a060AFK Roleplay|r: " .. msg) end

-- the text as it travels: newlines as '~'; bytes cut without splitting a UTF-8 character
local function encode(s) return (s or ""):gsub("\r", ""):gsub("\t", " "):gsub("~", "-"):gsub("\n", "~") end
local function decode(s) return (s or ""):gsub("~", "\n") end
local function cut(s, n)
  if #s <= n then return s end
  local i = n
  while i > 0 do
    local b = s:byte(i + 1)
    if not b or b < 128 or b >= 192 then break end
    i = i - 1
  end
  return s:sub(1, i)
end

local function send(body) queue[#queue + 1] = body end
local sender = CreateFrame("Frame")
local wait = 0
sender:SetScript("OnUpdate", function(_, dt)
  wait = wait - dt
  if wait > 0 or #queue == 0 then return end
  wait = 0.12
  SendAddonMessage(PREFIX, table.remove(queue, 1), "WHISPER", me())
end)

-- ---------------------------------------------------------------- the sheet window
local function backdrop(f)
  f:SetBackdrop({ bgFile = "Interface\\DialogFrame\\UI-DialogBox-Background", edgeFile = "Interface\\DialogFrame\\UI-DialogBox-Border",
                  tile = true, tileSize = 32, edgeSize = 32, insets = { left = 11, right = 12, top = 12, bottom = 11 } })
end

local view = CreateFrame("Frame", "AFKRP_View", UIParent)
size(view, 440, 500); view:SetPoint("CENTER", -160, 40); view:SetFrameStrata("DIALOG"); view:Hide()
view:EnableMouse(true); view:SetMovable(true); view:RegisterForDrag("LeftButton")
view:SetScript("OnDragStart", view.StartMoving); view:SetScript("OnDragStop", view.StopMovingOrSizing)
backdrop(view); tinsert(UISpecialFrames, "AFKRP_View")
CreateFrame("Button", nil, view, "UIPanelCloseButton"):SetPoint("TOPRIGHT", -6, -6)
view.name = view:CreateFontString(nil, "OVERLAY", "GameFontNormalLarge"); view.name:SetPoint("TOP", 0, -22)
view.title = view:CreateFontString(nil, "OVERLAY", "GameFontHighlight"); view.title:SetPoint("TOP", view.name, "BOTTOM", 0, -4)
view.title:SetTextColor(1, 0.82, 0)
local vscroll = CreateFrame("ScrollFrame", "AFKRP_ViewScroll", view, "UIPanelScrollFrameTemplate")
vscroll:SetPoint("TOPLEFT", 22, -60); vscroll:SetPoint("BOTTOMRIGHT", -40, 48)
local vchild = CreateFrame("Frame", nil, vscroll); size(vchild, 370, 10); vscroll:SetScrollChild(vchild)
view.body = vchild:CreateFontString(nil, "OVERLAY", "GameFontHighlight")
view.body:SetPoint("TOPLEFT"); view.body:SetWidth(370); view.body:SetJustifyH("LEFT"); view.body:SetJustifyV("TOP")
local mineBtn = CreateFrame("Button", nil, view, "UIPanelButtonTemplate")
size(mineBtn, 120, 22); mineBtn:SetPoint("BOTTOMLEFT", 18, 16); mineBtn:SetText(L.mine)

local function section(code, text)
  if not text or text == "" then return "" end
  return "|cffffd100" .. L[code] .. "|r\n" .. text .. "\n\n"
end

local function refresh()
  if not viewName then return end
  local s = sheets[viewName] or {}
  local f = s.f or {}
  view.name:SetText((f.NA and f.NA ~= "") and (f.NA .. "  |cff888888(" .. viewName .. ")|r") or viewName)
  view.title:SetText(f.TI and f.TI ~= "" and ("<" .. f.TI .. ">") or "")
  local text
  if s.state == "writing" then text = "|cff999999" .. L.writing .. "|r"
  elseif s.state == "asking" then text = "|cff999999" .. L.asking .. "|r"
  elseif s.state == "none" then text = L.none
  elseif s.state == "gone" then text = L.gone
  elseif s.state == "failed" then text = L.failed
  elseif s.state == "busy" then text = L.busy
  else
    text = section("AG", f.AG) .. section("HO", f.HO) .. section("AP", f.AP) .. section("PE", f.PE) .. section("HI", f.HI) .. section("CU", f.CU)
    if text == "" then text = viewName == me() and L.nothing or L.none end
  end
  view.body:SetText(text)
  vchild:SetHeight(view.body:GetStringHeight() + 10)
end

local function open(name)
  if not name or name == "" then return end
  viewName = name
  if name == me() then
    sheets[name] = { f = AFKRoleplayDB.sheet or {}, state = "done" }
  else
    sheets[name] = sheets[name] or { f = {} }
    sheets[name].state = "asking"
    send("get\t" .. name)
  end
  refresh(); view:Show()
end
AFKRoleplay = { Open = open }

-- ---------------------------------------------------------------- your own sheet
local edit = CreateFrame("Frame", "AFKRP_Edit", UIParent)
size(edit, 480, 600); edit:SetPoint("CENTER", 200, 0); edit:SetFrameStrata("DIALOG"); edit:Hide()
edit:EnableMouse(true); edit:SetMovable(true); edit:RegisterForDrag("LeftButton")
edit:SetScript("OnDragStart", edit.StartMoving); edit:SetScript("OnDragStop", edit.StopMovingOrSizing)
backdrop(edit); tinsert(UISpecialFrames, "AFKRP_Edit")
CreateFrame("Button", nil, edit, "UIPanelCloseButton"):SetPoint("TOPRIGHT", -6, -6)
local etitle = edit:CreateFontString(nil, "OVERLAY", "GameFontNormalLarge"); etitle:SetPoint("TOP", 0, -20); etitle:SetText(L.edit)
local boxes = {}
local y = -50
local function label(code, yy)
  local t = edit:CreateFontString(nil, "OVERLAY", "GameFontNormal"); t:SetPoint("TOPLEFT", 24, yy); t:SetText(L[code])
end
for _, code in ipairs({ "NA", "TI", "AG", "HO" }) do
  label(code, y - 4)
  local e = CreateFrame("EditBox", "AFKRP_Edit" .. code, edit, "InputBoxTemplate")
  size(e, 320, 20); e:SetPoint("TOPLEFT", 130, y); e:SetAutoFocus(false); e:SetMaxLetters(MAX[code])
  boxes[code] = e; y = y - 28
end
local heights = { AP = 70, PE = 70, HI = 130, CU = 40 }
for _, code in ipairs({ "AP", "PE", "HI", "CU" }) do
  label(code, y - 2); y = y - 18
  local holder = CreateFrame("Frame", nil, edit)
  holder:SetPoint("TOPLEFT", 22, y); size(holder, 430, heights[code])
  holder:SetBackdrop({ bgFile = "Interface\\Tooltips\\UI-Tooltip-Background", edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
                       tile = true, tileSize = 16, edgeSize = 12, insets = { left = 3, right = 3, top = 3, bottom = 3 } })
  holder:SetBackdropColor(0, 0, 0, 0.6)
  local sc = CreateFrame("ScrollFrame", "AFKRP_EditScroll" .. code, holder, "UIPanelScrollFrameTemplate")
  sc:SetPoint("TOPLEFT", 6, -6); sc:SetPoint("BOTTOMRIGHT", -26, 6)
  local e = CreateFrame("EditBox", "AFKRP_Edit" .. code, sc)
  e:SetMultiLine(true); e:SetAutoFocus(false); e:SetFontObject(ChatFontNormal); e:SetWidth(390)
  e:SetScript("OnEscapePressed", e.ClearFocus)
  e:SetScript("OnCursorChanged", function(self, _, yy, _, h)
    local top, height = sc:GetVerticalScroll(), sc:GetHeight()
    if -yy < top then sc:SetVerticalScroll(-yy) elseif -yy + h > top + height then sc:SetVerticalScroll(-yy + h - height) end
  end)
  holder:EnableMouse(true); holder:SetScript("OnMouseDown", function() e:SetFocus() end)
  sc:SetScrollChild(e)
  boxes[code] = e; y = y - heights[code] - 8
end

local function upload(sheet)
  for _, code in ipairs(FIELDS) do
    local text = encode(cut(sheet[code] or "", MAX[code] * 2))
    local seq = 0
    repeat
      local chunk = cut(text, 190)
      text = text:sub(#chunk + 1)
      send("set\t" .. code .. "\t" .. seq .. "\t" .. (text == "" and "1" or "0") .. "\t" .. chunk)
      seq = seq + 1
    until text == ""
  end
end

local saveBtn = CreateFrame("Button", nil, edit, "UIPanelButtonTemplate")
size(saveBtn, 120, 22); saveBtn:SetPoint("BOTTOMRIGHT", -22, 18); saveBtn:SetText(L.save)
local cancelBtn = CreateFrame("Button", nil, edit, "UIPanelButtonTemplate")
size(cancelBtn, 120, 22); cancelBtn:SetPoint("RIGHT", saveBtn, "LEFT", -8, 0); cancelBtn:SetText(L.cancel)
cancelBtn:SetScript("OnClick", function() edit:Hide() end)
saveBtn:SetScript("OnClick", function()
  local s = {}
  for _, code in ipairs(FIELDS) do s[code] = boxes[code]:GetText() or "" end
  AFKRoleplayDB.sheet = s
  upload(s)
  edit:Hide(); say(L.saved)
  if viewName == me() then open(me()) end
end)
-- SmartGen: fields the player wrote stay; empty ones and the last draft's are filled anew
local drafted = {}
local smartBtn = CreateFrame("Button", nil, edit, "UIPanelButtonTemplate")
size(smartBtn, 120, 22); smartBtn:SetPoint("BOTTOMLEFT", 22, 18); smartBtn:SetText(L.smart)
smartBtn:SetScript("OnEnter", function(self)
  GameTooltip:SetOwner(self, "ANCHOR_TOP"); GameTooltip:SetText(L.smartTip, 1, 1, 1, 1, true); GameTooltip:Show()
end)
smartBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)
local function smartGen(context)
  local hints = {}
  for _, code in ipairs({ "TI", "HO", "AG" }) do
    local v = boxes[code]:GetText() or ""
    if v ~= "" and v ~= drafted[code] then hints[#hints + 1] = L[code] .. ": " .. v end
  end
  context = context or (FreebornDB and FreebornDB.context) or ""
  if #hints > 0 then context = context .. (context ~= "" and "; " or "") .. "keep to what they wrote: " .. table.concat(hints, ", ") end
  send("gen\t" .. encode(cut(context, 190)))
  say(L.writing)
end
smartBtn:SetScript("OnClick", function() smartGen() end)
local function takeProposal(f)
  for code, v in pairs(f) do
    local box = boxes[code]
    if box and code ~= "NA" and v ~= "" then
      local cur = box:GetText() or ""
      if cur == "" or cur == drafted[code] then box:SetText(v); drafted[code] = v end
    end
  end
  if (boxes.NA:GetText() or "") == "" then boxes.NA:SetText(me()) end
  edit:Show(); say(L.proposal)
end

local function openEdit()
  local s = AFKRoleplayDB.sheet or {}
  for _, code in ipairs(FIELDS) do boxes[code]:SetText(s[code] or "") end
  edit:Show()
end
mineBtn:SetScript("OnClick", openEdit)

-- the sheet written at character creation (Freeborn's login screen); SmartGen fills what was left empty
function AFKRP_TakeSheet(sheet, smart, context)
  openEdit()
  for code, v in pairs(sheet or {}) do if boxes[code] and v ~= "" then boxes[code]:SetText(v) end end
  if (boxes.NA:GetText() or "") == "" then boxes.NA:SetText(me()) end
  if smart then smartGen(context) end
end

-- ---------------------------------------------------------------- acquaintances: who knows you, and how they feel
local bonds, bondRows, renown, landRows, contRows, continent = {}, {}, {}, {}, {}, {}
local tab, filter = "b", ""
local fr = CreateFrame("Frame", "AFKRP_Friends", UIParent)
size(fr, 380, 480); fr:SetPoint("CENTER", 180, 40); fr:SetFrameStrata("DIALOG"); fr:Hide()
fr:EnableMouse(true); fr:SetMovable(true); fr:RegisterForDrag("LeftButton")
fr:SetScript("OnDragStart", fr.StartMoving); fr:SetScript("OnDragStop", fr.StopMovingOrSizing)
backdrop(fr); tinsert(UISpecialFrames, "AFKRP_Friends")
CreateFrame("Button", nil, fr, "UIPanelCloseButton"):SetPoint("TOPRIGHT", -6, -6)
local frHead = fr:CreateFontString(nil, "OVERLAY", "GameFontNormalLarge"); frHead:SetPoint("TOP", 0, -22); frHead:SetText(L.friends)
local frScroll = CreateFrame("ScrollFrame", "AFKRP_FriendsScroll", fr, "UIPanelScrollFrameTemplate")
frScroll:SetPoint("TOPLEFT", 22, -104); frScroll:SetPoint("BOTTOMRIGHT", -40, 22)
local frChild = CreateFrame("Frame", nil, frScroll); size(frChild, 310, 10); frScroll:SetScrollChild(frChild)
local frEmpty = frChild:CreateFontString(nil, "OVERLAY", "GameFontDisable"); frEmpty:SetPoint("TOPLEFT", 4, -4); frEmpty:SetText(L.nobody)
local showBonds

-- two tabs (adventurers, the world: each land's renown with its townsfolk below), a search box, and for bots whether to list those who are away
local tabs = {}
local function tabButton(key, label, x)
  local b = CreateFrame("Button", nil, fr, "UIPanelButtonTemplate")
  size(b, 90, 22); b:SetPoint("TOPLEFT", x, -48); b:SetText(label)
  b:SetScript("OnClick", function() tab = key; showBonds() end)
  tabs[key] = b
end
tabButton("b", L.bots, 22); tabButton("n", L.npcs, 116)
local offBox = CreateFrame("CheckButton", nil, fr, "UICheckButtonTemplate"); size(offBox, 22, 22); offBox:SetPoint("TOPLEFT", 214, -48)
local offText = offBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall"); offText:SetPoint("LEFT", offBox, "RIGHT", 2, 0); offText:SetText(L.offline)
offBox:SetScript("OnClick", function(self) AFKRoleplayDB.showOffline = self:GetChecked() and true or false; showBonds() end)
local searchBox = CreateFrame("EditBox", "AFKRP_FriendsSearch", fr, "InputBoxTemplate")
size(searchBox, 300, 20); searchBox:SetPoint("TOPLEFT", 30, -76); searchBox:SetAutoFocus(false)
local searchHint = searchBox:CreateFontString(nil, "OVERLAY", "GameFontDisable"); searchHint:SetPoint("LEFT", 4, 0); searchHint:SetText(L.search)
searchBox:SetScript("OnTextChanged", function(self)
  filter = (self:GetText() or ""):lower()
  if filter == "" then searchHint:Show() else searchHint:Hide() end
  showBonds()
end)
searchBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)

-- the reputation bar's colours: red, orange, yellow, green
local function barColor(score)
  if score <= -300 then return 0.8, 0.13, 0.13 elseif score <= -100 then return 0.93, 0.4, 0.13
  elseif score < 30 then return 0.9, 0.7, 0 else return 0, 0.6, 0.1 end
end

local function bondRow(i)
  if bondRows[i] then return bondRows[i] end
  local r = CreateFrame("Button", nil, frChild); size(r, 310, 54)
  r:SetHighlightTexture("Interface\\QuestFrame\\UI-QuestTitleHighlight", "ADD")
  -- a bot's name opens its sheet
  r:SetScript("OnClick", function(self) if self.bond and self.bond.kind == "b" then open(self.bond.name) end end)
  r.name = r:CreateFontString(nil, "OVERLAY", "GameFontNormal"); r.name:SetPoint("TOPLEFT", 4, -2); r.name:SetJustifyH("LEFT")
  r.note = r:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall"); r.note:SetPoint("TOPRIGHT", -4, -4)
  r.who = r:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall"); r.who:SetPoint("TOPLEFT", 4, -18); r.who:SetJustifyH("LEFT")
  r.bar = CreateFrame("StatusBar", nil, r); size(r.bar, 300, 14); r.bar:SetPoint("TOPLEFT", 4, -34)
  r.bar:SetStatusBarTexture("Interface\\TargetingFrame\\UI-StatusBar"); r.bar:SetMinMaxValues(-500, 500)
  local bg = r.bar:CreateTexture(nil, "BACKGROUND"); bg:SetAllPoints(); bg:SetTexture(0, 0, 0, 0.5)
  r.word = r.bar:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall"); r.word:SetPoint("CENTER")
  bondRows[i] = r
  return r
end

-- folded lands and continents (World tab), kept per character; lands start folded, continents open
local function folded(key, default)
  local f = AFKRoleplayDB.fold and AFKRoleplayDB.fold[key]
  if f == nil then return default end
  return f
end
local function toggleFold(key, default)
  AFKRoleplayDB.fold = AFKRoleplayDB.fold or {}
  AFKRoleplayDB.fold[key] = not folded(key, default)
  showBonds()
end
local CONTINENTS_DE = { ["Eastern Kingdoms"] = "Östliche Königreiche", Kalimdor = "Kalimdor", Outland = "Scherbenwelt",
                        Northrend = "Nordend" }

local function contRow(i)
  if contRows[i] then return contRows[i] end
  local r = CreateFrame("Button", nil, frChild); size(r, 310, 24)
  r:SetHighlightTexture("Interface\\QuestFrame\\UI-QuestTitleHighlight", "ADD")
  local bg = r:CreateTexture(nil, "BACKGROUND"); bg:SetAllPoints(); bg:SetTexture(0.25, 0.18, 0.05, 0.6)
  r.name = r:CreateFontString(nil, "OVERLAY", "GameFontNormal"); r.name:SetPoint("LEFT", 6, 0); r.name:SetJustifyH("LEFT")
  r.note = r:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall"); r.note:SetPoint("RIGHT", -6, 0)
  r:SetScript("OnClick", function(self) toggleFold("c:" .. self.key, false) end)
  contRows[i] = r
  return r
end

local function landRow(i)
  if landRows[i] then return landRows[i] end
  local r = CreateFrame("Button", nil, frChild); size(r, 310, 40)
  r:SetHighlightTexture("Interface\\QuestFrame\\UI-QuestTitleHighlight", "ADD")
  r:SetScript("OnClick", function(self) toggleFold("l:" .. self.key, true) end)
  r.name = r:CreateFontString(nil, "OVERLAY", "GameFontNormalLarge"); r.name:SetPoint("TOPLEFT", 2, -2); r.name:SetJustifyH("LEFT")
  r.note = r:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall"); r.note:SetPoint("TOPRIGHT", -4, -6)
  r.bar = CreateFrame("StatusBar", nil, r); size(r.bar, 304, 12); r.bar:SetPoint("TOPLEFT", 2, -22)
  r.bar:SetStatusBarTexture("Interface\\TargetingFrame\\UI-StatusBar"); r.bar:SetStatusBarColor(0.85, 0.65, 0.15)
  local bg = r.bar:CreateTexture(nil, "BACKGROUND"); bg:SetAllPoints(); bg:SetTexture(0, 0, 0, 0.5)
  r.word = r.bar:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall"); r.word:SetPoint("CENTER")
  landRows[i] = r
  return r
end

-- the journey's steps of renown: stranger, known (60), respected (200), hero (450)
local STEPS = { 0, 60, 200, 450 }
local function fillLand(r, zone, pts)
  r.name:SetText(zone ~= "" and zone or L.elsewhere)
  if not pts then
    r.note:SetText(""); r.bar:Hide(); return
  end
  local t = 1
  for i = 2, 4 do if pts >= STEPS[i] then t = i end end
  r.note:SetText("|cffd0a060" .. L.tiers[t] .. "|r")
  r.bar:Show()
  if t == 4 then
    r.bar:SetMinMaxValues(0, 1); r.bar:SetValue(1); r.word:SetText(L.fame .. " " .. pts)
  else
    r.bar:SetMinMaxValues(STEPS[t], STEPS[t + 1]); r.bar:SetValue(pts)
    r.word:SetText(L.fame .. " " .. pts .. " / " .. STEPS[t + 1] .. "  (" .. L.tiers[t + 1] .. ")")
  end
end

local function matches(b)
  if filter == "" then return true end
  for _, v in ipairs({ b.name, b.cls, b.race, b.side }) do
    if v and v:lower():find(filter, 1, true) then return true end
  end
  return false
end

local function fillBond(r, b)
  r.bond = b
  if b.kind == "b" then
    r.name:SetText((b.online and b.name or "|cff808080" .. b.name .. "|r") .. "  " ..
                   (b.online and "|cff40ff40" .. L.online .. "|r" or "|cff808080" .. L.off .. "|r"))
    local side = b.side == "Alliance" and "|cff4a8cff" .. FACTION_ALLIANCE .. "|r" or b.side == "Horde" and "|cffe03030" .. FACTION_HORDE .. "|r" or ""
    local who = strtrim((b.race or "") .. " " .. (b.cls or ""))
    r.who:SetText(who .. ((who ~= "" and side ~= "") and " - " or "") .. side)
  else
    r.name:SetText(b.name)
    r.who:SetText(b.cls ~= "" and b.cls ~= b.name and "<" .. b.cls .. ">" or "")
  end
  r.note:SetText(b.known and "" or L.stranger)
  r.bar:SetValue(b.score); r.bar:SetStatusBarColor(barColor(b.score))
  r.word:SetText((L.ranks[b.rank] or b.rank) .. " (" .. b.score .. ")")
  r:Show()
end

showBonds = function()
  for k, b in pairs(tabs) do if k == tab then b:LockHighlight() else b:UnlockHighlight() end end
  if tab == "b" then offBox:Show() else offBox:Hide() end
  offBox:SetChecked(AFKRoleplayDB.showOffline)
  for _, r in ipairs(bondRows) do r:Hide() end
  for _, r in ipairs(landRows) do r:Hide() end
  for _, r in ipairs(contRows) do r:Hide() end
  local y, n = 0, 0
  if tab == "b" then
    local list = {}
    for _, b in ipairs(bonds) do
      if b.kind == "b" and matches(b) and (b.online or AFKRoleplayDB.showOffline) then list[#list + 1] = b end
    end
    table.sort(list, function(a, c) if a.online ~= c.online then return a.online end return a.name < c.name end)
    for i, b in ipairs(list) do
      local r = bondRow(i); r:ClearAllPoints(); r:SetPoint("TOPLEFT", 0, -y); y = y + 56; fillBond(r, b)
    end
    n = #list
  else
    -- every land with renown or townsfolk; a land whose name matches the search shows all of its people
    local people, lands = {}, {}
    for zone in pairs(renown) do people[zone] = {} end
    for _, b in ipairs(bonds) do
      if b.kind ~= "b" then local z = b.zone or ""; people[z] = people[z] or {}; table.insert(people[z], b) end
    end
    for zone, list in pairs(people) do
      local whole = filter == "" or zone:lower():find(filter, 1, true)
      local shown = {}
      for _, b in ipairs(list) do if whole or matches(b) then shown[#shown + 1] = b end end
      if whole or #shown > 0 then
        table.sort(shown, function(a, c) return a.name < c.name end)
        lands[#lands + 1] = { zone = zone, pts = renown[zone], list = shown }
      end
    end
    table.sort(lands, function(a, c)   -- the best-known lands first, the unplaced last
      if (a.zone == "") ~= (c.zone == "") then return c.zone == "" end
      if (a.pts or 0) ~= (c.pts or 0) then return (a.pts or 0) > (c.pts or 0) end
      return a.zone < c.zone
    end)
    -- by continent (as the realm names it), each folding open; a search opens everything it found
    local conts, order = {}, {}
    local mapZones = {}   -- the client's own map zones, for a land the realm has not placed (older realms)
    local cn = { GetMapContinents() }
    local EN = { "Kalimdor", "Eastern Kingdoms", "Outland", "Northrend" }
    for i = 1, #cn do for _, z in ipairs({ GetMapZones(i) }) do mapZones[z] = EN[i] or cn[i] end end
    for _, land in ipairs(lands) do
      local c = continent[land.zone] or mapZones[land.zone] or ""
      if not conts[c] then conts[c] = {}; order[#order + 1] = c end
      table.insert(conts[c], land)
    end
    table.sort(order, function(a, c) if (a == "") ~= (c == "") then return c == "" end return a < c end)
    local searching = filter ~= ""
    local bi, li = 0, 0
    for ci, c in ipairs(order) do
      local closedC = not searching and folded("c:" .. c, false)
      local ch = contRow(ci); ch.key = c; ch:ClearAllPoints(); ch:SetPoint("TOPLEFT", 0, -y); y = y + 26
      local label = c ~= "" and (de and CONTINENTS_DE[c] or c) or L.elsewhere
      ch.name:SetText((closedC and "|cffffd100[+]|r " or "|cffffd100[-]|r ") .. label)
      ch.note:SetText(#conts[c] .. (de and " Orte" or (#conts[c] == 1 and " land" or " lands")))
      ch:Show()
      if not closedC then
        for _, land in ipairs(conts[c]) do
          li = li + 1
          local closedL = not searching and folded("l:" .. land.zone, true)
          local h = landRow(li); h.key = land.zone; h:ClearAllPoints(); h:SetPoint("TOPLEFT", 8, -y); y = y + 42
          fillLand(h, land.zone, land.pts)
          h.name:SetText((closedL and "|cffffd100[+]|r " or "|cffffd100[-]|r ") .. h.name:GetText() ..
                         (#land.list > 0 and ("  |cffaaaaaa(" .. #land.list .. ")|r") or ""))
          h:Show()
          if not closedL then
            for _, b in ipairs(land.list) do
              bi = bi + 1
              local r = bondRow(bi); r:ClearAllPoints(); r:SetPoint("TOPLEFT", 8, -y); y = y + 56; fillBond(r, b)
            end
          end
          y = y + 4
        end
      end
      y = y + 4
    end
    n = #lands
  end
  if n == 0 then frEmpty:Show() else frEmpty:Hide() end
  frChild:SetHeight(math.max(10, y))
end

local function openFriends()
  fr:Show(); send("bonds\t")
end

-- ---------------------------------------------------------------- townsfolk's own names
-- The realm names the many "Coldridge Mountaineers" one by one; once you met one (talked, took a task), the exe
-- shows that name over their head with the kind below as title (AFKSetUnitName needs CoA64 0.7.26 or newer).
local named, asked = {}, {}
local function setName(guid, name, kind)
  named[guid] = name
  if AFKSetUnitName then AFKSetUnitName(guid, name, kind or "") end
end
local function askName(unit)
  if not unit or UnitIsPlayer(unit) or UnitPlayerControlled(unit) then return end
  local guid = UnitGUID(unit)
  if not guid or named[guid] or (asked[guid] and GetTime() - asked[guid] < 120) then return end
  asked[guid] = GetTime(); send("nm\t" .. guid)
end

-- ---------------------------------------------------------------- buttons, tooltip, messages
local targetBtn = CreateFrame("Button", "AFKRP_TargetButton", TargetFrame, "UIPanelButtonTemplate")
size(targetBtn, 34, 18); targetBtn:SetPoint("TOPLEFT", TargetFrame, "TOPLEFT", 6, -4); targetBtn:SetText("RP"); targetBtn:Hide()
targetBtn:SetScript("OnClick", function() open((UnitName("target"))) end)

-- Minimap button: left = acquaintances, right = own sheet, drag moves it around the rim.
local mmBtn = CreateFrame("Button", "AFKRP_MinimapButton", Minimap)
size(mmBtn, 31, 31); mmBtn:SetFrameStrata("MEDIUM"); mmBtn:SetFrameLevel(8)
mmBtn:RegisterForClicks("LeftButtonUp", "RightButtonUp"); mmBtn:RegisterForDrag("LeftButton")
mmBtn:SetHighlightTexture("Interface\\Minimap\\UI-Minimap-ZoomButton-Highlight")
local mmIcon = mmBtn:CreateTexture(nil, "BACKGROUND")
size(mmIcon, 20, 20); mmIcon:SetPoint("CENTER", 0, 1); mmIcon:SetTexture("Interface\\Icons\\INV_Misc_GroupNeedMore")
local mmRing = mmBtn:CreateTexture(nil, "OVERLAY")
size(mmRing, 53, 53); mmRing:SetPoint("TOPLEFT"); mmRing:SetTexture("Interface\\Minimap\\MiniMap-TrackingBorder")
local function mmPlace()
  local a = math.rad((AFKRoleplayDB and AFKRoleplayDB.mmAngle) or 200)
  mmBtn:ClearAllPoints(); mmBtn:SetPoint("CENTER", Minimap, "CENTER", 80 * math.cos(a), 80 * math.sin(a))
end
mmBtn:SetScript("OnDragStart", function(self)
  self:SetScript("OnUpdate", function()
    local mx, my = Minimap:GetCenter(); local s = Minimap:GetEffectiveScale()
    local cx, cy = GetCursorPosition()
    AFKRoleplayDB.mmAngle = math.deg(math.atan2(cy / s - my, cx / s - mx)); mmPlace()
  end)
end)
mmBtn:SetScript("OnDragStop", function(self) self:SetScript("OnUpdate", nil) end)
mmBtn:SetScript("OnClick", function(_, button)
  if button == "RightButton" then open(me()) elseif fr:IsShown() then fr:Hide() else openFriends() end
end)
mmBtn:SetScript("OnEnter", function(self)
  GameTooltip:SetOwner(self, "ANCHOR_LEFT"); GameTooltip:AddLine("AFK Roleplay")
  GameTooltip:AddLine(de and "Linksklick: Bekannte & Beziehungen" or "Left-click: acquaintances & standing", 1, 1, 1)
  GameTooltip:AddLine(de and "Rechtsklick: eigener RP-Bogen" or "Right-click: your RP sheet", 1, 1, 1)
  GameTooltip:AddLine(de and "Ziehen: verschieben" or "Drag: move", 0.6, 0.6, 0.6); GameTooltip:Show()
end)
mmBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

local function addInspectButton()
  if not InspectFrame or AFKRP_InspectButton then return end
  local b = CreateFrame("Button", "AFKRP_InspectButton", InspectFrame, "UIPanelButtonTemplate")
  size(b, 80, 20); b:SetPoint("TOPRIGHT", InspectFrame, "TOPRIGHT", -44, -44); b:SetText(de and "RP-Bogen" or "RP sheet")
  b:SetScript("OnClick", function() open((UnitName(InspectFrame.unit or "target"))) end)
end

GameTooltip:HookScript("OnTooltipSetUnit", function(self)
  local _, unit = self:GetUnit()
  if unit and not UnitIsPlayer(unit) then askName(unit) end
  if not unit or not UnitIsPlayer(unit) then return end
  local name = UnitName(unit)
  if not name then return end
  local t = titles[name]
  if t and t ~= "" then
    self:AddLine("<" .. t .. ">", 1, 0.82, 0); self:Show()
  elseif name ~= me() and (not peeked[name] or GetTime() - peeked[name] > 600) then
    peeked[name] = GetTime(); send("peek\t" .. name)
  end
end)

local function onMessage(msg)
  local cmd, rest = msg:match("^(%a+)\t(.*)$")
  if cmd == "f" then
    local name, code, seq, last, chunk = strsplit("\t", rest, 5)
    buf[name] = buf[name] or {}
    buf[name][code] = (seq == "0" and "" or (buf[name][code] or "")) .. (chunk or "")
    if last == "1" then
      sheets[name] = sheets[name] or { f = {} }
      sheets[name].f[code] = decode(buf[name][code]); buf[name][code] = nil
    end
  elseif cmd == "s" then
    local name, state = strsplit("\t", rest, 2)
    sheets[name] = sheets[name] or { f = {} }
    sheets[name].state = state
    if state == "proposal" and name == me() then takeProposal(sheets[name].f); return end
    if name == me() and edit:IsShown() and (state == "failed" or state == "busy") then say(L[state]) end
    if state == "done" or state == "bot" then titles[name] = sheets[name].f.TI or "" end
    if name == viewName then refresh() end
  elseif cmd == "bl" then
    wipe(bonds); wipe(renown)
  elseif cmd == "cz" then
    local zone, cont = strsplit("\t", rest, 2)
    if zone and cont then continent[zone] = cont end
  elseif cmd == "rn" then
    local zone, pts = strsplit("\t", rest, 2)
    if zone and zone ~= "" then renown[zone] = tonumber(pts) or 0 end
  elseif cmd == "b" then
    local kind, name, score, rank, known, race, cls, side, online = strsplit("\t", rest, 9)
    -- townsfolk send their kind where a bot has its class, and their zone where a bot has its side
    bonds[#bonds + 1] = { kind = kind, name = name or "?", score = tonumber(score) or 0, rank = rank or "neutral", known = known == "1",
                          race = race, cls = cls or "", side = side, online = online == "1",
                          zone = kind ~= "b" and (side or "") or nil }
  elseif cmd == "nm" then
    local guid, name, kind = strsplit("\t", rest, 3)
    if guid and name and name ~= "" then setName(guid, name, kind) end
  elseif cmd == "be" then
    if fr:IsShown() then showBonds() end
  elseif cmd == "t" then
    local name, title = strsplit("\t", rest, 2)
    titles[name] = title or ""
  end
end

local ev = CreateFrame("Frame")
ev:RegisterEvent("ADDON_LOADED"); ev:RegisterEvent("CHAT_MSG_ADDON"); ev:RegisterEvent("PLAYER_TARGET_CHANGED")
ev:RegisterEvent("PLAYER_ENTERING_WORLD"); ev:RegisterEvent("UPDATE_MOUSEOVER_UNIT")
local uploaded = false
ev:SetScript("OnEvent", function(_, event, a1, a2, a3, a4)
  if event == "ADDON_LOADED" then
    if a1 == "AFKRoleplay" then AFKRoleplayDB = AFKRoleplayDB or {}; mmPlace() end
    if a1 == "Blizzard_InspectUI" then addInspectButton() end
  elseif event == "CHAT_MSG_ADDON" then
    if a1 == PREFIX and a3 == "WHISPER" and a4 == me() then onMessage(a2) end
  elseif event == "PLAYER_TARGET_CHANGED" then
    if UnitIsPlayer("target") then targetBtn:Show() else targetBtn:Hide() end
    askName("target")
  elseif event == "UPDATE_MOUSEOVER_UNIT" then
    askName("mouseover")
  elseif event == "PLAYER_ENTERING_WORLD" and not uploaded then
    uploaded = true
    if InspectFrame then addInspectButton() end
    local s = AFKRoleplayDB and AFKRoleplayDB.sheet
    if s then for _, code in ipairs(FIELDS) do if (s[code] or "") ~= "" then upload(s); break end end end
  end
end)

SLASH_AFKROLEPLAY1 = "/rp"
SlashCmdList.AFKROLEPLAY = function(input)
  input = (input or ""):match("^%s*(.-)%s*$")
  if input == "edit" then openEdit()
  elseif input == "friends" or input == "bekannte" then openFriends()
  elseif input == "help" or input == "?" then say(L.help)
  elseif input ~= "" then open(input)
  elseif UnitIsPlayer("target") then open((UnitName("target")))
  else open(me()) end
end
