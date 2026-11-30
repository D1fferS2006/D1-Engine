#include "d1/ui/theme.h"

namespace d1::ui {

Theme dark_theme() {
    // The defaults in the header are the dark theme, so this exists to be named
    // rather than to differ: `dark_theme()` at a call site says what was meant,
    // where `Theme{}` says only that nothing was chosen.
    return Theme{};
}

Theme light_theme() {
    Theme theme;

    theme.dim          = { 0.10f, 0.11f, 0.13f, 0.35f };
    theme.panel        = { 0.96f, 0.96f, 0.97f, 0.98f };
    theme.panel_border = { 0.78f, 0.79f, 0.82f, 1.0f };

    theme.control          = { 0.89f, 0.90f, 0.92f, 1.0f };
    theme.control_hover    = { 0.83f, 0.85f, 0.88f, 1.0f };
    theme.control_active   = { 0.76f, 0.78f, 0.82f, 1.0f };
    theme.control_disabled = { 0.92f, 0.92f, 0.93f, 1.0f };

    theme.accent        = { 0.17f, 0.45f, 0.85f, 1.0f };
    theme.accent_hover  = { 0.25f, 0.55f, 0.95f, 1.0f };
    theme.accent_active = { 0.12f, 0.36f, 0.72f, 1.0f };

    theme.text          = { 0.11f, 0.12f, 0.15f, 1.0f };
    theme.text_dim      = { 0.42f, 0.45f, 0.50f, 1.0f };
    theme.text_on_accent = { 1.0f, 1.0f, 1.0f, 1.0f };

    theme.track = { 0.80f, 0.81f, 0.84f, 1.0f };

    // Darker than the dark theme's ring, because a pale yellow on near-white is
    // not a focus indicator at all.
    theme.focus_ring = { 0.85f, 0.45f, 0.05f, 1.0f };

    return theme;
}

}  // namespace d1::ui
