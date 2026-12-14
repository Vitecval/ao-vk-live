// RVK_FrameGen: AMD's FSR 3.1 frame generation (the FidelityFX SDK 1.1.4, third_party/ffx-sdk, MIT;
// docs/fsr3-plan.md Phase B) - a frame interpolated between each two the game renders, from optical flow over the
// presented pictures and our depth and motion vectors.
//
// - The swapchain is AMD's frame interpolation swapchain (its replacement functions for create / images / acquire /
//   present / destroy), which presents the generated frame and then the real one, paced, from a thread of its own on
//   a queue the engine never uses (m_fgPresentQueue; device.cpp makes it).
// - An `fsr3` context in its interpolation-only mode - whichever upscaler made the frame (ours, FSR 2, FSR 3) - is
//   handed the scene's depth and its motion vectors each frame (FgPrepare, from EndScene); at present the swapchain
//   calls back into it (ffxFsr3DispatchFrameGeneration) for the optical flow and the interpolation.
// - The interface isn't interpolated: its layer (interface.cpp) isn't laid over our frame but registered with the
//   swapchain, which lays it over the real and the generated frame alike (premultiplied, as ui_composite.frag).
#include "internal.h"
#include "win32_wait.h"

#include <FidelityFX/host/ffx_fsr3.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>

#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>
#include <new>
#include <cstdlib>

// The frame interpolation swapchain's lock on its queues (third_party/ffx-sdk, FrameInterpolationSwapchainVK_Helpers).
std::mutex& ffxQueueMutex();

namespace rvk {

using namespace vk;
using namespace detail;

struct Device::FrameGenState {
    FfxSwapchainReplacementFunctions fns{};
    VkFrameInterpolationInfoFFX info{};
    VkFormat format = VK_FORMAT_UNDEFINED;       // the swapchain's
    // The interpolation-only context, made at the first prepared frame, again when a size changes.
    bool failed = false;
    bool made = false;
    FfxFsr3Context context{};
    VkDeviceContext deviceContext{};             // (ffxGetDeviceVK keeps a pointer to it)
    std::vector<uint8_t> scratch;
    uint32_t renderW = 0, renderH = 0, displayW = 0, displayH = 0;
    uint64_t frame = 0;                          // this frame's id (prepare and configure share it)
    bool prepared = false;                       // FgPrepare ran this frame: generate a frame before it
    double lastTime = 0.0;
    double rateStarted = 0.0;
    uint32_t rendered = 0, generatedAsked = 0;   // (the log's)
    uint64_t shownBefore = 0;
};

namespace {

constexpr UINT kPresentMessage = WM_APP + 0x347;
template<class Work> bool SdkCallWithOwnerPumping(Work& work)
{
    HANDLE helper = CreateThread(nullptr, 0, [](void* context) -> DWORD {
        (*static_cast<Work*>(context))();
        return 0;
    }, &work, 0, nullptr);
    if (!helper) return false;
    const DWORD result = win32::WaitWithSentMessages(helper, INFINITE);
    CloseHandle(helper);
    return result == WAIT_OBJECT_0;
}

struct OwnerPresentRequest {
    VkQueue queue;
    const VkPresentInfoKHR* info;
    VkResult result = VK_ERROR_DEVICE_LOST;
};

LRESULT CALLBACK PresentWindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == kPresentMessage) {
        auto& request = *reinterpret_cast<OwnerPresentRequest*>(lp);
        std::lock_guard<std::mutex> lock(ffxQueueMutex());
        const auto ordinal = uintptr_t(GetWindowLongPtrW(window, GWLP_USERDATA)) + 1;
        SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(ordinal));
        if (ordinal <= 8) Log("frame generation: driver present %u begin, image %u", unsigned(ordinal), request.info->pImageIndices[0]);
        request.result = vk::vkQueuePresentKHR(request.queue, request.info);
        if (ordinal <= 8) Log("frame generation: driver present %u returned %d", unsigned(ordinal), int(request.result));
        return 1;
    }
    return DefWindowProcW(window, message, wp, lp);
}

