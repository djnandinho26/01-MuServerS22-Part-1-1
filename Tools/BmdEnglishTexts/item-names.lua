-- Copies the English item names of an older item.bmd into a newer one, by item index (S22 1.21.28 client)
-- usage: lua54 item-names.lua <english item.bmd> <current item.bmd> <output item.bmd>
-- format: dword count, count records of 708 bytes (XOR FC CF AB, restarting at every record), dword checksum
-- record: +0 dword index (cat*512+idx), +4 word cat, +6 word idx, +528 name[64]
-- checksum: GenerateCheckSum2(records, key 0xE2F1) over the encrypted records
local R, NAME, NAMELEN = 708, 528, 64
local K = {0xFC, 0xCF, 0xAB}

local function load(p) local f = assert(io.open(p, "rb")) local d = f:read("a") f:close() return d end
local function xor(s) local t = {} for i = 1, #s do t[i] = string.char(s:byte(i) ~ K[(i - 1) % 3 + 1]) end return table.concat(t) end
local function records(d)
	local n = string.unpack("<I4", d) assert(#d == 8 + n * R, "unexpected size")
	local t = {} for i = 0, n - 1 do t[#t + 1] = xor(d:sub(5 + R * i, 4 + R * (i + 1))) end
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
local function name(r) return r:sub(NAME + 1, NAME + NAMELEN):match("^[^%z]*") end

local eng, cur = records(load(arg[1])), records(load(arg[2]))
local byIdx = {} for _, r in ipairs(eng) do byIdx[string.unpack("<I4", r)] = r end

local copied, kept, modelDiff, out = 0, 0, 0, {}
for _, r in ipairs(cur) do
	local idx = string.unpack("<I4", r)
	local e = byIdx[idx]
	-- the English file has a broken apostrophe in one name (2/59 "Archangel" + invalid bytes + "s"): a run of high bytes becomes '
	if e and name(e):find("[\x80-\xFF]") then
		local fixed = name(e):gsub("[\x80-\xFF]+", "'")
		e = e:sub(1, NAME) .. fixed .. string.rep("\0", NAMELEN - #fixed) .. e:sub(NAME + NAMELEN + 1)
	end
	if e and name(r):find("[\x80-\xFF]") then
		if r:sub(9, NAME) ~= e:sub(9, NAME) then
			modelDiff = modelDiff + 1
			io.stderr:write(string.format("model differs %d/%d: %s -> %s\n", idx // 512, idx % 512, name(e), (r:sub(9, NAME):gsub("%z+", " "))))
		end
		r = r:sub(1, NAME) .. e:sub(NAME + 1, NAME + NAMELEN) .. r:sub(NAME + NAMELEN + 1)
		copied = copied + 1
	else
		kept = kept + 1
		if name(r):find("[\x80-\xFF]") then io.stderr:write(string.format("kept korean %d/%d\n", idx // 512, idx % 512)) end
	end
	out[#out + 1] = xor(r)
end
local body = table.concat(out)
local f = assert(io.open(arg[3], "wb"))
f:write(string.pack("<I4", #cur), body, string.pack("<I4", checksum(body, 0xE2F1)))
f:close()
print(string.format("records %d, names copied %d, kept %d, model path differs %d", #cur, copied, kept, modelDiff))
