#include "gl.hpp"

namespace talgl {
#define TAL_GL_DEF(ret, name, args) PFN_##name name = nullptr;
TAL_GL_FUNCS(TAL_GL_DEF)
#undef TAL_GL_DEF

bool load(void* (*getProc)(const char*), const char** missing) {
#define TAL_GL_LOAD(ret, name, args)                                   \
    name = reinterpret_cast<PFN_##name>(getProc(#name));               \
    if (!name) { if (missing) *missing = #name; return false; }
    TAL_GL_FUNCS(TAL_GL_LOAD)
#undef TAL_GL_LOAD
    return true;
}
}  // namespace talgl
