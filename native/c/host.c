/* SDL2 + OpenGL 3.3 Core host for the Amiblood Amiga A1200 emulator.
 *
 * Compile:
 *   cc -O2 -I/usr/include/SDL2 c/host.c -lSDL2 -lGL
 *
 * Framebuffer: packed 0xAARRGGBB, typically 640x256 (640x512 later).
 *
 * Host keys (consumed, not forwarded to the Amiga):
 *   F2   cycle shaders
 *   F5   disk next pulse
 *   F6   disk prev pulse
 *   F7   save-state pulse
 *   F8   load-state pulse
 *   F11  toggle fullscreen
 *   F12  toggle HUD
 *   Tab  hold = fast-forward
 *
 * Keyboard: SDL scancodes map to Amiga raw codes (key-up = code | 0x80).
 * See amiga_from_sdl[] below and src/host.blood for the table.
 */

#define _DEFAULT_SOURCE
#include <SDL.h>
#include <SDL_opengl.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

/* Packed host_poll / host_flags bits. */
#define HOST_QUIT        0x0001u
#define HOST_FF          0x0002u
#define HOST_DISK_NEXT   0x0004u
#define HOST_DISK_PREV   0x0008u
#define HOST_SAVE        0x0010u
#define HOST_LOAD        0x0020u
#define HOST_HUD         0x0040u
#define HOST_FULLSCREEN  0x0080u
#define HOST_SHADER      0x0100u

#define HOST_MB_LEFT     0x0001u
#define HOST_MB_RIGHT    0x0002u
#define HOST_MB_MIDDLE   0x0004u

#define HOST_JOY_UP      0x0001u
#define HOST_JOY_DOWN    0x0002u
#define HOST_JOY_LEFT    0x0004u
#define HOST_JOY_RIGHT   0x0008u
#define HOST_JOY_FIRE    0x0010u

#define KEYQ_CAP 256
#define DROP_CAP 8
#define WIN_W0   1280
#define WIN_H0   960
#define FB_W0    640
#define FB_H0    256
#define PACE_MS  20

/* GL 3.3 entry points loaded through SDL. */
typedef GLuint (APIENTRY *PFN_glCreateShader)(GLenum);
typedef void   (APIENTRY *PFN_glShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *);
typedef void   (APIENTRY *PFN_glCompileShader)(GLuint);
typedef void   (APIENTRY *PFN_glGetShaderiv)(GLuint, GLenum, GLint *);
typedef void   (APIENTRY *PFN_glGetShaderInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
typedef void   (APIENTRY *PFN_glDeleteShader)(GLuint);
typedef GLuint (APIENTRY *PFN_glCreateProgram)(void);
typedef void   (APIENTRY *PFN_glAttachShader)(GLuint, GLuint);
typedef void   (APIENTRY *PFN_glLinkProgram)(GLuint);
typedef void   (APIENTRY *PFN_glGetProgramiv)(GLuint, GLenum, GLint *);
typedef void   (APIENTRY *PFN_glGetProgramInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
typedef void   (APIENTRY *PFN_glUseProgram)(GLuint);
typedef void   (APIENTRY *PFN_glDeleteProgram)(GLuint);
typedef GLint  (APIENTRY *PFN_glGetUniformLocation)(GLuint, const GLchar *);
typedef void   (APIENTRY *PFN_glUniform1i)(GLint, GLint);
typedef void   (APIENTRY *PFN_glUniform1f)(GLint, GLfloat);
typedef void   (APIENTRY *PFN_glUniform2f)(GLint, GLfloat, GLfloat);
typedef void   (APIENTRY *PFN_glGenVertexArrays)(GLsizei, GLuint *);
typedef void   (APIENTRY *PFN_glBindVertexArray)(GLuint);
typedef void   (APIENTRY *PFN_glDeleteVertexArrays)(GLsizei, const GLuint *);
typedef void   (APIENTRY *PFN_glGenBuffers)(GLsizei, GLuint *);
typedef void   (APIENTRY *PFN_glBindBuffer)(GLenum, GLuint);
typedef void   (APIENTRY *PFN_glBufferData)(GLenum, GLsizeiptr, const void *, GLenum);
typedef void   (APIENTRY *PFN_glDeleteBuffers)(GLsizei, const GLuint *);
typedef void   (APIENTRY *PFN_glEnableVertexAttribArray)(GLuint);
typedef void   (APIENTRY *PFN_glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
typedef void   (APIENTRY *PFN_glActiveTexture)(GLenum);

static PFN_glCreateShader           p_glCreateShader;
static PFN_glShaderSource           p_glShaderSource;
static PFN_glCompileShader          p_glCompileShader;
static PFN_glGetShaderiv            p_glGetShaderiv;
static PFN_glGetShaderInfoLog       p_glGetShaderInfoLog;
static PFN_glDeleteShader           p_glDeleteShader;
static PFN_glCreateProgram          p_glCreateProgram;
static PFN_glAttachShader           p_glAttachShader;
static PFN_glLinkProgram            p_glLinkProgram;
static PFN_glGetProgramiv           p_glGetProgramiv;
static PFN_glGetProgramInfoLog      p_glGetProgramInfoLog;
static PFN_glUseProgram             p_glUseProgram;
static PFN_glDeleteProgram          p_glDeleteProgram;
static PFN_glGetUniformLocation     p_glGetUniformLocation;
static PFN_glUniform1i              p_glUniform1i;
static PFN_glUniform1f              p_glUniform1f;
static PFN_glUniform2f              p_glUniform2f;
static PFN_glGenVertexArrays        p_glGenVertexArrays;
static PFN_glBindVertexArray        p_glBindVertexArray;
static PFN_glDeleteVertexArrays     p_glDeleteVertexArrays;
static PFN_glGenBuffers             p_glGenBuffers;
static PFN_glBindBuffer             p_glBindBuffer;
static PFN_glBufferData             p_glBufferData;
static PFN_glDeleteBuffers          p_glDeleteBuffers;
static PFN_glEnableVertexAttribArray p_glEnableVertexAttribArray;
static PFN_glVertexAttribPointer    p_glVertexAttribPointer;
static PFN_glActiveTexture          p_glActiveTexture;

#define glCreateShader            p_glCreateShader
#define glShaderSource            p_glShaderSource
#define glCompileShader           p_glCompileShader
#define glGetShaderiv             p_glGetShaderiv
#define glGetShaderInfoLog        p_glGetShaderInfoLog
#define glDeleteShader            p_glDeleteShader
#define glCreateProgram           p_glCreateProgram
#define glAttachShader            p_glAttachShader
#define glLinkProgram             p_glLinkProgram
#define glGetProgramiv            p_glGetProgramiv
#define glGetProgramInfoLog       p_glGetProgramInfoLog
#define glUseProgram              p_glUseProgram
#define glDeleteProgram           p_glDeleteProgram
#define glGetUniformLocation      p_glGetUniformLocation
#define glUniform1i               p_glUniform1i
#define glUniform1f               p_glUniform1f
#define glUniform2f               p_glUniform2f
#define glGenVertexArrays         p_glGenVertexArrays
#define glBindVertexArray         p_glBindVertexArray
#define glDeleteVertexArrays      p_glDeleteVertexArrays
#define glGenBuffers              p_glGenBuffers
#define glBindBuffer              p_glBindBuffer
#define glBufferData              p_glBufferData
#define glDeleteBuffers           p_glDeleteBuffers
#define glEnableVertexAttribArray p_glEnableVertexAttribArray
#define glVertexAttribPointer     p_glVertexAttribPointer
#define glActiveTexture           p_glActiveTexture

void host_shutdown(void);
void host_ctl_start(void);
void host_ctl_stop(void);
void host_ctl_poll(void);
void host_ctl_keep_fb(const uint32_t *fb, int w, int h);
void host_ctl_after_present(void);
void host_ctl_set_inspect(const uint8_t *json, size_t n);
int32_t host_ctl_has_client(void);
void host_ctl_set_pointer(int x, int y, int mode);
int host_ctl_locked(void);
int host_ctl_goto_pending(void);
int host_ctl_goto_x(void);
int host_ctl_goto_y(void);
void host_ctl_goto_clear(void);
int host_ctl_cmd_pending(void);
int host_ctl_cmd_len(void);
int host_ctl_cmd_byte(int i);
void host_ctl_reply_text(const uint8_t *s, size_t n);

static const char *VS_SRC =
    "#version 330 core\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec2 aUV;\n"
    "out vec2 vUV;\n"
    "void main() {\n"
    "    vUV = aUV;\n"
    "    gl_Position = vec4(aPos, 0.0, 1.0);\n"
    "}\n";

/* 0: Sharp pixel-art scaling (anti-aliased pixel edges, fills full 4:3 viewport). */
static const char *FS_SHARP =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "out vec4 frag;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec2 uTexSize;\n"
    "void main() {\n"
    "    vec2 p = vUV * uTexSize - 0.5;\n"
    "    vec2 f = fract(p);\n"
    "    vec2 fw = max(fwidth(p), vec2(1e-4));\n"
    "    vec2 w = clamp((f - 0.5) / fw + 0.5, 0.0, 1.0);\n"
    "    vec2 uv = (floor(p) + 0.5 + w) / uTexSize;\n"
    "    frag = texture(uTex, uv);\n"
    "}\n";

/* 1: Commodore 1084S-style CRT (subtle scanlines, phosphor, and gentle curve). */
static const char *FS_CRT =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "out vec4 frag;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec2 uTexSize;\n"
    "uniform vec2 uViewSize;\n"
    "vec2 barrel(vec2 uv) {\n"
    "    vec2 c = uv * 2.0 - 1.0;\n"
    "    float r2 = dot(c, c);\n"
    "    c *= 1.0 + 0.007 * r2 + 0.001 * r2 * r2;\n"
    "    return c * 0.5 + 0.5;\n"
    "}\n"
    "void main() {\n"
    "    vec2 uv = barrel(vUV);\n"
    "    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {\n"
    "        frag = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec2 ts = 1.0 / uTexSize;\n"
    "    vec3 col = texture(uTex, uv).rgb;\n"
    "    vec3 bloom = texture(uTex, uv + vec2( ts.x, 0.0)).rgb\n"
    "               + texture(uTex, uv + vec2(-ts.x, 0.0)).rgb\n"
    "               + texture(uTex, uv + vec2(0.0,  ts.y)).rgb\n"
    "               + texture(uTex, uv + vec2(0.0, -ts.y)).rgb;\n"
    "    bloom *= 0.25;\n"
    "    col += max(bloom - col, vec3(0.0)) * 0.14;\n"
    "    float scan_y = uv.y * uTexSize.y;\n"
    "    float scan = 0.86 + 0.14 * pow(abs(sin(scan_y * 3.14159265)), 1.35);\n"
    "    col *= scan;\n"
    "    float mx = mod(gl_FragCoord.x, 3.0);\n"
    "    vec3 mask = vec3(0.95);\n"
    "    if (mx < 1.0)      mask = vec3(1.00, 0.93, 0.93);\n"
    "    else if (mx < 2.0) mask = vec3(0.93, 1.00, 0.93);\n"
    "    else               mask = vec3(0.93, 0.93, 1.00);\n"
    "    float slot = 0.97 + 0.03 * step(0.5, fract(gl_FragCoord.y * 0.5));\n"
    "    col *= mask * slot;\n"
    "    float vig = mix(0.92, 1.0, smoothstep(1.50, 0.45, length(vUV * 2.0 - 1.0)));\n"
    "    col *= vig;\n"
    "    col = pow(col, vec3(0.97));\n"
    "    frag = vec4(col, 1.0);\n"
    "}\n";

static const char *FS_HUD =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "out vec4 frag;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec3 uColor;\n"
    "void main() {\n"
    "    float a = texture(uTex, vUV).r;\n"
    "    if (a < 0.5) discard;\n"
    "    frag = vec4(uColor, 1.0);\n"
    "}\n";

/* Amiga raw scancode, or 0xFF if unmapped / host-only.
 * Index is SDL_Scancode. Key-up is this value | 0x80. */
static const uint8_t amiga_from_sdl[SDL_NUM_SCANCODES] = {
    [SDL_SCANCODE_GRAVE] = 0x00,
    [SDL_SCANCODE_1] = 0x01, [SDL_SCANCODE_2] = 0x02, [SDL_SCANCODE_3] = 0x03,
    [SDL_SCANCODE_4] = 0x04, [SDL_SCANCODE_5] = 0x05, [SDL_SCANCODE_6] = 0x06,
    [SDL_SCANCODE_7] = 0x07, [SDL_SCANCODE_8] = 0x08, [SDL_SCANCODE_9] = 0x09,
    [SDL_SCANCODE_0] = 0x0A,
    [SDL_SCANCODE_MINUS] = 0x0B, [SDL_SCANCODE_EQUALS] = 0x0C,
    [SDL_SCANCODE_BACKSLASH] = 0x0D, [SDL_SCANCODE_NONUSHASH] = 0x2B,
    [SDL_SCANCODE_KP_0] = 0x0F,
    [SDL_SCANCODE_Q] = 0x10, [SDL_SCANCODE_W] = 0x11, [SDL_SCANCODE_E] = 0x12,
    [SDL_SCANCODE_R] = 0x13, [SDL_SCANCODE_T] = 0x14, [SDL_SCANCODE_Y] = 0x15,
    [SDL_SCANCODE_U] = 0x16, [SDL_SCANCODE_I] = 0x17, [SDL_SCANCODE_O] = 0x18,
    [SDL_SCANCODE_P] = 0x19,
    [SDL_SCANCODE_LEFTBRACKET] = 0x1A, [SDL_SCANCODE_RIGHTBRACKET] = 0x1B,
    [SDL_SCANCODE_KP_1] = 0x1D, [SDL_SCANCODE_KP_2] = 0x1E, [SDL_SCANCODE_KP_3] = 0x1F,
    [SDL_SCANCODE_A] = 0x20, [SDL_SCANCODE_S] = 0x21, [SDL_SCANCODE_D] = 0x22,
    [SDL_SCANCODE_F] = 0x23, [SDL_SCANCODE_G] = 0x24, [SDL_SCANCODE_H] = 0x25,
    [SDL_SCANCODE_J] = 0x26, [SDL_SCANCODE_K] = 0x27, [SDL_SCANCODE_L] = 0x28,
    [SDL_SCANCODE_SEMICOLON] = 0x29, [SDL_SCANCODE_APOSTROPHE] = 0x2A,
    [SDL_SCANCODE_KP_4] = 0x2D, [SDL_SCANCODE_KP_5] = 0x2E, [SDL_SCANCODE_KP_6] = 0x2F,
    [SDL_SCANCODE_NONUSBACKSLASH] = 0x30,
    [SDL_SCANCODE_Z] = 0x31, [SDL_SCANCODE_X] = 0x32, [SDL_SCANCODE_C] = 0x33,
    [SDL_SCANCODE_V] = 0x34, [SDL_SCANCODE_B] = 0x35, [SDL_SCANCODE_N] = 0x36,
    [SDL_SCANCODE_M] = 0x37,
    [SDL_SCANCODE_COMMA] = 0x38, [SDL_SCANCODE_PERIOD] = 0x39, [SDL_SCANCODE_SLASH] = 0x3A,
    [SDL_SCANCODE_KP_PERIOD] = 0x3C,
    [SDL_SCANCODE_KP_7] = 0x3D, [SDL_SCANCODE_KP_8] = 0x3E, [SDL_SCANCODE_KP_9] = 0x3F,
    [SDL_SCANCODE_SPACE] = 0x40, [SDL_SCANCODE_BACKSPACE] = 0x41,
    [SDL_SCANCODE_TAB] = 0x42,
    [SDL_SCANCODE_KP_ENTER] = 0x43, [SDL_SCANCODE_RETURN] = 0x44,
    [SDL_SCANCODE_ESCAPE] = 0x45, [SDL_SCANCODE_DELETE] = 0x46,
    [SDL_SCANCODE_KP_MINUS] = 0x4A,
    [SDL_SCANCODE_UP] = 0x4C, [SDL_SCANCODE_DOWN] = 0x4D,
    [SDL_SCANCODE_RIGHT] = 0x4E, [SDL_SCANCODE_LEFT] = 0x4F,
    [SDL_SCANCODE_F1] = 0x50, [SDL_SCANCODE_F2] = 0x51,
    [SDL_SCANCODE_F3] = 0x52, [SDL_SCANCODE_F4] = 0x53,
    [SDL_SCANCODE_F5] = 0x54, [SDL_SCANCODE_F6] = 0x55,
    [SDL_SCANCODE_F7] = 0x56, [SDL_SCANCODE_F8] = 0x57,
    [SDL_SCANCODE_F9] = 0x58, [SDL_SCANCODE_F10] = 0x59,
    [SDL_SCANCODE_KP_LEFTPAREN] = 0x5A, [SDL_SCANCODE_KP_RIGHTPAREN] = 0x5B,
    [SDL_SCANCODE_KP_DIVIDE] = 0x5C, [SDL_SCANCODE_KP_MULTIPLY] = 0x5D,
    [SDL_SCANCODE_KP_PLUS] = 0x5E,
    [SDL_SCANCODE_INSERT] = 0x5F, /* Help */
    [SDL_SCANCODE_LSHIFT] = 0x60, [SDL_SCANCODE_RSHIFT] = 0x61,
    [SDL_SCANCODE_CAPSLOCK] = 0x62, [SDL_SCANCODE_LCTRL] = 0x63,
    [SDL_SCANCODE_RCTRL] = 0x63,
    [SDL_SCANCODE_LALT] = 0x64, [SDL_SCANCODE_RALT] = 0x65,
    [SDL_SCANCODE_LGUI] = 0x66, [SDL_SCANCODE_RGUI] = 0x67,
    [SDL_SCANCODE_APPLICATION] = 0x67,
};

/* 8x8 font, ASCII 32..90. Each byte is one row, MSB left. */
static const uint8_t FONT8[59][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /*   */
    {0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00}, /* ! */
    {0x6C,0x6C,0x24,0x00,0x00,0x00,0x00,0x00}, /* " */
    {0x6C,0x6C,0xFE,0x6C,0xFE,0x6C,0x6C,0x00}, /* # */
    {0x18,0x3E,0x60,0x3C,0x06,0x7C,0x18,0x00}, /* $ */
    {0x62,0x66,0x0C,0x18,0x30,0x66,0x46,0x00}, /* % */
    {0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0x00}, /* & */
    {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}, /* ' */
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}, /* ( */
    {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}, /* ) */
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, /* * */
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, /* + */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, /* , */
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, /* - */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, /* . */
    {0x02,0x06,0x0C,0x18,0x30,0x60,0x40,0x00}, /* / */
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}, /* 0 */
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, /* 1 */
    {0x3C,0x66,0x06,0x0C,0x18,0x30,0x7E,0x00}, /* 2 */
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, /* 3 */
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}, /* 4 */
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, /* 5 */
    {0x1C,0x30,0x60,0x7C,0x66,0x66,0x3C,0x00}, /* 6 */
    {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}, /* 7 */
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, /* 8 */
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, /* 9 */
    {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x00}, /* : */
    {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x30}, /* ; */
    {0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x00}, /* < */
    {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}, /* = */
    {0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x00}, /* > */
    {0x3C,0x66,0x06,0x0C,0x18,0x00,0x18,0x00}, /* ? */
    {0x3C,0x66,0x6E,0x6A,0x6E,0x60,0x3C,0x00}, /* @ */
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}, /* A */
    {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}, /* B */
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}, /* C */
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}, /* D */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}, /* E */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00}, /* F */
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3C,0x00}, /* G */
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, /* H */
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x7E,0x00}, /* I */
    {0x3E,0x0C,0x0C,0x0C,0x0C,0x6C,0x38,0x00}, /* J */
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}, /* K */
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}, /* L */
    {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00}, /* M */
    {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}, /* N */
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* O */
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}, /* P */
    {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00}, /* Q */
    {0x7C,0x66,0x66,0x7C,0x78,0x6C,0x66,0x00}, /* R */
    {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}, /* S */
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, /* T */
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* U */
    {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}, /* V */
    {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}, /* W */
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}, /* X */
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}, /* Y */
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}, /* Z */
};

