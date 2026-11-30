/*
 * Copyright (c) 2025 The reone project contributors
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

#include "reone/graphics/dlaa.h"

#include "reone/graphics/jitter.h"
#include "reone/system/logutil.h"

#ifdef REONE_STREAMLINE

#include <cfloat>
#include <cstdio>
#include <set>

#include "SDL3/SDL_timer.h"
#include "SDL3/SDL_video.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d12.h>
#include <dxgi1_4.h>

#include <sl.h>
#include <sl_consts.h>
#include <sl_dlss.h>
#include <sl_security.h>

#endif

namespace reone {

namespace graphics {

Dlaa &Dlaa::instance() {
    // Never destroyed: the runtime and the D3D12 device are left to the process exit, which is
    // safer than tearing them down after the GL context is gone.
    static Dlaa *instance = new Dlaa();
    return *instance;
}

void Dlaa::fail(const std::string &message) {
    if (_failed) {
        return;
    }
    _failed = true;
    _reason = message;
    warn("DLAA is off: " + message);
}

bool Dlaa::available() {
    if (!_started) {
        _started = true;
        if (!start()) {
            if (_reason.empty()) {
                _reason = "DLAA could not start";
            }
            if (!_failed) {
                _failed = true;
                warn("DLAA is off: " + _reason);
            }
        }
    }
    return !_failed;
}

#ifndef REONE_STREAMLINE

struct Dlaa::Impl {};

bool Dlaa::start() {
    _reason = "this build has no NVIDIA Streamline support";
    _failed = true; // nothing to log: the build simply lacks the bridge
    return false;
}

bool Dlaa::ensureSize(const glm::ivec2 &) { return false; }
bool Dlaa::beginFrame(const void *, const glm::ivec2 &, const glm::mat4 &, const glm::mat4 &, float, float, glm::vec2 &) { return false; }
void Dlaa::bindInputs() {}
bool Dlaa::evaluate() { return false; }
void Dlaa::resolve() {}

#else

// GL_EXT_memory_object(_win32) and GL_EXT_semaphore(_win32) are not in the engine's GL 4.0 loader.
constexpr GLenum kGLHandleTypeD3D12Resource = 0x958A;
constexpr GLenum kGLHandleTypeD3D12Fence = 0x9594;
constexpr GLenum kGLD3D12FenceValue = 0x9595;
constexpr GLenum kGLDeviceLuid = 0x9599;

using PFNGLCREATEMEMORYOBJECTSEXT = void(APIENTRY *)(GLsizei, GLuint *);
using PFNGLDELETEMEMORYOBJECTSEXT = void(APIENTRY *)(GLsizei, const GLuint *);
using PFNGLIMPORTMEMORYWIN32HANDLEEXT = void(APIENTRY *)(GLuint, GLuint64, GLenum, void *);
using PFNGLTEXTURESTORAGEMEM2DEXT = void(APIENTRY *)(GLuint, GLsizei, GLenum, GLsizei, GLsizei, GLuint, GLuint64);
using PFNGLGENSEMAPHORESEXT = void(APIENTRY *)(GLsizei, GLuint *);
using PFNGLIMPORTSEMAPHOREWIN32HANDLEEXT = void(APIENTRY *)(GLuint, GLenum, void *);
using PFNGLSEMAPHOREPARAMETERUI64VEXT = void(APIENTRY *)(GLuint, GLenum, const GLuint64 *);
using PFNGLSIGNALSEMAPHOREEXT = void(APIENTRY *)(GLuint, GLuint, const GLuint *, GLuint, const GLuint *, const GLenum *);
using PFNGLWAITSEMAPHOREEXT = void(APIENTRY *)(GLuint, GLuint, const GLuint *, GLuint, const GLuint *, const GLenum *);
using PFNGLGETUNSIGNEDBYTEVEXT = void(APIENTRY *)(GLenum, GLubyte *);

static constexpr int kSlots = 3;
static constexpr sl::Feature kFeature = sl::kFeatureDLSS;
// shortcut: one viewport, the world.
static const sl::ViewportHandle kViewport(0u);

template <class T>
static void release(T *&com) {
    if (com) {
        com->Release();
        com = nullptr;
    }
}

/** A D3D12 texture shared with GL: the GL name aliases the same memory. */
struct SharedImage {
    ID3D12Resource *resource {nullptr};
    HANDLE handle {nullptr};
    GLuint memory {0};
    GLuint texture {0};
};

