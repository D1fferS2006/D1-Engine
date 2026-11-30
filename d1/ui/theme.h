// d1/ui/theme.h
//
// What it does: every colour and measurement the UI draws with, in one struct
// of public fields.
//
// Why it is a struct and not a class with setters: so that restyling a whole
// game is three assignments rather than a rewrite.
//
//     ui::Theme theme = ui::dark_theme();
//     theme.accent         = { 0.90f, 0.30f, 0.50f, 1.0f };   // your colour
//     theme.corner_radius  = 14.0f;                            // rounder
//     theme.control_height = 44.0f;                            // chunkier
//     ui.set_theme(theme);
//
// Every button, slider, toggle and panel follows, because none of them carries
// its own numbers — they all read these. The same reasoning as `EmitterSettings`
// and `Sprite`: plain data with designated initializers beats an object with
// forty setters, and it means a theme can be built in a tool, stored in a save
// file, or tweened between.
//
// **What this can and cannot restyle.** It covers everything the engine draws
// itself — rounded boxes, outlines, focus rings, text — which is a lot: flat,
// rounded, outlined, chunky and minimal all fall out of these numbers. What it
// cannot do is hand-drawn art: an ornate carved frame needs a nine-slice
// texture, which is not here yet and which will arrive as more fields on this
// same struct rather than as a second system.
//
// **A widget can still override the theme for one call** — the styles in
// context.h take an optional colour. The theme is the default, not a law.
//
// How it connects: includes `math/vec.h` for Vec4 and `math/easing.h` for the
// hover curve. No renderer, no window.

#pragma once

#include "d1/math/easing.h"
#include "d1/math/vec.h"

namespace d1::ui {

struct Theme {
    // ------------------------------------------------------------- colours
    //
    // Backgrounds, in the order they stack: the screen dimmer behind a modal
    // panel, the panel itself, then the controls on it.

    Vec4 dim{ 0.0f, 0.0f, 0.0f, 0.55f };            // behind a modal panel
    Vec4 panel{ 0.11f, 0.12f, 0.15f, 0.97f };
    Vec4 panel_border{ 0.26f, 0.28f, 0.34f, 1.0f };

    Vec4 control{ 0.18f, 0.20f, 0.25f, 1.0f };
    Vec4 control_hover{ 0.24f, 0.27f, 0.34f, 1.0f };
    Vec4 control_active{ 0.15f, 0.17f, 0.21f, 1.0f };
    Vec4 control_disabled{ 0.14f, 0.15f, 0.18f, 1.0f };

    // The one colour that makes a game's UI look like *that game's* UI: the
    // slider's filled part, a toggle that is on, the focus ring.
    Vec4 accent{ 0.35f, 0.62f, 0.95f, 1.0f };
    Vec4 accent_hover{ 0.47f, 0.72f, 1.00f, 1.0f };
    Vec4 accent_active{ 0.28f, 0.52f, 0.85f, 1.0f };

    Vec4 text{ 0.92f, 0.94f, 0.97f, 1.0f };
    Vec4 text_dim{ 0.58f, 0.62f, 0.70f, 1.0f };
    Vec4 text_on_accent{ 0.05f, 0.07f, 0.10f, 1.0f };

    Vec4 track{ 0.09f, 0.10f, 0.13f, 1.0f };        // the unfilled part of a slider

    // ------------------------------------------------------------ measurements
    float corner_radius = 6.0f;
    float panel_radius  = 10.0f;
    float border        = 1.0f;    // panel outline; zero draws none

    float padding = 14.0f;   // inside a panel, on every side
    float spacing = 8.0f;    // between neighbouring widgets

    float control_height = 36.0f;
    float slider_track   = 6.0f;   // thickness of the groove
    float slider_knob    = 16.0f;  // diameter
    float toggle_width   = 44.0f;  // the switch, not the label

    // -------------------------------------------------------------- text
    float text_size  = 18.0f;
    float title_size = 26.0f;
    float text_pad   = 10.0f;   // between a label and the edge of its control

    // --------------------------------------------------------- focus ring
    //
    // Drawn *outside* the control rather than inset, so it never covers the
    // thing it is pointing at. A UI with no visible focus is a UI that cannot
    // be used with a gamepad, which is half the reason ui/layout.h has
    // navigate() in it at all.
    Vec4  focus_ring       = { 0.98f, 0.80f, 0.35f, 1.0f };
    float focus_ring_width = 2.0f;
    float focus_ring_gap   = 2.0f;

    // -------------------------------------------------------------- feel
    //
    // How long a control takes to light up when the pointer arrives, and the
    // shape of that fade. Almost everything a player sees wants an ease-out,
    // so that is the default here as it is in Tween.
    float  hover_fade  = 0.10f;   // seconds
    float  press_fade  = 0.05f;
    Easing hover_curve = Easing::OutQuad;
};

// Dark, which is what a game HUD usually wants over a bright scene.
Theme dark_theme();

// The same measurements with the colours turned over. Kept because a UI that
// only works on a dark background is one that has not been checked.
Theme light_theme();

}  // namespace d1::ui