VkResult PresentOnWindowOwner(VkQueue queue, const VkPresentInfoKHR* info, void* context)
{
    // Synchronous handoff keeps the SDK's stack-backed VkPresentInfo alive.
    // Caller waits already pump sent messages. No game input is dispatched here.
    OwnerPresentRequest request{queue, info};
    SendMessageW(static_cast<HWND>(context), kPresentMessage, 0, reinterpret_cast<LPARAM>(&request));
    return request.result;
}

FfxResource Resource(VkImage image, VkFormat format, uint32_t w, uint32_t h, FfxResourceStates state, const wchar_t* name)
{
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = format;
    ci.extent = {w, h, 1};
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    return ffxGetResourceVK(uint64_t(image), ffxGetImageResourceDescriptionVK(image, ci), name, state);
}

// The swapchain's frame generation callback: FSR 3's (which finds its context itself - the one configured).
FfxErrorCode GenerateFrame(const FfxFrameGenerationDispatchDescription* desc, void*)
{
    return ffxFsr3DispatchFrameGeneration(desc);
}

void DestroyContext(FfxFsr3Context& context, bool& made)
{
    if (!made)
        return;
    ffxFsr3ContextDestroy(&context);
    made = false;
}

}  // namespace

void Device::FgInitDispatcher(HWND window)
{
    if (!window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId())
        return;
    WNDCLASSW wc{};
    wc.lpfnWndProc = PresentWindowProc;
    // A module-scoped class prevents another loaded renderer DLL from sharing
    // this callback or invalidating its lifetime.
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                      reinterpret_cast<LPCWSTR>(&PresentWindowProc), &wc.hInstance);
    wc.lpszClassName = L"AO-VK private present dispatcher 23";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    m_fgDispatchWindow = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0,
                                         HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
}

void Device::FgReleaseDispatcher()
{
    if (m_fgDispatchWindow) {
        // Presenter teardown has completed before this window is released.
        const auto module = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(m_fgDispatchWindow, GWLP_HINSTANCE));
        SendMessageW(m_fgDispatchWindow, WM_CLOSE, 0, 0);
        m_fgDispatchWindow = nullptr;
        // If another Device owns a dispatcher, its final close unregisters it.
        UnregisterClassW(L"AO-VK private present dispatcher 23", module);
    }
}

// The frame interpolation swapchain in place of a plain one (CreateSwapchain's create info). False: it couldn't be
// made - CreateSwapchain makes a plain one.
bool Device::FgCreateSwapchain(const VkSwapchainCreateInfoKHR& ci, std::string* error)
{
    if (m_fgUnsupported || !m_fgPresentQueue || !m_fgAcquireQueue || !m_timelineSemaphores) {
        if (error) *error = m_fgUnsupported ? m_fgUnsupported : "independent frame generation queues unavailable";
        return false;
    }
    if (!m_fgDispatchWindow || GetWindowThreadProcessId(m_fgDispatchWindow, nullptr) != GetWindowThreadProcessId(m_window, nullptr)) {
        if (error) *error = "window-owner presentation dispatcher unavailable";
        return false;
    }
    auto* s = new (std::nothrow) FrameGenState;
    if (!s) { if (error) *error="frame generation CPU allocation failed"; return false; }
    // (Its device argument is the VkDevice itself, unlike the rest of the SDK's.)
    if (ffxGetSwapchainReplacementFunctionsVK(reinterpret_cast<FfxDevice>(m_device), &s->fns) != FFX_OK ||
        !s->fns.createSwapchainFFX) {
        delete s;
        if (error) *error = "frame generation: no swapchain replacement functions";
        return false;
    }
    s->info.physicalDevice = m_physical;
    s->info.device = m_device;
    s->info.gameQueue = {m_queue, m_queueFamily, nullptr};
    s->info.asyncComputeQueue = {VK_NULL_HANDLE, m_queueFamily, nullptr};
    s->info.presentQueue = {m_fgPresentQueue, m_queueFamily, nullptr};
    s->info.imageAcquireQueue = {m_fgAcquireQueue ? m_fgAcquireQueue : m_queue, m_queueFamily, nullptr};
    s->info.compositionMode = VK_COMPOSITION_MODE_NOT_FORCED_FFX;
    s->info.queuePresentCallback = PresentOnWindowOwner;
    s->info.queuePresentContext = m_fgDispatchWindow;
    s->info.serializePresentation = m_props.vendorID == 0x10de;
    const char* defer=std::getenv("RANDYVK_DEFER_PRESENT_GUARD");
    s->info.deferPresentationWait=s->info.serializePresentation&&!(defer&&*defer=='0');
    if(s->info.deferPresentationWait&&!s->fns.waitForPresentationFFX){delete s;if(error)*error="presentation submission guard unavailable";return false;}
    s->info.getCpuFrameMs = [](void* context) -> double {
        return static_cast<Device*>(context)->m_fgCpuProductionMs.load(std::memory_order_relaxed);
    };
    s->info.cpuFrameContext = this;
    s->format = ci.imageFormat;
    const VkResult r = s->fns.createSwapchainFFX(m_device, &ci, nullptr, &m_swapchain, &s->info);
    if (r != VK_SUCCESS) {
        m_swapchain = VK_NULL_HANDLE;
        delete s;
        if (error) *error = "frame generation: the frame interpolation swapchain failed (" + std::to_string(int(r)) + ")";
        return false;
    }
    m_fg = s;
    Log("frame generation: on (the frame interpolation swapchain, %ux%u)", ci.imageExtent.width, ci.imageExtent.height);
    Log("frame generation: GPU-ready presentation guard enabled (5 s limit, queue unlocked while waiting)");
    Log("frame generation: complete generated/real GPU pair submitted before WSI (requested images %u)", ci.minImageCount);
    Log("frame generation: WSI presents run on window owner %lu through a private dispatcher", GetWindowThreadProcessId(m_window, nullptr));
    if (s->info.serializePresentation)
        Log("frame generation: NVIDIA compatibility pacing waits for the full WSI pair before the next game GPU submission; timing excludes prior pair wait and retains game CPU work");
    if(s->info.deferPresentationWait)Log("frame generation: CPU recording overlaps presentation; every GPU submission still waits for actual WSI pair return");
    return true;
}

