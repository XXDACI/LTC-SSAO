#include "DebugOverlay.h"
#include "Camera/Camera.h"
#include "Scene/Scene.h"
#include <GL/glew.h>
#include <GL/freeglut.h>
#include <cstdio>
#include <string_view>

static void DrawString(float x, float y, std::string_view text)
{
    glRasterPos2f(x, y);
    for (char c : text)
    {
        glutBitmapCharacter(GLUT_BITMAP_8_BY_13, c);
    }
}

void DebugOverlay::Draw(const Scene& scene, const Camera& camera, int windowWidth, int windowHeight)
{
    glUseProgram(0);
    glDisable(GL_DEPTH_TEST);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, windowWidth, 0.0, windowHeight, -1.0, 1.0);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    // background panel
    glColor4f(0.08f, 0.08f, 0.08f, 0.85f);
    glBegin(GL_QUADS);
    glVertex2f(15.0f, windowHeight - 15.0f);
    glVertex2f(430.0f, windowHeight - 15.0f);
    glVertex2f(430.0f, windowHeight - 285.0f);
    glVertex2f(15.0f, windowHeight - 285.0f);
    glEnd();

    glColor3f(1.0f, 1.0f, 1.0f);

    char buffer[256];
    float x = 28.0f;
    float y = windowHeight - 38.0f;
    float line = 22.0f;

    DrawString(x, y, "Area Light (LTC)");
    y -= line;

    std::snprintf(buffer, sizeof(buffer), "Intensity (PageDown / PageUp): %.2f", scene.Light().Intensity());
    DrawString(x, y, buffer);
    y -= line;

    std::snprintf(buffer, sizeof(buffer), "Width     (Left / Right): %.2f", scene.Light().Width());
    DrawString(x, y, buffer);
    y -= line;

    std::snprintf(buffer, sizeof(buffer), "Height    (Up / Down): %.2f", scene.Light().Height());
    DrawString(x, y, buffer);
    y -= line;

    std::snprintf(buffer, sizeof(buffer), "Roughness ([ / ]): %.2f", scene.floor.Roughness());
    DrawString(x, y, buffer);
    y -= line;

    y -= 8.0f;

    std::snprintf(buffer, sizeof(buffer), "Cam Yaw: %.2f", camera.Yaw());
    DrawString(x, y, buffer);
    y -= line;

    std::snprintf(buffer, sizeof(buffer), "Cam Pitch: %.2f", camera.Pitch());
    DrawString(x, y, buffer);
    y -= line;

    std::snprintf(buffer, sizeof(buffer), "Cam Depth: %.2f", camera.Radius());
    DrawString(x, y, buffer);
    y -= line;

    y -= 8.0f;

    std::snprintf(buffer, sizeof(buffer), "Light X: %.2f", scene.Light().Center().x);
    DrawString(x, y, buffer);
    y -= line;

    y -= 6.0f;

    DrawString(x, y, "Reset (Ctrl+Shift+R)");

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}