static const char *SHADER_NAME[2] = {
    "Sharp",
    "1084S CRT",
};

typedef struct Host {
    int ready;
    SDL_Window *win;
    SDL_GLContext gl;
    SDL_AudioDeviceID audio;
    SDL_GameController *pad;

    GLuint prog[2];
    GLuint hud_prog;
    GLuint vao, vbo;
    GLuint hud_vao, hud_vbo;
    GLuint tex, font_tex;
    GLint loc_tex[2], loc_texsize[2], loc_viewsize[2];
    GLint hud_loc_tex, hud_loc_color;

    int tex_w, tex_h;
    int shader;
    int fullscreen;
    int hud;
    int quit;
    int ff;
    int muted;
    int autofire;
    uint32_t autofire_phase;
    uint32_t pulse; /* disk/save/load/shader this poll */

    int32_t mouse_dx, mouse_dy;
    int32_t wheel_dy;
    uint32_t mouse_btn;
    uint32_t joy;
    int key_down[SDL_NUM_SCANCODES];

    uint8_t keyq[KEYQ_CAP];
    int keyq_r, keyq_w, keyq_n;

    char drop_paths[DROP_CAP][4096];
    int drop_count;

    uint32_t pace_next;
    uint64_t pace_next_perf;
    uint32_t fps_last;
    int fps_frames;
    int fps_value;
    char title[128];
} Host;

/* Agent / demo control socket. Commands are newline-separated ASCII. */
#define CTL_PATH_DEFAULT "/tmp/amiblood.sock"
#define CTL_PATH_ALIAS "/tmp/amiblood.ctl"
#define CTL_BUF 8192

typedef struct Ctl {
    int listen_fd;
    int listen_fd2;
    int client_fd;
    char path[108];
    char path2[108];
    char in[CTL_BUF];
    int in_n;
    int inj_dx, inj_dy;
    uint32_t inj_btn;
    uint32_t inj_joy;
    int virt_x, virt_y;
    int shot_pending;
    char shot_path[256];
    uint32_t *last_fb;
    int last_w, last_h;
    int last_fb_valid; /* last_fb holds the most recently kept present */
    unsigned char *ppm_rgb;
    size_t ppm_n;
    int live;
    int lock; /* ignore host mouse/keyboard so the agent owns input */
    char *inspect_json;
    size_t inspect_n;
    int inspect_pending;
    int step_left;
    int wait_change;
    int wait_change_max;
    int wait_change_n;
    uint64_t wait_change_hash;
    int rec_left;
    int rec_frames;
    int rec_w, rec_h;
    char rec_path[256];
    unsigned char *rec_rgb;
    size_t rec_rgb_n;
    size_t rec_rgb_cap;
    unsigned char *rec_pcm;
    size_t rec_pcm_n;
    size_t rec_pcm_cap;
    int dbl_phase;
    int dbl_frames;
    uint32_t dbl_btn;
    int ptr_x, ptr_y, ptr_mode;
    int goto_pending, goto_x, goto_y;
    char blood_cmd[2048];
    int blood_pending;
} Ctl;

static Ctl C;

static Host H;