// The device idle (vkDeviceWaitIdle, for everything here that waits for it). With frame generation a wait on the device
// uses the swapchain's queues too, which its presenter thread submits to: the frames handed to it shown first, then the
// wait under its lock on them (its last present may come after).
void Device::WaitIdle()
{
    // Resize/destruction can call this on the HWND owner after the render
    // worker was synchronized/stopped. Let a helper perform the blocking driver
    // waits while that owner continues servicing WSI's synchronous messages.
    if (m_window && GetWindowThreadProcessId(m_window, nullptr) == GetCurrentThreadId()) {
        HANDLE helper = CreateThread(nullptr, 0, [](void* context) -> DWORD {
            static_cast<Device*>(context)->WaitIdle();
            return 0;
        }, this, 0, nullptr);
        if (helper) {
            win32::WaitWithSentMessages(helper, INFINITE);
            CloseHandle(helper);
            return;
        }
        Log("graphics idle: could not start the message-aware wait helper (error %lu)", GetLastError());
    }
    if (!m_fg || !m_swapchain) {
        vkDeviceWaitIdle(m_device);
        return;
    }
    (void)FgWaitForPresentation(); // retain the original GPU drain on failure too
    ffxWaitForPresents(FfxSwapchain(m_swapchain));
    std::lock_guard<std::mutex> lock(ffxQueueMutex());
    vkDeviceWaitIdle(m_device);
}

void Device::FgDestroySwapchain()
{
    if (!m_fg)
        return;
    // Idle GPU work does not mean the SDK's CPU presenter has returned from
    // WSI yet. Its shutdown/join must also leave the HWND owner message-aware.
    if (m_window && GetWindowThreadProcessId(m_window, nullptr) == GetCurrentThreadId()) {
        HANDLE helper = CreateThread(nullptr, 0, [](void* context) -> DWORD {
            static_cast<Device*>(context)->FgDestroySwapchain();
            return 0;
        }, this, 0, nullptr);
        if (helper) {
            win32::WaitWithSentMessages(helper, INFINITE);
            CloseHandle(helper);
            return;
        }
        Log("frame generation shutdown: could not start the message-aware wait helper (error %lu)", GetLastError());
    }
    // The swapchain first (its presenter thread ends), then the context its frame generation called into.
    (void)FgWaitForPresentation();
    if (m_swapchain) m_fg->fns.destroySwapchainKHR(m_device, m_swapchain, nullptr);
    m_swapchain = VK_NULL_HANDLE;
    m_liveShown.store(0, std::memory_order_relaxed);
    WaitIdle();
    DestroyContext(m_fg->context, m_fg->made);
    delete m_fg;
    m_fg = nullptr;
}

