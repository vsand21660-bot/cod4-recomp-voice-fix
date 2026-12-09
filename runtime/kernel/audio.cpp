// XAudio and XMA -- the kernel's side of sound. The mixer itself is XAudio2,
// statically linked into the title and so already recompiled; what it needs
// from the kernel is a render driver to pace it and hand its frames to, and
// hardware decoder contexts for its XMA voices. Both live in runtime/apu.
#include <ppc_recomp_shared.h>
#include "kernel.h"
#include "../guest.h"
#include "../log.h"
#include "../apu/audio.h"
#include "../apu/xma.h"
#include <atomic>
#include <cstdlib>

namespace
{
    constexpr uint32_t X_E_INVALIDARG = 0x80070057;
}

// XAudioRegisterRenderDriverClient(const struct { callback; context; }* client, uint32_t* driverOut)
PPC_FUNC(__imp__XAudioRegisterRenderDriverClient)
{
    auto* client = GuestPtr<be32>(ctx.r3.u32);
    auto* driverOut = GuestPtr<be32>(ctx.r4.u32);
    if (!client || !client[0]) { ctx.r3.u64 = X_E_INVALIDARG; return; }
    uint32_t handle = apu::audio::RegisterClient(client[0], client[1]);
    if (!handle) { ctx.r3.u64 = X_E_INVALIDARG; return; }
    if (driverOut) *driverOut = handle;
    ctx.r3.u64 = X_ERROR_SUCCESS;
}

PPC_FUNC(__imp__XAudioUnregisterRenderDriverClient)
{
    apu::audio::UnregisterClient(ctx.r3.u32);
    ctx.r3.u64 = X_ERROR_SUCCESS;
}

// XAudioSubmitRenderDriverFrame(driver, const float samples[6][256])
PPC_FUNC(__imp__XAudioSubmitRenderDriverFrame)
{
    apu::audio::SubmitFrame(ctx.r3.u32, ctx.r4.u32);
    ctx.r3.u64 = X_ERROR_SUCCESS;
}

// XAudioGetSpeakerConfig(config*): what the console's audio settings say is
// connected. Digital surround, the answer that has XAudio2 render all six
// channels, which is what the driver's frames carry (apu/audio.cpp folds them
// down where the device has fewer).
PPC_FUNC(__imp__XAudioGetSpeakerConfig)
{
    // Experimental CoD4 voice test: advertise stereo instead of digital 5.1.
    // If the title routes positional speech to a surround/centre bus incorrectly,
    // asking its own mixer for stereo may restore voices without changing the sink.
#ifdef COD4_TITLE
    constexpr uint32_t kSpeakerConfig = 0x00000000u; // stereo
#else
    constexpr uint32_t kSpeakerConfig = 0x00010001u; // digital surround
#endif
    if (auto* config = GuestPtr<be32>(ctx.r3.u32)) *config = kSpeakerConfig;
#ifdef COD4_TITLE
    static std::atomic<unsigned> calls{ 0 };
    if (calls.fetch_add(1) < 8) LOGI("voice-test3: XAudioGetSpeakerConfig -> stereo (0x%08X)", kSpeakerConfig);
#endif
    ctx.r3.u64 = X_ERROR_SUCCESS;
}

// The dashboard's per-category volumes; there is no dashboard, so full.
PPC_FUNC(__imp__XAudioGetVoiceCategoryVolume)
{
    if (auto* out = GuestPtr<be<float>>(ctx.r4.u32)) *out = 1.0f;
#ifdef COD4_TITLE
    static std::atomic<unsigned> calls{ 0 };
    if (calls.fetch_add(1) < 24) LOGI("voice-test3: XAudioGetVoiceCategoryVolume category=%u -> 1.0", ctx.r3.u32);
#endif
    ctx.r3.u64 = X_ERROR_SUCCESS;
}

// The mixer only fetches a category's volume when this says it changed, and
// its object starts out zeroed, so the first query has to report every
// category changed or every voice is scaled by zero for the whole run.
PPC_FUNC(__imp__XAudioGetVoiceCategoryVolumeChangeMask)
{
    static std::atomic<uint32_t> queries{ 0 };
    // CoD4 voice test 6: do not assume the title's category-volume cache is
    // initialized only once. Reassert all dashboard categories as changed so
    // later-created gameplay dialogue voices cannot inherit a zero gain.
    const uint32_t mask = 0xFFFFFFFFu;
    const uint32_t queryNumber = ++queries;
    if (auto* out = GuestPtr<be32>(ctx.r4.u32)) *out = mask;
#ifdef COD4_TITLE
    if (queryNumber <= 12 || queryNumber == 100 || queryNumber == 1000)
        LOGI("voice-test6: category mask query=%u -> %08X", queryNumber, mask);
#endif
    ctx.r3.u64 = X_ERROR_SUCCESS;
}

// XMACreateContext(void** contextOut)
PPC_FUNC(__imp__XMACreateContext)
{
    uint32_t context = apu::xma::AllocateContext();
    if (auto* out = GuestPtr<be32>(ctx.r3.u32)) *out = context;
    ctx.r3.u64 = context ? X_STATUS_SUCCESS : X_STATUS_NO_MEMORY;
}

PPC_FUNC(__imp__XMAReleaseContext)
{
    apu::xma::ReleaseContext(ctx.r3.u32);
    ctx.r3.u64 = 0;
}
