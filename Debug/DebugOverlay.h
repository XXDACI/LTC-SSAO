#pragma once
class Camera;
struct Scene;

namespace DebugOverlay {
    void Draw(const Scene& scene, const Camera& camera, int width, int height);
}