VkResult Device::FgGetSwapchainImages(uint32_t* count, VkImage* images)
{
    return m_fg->fns.getSwapchainImagesKHR(m_device, m_swapchain, count, images);
}

VkResult Device::FgAcquire(uint64_t timeout, VkSemaphore semaphore, uint32_t* index)
{
    // The SDK's logical acquire itself submits a GPU semaphore signal.
    const auto ready=FgWaitForPresentation();
    if(ready<0)return ready;
    return m_fg->fns.acquireNextImageKHR(m_device, m_swapchain, timeout, semaphore, VK_NULL_HANDLE, index);
}

VkResult Device::FgWaitForPresentation()
{
    if(m_deviceLost)return VK_ERROR_DEVICE_LOST;
    if(!m_fg||!m_swapchain||!m_fg->info.deferPresentationWait)return VK_SUCCESS;
    if(m_window&&GetWindowThreadProcessId(m_window,nullptr)==GetCurrentThreadId()){
        VkResult result=VK_ERROR_DEVICE_LOST;
        auto work=[&]{result=FgWaitForPresentation();};
        if(!SdkCallWithOwnerPumping(work)){m_deviceLost=true;return VK_ERROR_DEVICE_LOST;}
        return result;
    }
    const double guardStart=ProfileCpu();
    const auto result=m_fg->fns.waitForPresentationFFX(m_swapchain);
    ProfileCpuAdd("wait for presentation guard",guardStart);
    if(result==VK_ERROR_OUT_OF_DATE_KHR||result==VK_SUBOPTIMAL_KHR)m_swapchainStale=true;
    else if(result<0){Log("frame generation: presentation stopped (VkResult %d); GPU submission blocked; restart with frame generation off",int(result));m_deviceLost=true;}
    return result;
}

VkResult Device::SubmitGpuWork(uint32_t count,const VkSubmitInfo* submits,VkFence fence)
{
    // All engine queue submissions, including uploads and readbacks, use this
    // boundary. CPU recording may overlap; later GPU work must never do so.
    if(m_deviceLost)return VK_ERROR_DEVICE_LOST;
    const auto ready=FgWaitForPresentation();
    if(ready<0&&ready!=VK_ERROR_OUT_OF_DATE_KHR)return ready;
    // VMA may choose host-visible memory without HOST_COHERENT. Make the
    // frame's CPU writes visible before any upload, draw or readback submission.
    auto& frame = m_frames[m_frameIndex];
    if(frame.ringAllocation && frame.ringOffset)
        vmaFlushAllocation(m_allocator,frame.ringAllocation,0,frame.ringOffset);
    if(frame.postAllocation)
        vmaFlushAllocation(m_allocator,frame.postAllocation,0,VK_WHOLE_SIZE);
    const auto result=vkQueueSubmit(m_queue,count,submits,fence);
    if(result!=VK_SUCCESS){Log("GPU submission failed (%d); rendering stops",int(result));m_deviceLost=true;}
    return result;
}

VkResult Device::FgPresent(const VkPresentInfoKHR* info)
{
    if (m_window && GetWindowThreadProcessId(m_window, nullptr) == GetCurrentThreadId()) {
        VkResult result = VK_ERROR_DEVICE_LOST;
        auto work = [&] { result = FgPresent(info); };
        if (!SdkCallWithOwnerPumping(work)) {
            Log("frame generation: SDK presentation helper failed; rendering stops");
            m_deviceLost = true;
        }
        return result;
    }
    const VkResult result = m_fg->fns.queuePresentKHR(m_queue, info);
    if (result < 0 && result != VK_ERROR_OUT_OF_DATE_KHR) {
        Log("frame generation: presentation stopped (VkResult %d); restart with frame generation off", int(result));
        m_deviceLost = true;
    }
    return result;
}

