/*
 * Copyright (c) 2026 The reone project contributors
 * Copyright (c) 2026 dr-blitz
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "reone/graphics/rtshadows.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "reone/graphics/uniforms.h"
#include "reone/system/logutil.h"

#ifdef _WIN32

#include <cstdio>
#include <cstring>
#include <set>
#include <unordered_map>

#include "SDL3/SDL_video.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d12.h>
#include <dxgi1_4.h>

#include "reone/graphics/mesh.h"
#include "rtreflections_cs.h"
#include "rtshadows_cs.h"

#endif

namespace reone {

namespace graphics {

namespace {

bool isFiniteVec3(const glm::vec3 &v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

struct RankedRtLight {
    RtSelectedLight light;
    double score {0.0};
};

} // namespace

std::vector<RtSelectedLight> selectRtShadowLights(const std::vector<RtLightCandidate> &candidates, const glm::vec3 &cameraPos) {
    if (!isFiniteVec3(cameraPos)) {
        return {};
    }

    std::vector<RankedRtLight> ranked;
    ranked.reserve(candidates.size());

    for (const auto &candidate : candidates) {
        if (candidate.lightIndex < 0 ||
            candidate.ambientOnly ||
            candidate.directional ||
            candidate.dynamicType == 0 ||
            !isFiniteVec3(candidate.position) ||
            !std::isfinite(candidate.radius) ||
            !std::isfinite(candidate.multiplier) ||
            candidate.radius <= 0.0f ||
            candidate.multiplier <= 0.0f) {
            continue;
        }

        const double distance = static_cast<double>(glm::distance(candidate.position, cameraPos));
        const double score = (static_cast<double>(candidate.multiplier) * static_cast<double>(candidate.radius)) /
                             std::max(1.0, distance);
        if (std::isnan(score)) {
            continue;
        }

        ranked.push_back(RankedRtLight {
            RtSelectedLight {candidate.lightIndex, candidate.position, candidate.radius},
            score});
    }

    std::sort(ranked.begin(), ranked.end(), [](const RankedRtLight &a, const RankedRtLight &b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        return a.light.lightIndex < b.light.lightIndex;
    });

    const std::size_t count = std::min(ranked.size(), static_cast<std::size_t>(kMaxRtShadowLights));
    std::vector<RtSelectedLight> selected;
    selected.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        selected.push_back(ranked[i].light);
    }
    return selected;
}

std::vector<RtLightCandidate> rtLightCandidates(const GlobalUniformsLight *lights, int count) {
    std::vector<RtLightCandidate> candidates;
    candidates.reserve(std::max(0, count));
    for (int i = 0; i < count; ++i) {
        const auto &light = lights[i];
        RtLightCandidate candidate;
        candidate.lightIndex = i;
        candidate.position = glm::vec3(light.position);
        candidate.radius = light.radius;
        candidate.multiplier = light.multiplier;
        candidate.ambientOnly = light.ambientOnly != 0;
        candidate.directional = light.position.w == 0.0f;
        candidate.dynamicType = light.dynamicType;
        candidates.push_back(candidate);
    }
    return candidates;
}

glm::vec4 rtShadowLightIndices(const std::vector<RtSelectedLight> &lights) {
    glm::vec4 indices(-1.0f);
    for (std::size_t k = 0; k < lights.size() && k < static_cast<std::size_t>(kMaxRtShadowLights); ++k) {
        indices[static_cast<int>(k)] = static_cast<float>(lights[k].lightIndex);
    }
    return indices;
}

RtShadows &RtShadows::instance() {
    // Never destroyed: the D3D12 device and RT resources are left to process exit,
    // matching Dlaa::instance().
    static RtShadows *instance = new RtShadows();
    return *instance;
}

void RtShadows::fail(const std::string &message) {
    if (_failed) {
        return;
    }
    _failed = true;
    _frame = false;
    _reason = message;
    warn("RT shadows are off: " + message);
}

bool RtShadows::available() {
    if (!_started) {
        _started = true;
        if (!start()) {
            if (_reason.empty()) {
                _reason = "RT shadows could not start";
            }
            if (!_failed) {
                _failed = true;
                warn("RT shadows are off: " + _reason);
            }
        }
    }
    return !_failed;
}

#ifndef _WIN32

struct RtShadows::Impl {};

bool RtShadows::start() {
    _reason = "DXR shadows require Windows";
    _failed = true;
    return false;
}

bool RtShadows::ensureSize(const glm::ivec2 &) { return false; }
bool RtShadows::beginFrame(const void *, const glm::ivec2 &) {
    _frame = false;
    return false;
}
void RtShadows::bindInputs(bool) {}
void RtShadows::invalidateScene() {}
RtEvaluateResult RtShadows::evaluateFrame(const glm::mat4 &,
                                          const glm::mat4 &,
                                          uint32_t,
                                          const std::vector<RtSelectedLight> &,
                                          const std::vector<RtStaticMeshRef> &,
                                          const std::vector<RtDynamicMeshData> &,
                                          const RtReflectionParams &) {
    return {};
}
bool RtShadows::evaluate(const glm::mat4 &viewInv,
                         const glm::mat4 &viewProjInv,
                         uint32_t frameIndex,
                         const std::vector<RtSelectedLight> &lights,
                         const std::vector<RtStaticMeshRef> &staticMeshes,
                         const std::vector<RtDynamicMeshData> &dynamicMeshes) {
    return evaluateFrame(viewInv, viewProjInv, frameIndex, lights, staticMeshes, dynamicMeshes, RtReflectionParams {}).shadowsTraced;
}
uint32_t RtShadows::shadowTextureGL() const { return 0; }
uint32_t RtShadows::reflectionTextureGL() const { return 0; }

#else

constexpr GLenum kGLHandleTypeD3D12Resource = 0x958A;
constexpr GLenum kGLHandleTypeD3D12Fence = 0x9594;
constexpr GLenum kGLD3D12FenceValue = 0x9595;
constexpr GLenum kGLDeviceLuid = 0x9599;

using PFNGLCREATEMEMORYOBJECTSEXT = void(APIENTRY *)(GLsizei, GLuint *);
using PFNGLDELETEMEMORYOBJECTSEXT = void(APIENTRY *)(GLsizei, const GLuint *);
using PFNGLIMPORTMEMORYWIN32HANDLEEXT = void(APIENTRY *)(GLuint, GLuint64, GLenum, void *);
using PFNGLTEXTURESTORAGEMEM2DEXT = void(APIENTRY *)(GLuint, GLsizei, GLenum, GLsizei, GLsizei, GLuint, GLuint64);
using PFNGLGENSEMAPHORESEXT = void(APIENTRY *)(GLsizei, GLuint *);
using PFNGLDELETESEMAPHORESEXT = void(APIENTRY *)(GLsizei, const GLuint *);
using PFNGLIMPORTSEMAPHOREWIN32HANDLEEXT = void(APIENTRY *)(GLuint, GLenum, void *);
using PFNGLSEMAPHOREPARAMETERUI64VEXT = void(APIENTRY *)(GLuint, GLenum, const GLuint64 *);
using PFNGLSIGNALSEMAPHOREEXT = void(APIENTRY *)(GLuint, GLuint, const GLuint *, GLuint, const GLuint *, const GLenum *);
using PFNGLWAITSEMAPHOREEXT = void(APIENTRY *)(GLuint, GLuint, const GLuint *, GLuint, const GLuint *, const GLenum *);
using PFNGLGETUNSIGNEDBYTEVEXT = void(APIENTRY *)(GLenum, GLubyte *);

using PFN_D3D12CreateDevice = HRESULT(WINAPI *)(IUnknown *, D3D_FEATURE_LEVEL, REFIID, void **);
using PFN_D3D12SerializeRootSignature = HRESULT(WINAPI *)(const D3D12_ROOT_SIGNATURE_DESC *, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob **, ID3DBlob **);
using PFN_CreateDXGIFactory1 = HRESULT(WINAPI *)(REFIID, void **);

static constexpr int kSlots = 3;
static constexpr std::size_t kMaxStaticBlasCache = 2048;

template <class T>
static void release(T *&com) {
    if (com) {
        com->Release();
        com = nullptr;
    }
}

static std::string hex(uint32_t value) {
    char text[16];
    snprintf(text, sizeof(text), "0x%08X", value);
    return text;
}

static constexpr UINT64 alignUp(UINT64 value, UINT64 alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

static bool hasGLExtensions(std::string &missing) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    std::set<std::string> present;
    for (GLint i = 0; i < count; ++i) {
        const auto *ext = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, i));
        if (ext) {
            present.insert(ext);
        }
    }
    for (const char *name : {"GL_EXT_memory_object", "GL_EXT_memory_object_win32", "GL_EXT_semaphore", "GL_EXT_semaphore_win32"}) {
        if (!present.count(name)) {
            missing = name;
            return false;
        }
    }
    return true;
}

template <class F>
static bool loadGLProc(F &function, const char *name) {
    function = reinterpret_cast<F>(SDL_GL_GetProcAddress(name));
    return function != nullptr;
}

struct SharedImage {
    ID3D12Resource *resource {nullptr};
    HANDLE handle {nullptr};
    GLuint memory {0};
    GLuint texture {0};
};

struct GrowBuffer {
    ID3D12Resource *resource {nullptr};
    UINT64 size {0};
    void *mapped {nullptr};
};

struct StaticMeshKey {
    const Mesh *mesh {nullptr};
    int vertexCount {0};
    int faceCount {0};
    uint64_t generation {0};

    bool operator==(const StaticMeshKey &other) const {
        return mesh == other.mesh &&
               vertexCount == other.vertexCount &&
               faceCount == other.faceCount &&
               generation == other.generation;
    }
};

struct StaticMeshKeyHash {
    std::size_t operator()(const StaticMeshKey &key) const noexcept {
        std::size_t h = std::hash<const void *> {}(key.mesh);
        h ^= std::hash<int> {}(key.vertexCount) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int> {}(key.faceCount) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<uint64_t> {}(key.generation) + 0x9e3779b9 + (h << 6) + (h >> 2);
        return h;
    }
};

struct RtShadowConstants {
    glm::mat4 invViewProj {1.0f};
    glm::mat4 viewInv {1.0f};
    uint32_t size[2] {0, 0};
    uint32_t lightCount {0};
    uint32_t frameIndex {0};
    glm::vec4 lightPosRadius[kMaxRtShadowLights] {};
};
static_assert(sizeof(RtShadowConstants) == 208);

struct RtReflectionConstants {
    glm::mat4 invViewProj {1.0f};
    glm::mat4 viewInv {1.0f};
    glm::mat4 prevViewProj {1.0f};
    glm::mat4 prevView {1.0f};
    glm::vec4 cameraPos {0.0f};
    glm::vec4 worldAmbient {0.2f, 0.2f, 0.2f, 0.0f};
    uint32_t size[2] {0, 0};
    uint32_t frameIndex {0};
    uint32_t instanceCount {0};
};
static_assert(sizeof(RtReflectionConstants) == 304);

struct RtInstanceMaterial {
    glm::vec4 baseColor {0.35f, 0.35f, 0.35f, 1.0f};
    glm::vec4 emissive {0.0f};
};
static_assert(sizeof(RtInstanceMaterial) == 32);

struct PendingBlasBuild {
    D3D12_RAYTRACING_GEOMETRY_DESC geomDesc {};
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS inputs {};
    ID3D12Resource *dest {nullptr};
    UINT64 scratchOffset {0};
    UINT64 scratchSize {0};
};

struct RtShadows::Impl {
    HMODULE d3d12Module {nullptr};
    HMODULE dxgiModule {nullptr};

    PFNGLCREATEMEMORYOBJECTSEXT glCreateMemoryObjectsEXT {nullptr};
    PFNGLDELETEMEMORYOBJECTSEXT glDeleteMemoryObjectsEXT {nullptr};
    PFNGLIMPORTMEMORYWIN32HANDLEEXT glImportMemoryWin32HandleEXT {nullptr};
    PFNGLTEXTURESTORAGEMEM2DEXT glTextureStorageMem2DEXT {nullptr};
    PFNGLGENSEMAPHORESEXT glGenSemaphoresEXT {nullptr};
    PFNGLDELETESEMAPHORESEXT glDeleteSemaphoresEXT {nullptr};
    PFNGLIMPORTSEMAPHOREWIN32HANDLEEXT glImportSemaphoreWin32HandleEXT {nullptr};
    PFNGLSEMAPHOREPARAMETERUI64VEXT glSemaphoreParameterui64vEXT {nullptr};
    PFNGLSIGNALSEMAPHOREEXT glSignalSemaphoreEXT {nullptr};
    PFNGLWAITSEMAPHOREEXT glWaitSemaphoreEXT {nullptr};
    PFNGLGETUNSIGNEDBYTEVEXT glGetUnsignedBytevEXT {nullptr};

    ID3D12Device5 *device {nullptr};
    ID3D12CommandQueue *queue {nullptr};
    ID3D12Fence *fence {nullptr};
    HANDLE fenceHandle {nullptr};
    HANDLE fenceEvent {nullptr};
    GLuint glFence {0};
    uint64_t fenceValue {0};
    ID3D12CommandAllocator *allocators[kSlots] {};
    uint64_t slotFence[kSlots] {};
    ID3D12GraphicsCommandList4 *list {nullptr};
    int slot {0};

    ID3D12RootSignature *rootSignature {nullptr};
    ID3D12PipelineState *pso {nullptr};
    ID3D12RootSignature *reflectRootSignature {nullptr};
    ID3D12PipelineState *reflectPso {nullptr};
    ID3D12DescriptorHeap *srvUavHeap {nullptr};
    UINT descriptorIncrement {0};

    // depthIn (R32F), normalIn (RGBA16F), shadowOut (RGBA8), litHistoryIn (RGBA16F), reflectOut (RGBA16F)
    SharedImage images[5];
    GLuint fbInputs {0};
    bool sized {false};

    const void *scene {nullptr};
    bool hasScene {false};

    std::unordered_map<StaticMeshKey, ID3D12Resource *, StaticMeshKeyHash> staticBlasCache;
    std::vector<ID3D12Resource *> pendingReleases[kSlots];
    GrowBuffer cbuffer[kSlots];
    GrowBuffer reflectCbuffer[kSlots];
    GrowBuffer instanceMaterialsBuf[kSlots];
    GrowBuffer instanceBuf[kSlots];
    GrowBuffer tlas[kSlots];
    GrowBuffer scratch[kSlots];
    GrowBuffer dynamicUpload[kSlots];
    std::vector<GrowBuffer> dynamicBlas[kSlots];

    bool createImage(SharedImage &image, DXGI_FORMAT format, GLenum glFormat, const glm::ivec2 &size, bool writable, std::string &error);
    void destroyImages();
    bool waitFence(uint64_t value);
    bool waitIdle() { return waitFence(fenceValue); }
    void releasePending(int slotIndex);
    void clearStaticBlasCache();
    void destroy();
};

static bool createBuffer(ID3D12Device *device,
                         UINT64 size,
                         D3D12_HEAP_TYPE heapType,
                         D3D12_RESOURCE_FLAGS flags,
                         D3D12_RESOURCE_STATES initialState,
                         ID3D12Resource *&outBuffer) {
    D3D12_HEAP_PROPERTIES heap {};
    heap.Type = heapType;
    D3D12_RESOURCE_DESC desc {};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = size;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_UNKNOWN;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags = flags;
    return SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, initialState, nullptr, IID_PPV_ARGS(&outBuffer)));
}

static bool ensureBuffer(ID3D12Device *device,
                         GrowBuffer &buf,
                         UINT64 needed,
                         D3D12_HEAP_TYPE heapType,
                         D3D12_RESOURCE_FLAGS flags,
                         D3D12_RESOURCE_STATES initialState,
                         std::vector<ID3D12Resource *> &pending,
                         bool mapPersistent) {
    if (buf.resource && buf.size >= needed) {
        return true;
    }
    const UINT64 oldSize = buf.size;
    if (buf.resource) {
        if (buf.mapped) {
            buf.resource->Unmap(0, nullptr);
            buf.mapped = nullptr;
        }
        pending.push_back(buf.resource);
        buf.resource = nullptr;
        buf.size = 0;
    }
    const UINT64 newSize = alignUp(std::max<UINT64>(needed, oldSize > 0 ? oldSize * 2 : 256ULL), 256ULL);
    if (!createBuffer(device, newSize, heapType, flags, initialState, buf.resource)) {
        return false;
    }
    if (mapPersistent) {
        if (FAILED(buf.resource->Map(0, nullptr, &buf.mapped))) {
            release(buf.resource);
            return false;
        }
    }
    buf.size = newSize;
    return true;
}

static void releaseGrowBuffer(GrowBuffer &buf) {
    if (buf.resource) {
        if (buf.mapped) {
            buf.resource->Unmap(0, nullptr);
            buf.mapped = nullptr;
        }
        release(buf.resource);
    }
    buf.size = 0;
}

// Returns false on timeout, wait error or device removal.
bool RtShadows::Impl::waitFence(uint64_t value) {
    if (!fence || !fenceEvent) {
        return true;
    }
    if (fence->GetCompletedValue() < value &&
        (FAILED(fence->SetEventOnCompletion(value, fenceEvent)) || WaitForSingleObject(fenceEvent, 5000) != WAIT_OBJECT_0)) {
        return false;
    }
    return !device || SUCCEEDED(device->GetDeviceRemovedReason());
}

void RtShadows::Impl::releasePending(int slotIndex) {
    for (ID3D12Resource *res : pendingReleases[slotIndex]) {
        if (res) {
            res->Release();
        }
    }
    pendingReleases[slotIndex].clear();
}

void RtShadows::Impl::clearStaticBlasCache() {
    for (auto &[key, res] : staticBlasCache) {
        if (res) {
            res->Release();
        }
    }
    staticBlasCache.clear();
}

void RtShadows::Impl::destroyImages() {
    waitIdle();
    if (fbInputs) {
        glDeleteFramebuffers(1, &fbInputs);
        fbInputs = 0;
    }
    for (auto &image : images) {
        if (image.texture) {
            glDeleteTextures(1, &image.texture);
        }
        if (image.memory && glDeleteMemoryObjectsEXT) {
            glDeleteMemoryObjectsEXT(1, &image.memory);
        }
        if (image.handle) {
            CloseHandle(image.handle);
        }
        release(image.resource);
        image = SharedImage();
    }
    sized = false;
}

void RtShadows::Impl::destroy() {
    waitIdle();
    destroyImages();
    clearStaticBlasCache();
    for (int i = 0; i < kSlots; ++i) {
        releasePending(i);
        releaseGrowBuffer(cbuffer[i]);
        releaseGrowBuffer(reflectCbuffer[i]);
        releaseGrowBuffer(instanceMaterialsBuf[i]);
        releaseGrowBuffer(instanceBuf[i]);
        releaseGrowBuffer(tlas[i]);
        releaseGrowBuffer(scratch[i]);
        releaseGrowBuffer(dynamicUpload[i]);
        for (auto &buf : dynamicBlas[i]) {
            releaseGrowBuffer(buf);
        }
        dynamicBlas[i].clear();
    }
    release(srvUavHeap);
    release(reflectPso);
    release(reflectRootSignature);
    release(pso);
    release(rootSignature);
    release(list);
    for (int i = 0; i < kSlots; ++i) {
        release(allocators[i]);
    }
    if (glFence && glDeleteSemaphoresEXT) {
        glDeleteSemaphoresEXT(1, &glFence);
        glFence = 0;
    }
    if (fenceHandle) {
        CloseHandle(fenceHandle);
        fenceHandle = nullptr;
    }
    if (fenceEvent) {
        CloseHandle(fenceEvent);
        fenceEvent = nullptr;
    }
    release(fence);
    release(queue);
    release(device);
    if (dxgiModule) {
        FreeLibrary(dxgiModule);
        dxgiModule = nullptr;
    }
    if (d3d12Module) {
        FreeLibrary(d3d12Module);
        d3d12Module = nullptr;
    }
}

bool RtShadows::Impl::createImage(SharedImage &image, DXGI_FORMAT format, GLenum glFormat, const glm::ivec2 &size, bool writable, std::string &error) {
    D3D12_HEAP_PROPERTIES heap {};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc {};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = size.x;
    desc.Height = size.y;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Flags = writable ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE;
    HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_SHARED, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&image.resource));
    if (FAILED(hr)) {
        error = "a shared D3D12 image was not created (" + hex(hr) + ")";
        return false;
    }
    hr = device->CreateSharedHandle(image.resource, nullptr, GENERIC_ALL, nullptr, &image.handle);
    if (FAILED(hr)) {
        error = "a shared D3D12 image has no handle (" + hex(hr) + ")";
        return false;
    }
    auto allocation = device->GetResourceAllocationInfo(0, 1, &desc);
    glGetError();
    GLint prevTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glCreateMemoryObjectsEXT(1, &image.memory);
    glImportMemoryWin32HandleEXT(image.memory, allocation.SizeInBytes, kGLHandleTypeD3D12Resource, image.handle);
    glGenTextures(1, &image.texture);
    glBindTexture(GL_TEXTURE_2D, image.texture);
    glTextureStorageMem2DEXT(image.texture, 1, glFormat, size.x, size.y, image.memory, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex));
    if (glGetError() != GL_NO_ERROR) {
        error = "OpenGL did not import a shared D3D12 image";
        return false;
    }
    return true;
}

bool RtShadows::start() {
    if (!SDL_GL_GetCurrentContext() || !glGetIntegerv || !glGetStringi) {
        _reason = "no active OpenGL context";
        return false;
    }

    _impl = new Impl();
    auto &d = *_impl;
    auto abortStart = [this](const std::string &reason) {
        _reason = reason;
        _impl->destroy();
        delete _impl;
        _impl = nullptr;
        return false;
    };

    std::string missing;
    if (!hasGLExtensions(missing)) {
        return abortStart("the OpenGL driver lacks " + missing);
    }
    bool loaded = loadGLProc(d.glCreateMemoryObjectsEXT, "glCreateMemoryObjectsEXT") &&
                  loadGLProc(d.glDeleteMemoryObjectsEXT, "glDeleteMemoryObjectsEXT") &&
                  loadGLProc(d.glImportMemoryWin32HandleEXT, "glImportMemoryWin32HandleEXT") &&
                  loadGLProc(d.glTextureStorageMem2DEXT, "glTextureStorageMem2DEXT") &&
                  loadGLProc(d.glGenSemaphoresEXT, "glGenSemaphoresEXT") &&
                  loadGLProc(d.glImportSemaphoreWin32HandleEXT, "glImportSemaphoreWin32HandleEXT") &&
                  loadGLProc(d.glSemaphoreParameterui64vEXT, "glSemaphoreParameterui64vEXT") &&
                  loadGLProc(d.glSignalSemaphoreEXT, "glSignalSemaphoreEXT") &&
                  loadGLProc(d.glWaitSemaphoreEXT, "glWaitSemaphoreEXT") &&
                  loadGLProc(d.glGetUnsignedBytevEXT, "glGetUnsignedBytevEXT");
    loadGLProc(d.glDeleteSemaphoresEXT, "glDeleteSemaphoresEXT");
    if (!loaded) {
        return abortStart("the OpenGL driver does not export the external object functions");
    }

    // System32 only: the game folder is writable and often holds d3d12/dxgi proxy DLLs.
    d.d3d12Module = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    d.dxgiModule = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!d.d3d12Module || !d.dxgiModule) {
        return abortStart("d3d12.dll or dxgi.dll cannot be loaded");
    }
    auto d3d12CreateDevice = reinterpret_cast<PFN_D3D12CreateDevice>(GetProcAddress(d.d3d12Module, "D3D12CreateDevice"));
    auto d3d12SerializeRootSignature = reinterpret_cast<PFN_D3D12SerializeRootSignature>(GetProcAddress(d.d3d12Module, "D3D12SerializeRootSignature"));
    auto createDXGIFactory1 = reinterpret_cast<PFN_CreateDXGIFactory1>(GetProcAddress(d.dxgiModule, "CreateDXGIFactory1"));
    if (!d3d12CreateDevice || !d3d12SerializeRootSignature || !createDXGIFactory1) {
        return abortStart("d3d12.dll or dxgi.dll does not export required entry points");
    }

    LUID luid {};
    glGetError();
    d.glGetUnsignedBytevEXT(kGLDeviceLuid, reinterpret_cast<GLubyte *>(&luid));
    if (glGetError() != GL_NO_ERROR) {
        return abortStart("OpenGL did not report its device LUID");
    }

    IDXGIFactory4 *factory = nullptr;
    IDXGIAdapter *adapter = nullptr;
    if (FAILED(createDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter)))) {
        release(factory);
        return abortStart("the OpenGL adapter was not found through DXGI");
    }
    release(factory);

    HRESULT hr = d3d12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_1, IID_PPV_ARGS(&d.device));
    release(adapter);
    if (FAILED(hr)) {
        return abortStart("the D3D12 12_1 device was not created (" + hex(hr) + ")");
    }

    D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5 {};
    if (FAILED(d.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options5, sizeof(options5))) ||
        options5.RaytracingTier < D3D12_RAYTRACING_TIER_1_1) {
        return abortStart("GPU does not support DXR 1.1 (RaytracingTier 1.1)");
    }

    D3D12_COMMAND_QUEUE_DESC queueDesc {};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    hr = d.device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&d.queue));
    if (FAILED(hr)) {
        return abortStart("the D3D12 queue was not created (" + hex(hr) + ")");
    }
    for (int i = 0; i < kSlots; ++i) {
        if (FAILED(d.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&d.allocators[i])))) {
            return abortStart("the D3D12 command allocator was not created");
        }
    }
    if (FAILED(d.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, d.allocators[0], nullptr, IID_PPV_ARGS(&d.list)))) {
        return abortStart("the D3D12 command list was not created");
    }
    d.list->Close();

    d.fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!d.fenceEvent ||
        FAILED(d.device->CreateFence(0, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(&d.fence))) ||
        FAILED(d.device->CreateSharedHandle(d.fence, nullptr, GENERIC_ALL, nullptr, &d.fenceHandle))) {
        return abortStart("the shared D3D12 fence was not created");
    }
    glGetError();
    d.glGenSemaphoresEXT(1, &d.glFence);
    d.glImportSemaphoreWin32HandleEXT(d.glFence, kGLHandleTypeD3D12Fence, d.fenceHandle);
    if (glGetError() != GL_NO_ERROR) {
        return abortStart("OpenGL did not import the D3D12 fence");
    }

    auto createComputePass = [&](const D3D12_ROOT_SIGNATURE_DESC &rootDesc,
                               const void *bytecode,
                               SIZE_T bytecodeSize,
                               ID3D12RootSignature *&outRootSig,
                               ID3D12PipelineState *&outPso,
                               const char *label) -> bool {
        ID3DBlob *sigBlob = nullptr;
        ID3DBlob *errBlob = nullptr;
        hr = d3d12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob);
        release(errBlob);
        if (FAILED(hr) || !sigBlob) {
            release(sigBlob);
            return abortStart(std::string("the ") + label + " root signature could not be serialized");
        }
        hr = d.device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&outRootSig));
        release(sigBlob);
        if (FAILED(hr)) {
            return abortStart(std::string("the ") + label + " root signature was not created (" + hex(hr) + ")");
        }

        D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc {};
        psoDesc.pRootSignature = outRootSig;
        psoDesc.CS.pShaderBytecode = bytecode;
        psoDesc.CS.BytecodeLength = bytecodeSize;
        hr = d.device->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&outPso));
        if (FAILED(hr)) {
            return abortStart(std::string("the ") + label + " compute PSO was not created (" + hex(hr) + ")");
        }
        return true;
    };

    // Shadows root signature: b0 CBV, t0 TLAS SRV, descriptor table (t1..t2 SRVs, u0 UAV).
    D3D12_DESCRIPTOR_RANGE shadowRanges[2] {};
    shadowRanges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    shadowRanges[0].NumDescriptors = 2;
    shadowRanges[0].BaseShaderRegister = 1;
    shadowRanges[0].RegisterSpace = 0;
    shadowRanges[0].OffsetInDescriptorsFromTableStart = 0;

    shadowRanges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
    shadowRanges[1].NumDescriptors = 1;
    shadowRanges[1].BaseShaderRegister = 0;
    shadowRanges[1].RegisterSpace = 0;
    shadowRanges[1].OffsetInDescriptorsFromTableStart = 2;

    D3D12_ROOT_PARAMETER shadowParams[3] {};
    shadowParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    shadowParams[0].Descriptor.ShaderRegister = 0;
    shadowParams[0].Descriptor.RegisterSpace = 0;
    shadowParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    shadowParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    shadowParams[1].Descriptor.ShaderRegister = 0;
    shadowParams[1].Descriptor.RegisterSpace = 0;
    shadowParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    shadowParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    shadowParams[2].DescriptorTable.NumDescriptorRanges = 2;
    shadowParams[2].DescriptorTable.pDescriptorRanges = shadowRanges;
    shadowParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC shadowRootDesc {};
    shadowRootDesc.NumParameters = 3;
    shadowRootDesc.pParameters = shadowParams;
    shadowRootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

    if (!createComputePass(shadowRootDesc, kRtShadowsCSBytecode, sizeof(kRtShadowsCSBytecode), d.rootSignature, d.pso, "RT shadows")) {
        return false;
    }

    // Reflections root signature: b0 CBV, t0 TLAS SRV, t4 materials SRV, table (t1..t2, t3 SRVs, u1 UAV).
    D3D12_DESCRIPTOR_RANGE reflectRanges[3] {};
    reflectRanges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    reflectRanges[0].NumDescriptors = 2;
    reflectRanges[0].BaseShaderRegister = 1;
    reflectRanges[0].RegisterSpace = 0;
    reflectRanges[0].OffsetInDescriptorsFromTableStart = 0;

    reflectRanges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    reflectRanges[1].NumDescriptors = 1;
    reflectRanges[1].BaseShaderRegister = 3;
    reflectRanges[1].RegisterSpace = 0;
    reflectRanges[1].OffsetInDescriptorsFromTableStart = 3;

    reflectRanges[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
    reflectRanges[2].NumDescriptors = 1;
    reflectRanges[2].BaseShaderRegister = 1;
    reflectRanges[2].RegisterSpace = 0;
    reflectRanges[2].OffsetInDescriptorsFromTableStart = 4;

    D3D12_ROOT_PARAMETER reflectParams[4] {};
    reflectParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    reflectParams[0].Descriptor.ShaderRegister = 0;
    reflectParams[0].Descriptor.RegisterSpace = 0;
    reflectParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    reflectParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    reflectParams[1].Descriptor.ShaderRegister = 0;
    reflectParams[1].Descriptor.RegisterSpace = 0;
    reflectParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    reflectParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    reflectParams[2].Descriptor.ShaderRegister = 4;
    reflectParams[2].Descriptor.RegisterSpace = 0;
    reflectParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    reflectParams[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    reflectParams[3].DescriptorTable.NumDescriptorRanges = 3;
    reflectParams[3].DescriptorTable.pDescriptorRanges = reflectRanges;
    reflectParams[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC reflectRootDesc {};
    reflectRootDesc.NumParameters = 4;
    reflectRootDesc.pParameters = reflectParams;
    reflectRootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

    if (!createComputePass(reflectRootDesc, kRtReflectionsCSBytecode, sizeof(kRtReflectionsCSBytecode), d.reflectRootSignature, d.reflectPso, "RT reflections")) {
        return false;
    }

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc {};
    heapDesc.NumDescriptors = 5;
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    hr = d.device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&d.srvUavHeap));
    if (FAILED(hr)) {
        return abortStart("the RT shadows descriptor heap was not created (" + hex(hr) + ")");
    }
    d.descriptorIncrement = d.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    info("RT shadows: D3D12 DXR 1.1 bridge ready");
    return true;
}

bool RtShadows::ensureSize(const glm::ivec2 &size) {
    if (size.x <= 0 || size.y <= 0 || !_impl) {
        return false;
    }
    auto &d = *_impl;
    if (d.sized && _size == size) {
        return true;
    }
    d.destroyImages();

    std::string error;
    bool ok = d.createImage(d.images[0], DXGI_FORMAT_R32_FLOAT, GL_R32F, size, false, error) &&
              d.createImage(d.images[1], DXGI_FORMAT_R16G16B16A16_FLOAT, GL_RGBA16F, size, false, error) &&
              d.createImage(d.images[2], DXGI_FORMAT_R8G8B8A8_UNORM, GL_RGBA8, size, true, error) &&
              d.createImage(d.images[3], DXGI_FORMAT_R16G16B16A16_FLOAT, GL_RGBA16F, size, false, error) &&
              d.createImage(d.images[4], DXGI_FORMAT_R16G16B16A16_FLOAT, GL_RGBA16F, size, true, error);
    if (ok) {
        GLint prevDrawFbo = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFbo);
        glGenFramebuffers(1, &d.fbInputs);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d.fbInputs);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, d.images[0].texture, 0);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, d.images[1].texture, 0);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT2, GL_TEXTURE_2D, d.images[3].texture, 0);
        ok = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFbo));
        if (!ok) {
            error = "the shared RT shadow input images cannot be drawn to";
        }
    }
    if (!ok) {
        d.destroyImages();
        fail(error);
        return false;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle = d.srvUavHeap->GetCPUDescriptorHandleForHeapStart();

    auto createSrv2D = [&](ID3D12Resource *res, DXGI_FORMAT format) {
        D3D12_SHADER_RESOURCE_VIEW_DESC srv {};
        srv.Format = format;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Texture2D.MipLevels = 1;
        d.device->CreateShaderResourceView(res, &srv, cpuHandle);
        cpuHandle.ptr += d.descriptorIncrement;
    };
    auto createUav2D = [&](ID3D12Resource *res, DXGI_FORMAT format) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC uav {};
        uav.Format = format;
        uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
        d.device->CreateUnorderedAccessView(res, nullptr, &uav, cpuHandle);
        cpuHandle.ptr += d.descriptorIncrement;
    };

    createSrv2D(d.images[0].resource, DXGI_FORMAT_R32_FLOAT);
    createSrv2D(d.images[1].resource, DXGI_FORMAT_R16G16B16A16_FLOAT);
    createUav2D(d.images[2].resource, DXGI_FORMAT_R8G8B8A8_UNORM);
    createSrv2D(d.images[3].resource, DXGI_FORMAT_R16G16B16A16_FLOAT);
    createUav2D(d.images[4].resource, DXGI_FORMAT_R16G16B16A16_FLOAT);

    d.sized = true;
    _size = size;
    return true;
}

bool RtShadows::beginFrame(const void *scene, const glm::ivec2 &size) {
    _frame = false;
    if (!available() || !ensureSize(size)) {
        return false;
    }
    auto &d = *_impl;
    if (d.hasScene && scene != d.scene) {
        if (!d.waitIdle()) {
            fail("the D3D12 fence wait timed out or the device was removed");
            return false;
        }
        d.clearStaticBlasCache();
    }
    d.scene = scene;
    d.hasScene = true;
    _frame = true;
    return true;
}

void RtShadows::invalidateScene() {
    if (_impl) {
        // No scene matches a null key, so beginFrame waits for the GPU and clears the static BLAS cache.
        _impl->scene = nullptr;
    }
}

void RtShadows::bindInputs(bool includeLitHistory) {
    if (!_impl || !_frame || _failed) {
        return;
    }
    auto &d = *_impl;
    const GLenum targets[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d.fbInputs);
    glDrawBuffers(includeLitHistory ? 3 : 2, targets);
}

RtEvaluateResult RtShadows::evaluateFrame(const glm::mat4 &viewInv,
                                          const glm::mat4 &viewProjInv,
                                          uint32_t frameIndex,
                                          const std::vector<RtSelectedLight> &lights,
                                          const std::vector<RtStaticMeshRef> &staticMeshes,
                                          const std::vector<RtDynamicMeshData> &dynamicMeshes,
                                          const RtReflectionParams &reflections) {
    const bool runShadows = !lights.empty();
    const bool runReflections = reflections.enabled;
    if (!_impl || !_frame || _failed || (!runShadows && !runReflections)) {
        return {};
    }
    auto &d = *_impl;
    if (!d.sized || _size.x <= 0 || _size.y <= 0) {
        return {};
    }

    std::vector<const RtStaticMeshRef *> validStatic;
    validStatic.reserve(staticMeshes.size());
    for (const auto &ref : staticMeshes) {
        if (ref.mesh && !ref.mesh->vertices().empty() && !ref.mesh->faces().empty()) {
            validStatic.push_back(&ref);
        }
    }

    std::vector<const RtDynamicMeshData *> validDynamic;
    validDynamic.reserve(dynamicMeshes.size());
    for (const auto &dyn : dynamicMeshes) {
        if (!dyn.positions.empty() && dyn.indices.size() >= 3 && (dyn.indices.size() % 3) == 0) {
            validDynamic.push_back(&dyn);
        }
    }

    if (validStatic.empty() && validDynamic.empty()) {
        return {};
    }

    const int slot = d.slot++ % kSlots;
    if (!d.waitFence(d.slotFence[slot])) {
        fail("the D3D12 fence wait timed out or the device was removed");
        return {};
    }
    d.releasePending(slot);

    if (d.staticBlasCache.size() > kMaxStaticBlasCache) {
        if (!d.waitIdle()) {
            fail("the D3D12 fence wait timed out or the device was removed");
            return {};
        }
        d.clearStaticBlasCache();
    }

    std::vector<PendingBlasBuild> pendingBuilds;
    std::vector<D3D12_RAYTRACING_INSTANCE_DESC> instances;
    std::vector<RtInstanceMaterial> instanceMaterials;
    const std::size_t maxInstances = validStatic.size() + validDynamic.size();
    instances.reserve(maxInstances);
    instanceMaterials.reserve(maxInstances);
    UINT64 blasScratchTotal = 0;

    auto appendInstance = [&instances, &instanceMaterials](const glm::mat4 &transform,
                                                           D3D12_GPU_VIRTUAL_ADDRESS blasAddress,
                                                           const glm::vec3 &baseColor,
                                                           const glm::vec3 &emissive) {
        D3D12_RAYTRACING_INSTANCE_DESC desc {};
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                desc.Transform[r][c] = transform[c][r];
            }
        }
        desc.InstanceID = static_cast<UINT>(instances.size()) & 0xFFFFFFu;
        desc.InstanceMask = 0xFF;
        desc.Flags = D3D12_RAYTRACING_INSTANCE_FLAG_NONE;
        desc.AccelerationStructure = blasAddress;
        instances.push_back(desc);
        instanceMaterials.push_back(RtInstanceMaterial {glm::vec4(baseColor, 1.0f), glm::vec4(emissive, 0.0f)});
    };

    for (const RtStaticMeshRef *ref : validStatic) {
        const auto &verts = ref->mesh->vertices();
        const auto &faces = ref->mesh->faces();
        const StaticMeshKey key {ref->mesh, static_cast<int>(verts.size()), static_cast<int>(faces.size()), ref->mesh->generation()};

        auto it = d.staticBlasCache.find(key);
        if (it == d.staticBlasCache.end()) {
            const UINT64 vertsBytes = static_cast<UINT64>(verts.size()) * sizeof(glm::vec3);
            const UINT64 indexOffset = alignUp(vertsBytes, 4ULL);
            const UINT64 indicesBytes = static_cast<UINT64>(faces.size()) * 3ULL * sizeof(uint16_t);
            const UINT64 uploadBytes = alignUp(indexOffset + indicesBytes, 256ULL);

            ID3D12Resource *uploadBuf = nullptr;
            if (!createBuffer(d.device, uploadBytes, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ, uploadBuf)) {
                fail("failed to allocate static RT mesh upload buffer");
                return {};
            }
            d.pendingReleases[slot].push_back(uploadBuf);

            void *mapped = nullptr;
            if (FAILED(uploadBuf->Map(0, nullptr, &mapped))) {
                fail("failed to map static RT mesh upload buffer");
                return {};
            }
            auto *dstPos = static_cast<glm::vec3 *>(mapped);
            for (const auto &v : verts) {
                *dstPos++ = v.position;
            }
            auto *dstIdx = reinterpret_cast<uint16_t *>(static_cast<uint8_t *>(mapped) + indexOffset);
            for (const auto &f : faces) {
                *dstIdx++ = f.vertices[0];
                *dstIdx++ = f.vertices[1];
                *dstIdx++ = f.vertices[2];
            }
            uploadBuf->Unmap(0, nullptr);

            PendingBlasBuild build {};
            build.geomDesc.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
            build.geomDesc.Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
            build.geomDesc.Triangles.IndexFormat = DXGI_FORMAT_R16_UINT;
            build.geomDesc.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
            build.geomDesc.Triangles.IndexCount = static_cast<UINT>(faces.size() * 3);
            build.geomDesc.Triangles.VertexCount = static_cast<UINT>(verts.size());
            build.geomDesc.Triangles.IndexBuffer = uploadBuf->GetGPUVirtualAddress() + indexOffset;
            build.geomDesc.Triangles.VertexBuffer.StartAddress = uploadBuf->GetGPUVirtualAddress();
            build.geomDesc.Triangles.VertexBuffer.StrideInBytes = sizeof(glm::vec3);

            build.inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
            build.inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
            build.inputs.NumDescs = 1;
            build.inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
            build.inputs.pGeometryDescs = &build.geomDesc;

            D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO prebuild {};
            d.device->GetRaytracingAccelerationStructurePrebuildInfo(&build.inputs, &prebuild);

            const UINT64 blasSize = alignUp(std::max<UINT64>(prebuild.ResultDataMaxSizeInBytes, 256ULL), 256ULL);
            ID3D12Resource *blasRes = nullptr;
            if (!createBuffer(d.device, blasSize, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, blasRes)) {
                fail("failed to allocate static RT BLAS");
                return {};
            }

            build.dest = blasRes;
            build.scratchOffset = blasScratchTotal;
            build.scratchSize = alignUp(std::max<UINT64>(prebuild.ScratchDataSizeInBytes, 256ULL), 256ULL);
            blasScratchTotal += build.scratchSize;

            it = d.staticBlasCache.emplace(key, blasRes).first;
            pendingBuilds.push_back(build);
        }

        appendInstance(ref->transform, it->second->GetGPUVirtualAddress(), ref->baseColor, ref->emissive);
    }

    if (!validDynamic.empty()) {
        UINT64 totalDynUpload = 0;
        for (const RtDynamicMeshData *dyn : validDynamic) {
            totalDynUpload += alignUp(static_cast<UINT64>(dyn->positions.size()) * sizeof(glm::vec3), 16ULL);
            totalDynUpload += alignUp(static_cast<UINT64>(dyn->indices.size()) * sizeof(uint16_t), 16ULL);
        }
        if (!ensureBuffer(d.device, d.dynamicUpload[slot], totalDynUpload, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ, d.pendingReleases[slot], true)) {
            fail("failed to allocate dynamic RT mesh upload buffer");
            return {};
        }
        if (d.dynamicBlas[slot].size() < validDynamic.size()) {
            d.dynamicBlas[slot].resize(validDynamic.size());
        }

        UINT64 dynOffset = 0;
        auto *uploadBase = static_cast<uint8_t *>(d.dynamicUpload[slot].mapped);
        const D3D12_GPU_VIRTUAL_ADDRESS uploadGpuBase = d.dynamicUpload[slot].resource->GetGPUVirtualAddress();

        for (std::size_t i = 0; i < validDynamic.size(); ++i) {
            const RtDynamicMeshData *dyn = validDynamic[i];
            const UINT64 vertsBytes = static_cast<UINT64>(dyn->positions.size()) * sizeof(glm::vec3);
            const UINT64 indicesBytes = static_cast<UINT64>(dyn->indices.size()) * sizeof(uint16_t);

            const UINT64 vertsOffset = dynOffset;
            std::memcpy(uploadBase + vertsOffset, dyn->positions.data(), vertsBytes);
            dynOffset += alignUp(vertsBytes, 16ULL);

            const UINT64 indicesOffset = dynOffset;
            std::memcpy(uploadBase + indicesOffset, dyn->indices.data(), indicesBytes);
            dynOffset += alignUp(indicesBytes, 16ULL);

            PendingBlasBuild build {};
            build.geomDesc.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
            build.geomDesc.Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
            build.geomDesc.Triangles.IndexFormat = DXGI_FORMAT_R16_UINT;
            build.geomDesc.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
            build.geomDesc.Triangles.IndexCount = static_cast<UINT>(dyn->indices.size());
            build.geomDesc.Triangles.VertexCount = static_cast<UINT>(dyn->positions.size());
            build.geomDesc.Triangles.IndexBuffer = uploadGpuBase + indicesOffset;
            build.geomDesc.Triangles.VertexBuffer.StartAddress = uploadGpuBase + vertsOffset;
            build.geomDesc.Triangles.VertexBuffer.StrideInBytes = sizeof(glm::vec3);

            build.inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
            build.inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;
            build.inputs.NumDescs = 1;
            build.inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
            build.inputs.pGeometryDescs = &build.geomDesc;

            D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO prebuild {};
            d.device->GetRaytracingAccelerationStructurePrebuildInfo(&build.inputs, &prebuild);

            const UINT64 blasSize = alignUp(std::max<UINT64>(prebuild.ResultDataMaxSizeInBytes, 256ULL), 256ULL);
            if (!ensureBuffer(d.device, d.dynamicBlas[slot][i], blasSize, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, d.pendingReleases[slot], false)) {
                fail("failed to allocate dynamic RT BLAS");
                return {};
            }

            build.dest = d.dynamicBlas[slot][i].resource;
            build.scratchOffset = blasScratchTotal;
            build.scratchSize = alignUp(std::max<UINT64>(prebuild.ScratchDataSizeInBytes, 256ULL), 256ULL);
            blasScratchTotal += build.scratchSize;

            pendingBuilds.push_back(build);
            appendInstance(dyn->transform, d.dynamicBlas[slot][i].resource->GetGPUVirtualAddress(), dyn->baseColor, dyn->emissive);
        }
    }

    const UINT64 instanceBytes = static_cast<UINT64>(instances.size()) * sizeof(D3D12_RAYTRACING_INSTANCE_DESC);
    if (!ensureBuffer(d.device, d.instanceBuf[slot], instanceBytes, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ, d.pendingReleases[slot], true)) {
        fail("failed to allocate RT instance buffer");
        return {};
    }
    std::memcpy(d.instanceBuf[slot].mapped, instances.data(), instanceBytes);

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS tlasInputs {};
    tlasInputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    tlasInputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    tlasInputs.NumDescs = static_cast<UINT>(instances.size());
    tlasInputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    tlasInputs.InstanceDescs = d.instanceBuf[slot].resource->GetGPUVirtualAddress();

    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO tlasPrebuild {};
    d.device->GetRaytracingAccelerationStructurePrebuildInfo(&tlasInputs, &tlasPrebuild);

    const UINT64 tlasSize = alignUp(std::max<UINT64>(tlasPrebuild.ResultDataMaxSizeInBytes, 256ULL), 256ULL);
    if (!ensureBuffer(d.device, d.tlas[slot], tlasSize, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, d.pendingReleases[slot], false)) {
        fail("failed to allocate RT TLAS");
        return {};
    }

    const UINT64 tlasScratchSize = alignUp(std::max<UINT64>(tlasPrebuild.ScratchDataSizeInBytes, 256ULL), 256ULL);
    const UINT64 neededScratch = std::max<UINT64>({blasScratchTotal, tlasScratchSize, 256ULL});
    if (!ensureBuffer(d.device, d.scratch[slot], neededScratch, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, d.pendingReleases[slot], false)) {
        fail("failed to allocate RT scratch buffer");
        return {};
    }

    if (runShadows) {
        if (!ensureBuffer(d.device, d.cbuffer[slot], 256ULL, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ, d.pendingReleases[slot], true)) {
            fail("failed to allocate RT constant buffer");
            return {};
        }

        RtShadowConstants constants {};
        constants.invViewProj = viewProjInv;
        constants.viewInv = viewInv;
        constants.size[0] = static_cast<uint32_t>(_size.x);
        constants.size[1] = static_cast<uint32_t>(_size.y);
        constants.lightCount = static_cast<uint32_t>(std::min<std::size_t>(lights.size(), kMaxRtShadowLights));
        constants.frameIndex = frameIndex;
        for (uint32_t i = 0; i < constants.lightCount; ++i) {
            constants.lightPosRadius[i] = glm::vec4(lights[i].position, lights[i].radius);
        }
        std::memcpy(d.cbuffer[slot].mapped, &constants, sizeof(constants));
    }

    if (runReflections) {
        const UINT64 matBytes = static_cast<UINT64>(instanceMaterials.size()) * sizeof(RtInstanceMaterial);
        if (!ensureBuffer(d.device, d.instanceMaterialsBuf[slot], matBytes, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ, d.pendingReleases[slot], true)) {
            fail("failed to allocate RT instance materials buffer");
            return {};
        }
        std::memcpy(d.instanceMaterialsBuf[slot].mapped, instanceMaterials.data(), matBytes);

        const UINT64 reflectCbSize = alignUp(sizeof(RtReflectionConstants), 256ULL);
        if (!ensureBuffer(d.device, d.reflectCbuffer[slot], reflectCbSize, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ, d.pendingReleases[slot], true)) {
            fail("failed to allocate RT reflection constant buffer");
            return {};
        }

        RtReflectionConstants rConstants {};
        rConstants.invViewProj = viewProjInv;
        rConstants.viewInv = viewInv;
        rConstants.prevViewProj = reflections.prevViewProj;
        rConstants.prevView = reflections.prevView;
        rConstants.cameraPos = glm::vec4(reflections.cameraPos, 0.55f);
        rConstants.worldAmbient = glm::vec4(reflections.worldAmbient, reflections.hasLitHistory ? 1.0f : 0.0f);
        rConstants.size[0] = static_cast<uint32_t>(_size.x);
        rConstants.size[1] = static_cast<uint32_t>(_size.y);
        rConstants.frameIndex = frameIndex;
        rConstants.instanceCount = static_cast<uint32_t>(instanceMaterials.size());
        std::memcpy(d.reflectCbuffer[slot].mapped, &rConstants, sizeof(rConstants));
    }

    if (FAILED(d.allocators[slot]->Reset()) || FAILED(d.list->Reset(d.allocators[slot], nullptr))) {
        fail("the D3D12 command list cannot be reset");
        return {};
    }

    auto transition = [](ID3D12Resource *resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
        D3D12_RESOURCE_BARRIER barrier {};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = resource;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = before;
        barrier.Transition.StateAfter = after;
        return barrier;
    };

    D3D12_RESOURCE_BARRIER enterBarriers[5] {};
    D3D12_RESOURCE_BARRIER exitBarriers[5] {};
    UINT barrierCount = 0;
    auto pushImageTransition = [&](int idx, D3D12_RESOURCE_STATES activeState) {
        enterBarriers[barrierCount] = transition(d.images[idx].resource, D3D12_RESOURCE_STATE_COMMON, activeState);
        exitBarriers[barrierCount] = transition(d.images[idx].resource, activeState, D3D12_RESOURCE_STATE_COMMON);
        ++barrierCount;
    };
    pushImageTransition(0, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    pushImageTransition(1, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    if (runShadows) {
        pushImageTransition(2, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    }
    if (runReflections) {
        pushImageTransition(3, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        pushImageTransition(4, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    }
    d.list->ResourceBarrier(barrierCount, enterBarriers);

    const D3D12_GPU_VIRTUAL_ADDRESS scratchGpuBase = d.scratch[slot].resource->GetGPUVirtualAddress();
    for (auto &b : pendingBuilds) {
        b.inputs.pGeometryDescs = &b.geomDesc;
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC buildDesc {};
        buildDesc.DestAccelerationStructureData = b.dest->GetGPUVirtualAddress();
        buildDesc.Inputs = b.inputs;
        buildDesc.ScratchAccelerationStructureData = scratchGpuBase + b.scratchOffset;
        d.list->BuildRaytracingAccelerationStructure(&buildDesc, 0, nullptr);
    }

    D3D12_RESOURCE_BARRIER uavBarrier {};
    uavBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    uavBarrier.UAV.pResource = nullptr;
    if (!pendingBuilds.empty()) {
        d.list->ResourceBarrier(1, &uavBarrier);
    }

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC tlasDesc {};
    tlasDesc.DestAccelerationStructureData = d.tlas[slot].resource->GetGPUVirtualAddress();
    tlasDesc.Inputs = tlasInputs;
    tlasDesc.ScratchAccelerationStructureData = scratchGpuBase;
    d.list->BuildRaytracingAccelerationStructure(&tlasDesc, 0, nullptr);
    d.list->ResourceBarrier(1, &uavBarrier);

    ID3D12DescriptorHeap *heaps[] = {d.srvUavHeap};
    d.list->SetDescriptorHeaps(1, heaps);
    const UINT groupsX = (static_cast<UINT>(_size.x) + 7u) / 8u;
    const UINT groupsY = (static_cast<UINT>(_size.y) + 7u) / 8u;

    if (runShadows) {
        d.list->SetComputeRootSignature(d.rootSignature);
        d.list->SetPipelineState(d.pso);
        d.list->SetComputeRootConstantBufferView(0, d.cbuffer[slot].resource->GetGPUVirtualAddress());
        d.list->SetComputeRootShaderResourceView(1, d.tlas[slot].resource->GetGPUVirtualAddress());
        d.list->SetComputeRootDescriptorTable(2, d.srvUavHeap->GetGPUDescriptorHandleForHeapStart());
        d.list->Dispatch(groupsX, groupsY, 1u);
    }

    if (runReflections) {
        d.list->SetComputeRootSignature(d.reflectRootSignature);
        d.list->SetPipelineState(d.reflectPso);
        d.list->SetComputeRootConstantBufferView(0, d.reflectCbuffer[slot].resource->GetGPUVirtualAddress());
        d.list->SetComputeRootShaderResourceView(1, d.tlas[slot].resource->GetGPUVirtualAddress());
        d.list->SetComputeRootShaderResourceView(2, d.instanceMaterialsBuf[slot].resource->GetGPUVirtualAddress());
        d.list->SetComputeRootDescriptorTable(3, d.srvUavHeap->GetGPUDescriptorHandleForHeapStart());
        d.list->Dispatch(groupsX, groupsY, 1u);
    }

    d.list->ResourceBarrier(barrierCount, exitBarriers);

    if (FAILED(d.list->Close())) {
        fail("the D3D12 command list failed to close");
        return {};
    }

    const uint64_t glDone = ++d.fenceValue;
    d.glSemaphoreParameterui64vEXT(d.glFence, kGLD3D12FenceValue, &glDone);
    d.glSignalSemaphoreEXT(d.glFence, 0, nullptr, 0, nullptr, nullptr);
    glFlush();
    if (FAILED(d.queue->Wait(d.fence, glDone))) {
        fail("the D3D12 queue cannot wait for OpenGL");
        return {};
    }

    ID3D12CommandList *lists[] = {d.list};
    d.queue->ExecuteCommandLists(1, lists);
    const uint64_t d3dDone = ++d.fenceValue;
    // On failure GL must not wait for d3dDone: nothing would ever signal it.
    if (FAILED(d.queue->Signal(d.fence, d3dDone))) {
        fail("the D3D12 queue cannot signal OpenGL");
        return {};
    }
    d.slotFence[slot] = d3dDone;

    d.glSemaphoreParameterui64vEXT(d.glFence, kGLD3D12FenceValue, &d3dDone);
    d.glWaitSemaphoreEXT(d.glFence, 0, nullptr, 0, nullptr, nullptr);
    return RtEvaluateResult {runShadows, runReflections};
}

bool RtShadows::evaluate(const glm::mat4 &viewInv,
                         const glm::mat4 &viewProjInv,
                         uint32_t frameIndex,
                         const std::vector<RtSelectedLight> &lights,
                         const std::vector<RtStaticMeshRef> &staticMeshes,
                         const std::vector<RtDynamicMeshData> &dynamicMeshes) {
    return evaluateFrame(viewInv, viewProjInv, frameIndex, lights, staticMeshes, dynamicMeshes, RtReflectionParams {}).shadowsTraced;
}

uint32_t RtShadows::shadowTextureGL() const {
    return (_impl && !_failed) ? _impl->images[2].texture : 0;
}

uint32_t RtShadows::reflectionTextureGL() const {
    return (_impl && !_failed) ? _impl->images[4].texture : 0;
}

#endif // _WIN32

} // namespace graphics

} // namespace reone
