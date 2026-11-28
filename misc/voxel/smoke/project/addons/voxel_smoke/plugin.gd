@tool
extends EditorPlugin
# Runs inside the (headless) editor: finds the title-bar buttons added by the VOXEL ENGINE modules, presses
# each one, checks that its window becomes visible, closes it, prints the result and quits the editor.
# Output lines start with "SMOKE-UI:"; the exit code is 0 only when everything was found.

const EXPECTED := {
	"Animation": "AnimationStudioWindow",
	"Textures": "TextureStudioWindow",
	"Import Assets": "ImportHubWindow",
}

func _enter_tree() -> void:
	# Give the editor time to finish building its interface.
	get_tree().create_timer(4.0).timeout.connect(_run_checks)

func _find_button(node: Node, text: String):
	if node is Button and (node as Button).text == text:
		return node
	for c in node.get_children():
		var r = _find_button(c, text)
		if r != null:
			return r
	return null

func _find_class(node: Node, class_name_: String):
	if node.get_class() == class_name_:
		return node
	for c in node.get_children():
		var r = _find_class(c, class_name_)
		if r != null:
			return r
	return null

func _run_checks() -> void:
	var base: Control = EditorInterface.get_base_control()
	var fails := 0
	var simple_mode = EditorInterface.get_editor_settings().get_setting("interface/editor/behavior/simple_mode")
	print("SMOKE-UI: simple_mode setting = ", simple_mode)
	# Editor classes must be registered with ClassDB, or signals inherited from the parent class cannot be connected
	# by name (the first real run printed "Attempt to connect nonexistent signal 'confirmed'" for ImportHubWindow).
	for cls in ["AnimationDopesheet", "AnimationStudioWindow", "StudioLaunchButton", "AnimationStudioPlugin",
			"TextureCanvas", "TextureStudioWindow", "TextureStudioLaunchButton", "TextureStudioPlugin",
			"ImportHubWindow", "ImportHubLaunchButton", "ImportHubPlugin",
			"CutsceneTimelineView", "CutsceneStudioDock", "CutsceneEditorPlugin"]:
		if ClassDB.class_exists(cls):
			print("SMOKE-UI: ok   editor class %s is registered" % cls)
		else:
			fails += 1
			printerr("SMOKE-UI: FAIL editor class %s is not registered" % cls)
	for text in EXPECTED:
		var button = _find_button(base, text)
		if button == null:
			fails += 1
			printerr("SMOKE-UI: FAIL title-bar button '%s' not found" % text)
			continue
		print("SMOKE-UI: ok   button '%s' found (visible_in_tree=%s)" % [text, button.is_visible_in_tree()])
		button.emit_signal("pressed")
		await get_tree().create_timer(1.5).timeout
		var win = _find_class(base, EXPECTED[text])
		if win == null:
			fails += 1
			printerr("SMOKE-UI: FAIL window %s does not exist after pressing '%s'" % [EXPECTED[text], text])
			continue
		if not win.visible:
			fails += 1
			printerr("SMOKE-UI: FAIL window %s is not visible after pressing '%s'" % [EXPECTED[text], text])
		else:
			print("SMOKE-UI: ok   window %s opened (size %s)" % [EXPECTED[text], win.size])
			# The first real run showed ImportHubWindow at 761 x 5038: a wrapping label with no minimum width made the
			# dialog's minimum height huge. A window taller than any screen is a bug, so check it here.
			if win.size.y > 1600 or win.size.x > 3000:
				fails += 1
				printerr("SMOKE-UI: FAIL window %s has an unreasonable size %s" % [EXPECTED[text], win.size])
		win.hide()
		await get_tree().create_timer(0.5).timeout
		# Open it a second time: the handoff notes say "close, reopen" was never tried.
		button.emit_signal("pressed")
		await get_tree().create_timer(1.0).timeout
		if not win.visible:
			fails += 1
			printerr("SMOKE-UI: FAIL window %s did not reopen" % EXPECTED[text])
		else:
			print("SMOKE-UI: ok   window %s reopened" % EXPECTED[text])
		win.hide()
	print("SMOKE-UI: RESULT ", "PASS" if fails == 0 else "FAIL (%d)" % fails)
	get_tree().quit(0 if fails == 0 else 1)