uint64_t Device::FgShownFrames() const
{
    return m_fg && m_fg->fns.getLastPresentCountFFX ? m_fg->fns.getLastPresentCountFFX(m_swapchain) : 0;
}

// The scene's depth and motion vectors for the next generated frame (EndScene, after the upscaling; params:
// TaaParams'), at the scene's size, before the depth is brought up to the output's.
void Device::FgPrepare(VkCommandBuffer cmd, const float params[28])
{
    if (m_window && GetWindowThreadProcessId(m_window, nullptr) == GetCurrentThreadId()) {
        auto work = [&] { FgPrepare(cmd, params); };
        if (!SdkCallWithOwnerPumping(work)) {
            Log("frame generation: SDK preparation helper failed; rendering stops");
            m_deviceLost = true;
        }
        return;
    }
    FrameGenState& s = *m_fg;
    s.prepared = false;
    if (s.failed || m_deviceLost || !m_depth || !m_scene || !m_swapExtent.width)
        return;
    const uint32_t rw = m_scene->m_width, rh = m_scene->m_height, dw = m_swapExtent.width, dh = m_swapExtent.height;
    if (s.made && (s.renderW != rw || s.renderH != rh || s.displayW != dw || s.displayH != dh)) {
        WaitIdle();
        DestroyContext(s.context, s.made);
    }
    if (!s.made) {
        s.deviceContext = {m_device, m_physical, vkGetDeviceProcAddr};
        try { s.scratch.assign(ffxGetScratchMemorySizeVK(m_physical, FFX_FSR3_CONTEXT_COUNT), 0); }
        catch (const std::bad_alloc&) { s.failed=true; Log("frame generation: backend memory allocation failed; interpolation disabled for this swapchain"); return; }
        FfxFsr3ContextDescription desc{};
        FfxErrorCode e = ffxGetInterfaceVK(&desc.backendInterfaceFrameInterpolation, ffxGetDeviceVK(&s.deviceContext),
                                           s.scratch.data(), s.scratch.size(), FFX_FSR3_CONTEXT_COUNT);
        desc.backendInterfaceSharedResources = desc.backendInterfaceFrameInterpolation;
        desc.backendInterfaceUpscaling = desc.backendInterfaceFrameInterpolation;
        // LDR, motion vectors at the scene's size without the jitter, depth 0 near; interpolation alone (the
        // upscaling is RVK_Upscaler's).
        desc.flags = FFX_FSR3_ENABLE_INTERPOLATION_ONLY;
        desc.maxRenderSize = {rw, rh};
        desc.maxUpscaleSize = {dw, dh};
        desc.displaySize = {dw, dh};
        desc.backBufferFormat = ffxGetSurfaceFormatVK(s.format);
        if (e == FFX_OK)
            e = ffxFsr3ContextCreate(&s.context, &desc);
        if (e != FFX_OK) {
            static bool logged;
            if (!logged) { logged = true; Log("frame generation: the context could not be made (error 0x%x)", unsigned(e)); }
            s.failed = true;
            return;
        }
        s.made = true;
        s.renderW = rw;
        s.renderH = rh;
        s.displayW = dw;
        s.displayH = dh;
        Log("frame generation: %ux%u scene, %ux%u frames", rw, rh, dw, dh);
    }
    if (!FsrInputs(cmd, params))                 // (the motion vectors whole - done already if FSR upscaled)
        return;
    FfxFsr3DispatchFrameGenerationPrepareDescription d{};
    d.commandList = ffxGetCommandListVK(cmd);
    d.depth = Resource(m_depth, kDepthFormat, rw, rh, FFX_RESOURCE_STATE_COMPUTE_READ, L"depth");
    d.motionVectors = Resource(m_fsrMotion->m_image, GetFormatInfo(Format::RG16F).vk, rw, rh,
                               FFX_RESOURCE_STATE_COMPUTE_READ, L"motion");
    d.jitterOffset = {params[26] + 0.5f * (1.0f - SceneScaleX()), params[27] + 0.5f * (1.0f - SceneScaleY())};
    d.motionVectorScale = {-1.0f, -1.0f};        // (ours now - then: fsr2.cpp)
    d.renderSize = {rw, rh};
    const double now = SwayClock();
    d.frameTimeDelta = s.lastTime > 0.0 ? float(std::clamp((now - s.lastTime) * 1000.0, 1.0, 100.0)) : 16.7f;
    s.lastTime = now;
    const auto& p = m_aoProj.m;                  // (the world's camera: fsr2.cpp)
    const float n = p[2][2] != 0.0f ? -p[3][2] / p[2][2] : 0.5f;
    d.cameraNear = n > 0.0f ? n : 0.5f;
    d.cameraFar = p[2][2] > 1.0f ? d.cameraNear * p[2][2] / (p[2][2] - 1.0f) : 10000.0f;
    d.cameraFovAngleVertical = p[1][1] > 0.0f ? 2.0f * std::atan(1.0f / p[1][1]) : 1.0f;
    d.viewSpaceToMetersFactor = 1.0f;
    d.frameID = ++s.frame;
    const FfxErrorCode prepared = ffxFsr3ContextDispatchFrameGenerationPrepare(&s.context, &d);
    if (prepared == FFX_OK) s.prepared = true;
    else { s.failed=true; Log("frame generation: prepare failed 0x%x; interpolation disabled",unsigned(prepared)); }
}