struct Dlaa::Impl {
    HMODULE module {nullptr};
    PFun_slInit *slInit {nullptr};
    PFun_slShutdown *slShutdown {nullptr};
    PFun_slIsFeatureSupported *slIsFeatureSupported {nullptr};
    PFun_slGetFeatureFunction *slGetFeatureFunction {nullptr};
    PFun_slSetD3DDevice *slSetD3DDevice {nullptr};
    PFun_slUpgradeInterface *slUpgradeInterface {nullptr};
    PFun_slGetNewFrameToken *slGetNewFrameToken {nullptr};
    PFun_slSetConstants *slSetConstants {nullptr};
    PFun_slSetTagForFrame *slSetTagForFrame {nullptr};
    PFun_slEvaluateFeature *slEvaluateFeature {nullptr};
    PFun_slFreeResources *slFreeResources {nullptr};
    PFun_slDLSSSetOptions *slDLSSSetOptions {nullptr};

    PFNGLCREATEMEMORYOBJECTSEXT glCreateMemoryObjectsEXT {nullptr};
    PFNGLDELETEMEMORYOBJECTSEXT glDeleteMemoryObjectsEXT {nullptr};
    PFNGLIMPORTMEMORYWIN32HANDLEEXT glImportMemoryWin32HandleEXT {nullptr};
    PFNGLTEXTURESTORAGEMEM2DEXT glTextureStorageMem2DEXT {nullptr};
    PFNGLGENSEMAPHORESEXT glGenSemaphoresEXT {nullptr};
    PFNGLIMPORTSEMAPHOREWIN32HANDLEEXT glImportSemaphoreWin32HandleEXT {nullptr};
    PFNGLSEMAPHOREPARAMETERUI64VEXT glSemaphoreParameterui64vEXT {nullptr};
    PFNGLSIGNALSEMAPHOREEXT glSignalSemaphoreEXT {nullptr};
    PFNGLWAITSEMAPHOREEXT glWaitSemaphoreEXT {nullptr};
    PFNGLGETUNSIGNEDBYTEVEXT glGetUnsignedBytevEXT {nullptr};

    ID3D12Device *device {nullptr};
    ID3D12CommandQueue *queue {nullptr};
    ID3D12Fence *fence {nullptr};
    HANDLE fenceHandle {nullptr};
    HANDLE fenceEvent {nullptr};
    GLuint glFence {0};
    uint64_t fenceValue {0};
    ID3D12CommandAllocator *allocators[kSlots] {};
    uint64_t slotFence[kSlots] {};
    ID3D12GraphicsCommandList *list {nullptr};
    int slot {0};

    // colour in (RGBA16F), depth (R32F), motion vectors (RG16F), colour out (RGBA16F)
    SharedImage images[4];
    GLuint fbInputs {0};
    GLuint fbOutput {0};
    bool sized {false};

    // The camera of the frame being drawn and of the one before, jitter free.
    const void *scene {nullptr};
    glm::mat4 view {1.0f};
    glm::mat4 projection {1.0f};
    glm::mat4 prevViewProjection {1.0f};
    float zNear {0.1f};
    float zFar {100.0f};
    glm::vec2 jitter {0.0f};
    glm::vec3 lastPosition {0.0f};
    glm::vec3 lastForward {0.0f, 0.0f, -1.0f};
    uint32_t frameIndex {0};
    uint64_t lastFrameTicks {0};
    bool reset {true};

    bool createImage(SharedImage &image, DXGI_FORMAT format, GLenum glFormat, const glm::ivec2 &size, bool writable, std::string &error);
    void destroyImages();
    void waitIdle();
};

static std::string hex(uint32_t value) {
    char text[16];
    snprintf(text, sizeof(text), "0x%08X", value);
    return text;
}

static std::string code(sl::Result result) {
    return std::to_string(static_cast<int>(result));
}

static std::wstring engineFolder() {
    wchar_t path[2048];
    DWORD length = GetModuleFileNameW(nullptr, path, 2048);
    std::wstring folder(path, length);
    return folder.substr(0, folder.find_last_of(L"\\/"));
}

