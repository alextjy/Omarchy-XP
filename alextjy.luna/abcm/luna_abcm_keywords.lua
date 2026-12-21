-- Keep keywords in the schema, so each deployment can change them as data.
return function(config)
	local words = config:get_string("abcm/keywords") or ""
	local set = {}
	for word in words:gmatch "%S+" do
		set[word] = true
	end
	return set
end
