#include "d1/gfx/depth.h"

#include "d1/core/log.h"

#include <glad/gl.h>

namespace d1::gfx {

bool enable_reversed_z() {
    // Core since GL 4.5. glad leaves the pointer null when the driver does not
    // have it, which is the only way to ask without a context version query.
    if (glClipControl == nullptr) {
        log_error("reversed-Z unavailable: glClipControl is missing (needs GL 4.5). "
                  "Depth is left at the OpenGL default.");
        return false;
    }

    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glDepthFunc(GL_GREATER);
    glClearDepth(0.0);

    // Nothing is logged on success, on purpose. Most programs call this once at
    // startup, but it is also the way back from a pass that deliberately used a
    // different convention, and a state call that announces itself every frame
    // buries everything else in the log.
    return true;
}

}  // namespace d1::gfx