static void slLog(sl::LogType type, const char *message) {
    std::string text = std::string("Streamline: ") + message;
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.pop_back();
    }
    // The plugins are chatty; their notices go to the debug log, problems to the warnings.
    if (type == sl::LogType::eInfo) {
        debug(text);
    } else {
        warn(text);
    }
}

static bool hasGLExtensions(std::string &missing) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    std::set<std::string> present;
    for (GLint i = 0; i < count; ++i) {
        present.insert(reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, i)));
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
static bool load(F &function, const char *name) {
    function = reinterpret_cast<F>(SDL_GL_GetProcAddress(name));
    return function != nullptr;
}

bool Dlaa::start() {
    _impl = new Impl();
    auto &d = *_impl;

    std::string missing;
    if (!hasGLExtensions(missing)) {
        _reason = "the OpenGL driver lacks " + missing;
        return false;
    }
    bool loaded = load(d.glCreateMemoryObjectsEXT, "glCreateMemoryObjectsEXT") &&
                  load(d.glDeleteMemoryObjectsEXT, "glDeleteMemoryObjectsEXT") &&
                  load(d.glImportMemoryWin32HandleEXT, "glImportMemoryWin32HandleEXT") &&
                  load(d.glTextureStorageMem2DEXT, "glTextureStorageMem2DEXT") &&
                  load(d.glGenSemaphoresEXT, "glGenSemaphoresEXT") &&
                  load(d.glImportSemaphoreWin32HandleEXT, "glImportSemaphoreWin32HandleEXT") &&
                  load(d.glSemaphoreParameterui64vEXT, "glSemaphoreParameterui64vEXT") &&
                  load(d.glSignalSemaphoreEXT, "glSignalSemaphoreEXT") &&
                  load(d.glWaitSemaphoreEXT, "glWaitSemaphoreEXT") &&
                  load(d.glGetUnsignedBytevEXT, "glGetUnsignedBytevEXT");
    if (!loaded) {
        _reason = "the OpenGL driver does not export the external object functions";
        return false;
    }

    // The runtime: next to the engine, signed by NVIDIA.
    std::wstring path = engineFolder() + L"\\sl.interposer.dll";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        _reason = "sl.interposer.dll is not next to the engine";
        return false;
    }
    if (!sl::security::verifyEmbeddedSignature(path.c_str())) {
        _reason = "sl.interposer.dll is not signed by NVIDIA (use the production DLLs)";
        return false;
    }
    d.module = LoadLibraryW(path.c_str());
    if (!d.module) {
        _reason = "sl.interposer.dll cannot be loaded";
        return false;
    }
    auto proc = [&d](auto &function, const char *name) {
        function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(GetProcAddress(d.module, name));
        return function != nullptr;
    };
    if (!(proc(d.slInit, "slInit") && proc(d.slShutdown, "slShutdown") && proc(d.slIsFeatureSupported, "slIsFeatureSupported") &&
          proc(d.slGetFeatureFunction, "slGetFeatureFunction") && proc(d.slSetD3DDevice, "slSetD3DDevice") &&
          proc(d.slUpgradeInterface, "slUpgradeInterface") && proc(d.slGetNewFrameToken, "slGetNewFrameToken") &&
          proc(d.slSetConstants, "slSetConstants") && proc(d.slSetTagForFrame, "slSetTagForFrame") &&
          proc(d.slEvaluateFeature, "slEvaluateFeature") && proc(d.slFreeResources, "slFreeResources"))) {
        _reason = "sl.interposer.dll does not export the expected functions";
        return false;
    }

    // Manual hooking: the engine presents with GL, so no DXGI call is intercepted.
    // shortcut: with no swap chain Streamline never runs its once-per-frame cleanup (presentCommon);
    // its few buffers are sized once, so nothing grows. Upgrade if frames of different sizes pile up.
    sl::Preferences pref {};
    pref.showConsole = false;
    pref.logLevel = sl::LogLevel::eDefault;
    pref.logMessageCallback = slLog;
    pref.flags = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseManualHooking | sl::PreferenceFlags::eDisableDebugText | sl::PreferenceFlags::eUseFrameBasedResourceTagging;
    const sl::Feature features[] = {kFeature};
    pref.featuresToLoad = features;
    pref.numFeaturesToLoad = 1;
    pref.engine = sl::EngineType::eCustom;
    pref.engineVersion = "1.0";
    pref.projectId = "7c9e2b4a-5d1f-4a86-9b3e-2f6d8c0a1e57";
    pref.renderAPI = sl::RenderAPI::eD3D12;
    auto result = d.slInit(pref, sl::kSDKVersion);
    if (result != sl::Result::eOk) {
        _reason = "Streamline did not start (result " + code(result) + ")";
        return false;
    }

    // The D3D12 device must sit on the adapter GL draws with.
    LUID luid {};
    d.glGetUnsignedBytevEXT(kGLDeviceLuid, reinterpret_cast<GLubyte *>(&luid));
    IDXGIFactory4 *factory = nullptr;
    IDXGIAdapter *adapter = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter)))) {
        release(factory);
        _reason = "the OpenGL adapter was not found through DXGI";
        return false;
    }
    release(factory);
    sl::AdapterInfo adapterInfo {};
    adapterInfo.deviceLUID = reinterpret_cast<uint8_t *>(&luid);
    adapterInfo.deviceLUIDSizeInBytes = sizeof(LUID);
    result = d.slIsFeatureSupported(kFeature, adapterInfo);
    if (result != sl::Result::eOk) {
        release(adapter);
        switch (result) {
        case sl::Result::eErrorNoSupportedAdapterFound:
        case sl::Result::eErrorAdapterNotSupported:
            _reason = "DLSS needs an NVIDIA RTX graphics card";
            break;
        case sl::Result::eErrorDriverOutOfDate:
            _reason = "the NVIDIA driver is too old for DLSS";
            break;
        case sl::Result::eErrorOSOutOfDate:
            _reason = "Windows is too old for DLSS";
            break;
        default:
            _reason = "DLSS is not supported here (result " + code(result) + ")";
        }
        return false;
    }

    HRESULT hr = D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&d.device));
    release(adapter);
    if (FAILED(hr)) {
        _reason = "the D3D12 device was not created (" + hex(hr) + ")";
        return false;
    }
    result = d.slSetD3DDevice(d.device);
    if (result != sl::Result::eOk) {
        _reason = "Streamline rejected the D3D12 device (result " + code(result) + ")";
        return false;
    }
    void *dlssSetOptions = nullptr;
    result = d.slGetFeatureFunction(kFeature, "slDLSSSetOptions", dlssSetOptions);
    if (result != sl::Result::eOk || !dlssSetOptions) {
        _reason = "the DLSS plugin did not load (result " + code(result) + ")";
        return false;
    }
    d.slDLSSSetOptions = reinterpret_cast<PFun_slDLSSSetOptions *>(dlssSetOptions);

    // Queue creation is hooked by Streamline, so it goes through the proxy device.
    ID3D12Device *proxy = d.device;
    if (d.slUpgradeInterface(reinterpret_cast<void **>(&proxy)) != sl::Result::eOk) {
        proxy = d.device;
    }
    D3D12_COMMAND_QUEUE_DESC queueDesc {};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    hr = proxy->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&d.queue));
    if (FAILED(hr)) {
        _reason = "the D3D12 queue was not created (" + hex(hr) + ")";
        return false;
    }
    for (int i = 0; i < kSlots; ++i) {
        if (FAILED(d.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&d.allocators[i])))) {
            _reason = "the D3D12 command allocator was not created";
            return false;
        }
    }
    if (FAILED(d.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, d.allocators[0], nullptr, IID_PPV_ARGS(&d.list)))) {
        _reason = "the D3D12 command list was not created";
        return false;
    }
    d.list->Close();

    // One shared fence orders GL and D3D12 both ways.
    d.fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (FAILED(d.device->CreateFence(0, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(&d.fence))) ||
        FAILED(d.device->CreateSharedHandle(d.fence, nullptr, GENERIC_ALL, nullptr, &d.fenceHandle))) {
        _reason = "the shared D3D12 fence was not created";
        return false;
    }
    glGetError();
    d.glGenSemaphoresEXT(1, &d.glFence);
    d.glImportSemaphoreWin32HandleEXT(d.glFence, kGLHandleTypeD3D12Fence, d.fenceHandle);
    if (glGetError() != GL_NO_ERROR) {
        _reason = "OpenGL did not import the D3D12 fence";
        return false;
    }

    info("DLAA: Streamline and the D3D12 bridge are ready");
    return true;
}

