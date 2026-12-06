ardour { ["type"] = "Snippet", name = "Control Protocol Manager" }

function factory () return function ()
	local m = ARDOUR.ControlProtocolManager:manager ()

	for d in m:devices ():iter () do
		print (d.protocol_name, "|",  d.manufacturer, "|", d.device_name)
	end

	for d in m:devices ():iter () do
		local nfo = m:cpi_by_name (d.protocol_name)
		if d.device_name == "" then
			print (d.protocol_name, ":", nfo:active())
		else
			print (d.protocol_name, "|", d.device_name, ":", nfo:is_active(d))
		end
	end

	-- note this requires a session
	for d in m:devices ():iter () do
		if d.protocol_name == "MCP" then
			m:activate (d);
		end
		if d.protocol_name == "Generic MIDI" and d.device_name == "Generic MIDI" then
			m:activate (d);
		end
	end

end end
