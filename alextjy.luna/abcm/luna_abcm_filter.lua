local stroke = require "luna_abcm_stroke"
local cpattern = utf8.charpattern
local last_char = cpattern .. "$"
local first_comment = "(" .. cpattern .. ")(.*)"
local last_comment = "(.*)(" .. cpattern .. ")$"
local clut = stroke.hz

local filter = {}

function filter.init(env)
	local config = env.engine.schema.config
	env.hints = config:get_bool("abcm/stroke_hints")
	local delimiters = config:get_string("speller/delimiter"):gsub("(%W)", "%%%1")
	env.syllable = "[^%d" .. delimiters .. "]+(%d*)"
end

function filter.tags_match(seg, env)
	return seg:has_tag "abc"
end

local function match_stroke(cand, env)
	local pinyin = cand.preedit
	local hz = cand.text
	local s, e = 1
	local full_comment = ""
	for code in pinyin:gmatch(env.syllable) do
		local comment
		s, e = hz:find(cpattern, s)
		if not s then break end
		local ch = hz:sub(s,e)
		s = e + 1
		if code and code ~= "" then
			local full_code = clut[ch]
			if full_code then
				if full_code:find(code, 1, true) ~= 1 then
					return false
				end
				comment = full_code
			end
		else
			comment = clut[ch]
		end
		full_comment = full_comment .. (comment or "?") .. " "
	end
	return full_comment
end

local function filter_cand(cand, candidate_state, env)
	local comment = match_stroke(cand, env)
	if comment then
		local t = cand.text
		if candidate_state == "open_first" then
			return t:gsub(first_comment, "[%1]%2"), t:match(cpattern)
		elseif candidate_state == "open_last" then
			return t:gsub(last_comment, "%1[%2]"), t:match(last_char)
		else
			return env.hints and comment or "", t
		end
	end
end

function filter.func(input, env)
	local candidate_state = env.engine.context:get_property("abc_candidate")
	for cand in input:iter() do
		local comment, text = filter_cand(cand, candidate_state, env)
		if comment then
			-- Lua 5.5 treats generic for variables as constants.
			local original = cand:get_dynamic_type() == "Shadow" and cand:get_genuine() or cand
			local new_cand = ShadowCandidate(
				original,
				original.type,
				text,
				comment,
				false
			)
			yield(new_cand)
		end
	end
end

return filter