// The name labels (EndScene, after the post passes) into a layer of their own, cleared, for the overlay - drawn as the
// interface is into its layer (Device::InLayer), still behind what stands in front. False: no layer (drawn over the
// frame as without frame generation).
bool Device::FgLabelsBegin()
{
    const uint32_t w = m_ldrMain->m_width, h = m_ldrMain->m_height;
    if (!m_fgLabels || m_fgLabels->m_width != w || m_fgLabels->m_height != h) {
        if (m_fgLabels) DestroyTexture(m_fgLabels);
        m_fgLabels = CreateImage(w, h, Format::A8R8G8B8, 1, true);
        if (!m_fgLabels)
            return false;
    }
    m_renderEndCause = kEndTarget;
    EndRendering();
    m_target = m_fgLabels;
    m_fgLabelsActive = true;
    m_cache = StateCache{};                      // (the layer's blend equations differ)
    BeginRenderingOn(m_fgLabels);
    VkClearAttachment clear{VK_IMAGE_ASPECT_COLOR_BIT, 0, {}};
    clear.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    VkClearRect rect{{{0, 0}, {w, h}}, 0, 1};
    vkCmdClearAttachments(m_frames[m_frameIndex].main, 1, &clear, 1, &rect);
    return true;
}

void Device::FgLabelsEnd()
{
    m_renderEndCause = kEndTarget;
    EndRendering();
    m_fgLabelsActive = false;
    m_fgLabelsFrame = m_frameNumber;
    m_target = m_ldrMain;
    m_cache = StateCache{};
    BeginRenderingOn(m_ldrMain);
}

// The overlay's top (Draw: the first 2D draw on the frame after the interface), cleared; the draws to the frame go
// into it to the frame's end (SetRenderTarget, EndFrame), drawn as into the interface layer. False: none (into the
// frame, as without frame generation).
bool Device::FgTopBegin()
{
    const uint32_t w = m_main->m_width, h = m_main->m_height;
    if (m_main->m_format != Format::A8R8G8B8)
        return false;
    if (!m_fgTop || m_fgTop->m_width != w || m_fgTop->m_height != h) {
        if (m_fgTop) DestroyTexture(m_fgTop);
        m_fgTop = CreateImage(w, h, Format::A8R8G8B8, 1, true);
        if (!m_fgTop)
            return false;
    }
    m_renderEndCause = kEndTarget;
    EndRendering();
    m_target = m_fgTop;
    m_fgTopActive = true;
    m_cache = StateCache{};                      // (the layer's blend equations differ)
    BeginRenderingOn(m_fgTop);
    VkClearAttachment clear{VK_IMAGE_ASPECT_COLOR_BIT, 0, {}};
    clear.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    VkClearRect rect{{{0, 0}, {w, h}}, 0, 1};
    vkCmdClearAttachments(m_frames[m_frameIndex].main, 1, &clear, 1, &rect);
    return true;
}

