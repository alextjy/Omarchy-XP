local stroke = require "luna_abcm_stroke"
local keywords = require "luna_abcm_keywords"

local translator = {}

function translator.init(env)
	local config = env.engine.schema.config
	env.dict = Component.ScriptTranslator(env.engine, "translator", "script_translator")
	env.reverse = ReverseLookup(config:get_string("translator/dictionary"))
	env.keywords = keywords(config)
	env.hints = config:get_bool("abcm/stroke_hints")
	local delimiters = config:get_string("speller/delimiter"):gsub("(%W)", "%%%1")
	env.boundary = "[%d" .. delimiters .. "][a-z]"
	env.syllable = "[^" .. delimiters .. "]+"
end

-- Preedit may contain automatic syllable separators. Only count typed keys
-- when mapping a dictionary match back to the input with stroke digits.
local function restore_strokes(cand, input, env)
	local pos = 1
	cand.preedit = cand.preedit:gsub(env.syllable, function (syllable)
		local start, last = input:find(syllable, pos, true)
		if not start then return syllable end
		pos = input:find("%D", last + 1) or #input + 1
		return input:sub(start, pos - 1)
	end)
	cand._end = pos - 1
end

function translator.func(input, seg, env)
	local candidate_state = env.engine.context:get_property("abc_candidate")
	if candidate_state ~= "close" then
		local whole_word = candidate_state == "open_first" or candidate_state == "open_last"
		local pinyin, strokes = input:gsub("%d+", "")
		local length = #pinyin
		local qseg = Segment(0, length)
		qseg.tags = seg.tags
		local r = env.dict:query(pinyin, qseg)
		if r then
			local start = seg._start
			for cand in r:iter() do
				if not whole_word or (cand._end == length and cand.type ~= "sentence") then
					if strokes > 0 then
						restore_strokes(cand, input, env)
					end
					cand._start = start
					cand._end = cand._end + start
					if candidate_state ~= "one" or not cand.preedit:find(env.boundary) then
						yield(cand)
					end
				end
			end
		end
	elseif seg:has_tag "inumber" then
		if env.keywords[input] then
			return
		end
		local prefix = input:sub(1,1)
		local text = input:sub(2):gsub(".", stroke.numbers[prefix])
		local cand = Candidate("inumber", seg._start, seg._end, text, "")
		yield(cand)
	elseif seg:has_tag "ascii" then
		local text = input:sub(2)
		local cand = Candidate("ascii", seg._start, seg._end, text, "")
		yield(cand)
	elseif seg:has_tag "stroke" then
		local tbl = stroke.reverse[input:sub(2,3)]
		if not tbl then
			return
		end
		local input_code = input:sub(2)
		local n = #input_code
		for _, code in ipairs(tbl) do
			if code:sub(1, n) == input_code then
				local ch, hz = code:match "(%d+) (.*)"
				if ch then
					local pinyin = env.reverse:lookup(hz)
					local comment = env.hints and ch .. " " .. pinyin or pinyin
					local cand = Candidate("stroke", seg._start, seg._end, hz, comment)
					yield(cand)
				end
			end
		end
	end
end

return translator
