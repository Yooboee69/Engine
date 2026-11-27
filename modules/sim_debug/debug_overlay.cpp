/**************************************************************************/
/*  debug_overlay.cpp                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "debug_overlay.h"

#include "debug_core.h"
#include "input_recorder.h"
#include "performance_monitor.h"
#include "rewind_recorder.h"
#include "simulation_controller.h"

#include "core/config/engine.h"
#include "core/input/input_event.h"
#include "core/os/keyboard.h"
#include "scene/main/viewport.h"
#include "scene/resources/font.h"

DebugOverlay::DebugOverlay() {
	toggle_key = (int)Key::F3;
	pause_key = (int)Key::F6;
	step_key = (int)Key::F7;
	time_scale_key = (int)Key::F8;
	scrub_back_key = (int)Key::BRACKETLEFT;
	scrub_forward_key = (int)Key::BRACKETRIGHT;

	set_mouse_filter(MOUSE_FILTER_IGNORE);
	// The overlay has to keep drawing and reacting to keys while the game is paused.
	set_process_mode(PROCESS_MODE_ALWAYS);
}

void DebugOverlay::set_show_graph(bool p_show) {
	show_graph = p_show;
	queue_redraw();
}

void DebugOverlay::set_show_counters(bool p_show) {
	show_counters = p_show;
	queue_redraw();
}

void DebugOverlay::set_ui_scale(float p_scale) {
	ui_scale = CLAMP(p_scale, 0.5f, 4.0f);
	queue_redraw();
}

void DebugOverlay::set_panel_opacity(float p_opacity) {
	panel_opacity = CLAMP(p_opacity, 0.0f, 1.0f);
	queue_redraw();
}

void DebugOverlay::input(const Ref<InputEvent> &p_event) {
	if (!hotkeys_enabled || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	Ref<InputEventKey> k = p_event;
	if (k.is_null() || !k->is_pressed() || k->is_echo()) {
		return;
	}
	SimulationController *sim = SimulationController::get_singleton();
	if (!sim) {
		return;
	}
	const int code = (int)k->get_keycode();
	const int scrub_amount = k->is_shift_pressed() ? 10 : 1;
	bool handled = true;

	if (code == toggle_key) {
		set_visible(!is_visible());
	} else if (code == pause_key) {
		sim->toggle_pause();
	} else if (code == step_key) {
		sim->step_frames(1);
	} else if (code == time_scale_key) {
		sim->cycle_time_scale();
	} else if (code == scrub_back_key || code == scrub_forward_key) {
		RewindRecorder *rewind = sim->get_rewind_recorder();
		if (rewind && rewind->get_snapshot_count() > 0) {
			// Looking back in time only makes sense on a frozen game.
			sim->set_paused(true);
			rewind->scrub_by(code == scrub_back_key ? -scrub_amount : scrub_amount);
		}
	} else {
		handled = false;
	}
	if (handled && get_viewport()) {
		get_viewport()->set_input_as_handled();
	}
}

struct OverlayLine {
	String text;
	Color color;
};

void DebugOverlay::_draw_overlay() {
	SimulationController *sim = SimulationController::get_singleton();
	if (!sim) {
		return;
	}
	Ref<Font> font = get_theme_default_font();
	if (font.is_null()) {
		return;
	}
	const int fs = MAX(8, (int)(get_theme_default_font_size() * ui_scale * 0.85f));
	const float line_h = font->get_height(fs) + 2.0f * ui_scale;
	const float pad = 8.0f * ui_scale;
	const float panel_w = 380.0f * ui_scale;

	const Color white(0.95f, 0.95f, 0.95f);
	const Color dim(0.65f, 0.7f, 0.75f);
	const Color good(0.4f, 0.9f, 0.5f);
	const Color warn(1.0f, 0.82f, 0.3f);
	const Color bad(1.0f, 0.4f, 0.35f);
	const Color accent(0.45f, 0.75f, 1.0f);

	Vector<OverlayLine> lines;
	auto add = [&](const String &p_text, const Color &p_color) {
		OverlayLine l;
		l.text = p_text;
		l.color = p_color;
		lines.push_back(l);
	};

	PerformanceMonitor *perf = sim->get_performance_monitor();
	std::vector<double> samples;
	if (perf) {
		const Dictionary st = perf->get_frame_stats();
		const double avg_ms = st["average_ms"];
		const Color fps_color = avg_ms <= 16.8 ? good : (avg_ms <= 33.4 ? warn : bad);
		add(vformat("%d FPS   %.2f ms", (int)(double)st["fps_average"], avg_ms), fps_color);
		add(vformat("1%% low %d   p99 %.1f ms   jitter %.2f ms   spikes %d", (int)(double)st["fps_1_percent_low"], (double)st["p99_ms"], (double)st["jitter_ms"], (int)st["spikes"]), dim);
		if (show_counters) {
			const Dictionary c = perf->get_counters();
			add(vformat("draws %d   nodes %d   objects %d   orphans %d", (int)c["draw_calls"], (int)c["nodes"], (int)c["objects"], (int)c["orphan_nodes"]), dim);
			add(vformat("memory %s   process %.2f ms   physics %.2f ms", String::humanize_size((uint64_t)(int64_t)c["static_memory_bytes"]), (double)c["process_ms"], (double)c["physics_process_ms"]), dim);
		}
		const PackedFloat32Array ft = perf->get_frame_times_ms();
		samples.reserve(ft.size());
		for (int i = 0; i < ft.size(); i++) {
			samples.push_back(ft[i]);
		}
	}

	// Simulation state.
	const double scale = sim->get_time_scale();
	if (sim->is_paused()) {
		add(vformat("PAUSED   step %s   resume %s", keycode_get_string((Key)step_key), keycode_get_string((Key)pause_key)), warn);
	}
	if (!Math::is_equal_approx(scale, 1.0)) {
		add(vformat("time scale x%s   cycle %s", String::num(scale, 2), keycode_get_string((Key)time_scale_key)), accent);
	}

	InputRecorder *rec = sim->get_input_recorder();
	if (rec) {
		if (rec->is_recording()) {
			add(vformat("REC   %d input events", rec->get_event_count()), bad);
		} else if (rec->is_playing()) {
			add(vformat("REPLAY   %d events, %.1f s", rec->get_event_count(), rec->get_duration_seconds()), accent);
		}
	}

	RewindRecorder *rewind = sim->get_rewind_recorder();
	if (rewind && rewind->get_snapshot_count() > 0) {
		if (rewind->is_scrubbing()) {
			add(vformat("REWIND   %d / %d   -%.2f s", rewind->get_scrub_index() + 1, rewind->get_snapshot_count(), rewind->get_snapshot_age_seconds(rewind->get_scrub_index())), warn);
		} else {
			add(vformat("rewind buffer %d snapshots   scrub %s %s", rewind->get_snapshot_count(), keycode_get_string((Key)scrub_back_key), keycode_get_string((Key)scrub_forward_key)), dim);
		}
		const Dictionary values = rewind->get_watch_values();
		int shown = 0;
		for (const KeyValue<Variant, Variant> &kv : values) {
			if (shown++ >= 8) {
				break;
			}
			add(vformat("%s = %s", String(kv.key), String(kv.value)), white);
		}
	}

	const float graph_h = show_graph && !samples.empty() ? 56.0f * ui_scale : 0.0f;
	const float panel_h = pad * 2.0f + line_h * lines.size() + (graph_h > 0.0f ? graph_h + pad : 0.0f);
	const Point2 origin(8.0f * ui_scale, 8.0f * ui_scale);

	draw_rect(Rect2(origin, Size2(panel_w, panel_h)), Color(0.02f, 0.03f, 0.05f, panel_opacity));
	draw_rect(Rect2(origin, Size2(3.0f * ui_scale, panel_h)), accent);

	float y = origin.y + pad + font->get_ascent(fs);
	for (const OverlayLine &l : lines) {
		draw_string(font, Point2(origin.x + pad + 3.0f * ui_scale, y), l.text, HORIZONTAL_ALIGNMENT_LEFT, panel_w - pad * 2.0f, fs, l.color);
		y += line_h;
	}

	if (graph_h > 0.0f) {
		const float gx = origin.x + pad + 3.0f * ui_scale;
		const float gw = panel_w - pad * 2.0f - 3.0f * ui_scale;
		const float gy = origin.y + panel_h - pad - graph_h;
		double max_ms = 0.0;
		for (double s : samples) {
			max_ms = MAX(max_ms, s);
		}
		const double ceiling = vxdbg::graph_ceiling_ms(max_ms);

		std::vector<double> bars;
		vxdbg::downsample_max(samples, (size_t)MAX(1.0f, gw / (2.0f * ui_scale)), bars);
		const float bw = gw / (float)MAX<size_t>(1, bars.size());
		for (size_t i = 0; i < bars.size(); i++) {
			const float h = (float)(MIN(bars[i], ceiling) / ceiling) * graph_h;
			const Color c = bars[i] <= 16.8 ? good : (bars[i] <= 33.4 ? warn : bad);
			draw_rect(Rect2(Point2(gx + bw * (float)i, gy + graph_h - h), Size2(MAX(1.0f, bw - 0.5f), h)), c);
		}
		// Reference lines for 60 and 30 FPS.
		const double refs[2] = { 16.67, 33.34 };
		for (double r : refs) {
			if (r < ceiling) {
				const float ry = gy + graph_h - (float)(r / ceiling) * graph_h;
				draw_line(Point2(gx, ry), Point2(gx + gw, ry), Color(1, 1, 1, 0.25f), 1.0f);
			}
		}
		draw_string(font, Point2(gx + gw - 4.0f, gy + font->get_ascent(fs) * 0.8f), vformat("%.0f ms", ceiling), HORIZONTAL_ALIGNMENT_RIGHT, gw, MAX(8, fs - 2), dim);
	}
}

void DebugOverlay::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			set_anchors_and_offsets_preset(PRESET_FULL_RECT);
			set_process(true);
			set_process_input(true);
		} break;

		case NOTIFICATION_PROCESS: {
			if (is_visible_in_tree()) {
				queue_redraw();
			}
		} break;

		case NOTIFICATION_DRAW: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				_draw_overlay();
			}
		} break;
	}
}

void DebugOverlay::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_hotkeys_enabled", "enable"), &DebugOverlay::set_hotkeys_enabled);
	ClassDB::bind_method(D_METHOD("are_hotkeys_enabled"), &DebugOverlay::are_hotkeys_enabled);
	ClassDB::bind_method(D_METHOD("set_show_graph", "show"), &DebugOverlay::set_show_graph);
	ClassDB::bind_method(D_METHOD("get_show_graph"), &DebugOverlay::get_show_graph);
	ClassDB::bind_method(D_METHOD("set_show_counters", "show"), &DebugOverlay::set_show_counters);
	ClassDB::bind_method(D_METHOD("get_show_counters"), &DebugOverlay::get_show_counters);
	ClassDB::bind_method(D_METHOD("set_ui_scale", "scale"), &DebugOverlay::set_ui_scale);
	ClassDB::bind_method(D_METHOD("get_ui_scale"), &DebugOverlay::get_ui_scale);
	ClassDB::bind_method(D_METHOD("set_panel_opacity", "opacity"), &DebugOverlay::set_panel_opacity);
	ClassDB::bind_method(D_METHOD("get_panel_opacity"), &DebugOverlay::get_panel_opacity);
	ClassDB::bind_method(D_METHOD("set_toggle_key", "key"), &DebugOverlay::set_toggle_key);
	ClassDB::bind_method(D_METHOD("get_toggle_key"), &DebugOverlay::get_toggle_key);
	ClassDB::bind_method(D_METHOD("set_pause_key", "key"), &DebugOverlay::set_pause_key);
	ClassDB::bind_method(D_METHOD("get_pause_key"), &DebugOverlay::get_pause_key);
	ClassDB::bind_method(D_METHOD("set_step_key", "key"), &DebugOverlay::set_step_key);
	ClassDB::bind_method(D_METHOD("get_step_key"), &DebugOverlay::get_step_key);
	ClassDB::bind_method(D_METHOD("set_time_scale_key", "key"), &DebugOverlay::set_time_scale_key);
	ClassDB::bind_method(D_METHOD("get_time_scale_key"), &DebugOverlay::get_time_scale_key);
	ClassDB::bind_method(D_METHOD("set_scrub_back_key", "key"), &DebugOverlay::set_scrub_back_key);
	ClassDB::bind_method(D_METHOD("get_scrub_back_key"), &DebugOverlay::get_scrub_back_key);
	ClassDB::bind_method(D_METHOD("set_scrub_forward_key", "key"), &DebugOverlay::set_scrub_forward_key);
	ClassDB::bind_method(D_METHOD("get_scrub_forward_key"), &DebugOverlay::get_scrub_forward_key);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hotkeys_enabled"), "set_hotkeys_enabled", "are_hotkeys_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_graph"), "set_show_graph", "get_show_graph");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_counters"), "set_show_counters", "get_show_counters");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ui_scale", PROPERTY_HINT_RANGE, "0.5,4,0.05"), "set_ui_scale", "get_ui_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "panel_opacity", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_panel_opacity", "get_panel_opacity");
	ADD_GROUP("Hotkeys", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "toggle_key"), "set_toggle_key", "get_toggle_key");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "pause_key"), "set_pause_key", "get_pause_key");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "step_key"), "set_step_key", "get_step_key");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "time_scale_key"), "set_time_scale_key", "get_time_scale_key");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scrub_back_key"), "set_scrub_back_key", "get_scrub_back_key");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scrub_forward_key"), "set_scrub_forward_key", "get_scrub_forward_key");
}
