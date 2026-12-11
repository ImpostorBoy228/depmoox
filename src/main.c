#include "common.h"
#include "rend.h"

const int POINTS = 100;
const int WIDTH = 800;
const int HEIGHT = 600;

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    (void)window; // shut up the compiler
    glViewport(0, 0, width, height);
}

int main(void) {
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
        return -1;
    }

    GLuint program = create_program_from_files("src/shaders/vertex.glsl", "src/shaders/fragment.glsl");
    if (!program) {
        glfwTerminate();
        return -1;
    }

    GLint projLoc = glGetUniformLocation(program, "uProjection");
    float proj[16];
    ortho2d(proj, 0.0f, 800.0f, 600.0f, 0.0f);
    glUseProgram(program);
    glUniformMatrix4fv(projLoc, 1, GL_FALSE, proj);

    // physical string parameters
    const double L  = 1.0;  // string length
    const double c  = 20.0;  // wave speed
    const double x0 = 0.3;  // pluck position
    const double h  = 0.5;  // pluck height
    const int    n  = 16;   // number of modes
    const double damping = 0.4; // decay rate

    float verts[2 * POINTS];

    for (int u = 0; u<2 * POINTS; u = u+2) {
        int i = u / 2;
        verts[u] = (float)((double)i * WIDTH / (double)(POINTS - 1));
        verts[u+1] = (float)(HEIGHT / 2.0);
    }

    int vert_count = (int)(sizeof(verts) / sizeof(verts[0]) / 2);

    GLuint vao, vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof verts, verts, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    while (!glfwWindowShouldClose(window)) {
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        glClearColor(0.0, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        double t = glfwGetTime();

        for (int u = 0; u<2 * POINTS; u = u+2) {
            int i = u / 2;
            double x = L * (double)i / (double)(POINTS - 1);

            // window coords: x across the width, y around the middle (y grows downwards)
            verts[u] = (float)((double)i * WIDTH / (double)(POINTS - 1));
            verts[u+1] = (float)(HEIGHT / 2.0 - Fstring_gety_damped(x, t, L, c, x0, h, n, damping) * 50.0);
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
