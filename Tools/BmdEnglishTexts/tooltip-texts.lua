-- Copies the English texts of an older itemtooltip.bmd / itemtooltiptext.bmd into the newer one (S22 1.21.28 client)
-- usage: lua54 tooltip-texts.lua tooltip|text <english .bmd> <current .bmd> <output .bmd>
--
-- itemtooltip.bmd: 11264 records of 136 bytes, no count; XOR FC CF AB restarting at every record;
--   +0 word cat, +2 word idx, +4 name[64]; dword checksum at the end
-- itemtooltiptext.bmd: dword count, count records of 260 bytes; XOR 0D 3E 5A restarting at every record;
--   +0 word id, +2 text[256], +258 word; dword checksum at the end
-- checksum (both): GenerateCheckSum2(the encrypted records, key 0xE2F1)
--
-- A text is copied only when the current one is Korean (bytes >= 0x80) and the English one is plain ASCII;
-- texts also need the same printf specifiers in the same order, or the client could format them wrong
local FORMATS = {
	tooltip = { header = false, size = 136, key = {0xFC, 0xCF, 0xAB}, idLen = 4, text = 4, textLen = 64 },
	text = { header = true, size = 260, key = {0x0D, 0x3E, 0x5A}, idLen = 2, text = 2, textLen = 256 },
}
local F = assert(FORMATS[arg[1]], "first argument: tooltip or text")

local function load(p) local f = assert(io.open(p, "rb")) local d = f:read("a") f:close() return d end
local function xor(s) local t = {} for i = 1, #s do t[i] = string.char(s:byte(i) ~ F.key[(i - 1) % 3 + 1]) end return table.concat(t) end
local function records(d)
	local base, n = 0, (#d - 4) // F.size
	if F.header then base = 4 n = string.unpack("<I4", d) end
	assert(#d == base + n * F.size + 4, "unexpected size")
	local t = {} for i = 0, n - 1 do t[#t + 1] = xor(d:sub(base + 1 + F.size * i, base + F.size * (i + 1))) end
	return t
end
local function checksum(buf, key)
	local r = (key << 9) & 0xFFFFFFFF
	for c = 0, #buf - 4, 4 do
		local v = string.unpack("<I4", buf, c + 1)
		if ((c // 4) + key) % 2 == 0 then r = r ~ v else r = (r + v) & 0xFFFFFFFF end
		if c % 16 == 0 then r = r ~ (((key + r) & 0xFFFFFFFF) >> ((c // 4) % 8 + 1)) end
	end
	return r
end
local function text(r) return r:sub(F.text + 1, F.text + F.textLen):match("^[^%z]*") end
-- printf conversions in order ("%%" counts as "%"); a space is not taken as a flag, so "10% of" is text, not "% o"
local function specs(s) local t = {} for p in s:gmatch("%%[-+#0]*%d*%.?%d*[%a%%]") do t[#t + 1] = p:sub(-1) end return table.concat(t) end
local function literal(sp) return not sp:find("[^%%]") end
local function korean(s) return s:find("[\x80-\xFF]") ~= nil end

local eng, cur = records(load(arg[2])), records(load(arg[3]))
local byId = {}
for _, r in ipairs(eng) do
	-- a typographic apostrophe between letters (id 1573 "skill’s") is high bytes, not Korean: it becomes '
	local t = text(r):gsub("(%a)[\x80-\xFF]+(%a)", "%1'%2")
	if t ~= "" then byId[r:sub(1, F.idLen)] = r:sub(1, F.text) .. t .. string.rep("\0", F.textLen - #t) .. r:sub(F.text + F.textLen + 1) end
end

-- percent signs written as text: when the Korean has no conversion but %% / %, the English gets the same kind of percent
local function percents(eText, kText)
	if specs(kText):find("[^%%]") then return eText end
	local single = eText:gsub("%%+", "%%")
	if kText:find("%%%%") then return (single:gsub("%%", "%%%%")) end
	return single
end

local copied, noEnglish, formatDiff, out = 0, 0, 0, {}
for _, r in ipairs(cur) do
	local e = byId[r:sub(1, F.idLen)]
	if korean(text(r)) then
		if e == nil or korean(text(e)) or text(e) == "" then
			noEnglish = noEnglish + 1
			io.stderr:write(string.format("no English for id %s\n", r:sub(1, F.idLen):gsub(".", function(c) return string.format("%02X", c:byte()) end)))
		elseif specs(text(e)) ~= specs(text(r)) and not (literal(specs(text(r))) and literal(specs(percents(text(e), text(r))))) then
			formatDiff = formatDiff + 1
			io.stderr:write(string.format("format differs: [%s] vs [%s] (%s)\n", specs(text(e)), specs(text(r)), text(e)))
		else
			local t = text(e)
			if specs(t) ~= specs(text(r)) then t = percents(t, text(r)) end
			assert(#t < F.textLen, "text too long")
			r = r:sub(1, F.text) .. t .. string.rep("\0", F.textLen - #t) .. r:sub(F.text + F.textLen + 1)
			copied = copied + 1
		end
	end
	out[#out + 1] = xor(r)
end
local body = table.concat(out)
local f = assert(io.open(arg[4], "wb"))
if F.header then f:write(string.pack("<I4", #cur)) end
f:write(body, string.pack("<I4", checksum(body, 0xE2F1)))
f:close()
print(string.format("records %d, copied %d, Korean kept: no English %d, format differs %d", #cur, copied, noEnglish, formatDiff))
