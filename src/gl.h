// OpenGL access: the functions this mod calls, and the game's own function pointers.
#pragma once
#include <windows.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace gl {
#define RADIANCE_GL(X) \
    X(ACTIVETEXTURE, ActiveTexture) X(ATTACHSHADER, AttachShader) X(BINDBUFFERBASE, BindBufferBase) X(BINDBUFFER, BindBuffer) \
    X(BINDFRAMEBUFFER, BindFramebuffer) X(BINDSAMPLER, BindSampler) X(BINDVERTEXARRAY, BindVertexArray) X(BLENDEQUATIONSEPARATE, BlendEquationSeparate) \
    X(BLENDFUNCSEPARATE, BlendFuncSeparate) X(BLITFRAMEBUFFER, BlitFramebuffer) X(BUFFERDATA, BufferData) X(BUFFERSUBDATA, BufferSubData) \
    X(CLEARBUFFERFV, ClearBufferfv) X(DRAWARRAYSINSTANCED, DrawArraysInstanced) X(FRAMEBUFFERTEXTURE, FramebufferTexture) X(GENERATEMIPMAP, GenerateMipmap) \
    X(GENSAMPLERS, GenSamplers) X(SAMPLERPARAMETERI, SamplerParameteri) X(TEXIMAGE3D, TexImage3D) \
    X(CHECKFRAMEBUFFERSTATUS, CheckFramebufferStatus) X(COMPILESHADER, CompileShader) X(CREATEPROGRAM, CreateProgram) X(CREATESHADER, CreateShader) \
    X(DELETEFRAMEBUFFERS, DeleteFramebuffers) X(DELETEPROGRAM, DeleteProgram) X(DELETESHADER, DeleteShader) X(DRAWBUFFERS, DrawBuffers) \
    X(FRAMEBUFFERTEXTURE2D, FramebufferTexture2D) X(GENBUFFERS, GenBuffers) X(GENFRAMEBUFFERS, GenFramebuffers) X(GENQUERIES, GenQueries) \
    X(GENVERTEXARRAYS, GenVertexArrays) X(GETACTIVEUNIFORM, GetActiveUniform) X(GETATTACHEDSHADERS, GetAttachedShaders) \
    X(GETFRAMEBUFFERATTACHMENTPARAMETERIV, GetFramebufferAttachmentParameteriv) X(GETPROGRAMINFOLOG, GetProgramInfoLog) X(GETPROGRAMIV, GetProgramiv) \
    X(GETQUERYOBJECTUI64V, GetQueryObjectui64v) X(GETQUERYOBJECTIV, GetQueryObjectiv) X(GETSHADERINFOLOG, GetShaderInfoLog) X(GETSHADERIV, GetShaderiv) X(GETSHADERSOURCE, GetShaderSource) \
    X(GETUNIFORMBLOCKINDEX, GetUniformBlockIndex) X(GETUNIFORMFV, GetUniformfv) X(GETUNIFORMIV, GetUniformiv) X(GETUNIFORMLOCATION, GetUniformLocation) \
    X(ISFRAMEBUFFER, IsFramebuffer) X(LINKPROGRAM, LinkProgram) X(QUERYCOUNTER, QueryCounter) X(SHADERSOURCE, ShaderSource) X(UNIFORM1F, Uniform1f) X(UNIFORM1I, Uniform1i) \
    X(UNIFORM2F, Uniform2f) X(UNIFORM4F, Uniform4f) X(UNIFORMBLOCKBINDING, UniformBlockBinding) X(UNIFORMMATRIX4FV, UniformMatrix4fv) X(USEPROGRAM, UseProgram)
#define X(TYPE, NAME) inline PFNGL##TYPE##PROC NAME;
RADIANCE_GL(X)
#undef X

inline void load() {
#define X(TYPE, NAME) \
    NAME = reinterpret_cast<PFNGL##TYPE##PROC>(wglGetProcAddress("gl" #NAME)); \
    if (!NAME) throw std::runtime_error("OpenGL function missing: gl" #NAME);
    RADIANCE_GL(X)
#undef X
}

// A slot is one pointer of the table through which the game calls OpenGL.
// MT2.exe, Steam build 26719430.
template <class F> struct Slot {
    uintptr_t rva;
    const char* name;
    F original = nullptr;
    F* address() const { return reinterpret_cast<F*>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + rva); }
    // The driver's own address proves that the slot belongs to this function.
    void check() const {
        void* expected = reinterpret_cast<void*>(wglGetProcAddress(name));
        if (!expected) expected = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"opengl32.dll"), name));
        if (!expected || reinterpret_cast<void*>(*address()) != expected)
            throw std::runtime_error(std::string("The game's pointer for ") + name + " is not where this build has it");
    }
    void replace(F detour) {
        original = *address();
        *address() = detour;
    }
    // Leaves the slot alone when another mod replaced it later.
    bool restore(F detour) {
        if (original && *address() == detour) { *address() = original; return true; }
        return !original;
    }
};
}
