#define _POSIX_C_SOURCE 199309L
#include <stdint.h>
#include "common.h"
#include "rend.h"
#include "../synth/main.h"
#include "../neural/main.h"
#include <stdio.h>
#include <time.h>

#define GENERATE_AUDIO
#define STUPID_AI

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
    cSON_Obj* song = nullptr;
    if (!cSON_parse(&song, "song.son")) {
        return 1;
    }

    #ifdef GENERATE_AUDIO
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    size_t pcm_len = 0;
    int16_t* pcm = synth_son(song, "idk.wav", &pcm_len);

    clock_gettime(CLOCK_MONOTONIC, &end);
    double elapsed = (end.tv_sec - start.tv_sec) +
                     (end.tv_nsec - start.tv_nsec) / 1e9;
    printf("synth in: %.3f ms\n", elapsed * 1000.0);
    #endif

    #ifdef GENERATE_AUDIO
    #ifdef STUPID_AI
    int16_t* target_pcm = nullptr;
    size_t target_pcm_len = 0;
    if (wav_read_mono("target.wav", &target_pcm, &target_pcm_len) != 0) {
        printf("failed to read target.wav\n");
    } else {
        printf("target samples: %zu\n", target_pcm_len);
        float* base_e = infer_s(target_pcm, target_pcm_len);
        StupidAIResult best = stupid_ai(base_e);
        printf("best similarity: %.6f\n", best.similarity);
        printf("best params: L=%.6f xp=%.6f x0=%.6f h=%.6f n=%d p_exp=%.6f drive=%.6f level=%.6f hpf=%.6f lpf=%.6f\n",
               best.L, best.xp, best.x0, best.h, best.n, best.p_exp,
               best.drive, best.level, best.hpf, best.lpf);
        for (int i = 0; i < 6; ++i) {
            printf("string %d: freq=%.4f d=%.4f\n", 6 - i, best.freq[i], best.damping[i]);
        }
        free(target_pcm);
    }
    #endif
    #endif

    if (!glfwInit()) {
        free(pcm);
        cSON_free(song);
        return -1;
    }

    StringState strings[6];
    load_guitar_strings(strings, nullptr, 24000.0);

    const cSON_Obj* info = cSON_find(song, "info");
    const cSON_Obj* song_ticks = cSON_find(song, "ticks");
    const int song_bpm = (info) ? atoi(cSON_get(info, "bpm")) : 0;
    const int song_tpb = (info) ? atoi(cSON_get(info, "tpb")) : 0;
    const double song_sec_per_tick = (song_bpm > 0 && song_tpb > 0) ? (60.0 / ((double)song_bpm * (double)song_tpb)) : 0.0;
    static const char* song_string_keys[6] = {"6", "5", "4", "3", "2", "1"};
    int song_last_tick = 0;
    double song_t0 = 0.0;
    int song_t0_set = 0;
    for (int i = 0; i < 6; ++i) {
        memset(strings[i].q, 0, sizeof strings[i].q);
        memset(strings[i].qdot, 0, sizeof strings[i].qdot);
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);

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
    glEnable(GL_MULTISAMPLE);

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
    memset(verts, 0, 1200 * sizeof(float)); // blazing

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
    double last_t = glfwGetTime();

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
        double dt = t - last_t;
        last_t = t;

        if (song_sec_per_tick > 0.0 && song_ticks) {
            if (!song_t0_set) {
                song_t0 = t;
                song_t0_set = 1;
            }
            double song_time = t - song_t0;
            int cur_tick = (int)(song_time / song_sec_per_tick) + 1;
            if (cur_tick < 1) cur_tick = 1;
            while (song_last_tick < cur_tick) {
                song_last_tick++;
                char key[16];
                snprintf(key, sizeof key, "%d", song_last_tick);
                const cSON_Obj* tick_obj = cSON_find(song_ticks, key);
                if (!tick_obj) continue;
                const cSON_Obj* ss = cSON_find(tick_obj, "strings");
                if (!ss) continue;
                for (int i = 0; i < 6; ++i) {
                    const char* v = cSON_get(ss, song_string_keys[i]);
                    if (!v || v[0] == '\0') continue;
                    if (v[0] == 'x') {
                        Fstring_play_fret(&strings[i], -1, 1.0);
                        memset(strings[i].q, 0, sizeof strings[i].q);
                        memset(strings[i].qdot, 0, sizeof strings[i].qdot);
                    } else {
                        Fstring_play_fret(&strings[i], atoi(v), 1.0);
                    }
                }
            }
        }

        if (dt > 0.0) {
            for (int n = 0; n < 6; ++n) {
                Fstring_step(&strings[n], dt);
            }
        }
        for (int n = 0; n<6; ++n) {
            int base = n * 2 * POINTS;
            StringState p = strings[n];
            for (int u = 0; u < 2 * POINTS; u = u + 2) {
                int i = u / 2;
                p.x_pickup = p.L * (double)i / (double)(POINTS - 1); // m, evaluation point along string

                // window coords: x across the width, y around the middle (y grows downwards)
                verts[base + u] = (float)((double)i * proj_width / (double)(POINTS - 1));
                verts[base + u + 1] = (float)(proj_height / 7.0 * (n+1) - Fstring_output(&p) * 5000.0);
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
    free(pcm);
    cSON_free(song);
    return 0;
}
