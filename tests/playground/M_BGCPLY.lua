-- For testing only, not part of the mod. Skips the menus, puts a full party in
-- an open field and adds a panel of buttons. The same commands can be typed in
-- the game's console (Ctrl+Space), for example: T.enemies(5, 'WOLF')
T = {}

local kArea = 'AR4500'
local kField = {3500, 1200}
local kRuin = {3856, 2064}  -- slanted walls and narrow passages
local kSave = '000000042-Playground'
local kParty = {
	{'KHALID6', 'Khalid'}, {'JAHEIR6', 'jaheira'}, {'MINSC6', 'Minsc'},
	{'DYNAHE6', 'Dynaheir'}, {'IMOEN6', 'Imoen'},
}

T.godMode = true
T.panelOpen = true
T.peace = true  -- creatures that wander in are removed
T.status = ''

local function say(text)
	T.status = text
	print('Playground: ' .. text)
end

local function leader() return EEex_Sprite_GetInPortrait(0) end

local function party()
	local members = {}
	for i = 0, 5 do
		local member = EEex_Sprite_GetInPortrait(i)
		if member then members[#members + 1] = member end
	end
	return members
end

-- Queues script actions on a character. Walking with the stick clears the queue.
local function act(sprite, actions) EEex_Action_QueueResponseStringOnAIBase(actions, sprite) end

-- Does them right away, even in the middle of a fight. Only for actions that
-- take no time.
local function actNow(sprite, actions) EEex_Action_ExecuteResponseStringOnAIBaseInstantly(actions, sprite) end

-- `timing` 1 changes the character for good, 9 can be taken away again.
local function effect(sprite, id, amount, flags, source, timing)
	EEex_GameObject_ApplyEffect(sprite, {
		effectID = id, effectAmount = amount, dwFlags = flags, durationType = timing or 1, m_sourceRes = source,
	})
end

local function removeEffects(sprite, source)
	EEex_GameObject_ApplyEffect(sprite, {effectID = 321, durationType = 1, res = source})
end

-- Takes a creature out of the game at once, even in the middle of a fight.
local function remove(sprite) effect(sprite, 168, 0, 0, 'BGCGONE') end

local function place(sprite, x, y) actNow(sprite, ('JumpToPoint([%d.%d])'):format(x, y)) end

local function nearby(filter, range)
	return EEex_Sprite_GetAllOfTypeStringInRange(leader(), filter, range, false, false)
end

-- The game's Lua has no coroutines, so anything that takes a while is a list of
-- things to do later: run(func) once test() is true or the frames are over.
local waiting = {}
local function when(test, frames, func) waiting[#waiting + 1] = {test = test, frames = frames, func = func} end
local function later(frames, func) when(function() return false end, frames, func) end

T.later, T.when, T.leader, T.party, T.act, T.say, T.nearby = later, when, leader, party, act, say, nearby

-- The buttons are only there in the world, out of the way of other menus.
function T.inWorld()
	return worldScreen == e:GetActiveEngine() and not Infinity_IsMenuOnStack('JOURNAL')
end

-- Called by the panel at every frame.
function T.tick()
	local now = waiting
	waiting = {}
	for _, item in ipairs(now) do
		item.frames = item.frames - 1
		if item.frames <= 0 or item.test() then
			local ok, result = pcall(item.func)
			if not ok then say('Error: ' .. tostring(result)) end
		else
			waiting[#waiting + 1] = item
		end
	end
	return false
end

-- Nobody in the party can drop below 1 hit point.
function T.god(on)
	if on == nil then on = not T.godMode end
	T.godMode = on
	for _, member in ipairs(party()) do
		removeEffects(member, 'BGCGOD')
		if on then effect(member, 208, 1, 0, 'BGCGOD') end
	end
	say('God mode ' .. (on and 'on' or 'off'))
end

function T.heal()
	for _, member in ipairs(party()) do effect(member, 17, 999, 0, 'BGCHEAL') end
	say('Party healed')
end

-- All but the area script. Without scripts nobody attacks or starts talking.
local function removeScripts(sprite)
	for _, level in ipairs({0, 2, 3, 4, 5, 6, 7}) do
		actNow(sprite, ('ChangeAIScript("",%d)'):format(level))
	end
end

-- In an arc to the right of the leader.
local function spawn(count, creature)
	local at = leader().m_pos
	for i = 0, count - 1 do
		local angle = (i - (count - 1) / 2) * 0.35
		actNow(leader(), ('CreateCreature("%s",[%d.%d],0)'):format(creature,
			at.x + math.floor(420 * math.cos(angle)), at.y + math.floor(320 * math.sin(angle))))
	end
end

-- Creates enemies and does something to each of them once they are there.
local invited = {}
local settling = 0  -- frames until new creatures have been counted
local function spawnWith(count, creature, func)
	settling = 40
	local before = {}
	for _, s in ipairs(nearby('[ENEMY]', 4000)) do before[s.m_id] = true end
	spawn(count, creature)
	later(20, function()
		for _, s in ipairs(nearby('[ENEMY]', 4000)) do
			if not before[s.m_id] then
				invited[s.m_id] = true
				func(s)
			end
		end
	end)
end

-- With a third number they get that many extra hit points.
function T.enemies(count, creature, health)
	count, creature = count or 3, creature or 'GIBBER'
	spawnWith(count, creature, function(s)
		if health then effect(s, 18, health, 0, 'BGCHP') end
	end)
	say(('%d x %s%s'):format(count, creature, health and (' with %d more health'):format(health) or ''))
end

-- Enemies that stand still, do nothing and never die.
function T.dummies(count, creature)
	count, creature = count or 3, creature or 'GNOLL'
	spawnWith(count, creature, function(s)
		removeScripts(s)
		actNow(s, 'ClearActions(Myself)')
		effect(s, 208, 1, 0, 'BGCGOD')
	end)
	say(('%d dummies (%s)'):format(count, creature))
end

-- Removes everyone who is not in the party.
function T.clear()
	local mine, count = {}, 0
	for _, member in ipairs(party()) do mine[member.m_id] = true end
	for _, s in ipairs(nearby('[ANYONE]', 9000)) do
		if not mine[s.m_id] then
			count = count + 1
			remove(s)
		end
	end
	say(('Removed %d creatures'):format(count))
end

local function removeUninvited()
	if settling > 0 then return end
	for _, s in ipairs(nearby('[ENEMY]', 4000)) do
		if not invited[s.m_id] then remove(s) end
	end
end

-- Puts the party at a spot, with the leader in front.
function T.go(x, y)
	for i, member in ipairs(party()) do
		local row = math.floor(i / 2)
		local side = i == 1 and 0 or (i % 2 == 0 and -30 or 30)
		place(member, x - 40 * row, y + side)
	end
	actNow(leader(), ('MoveViewPoint([%d.%d],INSTANT)'):format(x, y))
	game:SelectAll()
end

function T.field()
	T.go(kField[1], kField[2])
	say('Open field')
end

function T.ruin()
	T.go(kRuin[1], kRuin[2])
	say('Ruin with slanted walls')
end

-- 1 normal, 2 hasted, 3 slowed. Without a number: the next one.
local kPaces = {'normal', 'hasted', 'slowed'}
local pace = 1
function T.speed(which)
	pace = which or pace % 3 + 1
	for _, member in ipairs(party()) do
		removeEffects(member, 'BGCPACE')
		-- 0x8000 hasted, 0x10000 slowed
		member.m_baseStats.m_generalState = bit32.band(member.m_baseStats.m_generalState, bit32.bnot(0x18000))
	end
	-- A little later, because slowing a hasted character only ends the haste.
	later(5, function()
		for _, member in ipairs(party()) do
			if pace == 2 then effect(member, 16, 0, 0, 'BGCPACE', 9) end
			if pace == 3 then effect(member, 40, 0, 0, 'BGCPACE', 9) end
		end
	end)
	say('Speed: ' .. kPaces[pace])
end

-- Any item to the leader, for example T.item('SW1H04')
function T.item(name, count)
	actNow(leader(), ('GiveItemCreate("%s",Myself,%d,0,0)'):format(name, count or 1))
	say('Item ' .. name)
end

local function areaName()
	local area = EEex_Area_GetVisible()
	return area and area.m_resref:get():upper() or ''
end

local function finishSetup()
	C:ExploreArea()
	T.god(true)
	T.heal()
	T.field()
	later(20, function()
		say(('Ready, party of %d'):format(#party()))
		T.ready = true
		local function keepPeace()
			if not T.ready then return end  -- starting over
			settling = math.max(0, settling - 10)
			if T.peace then removeUninvited() end
			later(10, keepPeace)
		end
		keepPeace()
		if T.onReady then T.onReady() end  -- for automatic tests
	end)
end

local function addMember(i)
	local npc = kParty[i]
	if not npc then return later(20, finishSetup) end
	for _, member in ipairs(party()) do
		if EEex_Sprite_GetName(member):lower() == npc[2]:lower() then return addMember(i + 1) end
	end
	act(leader(), ('CreateCreature("%s",[%d.%d],0)'):format(npc[1], kField[1] - 40 * i, kField[2] + 40))
	later(15, function()
		act(leader(), ('ActionOverride("%s",JoinParty())'):format(npc[2]))
		local count = #party()
		when(function() return #party() > count end, 60, function()
			local member = party()[count + 1]
			if not member then return say(npc[2] .. ' did not join') end
			act(member, 'SetDialogue("")')
			removeScripts(member)
			addMember(i + 1)
		end)
	end)
end

-- Everything from the start: the field, the party and nobody else.
function T.setup()
	T.ready = false
	local moving = areaName() ~= kArea
	if moving then C:MoveToArea(kArea) end
	when(function() return areaName() == kArea end, 900, function()
		if areaName() ~= kArea then return say('Could not reach the field') end
		later(moving and 60 or 1, function()
			T.clear()
			place(leader(), kField[1], kField[2])
			later(20, function() addMember(1) end)
		end)
	end)
end

-- From the main menu straight into the playground save.
local ticks, original = 0, nil
EEex_Menu_AddAfterMainFileLoadedListener(function()
	EEex_Menu_LoadFile('BGCPLAY')
	if original then return end
	original = GetDLCImage
	GetDLCImage = function()
		ticks = ticks + 1
		if ticks == 60 then
			Infinity_SetINIValue('Game Options', 'Last Save', kSave)
			startEngine:OnSoAButtonClick(false)
		elseif ticks == 110 then
			startEngine:OnContinueGame()
		end
		return original()
	end
end)

local function openPanel() Infinity_PushMenu('BGC_PLAYGROUND') end
EEex_Menu_AddAfterMainFileReloadedListener(openPanel)
EEex_GameState_AddInitializedListener(function()
	openPanel()
	waiting = {}
	when(function()
		return areaName() ~= '' and leader() and worldScreen == e:GetActiveEngine()
	end, 1200, function() later(30, T.setup) end)
end)