static void *gl_load(const char *name)
{
    void *p = SDL_GL_GetProcAddress(name);
    if (!p)
        fprintf(stderr, "host: missing GL function %s\n", name);
    return p;
}

static int load_gl(void)
{
    p_glCreateShader = (PFN_glCreateShader)gl_load("glCreateShader");
    p_glShaderSource = (PFN_glShaderSource)gl_load("glShaderSource");
    p_glCompileShader = (PFN_glCompileShader)gl_load("glCompileShader");
    p_glGetShaderiv = (PFN_glGetShaderiv)gl_load("glGetShaderiv");
    p_glGetShaderInfoLog = (PFN_glGetShaderInfoLog)gl_load("glGetShaderInfoLog");
    p_glDeleteShader = (PFN_glDeleteShader)gl_load("glDeleteShader");
    p_glCreateProgram = (PFN_glCreateProgram)gl_load("glCreateProgram");
    p_glAttachShader = (PFN_glAttachShader)gl_load("glAttachShader");
    p_glLinkProgram = (PFN_glLinkProgram)gl_load("glLinkProgram");
    p_glGetProgramiv = (PFN_glGetProgramiv)gl_load("glGetProgramiv");
    p_glGetProgramInfoLog = (PFN_glGetProgramInfoLog)gl_load("glGetProgramInfoLog");
    p_glUseProgram = (PFN_glUseProgram)gl_load("glUseProgram");
    p_glDeleteProgram = (PFN_glDeleteProgram)gl_load("glDeleteProgram");
    p_glGetUniformLocation = (PFN_glGetUniformLocation)gl_load("glGetUniformLocation");
    p_glUniform1i = (PFN_glUniform1i)gl_load("glUniform1i");
    p_glUniform1f = (PFN_glUniform1f)gl_load("glUniform1f");
    p_glUniform2f = (PFN_glUniform2f)gl_load("glUniform2f");
    p_glGenVertexArrays = (PFN_glGenVertexArrays)gl_load("glGenVertexArrays");
    p_glBindVertexArray = (PFN_glBindVertexArray)gl_load("glBindVertexArray");
    p_glDeleteVertexArrays = (PFN_glDeleteVertexArrays)gl_load("glDeleteVertexArrays");
    p_glGenBuffers = (PFN_glGenBuffers)gl_load("glGenBuffers");
    p_glBindBuffer = (PFN_glBindBuffer)gl_load("glBindBuffer");
    p_glBufferData = (PFN_glBufferData)gl_load("glBufferData");
    p_glDeleteBuffers = (PFN_glDeleteBuffers)gl_load("glDeleteBuffers");
    p_glEnableVertexAttribArray = (PFN_glEnableVertexAttribArray)gl_load("glEnableVertexAttribArray");
    p_glVertexAttribPointer = (PFN_glVertexAttribPointer)gl_load("glVertexAttribPointer");
    p_glActiveTexture = (PFN_glActiveTexture)gl_load("glActiveTexture");
    return (p_glCreateShader && p_glShaderSource && p_glCompileShader &&
            p_glCreateProgram && p_glLinkProgram && p_glUseProgram &&
            p_glGenVertexArrays && p_glBindVertexArray && p_glGenBuffers &&
            p_glBindBuffer && p_glBufferData && p_glVertexAttribPointer &&
            p_glGetUniformLocation && p_glUniform1i && p_glUniform2f)
               ? 0
               : -1;
}