void Dlaa::Impl::waitIdle() {
    if (!fence || !fenceEvent) {
        return;
    }
    if (fence->GetCompletedValue() < fenceValue && SUCCEEDED(fence->SetEventOnCompletion(fenceValue, fenceEvent))) {
        WaitForSingleObject(fenceEvent, 5000);
    }
}

void Dlaa::Impl::destroyImages() {
    waitIdle();
    if (sized) {
        slFreeResources(kFeature, kViewport);
    }
    if (fbInputs) {
        glDeleteFramebuffers(1, &fbInputs);
        fbInputs = 0;
    }
    if (fbOutput) {
        glDeleteFramebuffers(1, &fbOutput);
        fbOutput = 0;
    }
    for (auto &image : images) {
        if (image.texture) {
            glDeleteTextures(1, &image.texture);
        }
        if (image.memory) {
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

bool Dlaa::Impl::createImage(SharedImage &image, DXGI_FORMAT format, GLenum glFormat, const glm::ivec2 &size, bool writable, std::string &error) {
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
    glCreateMemoryObjectsEXT(1, &image.memory);
    glImportMemoryWin32HandleEXT(image.memory, allocation.SizeInBytes, kGLHandleTypeD3D12Resource, image.handle);
    glGenTextures(1, &image.texture);
    glBindTexture(GL_TEXTURE_2D, image.texture);
    glTextureStorageMem2DEXT(image.texture, 1, glFormat, size.x, size.y, image.memory, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (glGetError() != GL_NO_ERROR) {
        error = "OpenGL did not import a shared D3D12 image";
        return false;
    }
    return true;
}

bool Dlaa::ensureSize(const glm::ivec2 &size) {
    auto &d = *_impl;
    if (d.sized && _size == size) {
        return true;
    }
    d.destroyImages();
    std::string error;
    bool ok = d.createImage(d.images[0], DXGI_FORMAT_R16G16B16A16_FLOAT, GL_RGBA16F, size, false, error) &&
              d.createImage(d.images[1], DXGI_FORMAT_R32_FLOAT, GL_R32F, size, false, error) &&
              d.createImage(d.images[2], DXGI_FORMAT_R16G16_FLOAT, GL_RG16F, size, false, error) &&
              d.createImage(d.images[3], DXGI_FORMAT_R16G16B16A16_FLOAT, GL_RGBA16F, size, true, error);
    if (ok) {
        glGenFramebuffers(1, &d.fbInputs);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d.fbInputs);
        for (int i = 0; i < 3; ++i) {
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D, d.images[i].texture, 0);
        }
        ok = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glGenFramebuffers(1, &d.fbOutput);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, d.fbOutput);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, d.images[3].texture, 0);
        ok = ok && glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        error = "the shared images cannot be drawn to";
    }
    if (!ok) {
        d.destroyImages();
        fail(error);
        return false;
    }
    d.sized = true;
    d.reset = true;
    _size = size;
    return true;
}

