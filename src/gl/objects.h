#pragma once

#include <memory>
#include <type_traits>
#include <utility>

#include <glad/glad.h>

namespace Parto {

template <typename Deleter>
class GLObject {
public:
    GLObject() = default;
    explicit GLObject(GLuint id) : handle{id} {}

    ~GLObject() { reset(); }

    GLObject(GLObject&& other) noexcept : handle{std::exchange(other.handle, 0)} {}

    GLObject& operator=(GLObject&& other) noexcept {
        if (this != &other) {
            reset();
            handle = std::exchange(other.handle, 0);
        }
        return *this;
    }

    GLuint id() const { return handle; }

private:
    void reset() {
        if (handle) {
            Deleter{}(handle);
            handle = 0;
        }
    }

    GLuint handle = 0;
};

struct TextureDeleter {
    void operator()(GLuint id) const { glDeleteTextures(1, &id); }
};

struct FramebufferDeleter {
    void operator()(GLuint id) const { glDeleteFramebuffers(1, &id); }
};

struct BufferDeleter {
    void operator()(GLuint id) const { glDeleteBuffers(1, &id); }
};

struct SyncDeleter {
    void operator()(GLsync sync) const { glDeleteSync(sync); }
};

using Texture = GLObject<TextureDeleter>;
using Framebuffer = GLObject<FramebufferDeleter>;
using Buffer = GLObject<BufferDeleter>;
using Fence = std::unique_ptr<std::remove_pointer_t<GLsync>, SyncDeleter>;

inline Texture createTexture2D(GLenum format, int width, int height) {
    GLuint id = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &id);
    Texture texture{id};
    glTextureStorage2D(id, 1, format, width, height);
    return texture;
}

inline Texture createTexture2DArray(GLenum format, int width, int height, int layers) {
    GLuint id = 0;
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &id);
    Texture texture{id};
    glTextureStorage3D(id, 1, format, width, height, layers);
    glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    return texture;
}

inline Texture createTextureView(const Texture& original, GLenum target, GLenum format, int layers) {
    GLuint id = 0;
    glGenTextures(1, &id);
    Texture view{id};
    glTextureView(id, target, original.id(), format, 0, 1, 0, static_cast<GLuint>(layers));
    glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    return view;
}

inline Framebuffer createFramebuffer() {
    GLuint id = 0;
    glCreateFramebuffers(1, &id);
    return Framebuffer{id};
}

inline Buffer createBuffer(GLsizeiptr size, GLbitfield flags) {
    GLuint id = 0;
    glCreateBuffers(1, &id);
    Buffer buffer{id};
    glNamedBufferStorage(id, size, nullptr, flags);
    return buffer;
}

inline Fence createFence() {
    return Fence{glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0)};
}

}