static GLuint compile_shader(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type);
    GLint ok = 0;
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, (GLsizei)sizeof log, NULL, log);
        fprintf(stderr, "host: shader compile failed: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint link_program(const char *vs, const char *fs)
{
    GLuint v = compile_shader(GL_VERTEX_SHADER, vs);
    GLuint f = compile_shader(GL_FRAGMENT_SHADER, fs);
    GLuint p;
    GLint ok = 0;
    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return 0;
    }
    p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, (GLsizei)sizeof log, NULL, log);
        fprintf(stderr, "host: program link failed: %s\n", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

static void keyq_push(uint8_t code)
{
    if (H.keyq_n >= KEYQ_CAP)
        return;
    H.keyq[H.keyq_w] = code;
    H.keyq_w = (H.keyq_w + 1) % KEYQ_CAP;
    H.keyq_n++;
}

static int host_key(SDL_Scancode sc, int alt)
{
    if (sc == SDL_SCANCODE_F11 || sc == SDL_SCANCODE_F12)
        return 1;
    if (!alt)
        return 0;
    return sc == SDL_SCANCODE_F || sc == SDL_SCANCODE_C ||
           sc == SDL_SCANCODE_A || sc == SDL_SCANCODE_M ||
           sc == SDL_SCANCODE_LEFTBRACKET || sc == SDL_SCANCODE_RIGHTBRACKET ||
           sc == SDL_SCANCODE_S || sc == SDL_SCANCODE_L ||
           sc == SDL_SCANCODE_H || sc == SDL_SCANCODE_W;
}

static void apply_filter(void)
{
    glBindTexture(GL_TEXTURE_2D, H.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}

static int ensure_texture(int w, int h)
{
    if (w <= 0 || h <= 0)
        return -1;
    if (H.tex && H.tex_w == w && H.tex_h == h)
        return 0;
    if (!H.tex)
        glGenTextures(1, &H.tex);
    glBindTexture(GL_TEXTURE_2D, H.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
    H.tex_w = w;
    H.tex_h = h;
    apply_filter();
    return 0;
}

static void make_font_texture(void)
{
    /* 16x4 glyphs of 8x8, ASCII 32..90 */
    const int cols = 16, rows = 4, gw = 8, gh = 8;
    const int tw = cols * gw, th = rows * gh;
    uint8_t *pix = (uint8_t *)calloc((size_t)tw * (size_t)th, 1);
    int i, y, x;
    if (!pix)
        return;
    for (i = 0; i < 59; i++) {
        int gx = (i % cols) * gw;
        int gy = (i / cols) * gh;
        for (y = 0; y < gh; y++) {
            uint8_t bits = FONT8[i][y];
            for (x = 0; x < gw; x++) {
                if (bits & (0x80 >> x))
                    pix[(gy + y) * tw + (gx + x)] = 255;
            }
        }
    }
    glGenTextures(1, &H.font_tex);
    glBindTexture(GL_TEXTURE_2D, H.font_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, tw, th, 0, GL_RED, GL_UNSIGNED_BYTE, pix);
    free(pix);
}

static void letterbox(int ww, int wh, int iw, int ih, int *vx, int *vy, int *vw, int *vh)
{
    /* Classic 640x256 PAL screens use exact 4:3; PAL overscan (640x257..288) preserves
     * the same PAL pixel aspect ratio with zero cropping; widescreen Bloodbench uses 1:2 pixels. */
    int aw, ah;
    if (iw == 640 && ih >= 256 && ih <= 288) {
        aw = 4 * 256;
        ah = 3 * ih;
    } else {
        aw = iw;
        ah = ih * 2;
    }
    int w = ww, h = wh;
    if (aw <= 0 || ah <= 0) {
        aw = 4;
        ah = 3;
    }
    if ((int64_t)ww * (int64_t)ah > (int64_t)wh * (int64_t)aw) {
        h = wh;
        w = (int)(((int64_t)wh * (int64_t)aw) / (int64_t)ah);
    } else {
        w = ww;
        h = (int)(((int64_t)ww * (int64_t)ah) / (int64_t)aw);
    }
    /* Keep the whole picture inside the drawable. Never scale past the window. */
    if (w > ww)
        w = ww;
    if (h > wh)
        h = wh;
    *vw = w;
    *vh = h;
    *vx = (ww - w) / 2;
    *vy = (wh - h) / 2;
}

static void refresh_title(void)
{
    char buf[192];
    if (!H.win)
        return;
    if (H.hud) {
        snprintf(buf, sizeof buf, "%s  |  %s  |  %d FPS%s%s%s%s",
                 H.title[0] ? H.title : "Amiblood",
                 SHADER_NAME[H.shader],
                 H.fps_value,
                 H.autofire ? "  |  AUTOFIRE" : "",
                 H.ff ? "  |  FF" : "",
                 H.fullscreen ? "  |  FULL" : "",
                 C.lock ? "  |  AGENT  click to take over" : "");
    } else {
        snprintf(buf, sizeof buf, "%s  [%s]%s%s",
                 H.title[0] ? H.title : "Amiblood",
                 SHADER_NAME[H.shader],
                 H.autofire ? "  [AUTOFIRE]" : "",
                 C.lock ? "  |  AGENT  click to take over" : "");
    }
    SDL_SetWindowTitle(H.win, buf);
}

static void host_set_lock(int lock)
{
    C.lock = lock ? 1 : 0;
    if (C.lock)
        SDL_SetRelativeMouseMode(SDL_FALSE);
    else
        SDL_SetRelativeMouseMode(SDL_TRUE);
    refresh_title();
}

static void hud_draw_text(int ww, int wh, const char *text, float x, float y, float scale)
{
    float verts[6 * 4 * 64];
    int n = 0;
    const float tw = 128.0f, th = 32.0f;
    int i;
    if (!text || !H.hud_prog)
        return;
    for (i = 0; text[i] && n < 64; i++) {
        unsigned char ch = (unsigned char)text[i];
        int idx, gx, gy;
        float x0, y0, x1, y1, u0, v0, u1, v1;
        float *v;
        if (ch >= 'a' && ch <= 'z')
            ch = (unsigned char)(ch - 32);
        if (ch < 32 || ch > 90)
            ch = '?';
        idx = (int)ch - 32;
        gx = (idx % 16) * 8;
        gy = (idx / 16) * 8;
        x0 = (x + (float)n * 8.0f * scale) / (float)ww * 2.0f - 1.0f;
        x1 = (x + (float)(n + 1) * 8.0f * scale) / (float)ww * 2.0f - 1.0f;
        y0 = 1.0f - (y / (float)wh) * 2.0f;
        y1 = 1.0f - ((y + 8.0f * scale) / (float)wh) * 2.0f;
        u0 = (float)gx / tw;
        v0 = (float)gy / th;
        u1 = (float)(gx + 8) / tw;
        v1 = (float)(gy + 8) / th;
        v = &verts[n * 24];
        v[0] = x0; v[1] = y0; v[2] = u0; v[3] = v0;
        v[4] = x1; v[5] = y0; v[6] = u1; v[7] = v0;
        v[8] = x0; v[9] = y1; v[10] = u0; v[11] = v1;
        v[12] = x1; v[13] = y0; v[14] = u1; v[15] = v0;
        v[16] = x1; v[17] = y1; v[18] = u1; v[19] = v1;
        v[20] = x0; v[21] = y1; v[22] = u0; v[23] = v1;
        n++;
    }
    if (n == 0)
        return;
    glUseProgram(H.hud_prog);
    glBindVertexArray(H.hud_vao);
    glBindBuffer(GL_ARRAY_BUFFER, H.hud_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * 24 * (int)sizeof(float)), verts, GL_DYNAMIC_DRAW);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, H.font_tex);
    glUniform1i(H.hud_loc_tex, 0);
    if (p_glUniform1f) {
        /* color via 3 uniforms not loaded; set with glUniform3f if present */
    }
    {
        typedef void (APIENTRY *PFN_u3)(GLint, GLfloat, GLfloat, GLfloat);
        static PFN_u3 u3;
        if (!u3)
            u3 = (PFN_u3)SDL_GL_GetProcAddress("glUniform3f");
        if (u3)
            u3(H.hud_loc_color, 0.95f, 0.92f, 0.55f);
    }
    glDrawArrays(GL_TRIANGLES, 0, n * 6);
}

static void open_first_pad(void)
{
    int i, n;
    if (H.pad)
        return;
    n = SDL_NumJoysticks();
    for (i = 0; i < n; i++) {
        if (SDL_IsGameController(i)) {
            H.pad = SDL_GameControllerOpen(i);
            if (H.pad)
                return;
        }
    }
}

static uint32_t sample_joy(void)
{
    uint32_t j = 0;
    const Uint8 *ks = SDL_GetKeyboardState(NULL);
    if (ks[SDL_SCANCODE_UP])
        j |= HOST_JOY_UP;
    if (ks[SDL_SCANCODE_DOWN])
        j |= HOST_JOY_DOWN;
    if (ks[SDL_SCANCODE_LEFT])
        j |= HOST_JOY_LEFT;
    if (ks[SDL_SCANCODE_RIGHT])
        j |= HOST_JOY_RIGHT;
    if (ks[SDL_SCANCODE_LCTRL] || ks[SDL_SCANCODE_RCTRL])
        j |= HOST_JOY_FIRE;
    if (H.pad) {
        Sint16 ax = SDL_GameControllerGetAxis(H.pad, SDL_CONTROLLER_AXIS_LEFTX);
        Sint16 ay = SDL_GameControllerGetAxis(H.pad, SDL_CONTROLLER_AXIS_LEFTY);
        if (SDL_GameControllerGetButton(H.pad, SDL_CONTROLLER_BUTTON_DPAD_UP) || ay < -16000)
            j |= HOST_JOY_UP;
        if (SDL_GameControllerGetButton(H.pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ay > 16000)
            j |= HOST_JOY_DOWN;
        if (SDL_GameControllerGetButton(H.pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || ax < -16000)
            j |= HOST_JOY_LEFT;
        if (SDL_GameControllerGetButton(H.pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || ax > 16000)
            j |= HOST_JOY_RIGHT;
        if (SDL_GameControllerGetButton(H.pad, SDL_CONTROLLER_BUTTON_A) ||
            SDL_GameControllerGetButton(H.pad, SDL_CONTROLLER_BUTTON_B) ||
            SDL_GameControllerGetButton(H.pad, SDL_CONTROLLER_BUTTON_X))
            j |= HOST_JOY_FIRE;
    }
    return j;
}

static uint32_t flags_now(void)
{
    uint32_t f = H.pulse;
    if (H.quit)
        f |= HOST_QUIT;
    if (H.ff)
        f |= HOST_FF;
    if (H.hud)
        f |= HOST_HUD;
    if (H.fullscreen)
        f |= HOST_FULLSCREEN;
    return f;
}

static int sdl_init_video(void)
{
    Uint32 flags = SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER | SDL_INIT_AUDIO;
    const char *forced = getenv("SDL_VIDEODRIVER");

    /* Prefer Wayland when the user did not pick a driver; fall back to X11. */
    if (!forced || !forced[0])
        SDL_SetHint(SDL_HINT_VIDEODRIVER, "wayland,x11");

    if (SDL_Init(flags) == 0)
        return 0;

    fprintf(stderr, "host: SDL_Init failed (%s); retrying default video\n", SDL_GetError());
    SDL_Quit();
    SDL_SetHint(SDL_HINT_VIDEODRIVER, "");
    if (SDL_Init(flags) == 0)
        return 0;

    /* Last chance: video only, no audio/gamecontroller. */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) == 0)
        return 0;

    fprintf(stderr, "host: SDL_Init failed: %s\n", SDL_GetError());
    return -1;
}

int32_t host_init(void)
{
    SDL_GLContext gl;
    static const float quad[] = {
        /* pos      uv */
        -1.f, -1.f, 0.f, 1.f,
         1.f, -1.f, 1.f, 1.f,
        -1.f,  1.f, 0.f, 0.f,
         1.f, -1.f, 1.f, 1.f,
         1.f,  1.f, 1.f, 0.f,
        -1.f,  1.f, 0.f, 0.f,
    };
    int i;

    if (H.ready)
        return 0;

    memset(&H, 0, sizeof H);

    if (sdl_init_video() != 0)
        return -1;

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);

    H.win = SDL_CreateWindow("Amiblood",
                             SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             WIN_W0, WIN_H0,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!H.win) {
        fprintf(stderr, "host: window failed: %s\n", SDL_GetError());
        SDL_Quit();
        return -1;
    }

    gl = SDL_GL_CreateContext(H.win);
    if (!gl) {
        fprintf(stderr, "host: GL 3.3 core context failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(H.win);
        SDL_Quit();
        memset(&H, 0, sizeof H);
        return -1;
    }
    H.gl = gl;
    SDL_GL_MakeCurrent(H.win, H.gl);
    SDL_GL_SetSwapInterval(0);

    if (load_gl() != 0) {
        host_shutdown();
        return -1;
    }

    H.prog[0] = link_program(VS_SRC, FS_SHARP);
    H.prog[1] = link_program(VS_SRC, FS_CRT);
    H.hud_prog = link_program(VS_SRC, FS_HUD);
    if (!H.prog[0] || !H.prog[1]) {
        fprintf(stderr, "host: required shaders failed to compile\n");
        host_shutdown();
        return -1;
    }
    for (i = 0; i < 2; i++) {
        H.loc_tex[i] = glGetUniformLocation(H.prog[i], "uTex");
        H.loc_texsize[i] = glGetUniformLocation(H.prog[i], "uTexSize");
        H.loc_viewsize[i] = glGetUniformLocation(H.prog[i], "uViewSize");
    }
    if (H.hud_prog) {
        H.hud_loc_tex = glGetUniformLocation(H.hud_prog, "uTex");
        H.hud_loc_color = glGetUniformLocation(H.hud_prog, "uColor");
    }

    glGenVertexArrays(1, &H.vao);
    glBindVertexArray(H.vao);
    glGenBuffers(1, &H.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, H.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof quad, quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * (GLsizei)sizeof(float), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * (GLsizei)sizeof(float),
                          (void *)(2 * sizeof(float)));

    glGenVertexArrays(1, &H.hud_vao);
    glBindVertexArray(H.hud_vao);
    glGenBuffers(1, &H.hud_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, H.hud_vbo);
    glBufferData(GL_ARRAY_BUFFER, 64 * 24 * (GLsizeiptr)sizeof(float), NULL, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * (GLsizei)sizeof(float), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * (GLsizei)sizeof(float),
                          (void *)(2 * sizeof(float)));

    ensure_texture(FB_W0, FB_H0);
    make_font_texture();

    glClearColor(0.02f, 0.02f, 0.03f, 1.f);
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    SDL_SetRelativeMouseMode(SDL_TRUE);
    open_first_pad();

    {
        SDL_AudioSpec want, have;
        SDL_zero(want);
        want.freq = 44100;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 1024;
        H.audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (H.audio)
            SDL_PauseAudioDevice(H.audio, 0);
    }

    strncpy(H.title, "Amiblood", sizeof H.title - 1);
    H.fps_last = SDL_GetTicks();
    H.ready = 1;
    refresh_title();
    fprintf(stderr, "host: video driver %s\n", SDL_GetCurrentVideoDriver());
    host_ctl_start();
    return 0;
}

void host_shutdown(void)
{
    int i;
    host_ctl_stop();
    if (H.gl) {
        if (H.tex)
            glDeleteTextures(1, &H.tex);
        if (H.font_tex)
            glDeleteTextures(1, &H.font_tex);
        if (H.vbo)
            glDeleteBuffers(1, &H.vbo);
        if (H.hud_vbo)
            glDeleteBuffers(1, &H.hud_vbo);
        if (H.vao)
            glDeleteVertexArrays(1, &H.vao);
        if (H.hud_vao)
            glDeleteVertexArrays(1, &H.hud_vao);
        for (i = 0; i < 2; i++) {
            if (H.prog[i])
                glDeleteProgram(H.prog[i]);
        }
        if (H.hud_prog)
            glDeleteProgram(H.hud_prog);
        SDL_GL_DeleteContext(H.gl);
    }
    if (H.audio)
        SDL_CloseAudioDevice(H.audio);
    if (H.pad)
        SDL_GameControllerClose(H.pad);
    if (H.win)
        SDL_DestroyWindow(H.win);
    if (SDL_WasInit(0))
        SDL_Quit();
    memset(&H, 0, sizeof H);
}

void host_present(const uint32_t *fb, size_t fb_len, uint32_t w, uint32_t h)
{
    int ww = 0, wh = 0, vx, vy, vw, vh;
    int iw, ih;
    size_t need;
    uint32_t now;

    if (!H.ready || !fb)
        return;
    iw = (w == 0) ? H.tex_w : (int)w;
    ih = (h == 0) ? H.tex_h : (int)h;
    if (iw <= 0 || ih <= 0)
        return;
    need = (size_t)iw * (size_t)ih;
    if (fb_len < need)
        return;
    if (ensure_texture(iw, ih) != 0)
        return;

    SDL_GL_GetDrawableSize(H.win, &ww, &wh);
    if (ww <= 0 || wh <= 0)
        SDL_GetWindowSize(H.win, &ww, &wh);
    {
        int lw = 0, lh = 0;
        SDL_GetWindowSize(H.win, &lw, &lh);
        /* If the drawable is larger than the window, the compositor is scaling.
           Fit the picture to the visible window so the edges are not clipped. */
        if (lw > 0 && lh > 0 && (ww > lw || wh > lh)) {
            ww = lw;
            wh = lh;
        }
    }

    host_ctl_keep_fb(fb, iw, ih);

    glBindTexture(GL_TEXTURE_2D, H.tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, iw, ih, GL_BGRA, GL_UNSIGNED_BYTE, fb);

    glViewport(0, 0, ww, wh);
    glClear(GL_COLOR_BUFFER_BIT);
    letterbox(ww, wh, iw, ih, &vx, &vy, &vw, &vh);
    glViewport(vx, vy, vw, vh);

    glUseProgram(H.prog[H.shader]);
    glBindVertexArray(H.vao);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, H.tex);
    if (H.loc_tex[H.shader] >= 0)
        glUniform1i(H.loc_tex[H.shader], 0);
    if (H.loc_texsize[H.shader] >= 0)
        glUniform2f(H.loc_texsize[H.shader], (float)iw, (float)ih);
    if (H.loc_viewsize[H.shader] >= 0)
        glUniform2f(H.loc_viewsize[H.shader], (float)vw, (float)vh);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    H.fps_frames++;
    now = SDL_GetTicks();
    if (now - H.fps_last >= 500) {
        H.fps_value = (int)((H.fps_frames * 1000u) / (now - H.fps_last));
        H.fps_frames = 0;
        H.fps_last = now;
        refresh_title();
    }

    if (H.hud && H.hud_prog) {
        char line[96];
        glViewport(0, 0, ww, wh);
        snprintf(line, sizeof line, "%s  %d FPS  F2 SHADER  F11 FULL  TAB FF",
                 SHADER_NAME[H.shader], H.fps_value);
        hud_draw_text(ww, wh, line, 12.f, 10.f, 2.f);
        snprintf(line, sizeof line, "F5/F6 DISK  F7 SAVE  F8 LOAD  F9 AUTO%s  F12 HUD",
                 H.autofire ? ":ON" : "");
        hud_draw_text(ww, wh, line, 12.f, 30.f, 2.f);
    }

    SDL_GL_SwapWindow(H.win);
    host_ctl_after_present();
}

uint32_t host_poll(void)
{
    SDL_Event e;
    if (!H.ready)
        return HOST_QUIT;

    H.mouse_dx = 0;
    H.mouse_dy = 0;
    H.wheel_dy = 0;
    H.pulse = 0;

    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT:
            H.quit = 1;
            break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_CLOSE)
                H.quit = 1;
            break;
        case SDL_KEYDOWN:
        case SDL_KEYUP: {
            SDL_Scancode sc = e.key.keysym.scancode;
            int down = (e.type == SDL_KEYDOWN);
            int repeat = e.key.repeat;
            int alt = (e.key.keysym.mod & KMOD_ALT) != 0;
            if (sc < 0 || sc >= SDL_NUM_SCANCODES)
                break;
            if (down && !repeat) {
                if (alt && sc == SDL_SCANCODE_C) {
                    H.shader = (H.shader + 1) % 2;
                    apply_filter();
                    H.pulse |= HOST_SHADER;
                    refresh_title();
                } else if (alt && sc == SDL_SCANCODE_RIGHTBRACKET) {
                    H.pulse |= HOST_DISK_NEXT;
                } else if (alt && sc == SDL_SCANCODE_LEFTBRACKET) {
                    H.pulse |= HOST_DISK_PREV;
                } else if (alt && sc == SDL_SCANCODE_S) {
                    H.pulse |= HOST_SAVE;
                } else if (alt && sc == SDL_SCANCODE_L) {
                    H.pulse |= HOST_LOAD;
                } else if (alt && sc == SDL_SCANCODE_A) {
                    H.autofire = !H.autofire;
                    H.autofire_phase = 0;
                    refresh_title();
                } else if (alt && sc == SDL_SCANCODE_M) {
                    H.muted = !H.muted;
                    if (H.muted && H.audio)
                        SDL_ClearQueuedAudio(H.audio);
                    refresh_title();
                } else if ((alt && sc == SDL_SCANCODE_F) || sc == SDL_SCANCODE_F11) {
                    H.fullscreen = !H.fullscreen;
                    SDL_SetWindowFullscreen(H.win, H.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                    refresh_title();
                } else if ((alt && sc == SDL_SCANCODE_H) || sc == SDL_SCANCODE_F12) {
                    H.hud = !H.hud;
                    refresh_title();
                } else if (alt && sc == SDL_SCANCODE_W) {
                    H.ff = 1;
                }
            }
            if (!down && (sc == SDL_SCANCODE_W || sc == SDL_SCANCODE_LALT || sc == SDL_SCANCODE_RALT))
                H.ff = 0;
            if (!C.lock && !repeat && !host_key(sc, alt)) {
                uint8_t raw = 0xFF;
                if (sc == SDL_SCANCODE_GRAVE)
                    raw = 0x00;
                else if (amiga_from_sdl[sc] != 0)
                    raw = amiga_from_sdl[sc];
                if (raw != 0xFF) {
                    if (down)
                        keyq_push(raw);
                    else
                        keyq_push((uint8_t)(raw | 0x80));
                }
            }
            H.key_down[sc] = down;
            break;
        }
        case SDL_MOUSEMOTION:
            if (!C.lock) {
                H.mouse_dx += e.motion.xrel;
                H.mouse_dy += e.motion.yrel;
            }
            break;
        case SDL_MOUSEWHEEL:
            if (!C.lock) {
                int32_t wy = e.wheel.y;
                if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
                    wy = -wy;
                H.wheel_dy += wy;
            }
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP: {
            uint32_t bit = 0;
            if (e.button.button == SDL_BUTTON_LEFT)
                bit = HOST_MB_LEFT;
            else if (e.button.button == SDL_BUTTON_RIGHT)
                bit = HOST_MB_RIGHT;
            else if (e.button.button == SDL_BUTTON_MIDDLE)
                bit = HOST_MB_MIDDLE;
            if (C.lock && e.type == SDL_MOUSEBUTTONDOWN)
                host_set_lock(0);
            if (e.type == SDL_MOUSEBUTTONDOWN)
                H.mouse_btn |= bit;
            else
                H.mouse_btn &= ~bit;
            break;
        }
        case SDL_DROPFILE:
            if (e.drop.file) {
                if (H.drop_count < DROP_CAP) {
                    size_t n = strlen(e.drop.file);
                    while (n > 0 && (e.drop.file[n - 1] == '\n' || e.drop.file[n - 1] == '\r'))
                        n--;
                    if (n >= sizeof(H.drop_paths[0]))
                        n = sizeof(H.drop_paths[0]) - 1;
                    memcpy(H.drop_paths[H.drop_count], e.drop.file, n);
                    H.drop_paths[H.drop_count][n] = '\0';
                    if (n > 0)
                        H.drop_count++;
                }
                SDL_free(e.drop.file);
                if (H.win)
                    SDL_RaiseWindow(H.win);
            }
            break;
        case SDL_CONTROLLERDEVICEADDED:
            open_first_pad();
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (H.pad) {
                SDL_Joystick *js = SDL_GameControllerGetJoystick(H.pad);
                if (js && SDL_JoystickInstanceID(js) == e.cdevice.which) {
                    SDL_GameControllerClose(H.pad);
                    H.pad = NULL;
                    open_first_pad();
                }
            }
            break;
        default:
            break;
        }
    }

    if (!C.lock) {
        Uint32 buttons = SDL_GetMouseState(NULL, NULL);
        H.mouse_btn = 0;
        if (buttons & SDL_BUTTON(SDL_BUTTON_LEFT))
            H.mouse_btn |= HOST_MB_LEFT;
        if (buttons & SDL_BUTTON(SDL_BUTTON_RIGHT))
            H.mouse_btn |= HOST_MB_RIGHT;
        if (buttons & SDL_BUTTON(SDL_BUTTON_MIDDLE))
            H.mouse_btn |= HOST_MB_MIDDLE;
        H.joy = sample_joy();
        if (H.autofire && (H.joy & HOST_JOY_FIRE)) {
            if ((H.autofire_phase % 6u) >= 3u)
                H.joy &= ~HOST_JOY_FIRE;
            H.autofire_phase++;
        } else {
            H.autofire_phase = 0;
        }
    } else {
        H.mouse_btn = 0;
        H.joy = 0;
        H.autofire_phase = 0;
    }
    if (SDL_GetKeyboardState(NULL)[SDL_SCANCODE_TAB])
        H.ff = 1;

    host_ctl_poll();
    H.mouse_dx += C.inj_dx;
    H.mouse_dy += C.inj_dy;
    C.inj_dx = 0;
    C.inj_dy = 0;
    H.mouse_btn |= C.inj_btn;
    H.joy |= C.inj_joy;

    return flags_now();
}

