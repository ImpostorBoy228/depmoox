#include "common.h"
#include "rend.h"
#include "synth.h"
#include <stdio.h>

const int POINTS = 100;
const int WIDTH = 800;
const int HEIGHT = 600;

static int g_fb_width = WIDTH;
static int g_fb_height = HEIGHT;

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    (void)window; // shut up the compiler
    g_fb_width = width;
    g_fb_height = height;
    glViewport(0, 0, width, height);
}

// Visualization-only parameters. Kept separate from the audio DEFAULT in synth.h.
// Uses a slow wave speed and few modes to avoid temporal aliasing at 60 FPS.
static const struct StringParams VISUAL_PARAMS = {
    .L        = 1.0,   // string length (m)
    .c        = 1.0,   // wave speed sqrt(T/mu) (m/s), slow for visible animation
    .x0       = 0.3,   // pluck position from bridge (m)
    .h        = 0.5,   // initial pluck displacement (m, visual scale)
    .n        = 4,     // number of vibration modes (low to avoid aliasing at 60 FPS)
    .damping  = 0.4,   // per-mode decay rate (1/s)
    .p_exp    = 0.7,   // damping exponent for mode dependence (dimensionless)
    .x_pickup = 0.0,   // evaluation position from bridge (m), set per vertex
};

int main(void) {
    printf("%d\n", synth("idk.wav"));
    if (!glfwInit()) return -1;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "fuck you", NULL, NULL);
    if (!window) {
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        fprintf(stderr, "Failed to initialize GLAD\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    glfwGetFramebufferSize(window, &g_fb_width, &g_fb_height);
    glViewport(0, 0, g_fb_width, g_fb_height);

    GLuint program = create_program_from_files("src/shaders/vertex.glsl", "src/shaders/fragment.glsl");
    if (!program) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    GLint projLoc = glGetUniformLocation(program, "uProjection");
    float proj[16];
    ortho2d(proj, 0.0f, (float)g_fb_width, (float)g_fb_height, 0.0f);
    glUseProgram(program);
    glUniformMatrix4fv(projLoc, 1, GL_FALSE, proj);

    float verts[2 * POINTS];

    for (int u = 0; u < 2 * POINTS; u = u + 2) {
        int i = u / 2;
        verts[u] = (float)((double)i * g_fb_width / (double)(POINTS - 1));
        verts[u + 1] = (float)(g_fb_height / 2.0);
    }

    int vert_count = (int)(sizeof(verts) / sizeof(verts[0]) / 2);

    GLuint vao, vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof verts, verts, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    int proj_width = -1;
    int proj_height = -1;

    while (!glfwWindowShouldClose(window)) {
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }

        int fb_width = g_fb_width > 0 ? g_fb_width : 1;
        int fb_height = g_fb_height > 0 ? g_fb_height : 1;

        if (fb_width != proj_width || fb_height != proj_height) {
            proj_width = fb_width;
            proj_height = fb_height;
            glViewport(0, 0, proj_width, proj_height);
            ortho2d(proj, 0.0f, (float)proj_width, (float)proj_height, 0.0f);
            glUseProgram(program);
            glUniformMatrix4fv(projLoc, 1, GL_FALSE, proj);
        }

        glClearColor(0.0, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        double t = glfwGetTime(); // s

        for (int u = 0; u < 2 * POINTS; u = u + 2) {
            int i = u / 2;
            struct StringParams p = VISUAL_PARAMS;
            p.x_pickup = p.L * (double)i / (double)(POINTS - 1); // m, evaluation point along string

            // window coords: x across the width, y around the middle (y grows downwards)
            verts[u] = (float)((double)i * proj_width / (double)(POINTS - 1));
            verts[u + 1] = (float)(proj_height / 2.0 - Fstring(t, &p) * 50.0);
        }

        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof verts, verts);

        glUseProgram(program);
        glBindVertexArray(vao);
        glDrawArrays(GL_LINE_STRIP, 0, vert_count);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(program);
    glfwTerminate();
    return 0;
}