bool Dlaa::beginFrame(const void *scene, const glm::ivec2 &size, const glm::mat4 &view, const glm::mat4 &projection, float zNear, float zFar, glm::vec2 &jitterPixels) {
    _frame = false;
    if (!available() || !ensureSize(size)) {
        return false;
    }
    auto &d = *_impl;

    // The history is useless after another scene, a pause (menus, movies, the option off for a while)
    // or a cut: a jump of the camera or a sharp turn.
    glm::mat4 viewInv = glm::inverse(view);
    glm::vec3 position(viewInv[3]);
    glm::vec3 forward = -glm::normalize(glm::vec3(viewInv[2]));
    uint64_t now = SDL_GetTicks();
    if (scene != d.scene || now - d.lastFrameTicks > 250 || glm::distance(position, d.lastPosition) > 2.0f || glm::dot(forward, d.lastForward) < 0.9f) {
        d.reset = true;
    }
    d.scene = scene;
    d.lastFrameTicks = now;
    d.lastPosition = position;
    d.lastForward = forward;

    d.prevViewProjection = d.reset ? projection * view : d.projection * d.view;
    d.view = view;
    d.projection = projection;
    d.zNear = zNear;
    d.zFar = zFar;
    d.jitter = graphics::jitterPixels(d.frameIndex++);
    jitterPixels = d.jitter;
    _frame = true;
    return true;
}