int32_t host_shader_next(void)
{
    if (!H.ready)
        return 0;
    H.shader = (H.shader + 1) % 2;
    apply_filter();
    refresh_title();
    return H.shader;
}

int32_t host_shader_index(void)
{
    return H.shader;
}

int32_t host_should_quit(void)
{
    return H.quit ? 1 : 0;
}

void host_delay_ms(uint32_t ms)
{
    if (ms)
        SDL_Delay(ms);
}

uint32_t host_ticks(void)
{
    return SDL_GetTicks();
}

void host_pace_50hz(void)
{
    uint64_t freq, step, now, max_behind, margin;
    if (!H.ready)
        return;
    freq = SDL_GetPerformanceFrequency();
    if (freq == 0)
        return;
    step = freq / 50u;
    now = SDL_GetPerformanceCounter();
    if (H.pace_next_perf == 0 || H.ff) {
        H.pace_next_perf = now;
        return;
    }
    H.pace_next_perf += step;
    max_behind = freq / 10u; /* 100 ms */
    margin = (freq * 3u) / 2000u; /* 1.5 ms */
    if (now < H.pace_next_perf) {
        uint64_t rem = H.pace_next_perf - now;
        if (rem > margin) {
            uint32_t ms = (uint32_t)(((rem - margin) * 1000u) / freq);
            if (ms > 0)
                SDL_Delay(ms);
        }
        while (SDL_GetPerformanceCounter() < H.pace_next_perf) {
            /* Short spin tail for exact 50.000 Hz PAL cadence. */
        }
    } else if (now > H.pace_next_perf + max_behind) {
        H.pace_next_perf = now;
    }
}

void host_set_title(const char *title)
{
    if (!title)
        title = "Amiblood";
    strncpy(H.title, title, sizeof H.title - 1);
    H.title[sizeof H.title - 1] = 0;
    refresh_title();
}

int32_t host_mouse_dx(void) { return H.mouse_dx; }
int32_t host_mouse_dy(void) { return H.mouse_dy; }
int32_t host_mouse_wheel(void) { return H.wheel_dy; }
uint32_t host_mouse_buttons(void) { return H.mouse_btn; }
uint32_t host_joy1(void) { return H.joy; }

uint32_t host_joy1_dat(void)
{
    uint32_t v = 0;
    uint32_t j = H.joy;
    int left = (j & HOST_JOY_LEFT) != 0;
    int right = (j & HOST_JOY_RIGHT) != 0;
    int up = (j & HOST_JOY_UP) != 0;
    int down = (j & HOST_JOY_DOWN) != 0;
    /* Digital sticks are quadrature: the companion bit is direction XOR the opposite axis bit. */
    if (left)
        v |= 0x0200u;
    if (right)
        v |= 0x0002u;
    if (up != left)
        v |= 0x0100u;
    if (down != right)
        v |= 0x0001u;
    return v;
}

int32_t host_joy1_fire(void)
{
    return (H.joy & HOST_JOY_FIRE) ? 1 : 0;
}

int32_t host_key_pop(void)
{
    uint8_t code;
    if (H.keyq_n <= 0)
        return -1;
    code = H.keyq[H.keyq_r];
    H.keyq_r = (H.keyq_r + 1) % KEYQ_CAP;
    H.keyq_n--;
    return (int32_t)code;
}

uint32_t host_flags(void)
{
    return flags_now();
}

int32_t host_fast_forward(void)
{
    return H.ff ? 1 : 0;
}

static int ctl_ensure_bytes(unsigned char **buf, size_t *cap, size_t need)
{
    unsigned char *p;
    size_t ncap;
    if (*buf && *cap >= need)
        return 0;
    ncap = *cap ? *cap : 4096u;
    while (ncap < need)
        ncap *= 2u;
    p = (unsigned char *)realloc(*buf, ncap);
    if (!p)
        return -1;
    *buf = p;
    *cap = ncap;
    return 0;
}

static void ctl_capture_audio(const int16_t *samples, size_t n)
{
    size_t bytes, i;
    if (C.rec_left <= 0 || !samples || n == 0)
        return;
    bytes = n * sizeof(int16_t);
    if (ctl_ensure_bytes(&C.rec_pcm, &C.rec_pcm_cap, C.rec_pcm_n + bytes) != 0)
        return;
    for (i = 0; i < n; i++) {
        uint16_t u = (uint16_t)samples[i];
        C.rec_pcm[C.rec_pcm_n++] = (unsigned char)(u & 0xFF);
        C.rec_pcm[C.rec_pcm_n++] = (unsigned char)((u >> 8) & 0xFF);
    }
}

void host_queue_audio(const int16_t *samples, size_t n)
{
    ctl_capture_audio(samples, n);
    if (H.muted || !H.audio || !samples || n == 0)
        return;
    /* Keep the queue from growing without bound (~200 ms). */
    if (SDL_GetQueuedAudioSize(H.audio) > 44100u * 2u * sizeof(int16_t) / 5u)
        SDL_ClearQueuedAudio(H.audio);
    SDL_QueueAudio(H.audio, samples, (Uint32)(n * sizeof(int16_t)));
}

static int ctl_set_nonblock(int fd)
{
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl < 0)
        return -1;
    return fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

static void ctl_send_all(const void *buf, size_t n)
{
    const char *p = (const char *)buf;
    int spins = 0;
    if (C.client_fd < 0 || !p)
        return;
    while (n > 0 && C.client_fd >= 0) {
        ssize_t w = send(C.client_fd, p, n, MSG_NOSIGNAL);
        if (w > 0) {
            p += w;
            n -= (size_t)w;
            spins = 0;
            continue;
        }
        if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd;
            if (spins++ > 50)
                break;
            pfd.fd = C.client_fd;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            (void)poll(&pfd, 1, 100);
            continue;
        }
        break;
    }
}

