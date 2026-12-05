ardour { ["type"] = "Snippet", name = "Control Protocol Manager" }

function factory () return function ()
	local m = ARDOUR.ControlProtocolManager:manager ()

	for p in m:control_protocol_infos ():iter () do
		print (p.name, p:active ())
		for manufacturer, d in p:enumerate_device_models ():iter () do
			if d:empty () then
				print ("- ", manufacturer)
			else
				for device in d:iter () do
					print ("* ", manufacturer, ":", device)
				end
			end
		end
	end

	for p in m:control_protocol_infos ():iter () do
		if p.name == "Generic MIDI" and not p:active () then
			m:activate (p, "Any Generic MIDI")
		end
		if p.name == "PreSonus FaderPort" and p:active () then
			m:deactivate (p, "")
		end
	end
end end
