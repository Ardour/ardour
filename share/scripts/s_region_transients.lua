ardour { ["type"] = "Snippet", name = "Region Transients" }
function factory () return function ()
	-- http://manual.ardour.org/lua-scripting/class_reference/#ArdourUI:Selection
	local sel = Editor:get_selection ()

	-- iterate over selected regions
	-- http://manual.ardour.org/lua-scripting/class_reference/#ArdourUI:RegionSelection
	for r in sel.regions:regionlist ():iter () do
		print (r:name())

		--r:add_transient (100)

		-- Note that transients are not sorted by time.
		-- User-added transients are first.
		-- time is given in samples at sample-rate.
		for c in r:transients():iter () do
			print (" * " , c)
		end

		::next::
	end

end end