static void ctl_reply(const char *msg)
{
    size_t n;
    if (C.client_fd < 0 || !msg)
        return;
    n = strlen(msg);
    if (n)
        ctl_send_all(msg, n);
}

static int ctl_raw_from_char(unsigned char ch, uint8_t *raw, int *shift)
{
    *shift = 0;
    if (ch >= 'a' && ch <= 'z')
        ch = (unsigned char)(ch - 32);
    if (ch >= 'A' && ch <= 'Z') {
        static const uint8_t letters[26] = {
            0x20, 0x35, 0x33, 0x22, 0x12, 0x23, 0x24, 0x25, 0x17, 0x26,
            0x27, 0x28, 0x37, 0x36, 0x18, 0x19, 0x10, 0x13, 0x21, 0x14,
            0x16, 0x34, 0x11, 0x32, 0x15, 0x31
        };
        *raw = letters[ch - 'A'];
        *shift = 1;
        return 0;
    }
    if (ch >= '0' && ch <= '9') {
        *raw = (ch == '0') ? 0x0A : (uint8_t)(ch - '1' + 0x01);
        return 0;
    }
    switch (ch) {
    case ' ': *raw = 0x40; return 0;
    case '\n': case '\r': *raw = 0x44; return 0;
    case '\t': *raw = 0x42; return 0;
    case '-': *raw = 0x0B; return 0;
    case '=': *raw = 0x0C; return 0;
    case '\\': *raw = 0x0D; return 0;
    case '[': *raw = 0x1A; return 0;
    case ']': *raw = 0x1B; return 0;
    case ';': *raw = 0x29; return 0;
    case '\'': *raw = 0x2A; return 0;
    case ',': *raw = 0x38; return 0;
    case '.': *raw = 0x39; return 0;
    case '/': *raw = 0x3A; return 0;
    case '`': *raw = 0x00; return 0;
    case '!': *raw = 0x01; *shift = 1; return 0;
    case '@': *raw = 0x02; *shift = 1; return 0;
    case '#': *raw = 0x03; *shift = 1; return 0;
    case '$': *raw = 0x04; *shift = 1; return 0;
    case '%': *raw = 0x05; *shift = 1; return 0;
    case '^': *raw = 0x06; *shift = 1; return 0;
    case '&': *raw = 0x07; *shift = 1; return 0;
    case '*': *raw = 0x08; *shift = 1; return 0;
    case '(': *raw = 0x09; *shift = 1; return 0;
    case ')': *raw = 0x0A; *shift = 1; return 0;
    case '_': *raw = 0x0B; *shift = 1; return 0;
    case '+': *raw = 0x0C; *shift = 1; return 0;
    case '|': *raw = 0x0D; *shift = 1; return 0;
    case '{': *raw = 0x1A; *shift = 1; return 0;
    case '}': *raw = 0x1B; *shift = 1; return 0;
    case ':': *raw = 0x29; *shift = 1; return 0;
    case '"': *raw = 0x2A; *shift = 1; return 0;
    case '<': *raw = 0x38; *shift = 1; return 0;
    case '>': *raw = 0x39; *shift = 1; return 0;
    case '?': *raw = 0x3A; *shift = 1; return 0;
    case '~': *raw = 0x00; *shift = 1; return 0;
    default: return -1;
    }
}

static void ctl_tap(uint8_t raw)
{
    keyq_push(raw);
    keyq_push((uint8_t)(raw | 0x80));
}

static void ctl_type(const char *text)
{
    int i;
    if (!text)
        return;
    for (i = 0; text[i]; i++) {
        uint8_t raw = 0;
        int shift = 0;
        unsigned char ch = (unsigned char)text[i];
        if (ch >= 'a' && ch <= 'z') {
            if (ctl_raw_from_char(ch, &raw, &shift) == 0)
                ctl_tap(raw);
            continue;
        }
        if (ctl_raw_from_char(ch, &raw, &shift) != 0)
            continue;
        if (shift)
            keyq_push(0x60);
        ctl_tap(raw);
        if (shift)
            keyq_push(0xE0);
    }
}

static int ctl_ensure_ppm_rgb(size_t nbytes)
{
    unsigned char *p;
    if (C.ppm_rgb && C.ppm_n >= nbytes)
        return 0;
    p = (unsigned char *)realloc(C.ppm_rgb, nbytes);
    if (!p)
        return -1;
    C.ppm_rgb = p;
    C.ppm_n = nbytes;
    return 0;
}

static int ctl_fill_ppm_rgb(void)
{
    size_t npix, i;
    unsigned char *rgb;

    npix = (size_t)C.last_w * (size_t)C.last_h;
    if (ctl_ensure_ppm_rgb(npix * 3u) != 0)
        return -1;
    rgb = C.ppm_rgb;
    for (i = 0; i < npix; i++) {
        uint32_t px = C.last_fb[i];
        rgb[i * 3u + 0] = (unsigned char)((px >> 16) & 0xFF);
        rgb[i * 3u + 1] = (unsigned char)((px >> 8) & 0xFF);
        rgb[i * 3u + 2] = (unsigned char)(px & 0xFF);
    }
    return 0;
}

static int ctl_write_ppm_file(const char *path)
{
    FILE *f;
    char hdr[64];
    int hdr_n;
    size_t nbytes;

    f = fopen(path, "wb");
    if (!f)
        return -1;
    hdr_n = snprintf(hdr, sizeof hdr, "P6\n%d %d\n255\n", C.last_w, C.last_h);
    nbytes = (size_t)C.last_w * (size_t)C.last_h * 3u;
    if (hdr_n < 0 || (size_t)hdr_n >= sizeof hdr ||
        fwrite(hdr, 1, (size_t)hdr_n, f) != (size_t)hdr_n ||
        fwrite(C.ppm_rgb, 1, nbytes, f) != nbytes) {
        fclose(f);
        return -1;
    }
    if (fclose(f) != 0)
        return -1;
    return 0;
}

