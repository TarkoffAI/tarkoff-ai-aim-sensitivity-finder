// Minimal OpenGL 3.3 function loader (via glfwGetProcAddress).
#pragma once
#include <cstddef>
#include <cstdint>

#ifdef _WIN32
#define TAL_APIENTRY __stdcall
#else
#define TAL_APIENTRY
#endif

typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLuint;
typedef float GLfloat;
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_TRIANGLES 0x0004
#define GL_LINES 0x0001
#define GL_DEPTH_TEST 0x0B71
#define GL_BLEND 0x0BE2
#define GL_CULL_FACE 0x0B44
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_DEPTH_BUFFER_BIT 0x00000100
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STATIC_DRAW 0x88E4
#define GL_FLOAT 0x1406
#define GL_UNSIGNED_INT 0x1405
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_LESS 0x0201
#define GL_LEQUAL 0x0203
#define GL_SCISSOR_TEST 0x0C11
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_MULTISAMPLE 0x809D
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_LINEAR 0x2601
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_RGBA 0x1908
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNPACK_ALIGNMENT 0x0CF5

#define TAL_GL_FUNCS(X)                                                                                        \
    X(void, glClear, (GLbitfield))                                                                             \
    X(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                                               \
    X(void, glViewport, (GLint, GLint, GLsizei, GLsizei))                                                      \
    X(void, glScissor, (GLint, GLint, GLsizei, GLsizei))                                                       \
    X(void, glEnable, (GLenum))                                                                                \
    X(void, glDisable, (GLenum))                                                                               \
    X(void, glBlendFunc, (GLenum, GLenum))                                                                     \
    X(void, glDepthFunc, (GLenum))                                                                             \
    X(void, glDepthMask, (GLboolean))                                                                          \
    X(void, glLineWidth, (GLfloat))                                                                            \
    X(void, glFinish, (void))                                                                                  \
    X(void, glGenTextures, (GLsizei, GLuint*))                                                                 \
    X(void, glBindTexture, (GLenum, GLuint))                                                                   \
    X(void, glTexParameteri, (GLenum, GLenum, GLint))                                                          \
    X(void, glPixelStorei, (GLenum, GLint))                                                                    \
    X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))       \
    X(const unsigned char*, glGetString, (GLenum))                                                             \
    X(void, glDrawArrays, (GLenum, GLint, GLsizei))                                                            \
    X(void, glDrawElements, (GLenum, GLsizei, GLenum, const void*))                                            \
    X(GLuint, glCreateShader, (GLenum))                                                                        \
    X(void, glShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))                             \
    X(void, glCompileShader, (GLuint))                                                                         \
    X(void, glGetShaderiv, (GLuint, GLenum, GLint*))                                                           \
    X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                          \
    X(void, glDeleteShader, (GLuint))                                                                          \
    X(GLuint, glCreateProgram, (void))                                                                         \
    X(void, glAttachShader, (GLuint, GLuint))                                                                  \
    X(void, glLinkProgram, (GLuint))                                                                           \
    X(void, glGetProgramiv, (GLuint, GLenum, GLint*))                                                          \
    X(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                         \
    X(void, glUseProgram, (GLuint))                                                                            \
    X(GLint, glGetUniformLocation, (GLuint, const GLchar*))                                                    \
    X(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat*))                                   \
    X(void, glUniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                                          \
    X(void, glUniform3f, (GLint, GLfloat, GLfloat, GLfloat))                                                   \
    X(void, glUniform1f, (GLint, GLfloat))                                                                     \
    X(void, glGenVertexArrays, (GLsizei, GLuint*))                                                             \
    X(void, glBindVertexArray, (GLuint))                                                                       \
    X(void, glGenBuffers, (GLsizei, GLuint*))                                                                  \
    X(void, glBindBuffer, (GLenum, GLuint))                                                                    \
    X(void, glBufferData, (GLenum, GLsizeiptr, const void*, GLenum))                                           \
    X(void, glEnableVertexAttribArray, (GLuint))                                                               \
    X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*))

#define TAL_GL_DECL(ret, name, args) typedef ret(TAL_APIENTRY* PFN_##name) args; extern PFN_##name name;
namespace talgl {
TAL_GL_FUNCS(TAL_GL_DECL)
// returns false and names the first missing function on failure
bool load(void* (*getProc)(const char*), const char** missing);
}  // namespace talgl
#undef TAL_GL_DECL
using namespace talgl;