void Dlaa::bindInputs() {
    auto &d = *_impl;
    const GLenum targets[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d.fbInputs);
    glDrawBuffers(3, targets);
}

// Streamline matrices are row major with row vectors, which is the memory of the column major
// column vector matrices the engine and glm use.
static sl::float4x4 toStreamline(const glm::mat4 &matrix) {
    sl::float4x4 result;
    static_assert(sizeof(result) == sizeof(matrix));
    memcpy(&result, &matrix, sizeof(result));
    return result;
}

bool Dlaa::evaluate() {
    auto &d = *_impl;
    const glm::ivec2 size = _size;

    // The slot's last use must be over before its allocator is reset.
    int slot = d.slot++ % kSlots;
    if (d.fence->GetCompletedValue() < d.slotFence[slot]) {
        d.fence->SetEventOnCompletion(d.slotFence[slot], d.fenceEvent);
        WaitForSingleObject(d.fenceEvent, 5000);
    }
    if (FAILED(d.allocators[slot]->Reset()) || FAILED(d.list->Reset(d.allocators[slot], nullptr))) {
        fail("the D3D12 command list cannot be reset");
        return false;
    }

    sl::FrameToken *token = nullptr;
    auto result = d.slGetNewFrameToken(token, nullptr);
    if (result != sl::Result::eOk || !token) {
        fail("Streamline gave no frame (result " + code(result) + ")");
        return false;
    }

    // Super resolution at the display size is DLAA. The colour is linear HDR from before tone mapping.
    sl::DLSSOptions options {};
    options.mode = sl::DLSSMode::eDLAA;
    options.outputWidth = size.x;
    options.outputHeight = size.y;
    options.colorBuffersHDR = sl::Boolean::eTrue;
    options.useAutoExposure = sl::Boolean::eTrue;
    result = d.slDLSSSetOptions(kViewport, options);
    if (result != sl::Result::eOk) {
        fail("DLSS rejected its options (result " + code(result) + ")");
        return false;
    }

    // Constants: no jitter in the matrices, depth 0 to 1 and a view that looks down +z (see streamlineProjection).
    glm::mat4 viewInv = glm::inverse(d.view);
    glm::mat4 slProjection = streamlineProjection(d.projection);
    // Clip space of the current frame to that of the previous one, both in Streamline's depth range.
    glm::mat4 toZeroOne = streamlineProjection(glm::mat4(1.0f)) * glm::scale(glm::vec3(1.0f, 1.0f, -1.0f)); // GL clip depth to 0..1
    glm::mat4 clipToPrevClip = toZeroOne * d.prevViewProjection * glm::inverse(d.projection * d.view) * glm::inverse(toZeroOne);

    sl::Constants constants {};
    constants.cameraViewToClip = toStreamline(slProjection);
    constants.clipToCameraView = toStreamline(glm::inverse(slProjection));
    constants.clipToLensClip = toStreamline(glm::mat4(1.0f));
    constants.clipToPrevClip = toStreamline(clipToPrevClip);
    constants.prevClipToClip = toStreamline(glm::inverse(clipToPrevClip));
    constants.jitterOffset = sl::float2(d.jitter.x, d.jitter.y);
    constants.mvecScale = sl::float2(1.0f / size.x, 1.0f / size.y); // pixels
    constants.cameraPinholeOffset = sl::float2(0.0f, 0.0f);
    constants.cameraPos = sl::float3(viewInv[3].x, viewInv[3].y, viewInv[3].z);
    constants.cameraRight = sl::float3(viewInv[0].x, viewInv[0].y, viewInv[0].z);
    constants.cameraUp = sl::float3(viewInv[1].x, viewInv[1].y, viewInv[1].z);
    constants.cameraFwd = sl::float3(-viewInv[2].x, -viewInv[2].y, -viewInv[2].z);
    constants.cameraNear = d.zNear;
    constants.cameraFar = d.zFar;
    constants.cameraFOV = 2.0f * std::atan(1.0f / d.projection[1][1]);
    constants.cameraAspectRatio = d.projection[1][1] / d.projection[0][0];
    constants.motionVectorsInvalidValue = FLT_MAX;
    constants.depthInverted = sl::Boolean::eFalse;
    constants.cameraMotionIncluded = sl::Boolean::eTrue;
    constants.motionVectors3D = sl::Boolean::eFalse;
    constants.reset = d.reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
    constants.orthographicProjection = sl::Boolean::eFalse;
    constants.motionVectorsDilated = sl::Boolean::eFalse;
    constants.motionVectorsJittered = sl::Boolean::eFalse;
    result = d.slSetConstants(constants, *token, kViewport);
    if (result != sl::Result::eOk) {
        fail("Streamline rejected the camera (result " + code(result) + ")");
        return false;
    }

    // The shared images stay in the common state between frames; Streamline moves them as it needs.
    sl::Resource colorIn(sl::ResourceType::eTex2d, d.images[0].resource, D3D12_RESOURCE_STATE_COMMON);
    sl::Resource depth(sl::ResourceType::eTex2d, d.images[1].resource, D3D12_RESOURCE_STATE_COMMON);
    sl::Resource motion(sl::ResourceType::eTex2d, d.images[2].resource, D3D12_RESOURCE_STATE_COMMON);
    sl::Resource colorOut(sl::ResourceType::eTex2d, d.images[3].resource, D3D12_RESOURCE_STATE_COMMON);
    sl::Extent extent {0, 0, static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y)};
    const sl::ResourceTag tags[] = {
        sl::ResourceTag(&colorIn, sl::kBufferTypeScalingInputColor, sl::ResourceLifecycle::eValidUntilEvaluate, &extent),
        sl::ResourceTag(&depth, sl::kBufferTypeDepth, sl::ResourceLifecycle::eValidUntilEvaluate, &extent),
        sl::ResourceTag(&motion, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilEvaluate, &extent),
        sl::ResourceTag(&colorOut, sl::kBufferTypeScalingOutputColor, sl::ResourceLifecycle::eValidUntilEvaluate, &extent)};
    result = d.slSetTagForFrame(*token, kViewport, tags, 4, d.list);
    if (result != sl::Result::eOk) {
        fail("Streamline rejected the images (result " + code(result) + ")");
        return false;
    }

    // GL hands the inputs over, D3D12 runs the upscaler, GL takes the output back.
    const uint64_t glDone = ++d.fenceValue;
    d.glSemaphoreParameterui64vEXT(d.glFence, kGLD3D12FenceValue, &glDone);
    d.glSignalSemaphoreEXT(d.glFence, 0, nullptr, 0, nullptr, nullptr);
    glFlush();
    d.queue->Wait(d.fence, glDone);

    const sl::BaseStructure *inputs[] = {&kViewport};
    result = d.slEvaluateFeature(kFeature, *token, inputs, 1, d.list);
    // Close and run the list either way so the fence keeps moving and GL never waits for nothing.
    d.list->Close();
    ID3D12CommandList *lists[] = {d.list};
    d.queue->ExecuteCommandLists(1, lists);
    const uint64_t d3dDone = ++d.fenceValue;
    d.queue->Signal(d.fence, d3dDone);
    d.slotFence[slot] = d3dDone;
    if (result != sl::Result::eOk) {
        fail("DLSS did not run (result " + code(result) + ")");
        return false;
    }
    d.glSemaphoreParameterui64vEXT(d.glFence, kGLD3D12FenceValue, &d3dDone);
    d.glWaitSemaphoreEXT(d.glFence, 0, nullptr, 0, nullptr, nullptr);
    d.reset = false;
    return true;
}

void Dlaa::resolve() {
    auto &d = *_impl;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, d.fbOutput);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBlitFramebuffer(0, 0, _size.x, _size.y, 0, 0, _size.x, _size.y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}

#endif // REONE_STREAMLINE

} // namespace graphics

} // namespace reone