static int ctl_write_ppm(const char *path, int atomic)
{
    char tmp[300];
    int n;

    if (!path || !path[0] || !C.last_fb || C.last_w <= 0 || C.last_h <= 0)
        return -1;
    if (ctl_fill_ppm_rgb() != 0)
        return -1;
    if (!atomic)
        return ctl_write_ppm_file(path);

    n = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof tmp)
        return -1;
    if (ctl_write_ppm_file(tmp) != 0) {
        unlink(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

static uint32_t ctl_button_bit(const char *name)
{
    if (!name)
        return 0;
    if (strcmp(name, "left") == 0 || strcmp(name, "l") == 0 || strcmp(name, "lmb") == 0)
        return HOST_MB_LEFT;
    if (strcmp(name, "right") == 0 || strcmp(name, "r") == 0 || strcmp(name, "rmb") == 0)
        return HOST_MB_RIGHT;
    if (strcmp(name, "middle") == 0 || strcmp(name, "m") == 0)
        return HOST_MB_MIDDLE;
    return 0;
}

static uint32_t ctl_joy_bit(const char *name)
{
    if (!name)
        return 0;
    if (strcmp(name, "up") == 0) return HOST_JOY_UP;
    if (strcmp(name, "down") == 0) return HOST_JOY_DOWN;
    if (strcmp(name, "left") == 0) return HOST_JOY_LEFT;
    if (strcmp(name, "right") == 0) return HOST_JOY_RIGHT;
    if (strcmp(name, "fire") == 0) return HOST_JOY_FIRE;
    return 0;
}

static uint64_t ctl_fb_hash(void)
{
    uint64_t hash = 14695981039346656037ull;
    size_t n, i;
    if (!C.last_fb || C.last_w <= 0 || C.last_h <= 0)
        return 0;
    n = (size_t)C.last_w * (size_t)C.last_h;
    for (i = 0; i < n; i++) {
        uint32_t px = C.last_fb[i];
        hash ^= (uint64_t)(px & 0xFFu);
        hash *= 1099511628211ull;
        hash ^= (uint64_t)((px >> 8) & 0xFFu);
        hash *= 1099511628211ull;
        hash ^= (uint64_t)((px >> 16) & 0xFFu);
        hash *= 1099511628211ull;
        hash ^= (uint64_t)((px >> 24) & 0xFFu);
        hash *= 1099511628211ull;
    }
    return hash;
}

static int ctl_busy(void)
{
    return C.step_left > 0 || C.wait_change || C.rec_left > 0 || C.inspect_pending;
}

static int ctl_write_file(const char *path, const unsigned char *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return -1;
    if (n && fwrite(data, 1, n, f) != n) {
        fclose(f);
        return -1;
    }
    return fclose(f) == 0 ? 0 : -1;
}

static int ctl_run_ffmpeg(const char *rgb, const char *pcm, const char *out, int w, int h)
{
    pid_t pid;
    int status;
    char size[32], vf[64];
    snprintf(size, sizeof size, "%dx%d", w, h);
    snprintf(vf, sizeof vf, "scale=%d:%d:flags=neighbor", w, h * 2);
    pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        execlp("ffmpeg", "ffmpeg", "-y",
               "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", size, "-r", "50", "-i", rgb,
               "-f", "s16le", "-ar", "44100", "-ac", "2", "-i", pcm,
               "-vf", vf,
               "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20",
               "-c:a", "aac", "-b:a", "128k", out,
               (char *)NULL);
        _exit(127);
    }
    if (waitpid(pid, &status, 0) < 0)
        return -1;
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : -1;
}

static int ctl_finish_record(void)
{
    char rgb_path[] = "/tmp/amiblood-live-rec.rgb";
    char pcm_path[] = "/tmp/amiblood-live-rec.pcm";
    size_t need_pcm, pad;
    int rc, rw, rh;

    /* Keep A/V aligned: 882 stereo S16 frames per presented PAL frame. */
    need_pcm = (size_t)C.rec_frames * 882u * 2u * 2u;
    if (C.rec_pcm_n < need_pcm) {
        pad = need_pcm - C.rec_pcm_n;
        if (ctl_ensure_bytes(&C.rec_pcm, &C.rec_pcm_cap, need_pcm) != 0)
            return -1;
        memset(C.rec_pcm + C.rec_pcm_n, 0, pad);
        C.rec_pcm_n = need_pcm;
    }
    if (ctl_write_file(rgb_path, C.rec_rgb, C.rec_rgb_n) != 0)
        return -1;
    if (ctl_write_file(pcm_path, C.rec_pcm, C.rec_pcm_n) != 0) {
        unlink(rgb_path);
        return -1;
    }
    rw = C.rec_w > 0 ? C.rec_w : (C.last_w > 0 ? C.last_w : 640);
    rh = C.rec_h > 0 ? C.rec_h : (C.last_h > 0 ? C.last_h : 256);
    rc = ctl_run_ffmpeg(rgb_path, pcm_path, C.rec_path, rw, rh);
    unlink(rgb_path);
    unlink(pcm_path);
    return rc;
}

static int ctl_append_record_frame(void)
{
    size_t npix, i, nbytes;
    int y, x;
    if (!C.last_fb || C.last_w <= 0 || C.last_h <= 0)
        return -1;
    if (C.rec_w <= 0 || C.rec_h <= 0) {
        C.rec_w = C.last_w;
        C.rec_h = C.last_h;
    }
    npix = (size_t)C.rec_w * (size_t)C.rec_h;
    nbytes = npix * 3u;
    if (ctl_ensure_bytes(&C.rec_rgb, &C.rec_rgb_cap, C.rec_rgb_n + nbytes) != 0)
        return -1;
    if (C.last_w == C.rec_w && C.last_h == C.rec_h) {
        for (i = 0; i < npix; i++) {
            uint32_t px = C.last_fb[i];
            C.rec_rgb[C.rec_rgb_n++] = (unsigned char)((px >> 16) & 0xFF);
            C.rec_rgb[C.rec_rgb_n++] = (unsigned char)((px >> 8) & 0xFF);
            C.rec_rgb[C.rec_rgb_n++] = (unsigned char)(px & 0xFF);
        }
    } else {
        for (y = 0; y < C.rec_h; y++) {
            for (x = 0; x < C.rec_w; x++) {
                uint32_t px = (y < C.last_h && x < C.last_w)
                                  ? C.last_fb[(size_t)y * (size_t)C.last_w + (size_t)x]
                                  : 0xFF000000u;
                C.rec_rgb[C.rec_rgb_n++] = (unsigned char)((px >> 16) & 0xFF);
                C.rec_rgb[C.rec_rgb_n++] = (unsigned char)((px >> 8) & 0xFF);
                C.rec_rgb[C.rec_rgb_n++] = (unsigned char)(px & 0xFF);
            }
        }
    }
    return 0;
}

void host_ctl_set_pointer(int x, int y, int mode)
{
    C.ptr_x = x;
    C.ptr_y = y;
    C.ptr_mode = mode;
}

int host_ctl_locked(void)
{
    return C.lock;
}

int host_ctl_goto_pending(void)
{
    return C.goto_pending;
}

int host_ctl_goto_x(void)
{
    return C.goto_x;
}

int host_ctl_goto_y(void)
{
    return C.goto_y;
}

void host_ctl_goto_clear(void)
{
    C.goto_pending = 0;
}

int host_ctl_cmd_pending(void)
{
    return C.blood_pending;
}

int host_ctl_cmd_len(void)
{
    return (int)strlen(C.blood_cmd);
}

int host_ctl_cmd_byte(int i)
{
    if (i < 0 || i >= (int)strlen(C.blood_cmd))
        return 0;
    return (unsigned char)C.blood_cmd[i];
}

void host_ctl_reply_text(const uint8_t *s, size_t n)
{
    if (C.client_fd >= 0 && s && n)
        ctl_send_all(s, n);
    if (C.client_fd >= 0)
        ctl_send_all("\n", 1);
    C.blood_pending = 0;
    C.blood_cmd[0] = 0;
}

int32_t host_ctl_has_client(void)
{
    return (C.client_fd >= 0) ? 1 : 0;
}

void host_ctl_set_inspect(const uint8_t *json, size_t n)
{
    char *p;
    if (!json)
        return;
    p = (char *)realloc(C.inspect_json, n + 1u);
    if (!p)
        return;
    C.inspect_json = p;
    memcpy(C.inspect_json, json, n);
    C.inspect_json[n] = 0;
    C.inspect_n = n;
}

static void ctl_handle_line(char *line)
{
    char cmd[32], a[128], b[128], c[128];
    int n, x, y, raw, down;
    char reply[192];

    while (*line == ' ' || *line == '\t')
        line++;
    if (!*line || *line == '#') {
        ctl_reply("ok\n");
        return;
    }
    cmd[0] = a[0] = b[0] = c[0] = 0;
    n = sscanf(line, "%31s %127s %127s %127s", cmd, a, b, c);
    if (n < 1) {
        ctl_reply("err empty\n");
        return;
    }

    if (strcmp(cmd, "ping") == 0) {
        ctl_reply("ok pong\n");
        return;
    }
    if (strcmp(cmd, "lock") == 0) {
        host_set_lock(!(n >= 2 && (strcmp(a, "off") == 0 || strcmp(a, "0") == 0)));
        ctl_reply(C.lock ? "ok locked\n" : "ok unlocked\n");
        return;
    }
    if (strcmp(cmd, "status") == 0) {
        int sx = C.ptr_mode >= 0 ? C.ptr_x : C.virt_x;
        int sy = C.ptr_mode >= 0 ? C.ptr_y : C.virt_y;
        snprintf(reply, sizeof reply,
                 "ok x=%d y=%d btn=%u joy=%u shot=%d lock=%d mode=%d\n",
                 sx, sy, C.inj_btn, C.inj_joy, C.shot_pending, C.lock, C.ptr_mode);
        ctl_reply(reply);
        return;
    }
    if (strcmp(cmd, "pointer") == 0) {
        snprintf(reply, sizeof reply, "ok x=%d y=%d mode=%d\n", C.ptr_x, C.ptr_y, C.ptr_mode);
        ctl_reply(reply);
        return;
    }
    if (strcmp(cmd, "mouse") == 0 && n >= 3) {
        x = atoi(a);
        y = atoi(b);
        C.inj_dx += x;
        C.inj_dy += y;
        C.virt_x += x;
        C.virt_y += y;
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "goto") == 0 && n >= 3) {
        x = atoi(a);
        y = atoi(b);
        C.goto_x = x;
        C.goto_y = y;
        C.goto_pending = 1;
        C.virt_x = x;
        C.virt_y = y;
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "setpos") == 0 && n >= 3) {
        C.virt_x = atoi(a);
        C.virt_y = atoi(b);
        ctl_reply("ok\n");
        return;
    }
    if ((strcmp(cmd, "down") == 0 || strcmp(cmd, "up") == 0 || strcmp(cmd, "click") == 0) && n >= 2) {
        uint32_t bit = ctl_button_bit(a);
        if (!bit) {
            ctl_reply("err button\n");
            return;
        }
        if (strcmp(cmd, "down") == 0)
            C.inj_btn |= bit;
        else if (strcmp(cmd, "up") == 0)
            C.inj_btn &= ~bit;
        else {
            C.inj_btn |= bit;
            /* Release on the next poll after this frame applies the press. */
            C.inj_btn |= 0x80000000u; /* mark pending release of last click bits */
        }
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "key") == 0 && n >= 2) {
        raw = (int)strtol(a, NULL, 0);
        down = 1;
        if (n >= 3 && (strcmp(b, "up") == 0 || strcmp(b, "0") == 0))
            down = 0;
        if (raw < 0 || raw > 0x7F) {
            ctl_reply("err key\n");
            return;
        }
        keyq_push(down ? (uint8_t)raw : (uint8_t)(raw | 0x80));
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "tap") == 0 && n >= 2) {
        raw = (int)strtol(a, NULL, 0);
        if (raw < 0 || raw > 0x7F) {
            ctl_reply("err key\n");
            return;
        }
        ctl_tap((uint8_t)raw);
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "type") == 0) {
        const char *text = line;
        while (*text && *text != ' ' && *text != '\t')
            text++;
        while (*text == ' ' || *text == '\t')
            text++;
        ctl_type(text);
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "joy") == 0 && n >= 2) {
        if (strcmp(a, "clear") == 0 || strcmp(a, "off") == 0) {
            C.inj_joy = 0;
            ctl_reply("ok\n");
            return;
        }
        {
            uint32_t bit = ctl_joy_bit(a);
            int on = 1;
            if (!bit) {
                ctl_reply("err joy\n");
                return;
            }
            if (n >= 3 && (strcmp(b, "off") == 0 || strcmp(b, "0") == 0 || strcmp(b, "up") == 0))
                on = 0;
            if (on)
                C.inj_joy |= bit;
            else
                C.inj_joy &= ~bit;
        }
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "shot") == 0) {
        const char *path = (n >= 2) ? a : "/tmp/amiblood-live.ppm";
        strncpy(C.shot_path, path, sizeof C.shot_path - 1);
        C.shot_path[sizeof C.shot_path - 1] = 0;
        C.shot_pending = 1;
        if (C.last_fb_valid && C.last_fb && ctl_write_ppm(C.shot_path, 1) == 0) {
            C.shot_pending = 0;
            ctl_reply("ok shot\n");
        } else {
            ctl_reply("ok pending\n");
        }
        return;
    }
    if (strcmp(cmd, "ff") == 0) {
        H.ff = (n >= 2 && (strcmp(a, "on") == 0 || strcmp(a, "1") == 0)) ? 1 : 0;
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "disk") == 0 && n >= 2) {
        if (strcmp(a, "next") == 0)
            H.pulse |= HOST_DISK_NEXT;
        else if (strcmp(a, "prev") == 0)
            H.pulse |= HOST_DISK_PREV;
        else {
            ctl_reply("err disk\n");
            return;
        }
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "quit") == 0) {
        H.quit = 1;
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "dblclick") == 0 && n >= 2) {
        uint32_t bit = ctl_button_bit(a);
        if (!bit) {
            ctl_reply("err button\n");
            return;
        }
        C.dbl_btn = bit;
        C.dbl_phase = 1;
        C.dbl_frames = 4;
        C.inj_btn |= bit;
        ctl_reply("ok\n");
        return;
    }
    if (strcmp(cmd, "step") == 0) {
        int frames = (n >= 2) ? atoi(a) : 1;
        if (ctl_busy()) {
            ctl_reply("err busy\n");
            return;
        }
        if (frames <= 0) {
            ctl_reply("ok stepped 0\n");
            return;
        }
        C.step_left = frames;
        return;
    }
    if (strcmp(cmd, "wait-change") == 0) {
        int maxf = (n >= 2) ? atoi(a) : 500;
        if (ctl_busy()) {
            ctl_reply("err busy\n");
            return;
        }
        if (maxf <= 0)
            maxf = 500;
        C.wait_change = 1;
        C.wait_change_max = maxf;
        C.wait_change_n = 0;
        C.wait_change_hash = C.last_fb_valid ? ctl_fb_hash() : 0;
        return;
    }
    if (strcmp(cmd, "record") == 0 && n >= 3) {
        int frames = atoi(a);
        if (ctl_busy()) {
            ctl_reply("err busy\n");
            return;
        }
        if (frames <= 0 || !b[0]) {
            ctl_reply("err record\n");
            return;
        }
        strncpy(C.rec_path, b, sizeof C.rec_path - 1);
        C.rec_path[sizeof C.rec_path - 1] = 0;
        C.rec_frames = frames;
        C.rec_left = frames;
        C.rec_w = 0;
        C.rec_h = 0;
        C.rec_rgb_n = 0;
        C.rec_pcm_n = 0;
        return;
    }
    if (strcmp(cmd, "open") == 0 || strcmp(cmd, "regs") == 0 || strcmp(cmd, "mem") == 0 ||
        strcmp(cmd, "break") == 0 || strcmp(cmd, "cont") == 0 || strcmp(cmd, "istep") == 0 ||
        strcmp(cmd, "trace") == 0 || strcmp(cmd, "find") == 0 || strcmp(cmd, "finds") == 0 ||
        strcmp(cmd, "disasm") == 0 || strcmp(cmd, "pause") == 0 || strcmp(cmd, "watch") == 0 ||
        strcmp(cmd, "exc") == 0) {
        if (C.blood_pending) {
            ctl_reply("err busy\n");
            return;
        }
        strncpy(C.blood_cmd, line, sizeof C.blood_cmd - 1);
        C.blood_cmd[sizeof C.blood_cmd - 1] = 0;
        C.blood_pending = 1;
        return;
    }
    if (strcmp(cmd, "inspect") == 0) {
        if (C.inspect_json && C.inspect_n > 0) {
            ctl_reply(C.inspect_json);
            ctl_reply("\n");
        } else {
            C.inspect_pending = 1;
        }
        return;
    }
    ctl_reply("err unknown\n");
}

static void ctl_accept_one(int listen_fd)
{
    int fd;
    if (listen_fd < 0 || C.client_fd >= 0)
        return;
    fd = accept(listen_fd, NULL, NULL);
    if (fd < 0)
        return;
    ctl_set_nonblock(fd);
    C.client_fd = fd;
    C.in_n = 0;
}

