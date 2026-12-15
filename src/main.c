#include "common.h"
#include "rend.h"
#include "synth.h"
#include <stdio.h>

const int POINTS = 100;
const int WIDTH = 800;
const int HEIGHT = 600;

static int g_fb_width = WIDTH;
static int g_fb_height = HEIGHT;
const GLint firsts[6] = { 0, 100, 200, 300, 400, 500 };
const GLsizei counts[6] = { 100, 100, 100, 100, 100, 100 };

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    (void)window; // shut up the compiler
    g_fb_width = width;
    g_fb_height = height;
    glViewport(0, 0, width, height);
}

int main(void) {
    printf("%d\n", synth("idk.wav"));
    if (!glfwInit()) return -1;

    struct StringParams strings[6];
    load_guitar_strings(strings);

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

    float verts[2 * POINTS * 6];
    for (int u = 0; u<2*POINTS*6; ++u) {
        verts[u] = 0.0f;
    }

//     for (int u = 0; u < 2 * POINTS; u = u + 2) {
//         int i = u / 2;
//         verts[u] = (float)((double)i * g_fb_width / (double)(POINTS - 1));
//         verts[u + 1] = (float)(g_fb_height / 2.0);
//     }

    GLuint vao, vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof verts, NULL, GL_DYNAMIC_DRAW);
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

        double t = glfwGetTime()/10.0; // s
        for (int n = 0; n<6; ++n) {
            int base = n * 2 * POINTS;
            for (int u = 0; u < 2 * POINTS; u = u + 2) {
                int i = u / 2;
                struct StringParams p = strings[n];
                p.x_pickup = p.L * (double)i / (double)(POINTS - 1); // m, evaluation point along string

                // window coords: x across the width, y around the middle (y grows downwards)
                verts[base + u] = (float)((double)i * proj_width / (double)(POINTS - 1));
                verts[base + u + 1] = (float)(proj_height / 7.0 * (n+1) - Fstring(t, &p) * 5000.0);
            }
        }

        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof verts, verts);

        glUseProgram(program);
        glBindVertexArray(vao);
        glMultiDrawArrays(GL_LINE_STRIP, firsts, counts, 6);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(program);
    glfwTerminate();
    return 0;
}