// An image cleared to transparent black (a render target, left as a colour attachment).
void Device::ClearImage(VkCommandBuffer cmd, Texture* t)
{
    Transition(cmd, t, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = t->m_view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {t->m_width, t->m_height}};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &ri);
    vkCmdEndRendering(cmd);
}

// The frame as the player sees it, for reading back with frame generation on (screenshots, the game's own through a
// Lock - ReadPixels): the frame with the labels and the interface over it (not the console, as without frame
// generation), in an image of its own, left in TRANSFER_SRC. Null: nothing is laid over the frame - m_main is it.
// (Outside a rendering; the passes change the pipeline, the caller binds again.)
Texture* Device::FgComposedFrame(VkCommandBuffer cmd)
{
    if (!m_fgUiLayer || !m_main || m_main->m_format != Format::A8R8G8B8 || !m_uiCompositePipeline)
        return nullptr;
    const uint32_t w = m_main->m_width, h = m_main->m_height;
    const bool interface = !m_previewFrame && m_uiLayer && m_uiLayerReady.load(std::memory_order_relaxed) && !m_hideInterface &&
                           m_uiLayer->m_width == w && m_uiLayer->m_height == h;
    const bool labels = m_fgLabels && m_fgLabelsFrame == m_frameNumber && m_fgLabels->m_width == w &&
                        m_fgLabels->m_height == h;
    const bool top = m_fgTop && m_fgTopFrame == m_frameNumber && m_fgTop->m_width == w && m_fgTop->m_height == h;
    if (!interface && !labels && !top)
        return nullptr;
    if (!m_fgShot || m_fgShot->m_width != w || m_fgShot->m_height != h) {
        if (m_fgShot) DestroyTexture(m_fgShot);
        m_fgShot = CreateImage(w, h, Format::A8R8G8B8, 1, true);
        if (!m_fgShot)
            return nullptr;
    }
    Transition(cmd, m_main, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    Transition(cmd, m_fgShot, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy region{};
    region.srcSubresource = region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.extent = {w, h, 1};
    vkCmdCopyImage(cmd, m_main->m_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m_fgShot->m_image,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    const float none[4] = {};
    for (Texture* layer : {labels ? m_fgLabels : nullptr, interface ? m_uiLayer : nullptr, top ? m_fgTop : nullptr}) {
        if (!layer) continue;
        Transition(cmd, layer, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        FullscreenPass(cmd, m_fgShot, m_uiCompositePipeline, layer->m_view, layer->m_view, m_pointSampler, none,
                       sizeof(none), true);
    }
    Transition(cmd, m_fgShot, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    return m_fgShot;
}

// Before the frame is presented (EndFrame, its commands still open): whether a frame is generated before it (only
// after a prepared one - menus and loading screens without 3D have none), and the interface's layer for the
// swapchain to lay over both.
void Device::FgBeforePresent(VkCommandBuffer cmd)
{
    if (m_window && GetWindowThreadProcessId(m_window, nullptr) == GetCurrentThreadId()) {
        auto work = [&] { FgBeforePresent(cmd); };
        if (!SdkCallWithOwnerPumping(work)) {
            Log("frame generation: SDK configuration helper failed; rendering stops");
            m_deviceLost = true;
        }
        return;
    }
    FrameGenState& s = *m_fg;
    if (s.made) {
        FfxFrameGenerationConfig config{};
        config.swapChain = FfxSwapchain(m_swapchain);
        config.frameGenerationCallback = GenerateFrame;
        config.frameGenerationCallbackContext = &s.context;
        config.frameGenerationEnabled = !m_previewFrame && s.prepared;
        config.allowAsyncWorkloads = false;
        // The part of the frame interpolated: all of it. (Pixels outside it are the real frame's - left empty, every
        // generated frame was a copy of the next real one.)
        config.interpolationRect = {0, 0, int32_t(s.displayW), int32_t(s.displayH)};
        config.frameID = s.frame;
        const FfxErrorCode configured = ffxFsr3ConfigureFrameGeneration(&s.context, &config);
        if (configured != FFX_OK) {
            s.failed = true; s.prepared = false;
            Log("frame generation: configuration failed 0x%x; presentation stopped safely",unsigned(configured));
            m_deviceLost = true; // SDK configuration state is unknown; never submit invalid dependent work.
        }
    }
    // The overlay: the interface layer alone when nothing else is over the frame, otherwise put together - the name
    // labels, the interface, the console, what the game drew after the interface (the mouse pointer) - in an image of
    // its own. The swapchain copies it at present (double
    // buffering: it lays it over a generated frame later, while the next frame is being drawn into ours).
    const uint32_t w = m_ldrMain->m_width, h = m_ldrMain->m_height;
    const bool interface = m_uiLayer && m_uiLayerReady.load(std::memory_order_relaxed) && !m_hideInterface &&
                           m_uiLayer->m_width == w && m_uiLayer->m_height == h;
    const bool labels = m_fgLabels && m_fgLabelsFrame == m_frameNumber && m_fgLabels->m_width == w &&
                        m_fgLabels->m_height == h;
    const bool top = m_fgTop && m_fgTopFrame == m_frameNumber && m_fgTop->m_width == w && m_fgTop->m_height == h;
    const bool console = !m_previewFrame && m_consoleH && m_consoleW == w && m_consoleH <= h && m_uiOverlayPipeline;
    Texture* overlay = interface ? m_uiLayer : nullptr;
    if (labels || console || top) {
        if (!m_fgOverlay || m_fgOverlay->m_width != w || m_fgOverlay->m_height != h) {
            if (m_fgOverlay) DestroyTexture(m_fgOverlay);
            m_fgOverlay = CreateImage(w, h, Format::A8R8G8B8, 1, true);
        }
        if (m_fgOverlay) {
            overlay = m_fgOverlay;
            ClearImage(cmd, m_fgOverlay);
            const float none[4] = {};
            for (Texture* layer : {labels ? m_fgLabels : nullptr, interface ? m_uiLayer : nullptr}) {
                if (!layer) continue;
                Transition(cmd, layer, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                FullscreenPass(cmd, m_fgOverlay, m_uiOverlayPipeline, layer->m_view, layer->m_view, m_pointSampler, none,
                               sizeof(none), true);
            }
            if (console)
                DrawConsole(cmd, m_fgOverlay);
            if (top) {
                Transition(cmd, m_fgTop, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                FullscreenPass(cmd, m_fgOverlay, m_uiOverlayPipeline, m_fgTop->m_view, m_fgTop->m_view, m_pointSampler,
                               none, sizeof(none), true);
            }
        }
    }
    FfxResource ui{};
    if (overlay) {
        Transition(cmd, overlay, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        ui = Resource(overlay->m_image, GetFormatInfo(overlay->m_format).vk, w, h, FFX_RESOURCE_STATE_PIXEL_COMPUTE_READ,
                      L"interface");
    }
    ffxRegisterFrameinterpolationUiResourceVK(FfxSwapchain(m_swapchain), ui,
                                              FFX_UI_COMPOSITION_FLAG_USE_PREMUL_ALPHA |
                                                  FFX_UI_COMPOSITION_FLAG_ENABLE_INTERNAL_UI_DOUBLE_BUFFERING);
    if (!m_previewFrame && s.prepared) ++s.generatedAsked;
    s.prepared = false;
    m_liveShown.store(FgShownFrames(), std::memory_order_relaxed);   // (the readout's shown rate)
    const double rateNow = SwayClock();
    if (!s.rateStarted) s.rateStarted = rateNow;
    if (++s.rendered == 600) {                   // (the log: frames shown for frames rendered - about 2 when it works)
        const uint64_t shown = FgShownFrames();
        const double elapsed = std::max(1e-3, rateNow - s.rateStarted);
        Log("frame generation: %llu frames shown for %u rendered (%u with a generated one asked for); %.1f rendered fps, %.1f presented fps",
            (unsigned long long)(shown - s.shownBefore), s.rendered, s.generatedAsked,
            s.rendered / elapsed, (shown - s.shownBefore) / elapsed);
        s.shownBefore = shown;
        s.rendered = s.generatedAsked = 0;
        s.rateStarted = rateNow;
    }
}

}  // namespace rvk