static void ctl_accept(void)
{
    ctl_accept_one(C.listen_fd);
    ctl_accept_one(C.listen_fd2);
}

static int ctl_bind_path(const char *path)
{
    struct sockaddr_un addr;
    int fd;
    unlink(path);
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof addr.sun_path - 1);
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) != 0 || listen(fd, 1) != 0) {
        close(fd);
        return -1;
    }
    ctl_set_nonblock(fd);
    return fd;
}

static void ctl_read(void)
{
    ssize_t n;
    if (C.client_fd < 0)
        return;
    for (;;) {
        if (C.in_n >= CTL_BUF - 1)
            C.in_n = 0;
        n = recv(C.client_fd, C.in + C.in_n, (size_t)(CTL_BUF - 1 - C.in_n), 0);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;
            close(C.client_fd);
            C.client_fd = -1;
            C.in_n = 0;
            return;
        }
        if (n == 0) {
            close(C.client_fd);
            C.client_fd = -1;
            C.in_n = 0;
            return;
        }
        C.in_n += (int)n;
        C.in[C.in_n] = 0;
        for (;;) {
            char *nl = strchr(C.in, '\n');
            char line[CTL_BUF];
            int len;
            if (!nl)
                break;
            len = (int)(nl - C.in);
            if (len >= CTL_BUF)
                len = CTL_BUF - 1;
            memcpy(line, C.in, (size_t)len);
            line[len] = 0;
            if (len > 0 && line[len - 1] == '\r')
                line[len - 1] = 0;
            memmove(C.in, nl + 1, (size_t)(C.in_n - len - 1));
            C.in_n -= len + 1;
            C.in[C.in_n] = 0;
            ctl_handle_line(line);
        }
    }
}

void host_ctl_start(void)
{
    const char *path = getenv("AMIBLOOD_CTL");
    const char *live = getenv("AMIBLOOD_LIVE");
    int custom = (path && path[0]) ? 1 : 0;

    memset(&C, 0, sizeof C);
    C.ptr_mode = -1;
    C.listen_fd = -1;
    C.listen_fd2 = -1;
    C.client_fd = -1;
    if (!custom)
        path = CTL_PATH_DEFAULT;
    strncpy(C.path, path, sizeof C.path - 1);
    C.live = (live && live[0] && live[0] != '0') ? 1 : 0;
    {
        const char *agent = getenv("AMIBLOOD_AGENT");
        host_set_lock((agent && agent[0] && agent[0] != '0') ? 1 : 0);
    }

    C.listen_fd = ctl_bind_path(C.path);
    if (C.listen_fd < 0) {
        fprintf(stderr, "host: ctl bind %s failed: %s\n", C.path, strerror(errno));
        return;
    }
    fprintf(stderr, "host: control socket %s\n", C.path);
    if (!custom) {
        strncpy(C.path2, CTL_PATH_ALIAS, sizeof C.path2 - 1);
        C.listen_fd2 = ctl_bind_path(C.path2);
        if (C.listen_fd2 >= 0)
            fprintf(stderr, "host: control socket %s\n", C.path2);
    }
}

void host_ctl_stop(void)
{
    if (C.client_fd >= 0)
        close(C.client_fd);
    if (C.listen_fd >= 0)
        close(C.listen_fd);
    if (C.listen_fd2 >= 0)
        close(C.listen_fd2);
    if (C.path[0])
        unlink(C.path);
    if (C.path2[0])
        unlink(C.path2);
    free(C.last_fb);
    free(C.ppm_rgb);
    free(C.inspect_json);
    free(C.rec_rgb);
    free(C.rec_pcm);
    memset(&C, 0, sizeof C);
    C.listen_fd = -1;
    C.listen_fd2 = -1;
    C.client_fd = -1;
}

void host_ctl_keep_fb(const uint32_t *fb, int w, int h)
{
    size_t n;
    if (!fb || w <= 0 || h <= 0)
        return;
    /* last_fb is consumed by live PPM, shot, record, wait-change, and step. */
    if (!C.live && !C.shot_pending && C.rec_left <= 0 && !C.wait_change && C.step_left <= 0) {
        C.last_fb_valid = 0;
        return;
    }
    n = (size_t)w * (size_t)h;
    if (!C.last_fb || C.last_w != w || C.last_h != h) {
        free(C.last_fb);
        C.last_fb = (uint32_t *)malloc(n * sizeof(uint32_t));
        C.last_w = w;
        C.last_h = h;
        C.last_fb_valid = 0;
    }
    if (C.last_fb) {
        memcpy(C.last_fb, fb, n * sizeof(uint32_t));
        C.last_fb_valid = 1;
    } else {
        C.last_fb_valid = 0;
    }
}

void host_ctl_poll(void)
{
    static uint32_t click_hold;
    static int click_frames;
    ctl_accept();
    ctl_read();
    /* Hold a one-shot click for a few frames so Intuition sees the press. */
    if (click_frames > 0) {
        click_frames--;
        if (click_frames == 0) {
            C.inj_btn &= ~click_hold;
            click_hold = 0;
        }
    }
    if (C.inj_btn & 0x80000000u) {
        click_hold = C.inj_btn & (HOST_MB_LEFT | HOST_MB_RIGHT | HOST_MB_MIDDLE);
        C.inj_btn &= ~0x80000000u;
        click_frames = 4;
    }
    if (C.dbl_phase > 0) {
        C.dbl_frames--;
        if (C.dbl_frames <= 0) {
            if (C.dbl_phase == 1) {
                C.inj_btn &= ~C.dbl_btn;
                C.dbl_phase = 2;
                C.dbl_frames = 4;
            } else if (C.dbl_phase == 2) {
                C.inj_btn |= C.dbl_btn;
                C.dbl_phase = 3;
                C.dbl_frames = 4;
            } else if (C.dbl_phase == 3) {
                C.inj_btn &= ~C.dbl_btn;
                C.dbl_phase = 4;
                C.dbl_frames = 4;
            } else {
                C.inj_btn &= ~C.dbl_btn;
                C.dbl_phase = 0;
                C.dbl_btn = 0;
            }
        }
    }
}

void host_ctl_after_present(void)
{
    char reply[192];
    uint64_t hash;

    if (C.live)
        (void)ctl_write_ppm("/tmp/amiblood-live.ppm", 1);
    if (C.shot_pending && C.last_fb && ctl_write_ppm(C.shot_path, 1) == 0) {
        C.shot_pending = 0;
        ctl_reply("ok shot\n");
    }
    if (C.inspect_pending && C.inspect_json && C.inspect_n > 0) {
        C.inspect_pending = 0;
        ctl_reply(C.inspect_json);
        ctl_reply("\n");
    }
    if (C.step_left > 0) {
        C.step_left--;
        if (C.step_left == 0) {
            ctl_reply("ok stepped\n");
        }
    }
    if (C.wait_change && C.last_fb_valid) {
        hash = ctl_fb_hash();
        C.wait_change_n++;
        if (C.wait_change_hash == 0)
            C.wait_change_hash = hash;
        if (hash != C.wait_change_hash || C.wait_change_n >= C.wait_change_max) {
            snprintf(reply, sizeof reply, "ok changed %d 0x%016llx\n",
                     C.wait_change_n, (unsigned long long)hash);
            C.wait_change = 0;
            ctl_reply(reply);
        }
    }
    if (C.rec_left > 0) {
        if (ctl_append_record_frame() == 0)
            C.rec_left--;
        else
            C.rec_left = 0;
        if (C.rec_left == 0) {
            if (ctl_finish_record() == 0) {
                snprintf(reply, sizeof reply, "ok recorded %s\n", C.rec_path);
                ctl_reply(reply);
            } else {
                ctl_reply("err record\n");
            }
        }
    }
}

int32_t host_drop_count(void)
{
    return (int32_t)H.drop_count;
}

int32_t host_drop_len(int32_t idx)
{
    if (idx < 0 || idx >= H.drop_count)
        return 0;
    return (int32_t)strlen(H.drop_paths[idx]);
}

int32_t host_drop_byte(int32_t idx, int32_t i)
{
    if (idx < 0 || idx >= H.drop_count || i < 0)
        return 0;
    size_t n = strlen(H.drop_paths[idx]);
    if ((size_t)i >= n)
        return 0;
    return (int32_t)(unsigned char)H.drop_paths[idx][i];
}

void host_drop_clear(void)
{
    H.drop_count = 0;
}

static void host_pick_dir_internal(void)
{
    const char *cmd =
        (access("/mnt/internal/Software/Amiga/games/adfs", R_OK | X_OK) == 0)
            ? "zenity --file-selection --directory --title='Mount Amiga Disk Folder (ADFs)' "
              "--filename='/mnt/internal/Software/Amiga/games/adfs/' 2>/dev/null"
            : "zenity --file-selection --directory --title='Mount Amiga Disk Folder (ADFs)' 2>/dev/null";
    FILE *fp = popen(cmd, "r");
    if (fp) {
        char line[4096];
        if (fgets(line, (int)sizeof(line), fp)) {
            size_t n = strlen(line);
            while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
                n--;
            if (n > 0 && H.drop_count < DROP_CAP) {
                if (n >= sizeof(H.drop_paths[0]))
                    n = sizeof(H.drop_paths[0]) - 1;
                memcpy(H.drop_paths[H.drop_count], line, n);
                H.drop_paths[H.drop_count][n] = '\0';
                H.drop_count++;
            }
        }
        pclose(fp);
    }
}

void host_pick_adf(void)
{
    if (!H.ready)
        return;
    SDL_SetRelativeMouseMode(SDL_FALSE);
    const char *cmd =
        (access("/mnt/internal/Software/Amiga/games/adfs", R_OK | X_OK) == 0)
            ? "zenity --file-selection --title='Drop ADF / WHDLoad ZIP or Mount Folder' "
              "--filename='/mnt/internal/Software/Amiga/games/adfs/' "
              "--file-filter='Amiga Disks & WHDLoad (*.adf, *.zip) | *.adf *.ADF *.zip *.ZIP' "
              "--file-filter='All files | *' "
              "--multiple --separator='\n' "
              "--extra-button='Mount Folder...' 2>/dev/null"
            : "zenity --file-selection --title='Drop ADF / WHDLoad ZIP or Mount Folder' "
              "--file-filter='Amiga Disks & WHDLoad (*.adf, *.zip) | *.adf *.ADF *.zip *.ZIP' "
              "--file-filter='All files | *' "
              "--multiple --separator='\n' "
              "--extra-button='Mount Folder...' 2>/dev/null";
    int want_dir = 0;
    FILE *fp = popen(cmd, "r");
    if (fp) {
        char line[4096];
        while (fgets(line, (int)sizeof(line), fp)) {
            size_t n = strlen(line);
            while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
                n--;
            if (n == 0)
                continue;
            if (strcmp(line, "Mount Folder...") == 0) {
                want_dir = 1;
                break;
            }
            if (H.drop_count < DROP_CAP) {
                if (n >= sizeof(H.drop_paths[0]))
                    n = sizeof(H.drop_paths[0]) - 1;
                memcpy(H.drop_paths[H.drop_count], line, n);
                H.drop_paths[H.drop_count][n] = '\0';
                H.drop_count++;
            }
        }
        pclose(fp);
    }
    if (want_dir) {
        H.drop_count = 0;
        host_pick_dir_internal();
    }
    if (H.win)
        SDL_RaiseWindow(H.win);
    if (!C.lock)
        SDL_SetRelativeMouseMode(SDL_TRUE);
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT)
            H.quit = 1;
        else if (ev.type == SDL_DROPFILE && ev.drop.file)
            SDL_free(ev.drop.file);
    }
    H.mouse_dx = 0;
    H.mouse_dy = 0;
    H.mouse_btn = 0;
}
