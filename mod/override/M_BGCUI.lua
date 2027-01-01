-- Loads BGConsoleUI.dll and its menus through EEex.
if EEex_OpenLuaBindings then
	EEex_Menu_AddAfterMainFileLoadedListener(function() EEex_Menu_LoadFile('BGCWHEEL') end)
	EEex_OpenLuaBindings('BGConsoleUI')
end
