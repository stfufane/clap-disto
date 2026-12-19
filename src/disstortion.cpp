#include "disstortion.h"

#include "utils/Logger.h"
#include "utils/ScopedNoDenormals.h"
#include "presets/PresetManager.h"

#include <clap/helpers/host-proxy.hh>
#include <clap/helpers/plugin.hh>
#include <clap/helpers/plugin.hxx>
#include <nlohmann/json.hpp>

namespace stfefane {

static const char* kClapFeatures[] = {CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, nullptr};

clap_plugin_descriptor Disstortion::descriptor = {CLAP_VERSION,
                                                  "dev.stephanealbanese.disstortion" PLUGIN_ID_SUFFIX,
                                                  "Disstortion" PLUGIN_ID_SUFFIX,
                                                  "Stfefane",
                                                  "stephanealbanese.dev",
                                                  "stephanealbanese.dev",
                                                  "stephanealbanese.dev",
                                                  PROJECT_VERSION,
                                                  "Disstortion Plugin",
                                                  kClapFeatures};

Disstortion::Disstortion(const clap_host* host)
: ClapPluginBase(&descriptor, host)
, mPresetManager(std::make_unique<presets::PresetManager>(*this)) {
    LOG_INFO("dsp", "[Disstortion::constructor]");

    std::ranges::for_each(mDistoProcessors, [&](auto& proc) { proc.init(mParameters); });
    syncDspFromParameters();
}

presets::PresetManager& Disstortion::getPresetManager() const {
    return *mPresetManager;
}

bool Disstortion::activate(double sampleRate, uint32_t, uint32_t) noexcept {
    LOG_INFO("dsp", "[Disstortion::activate]");
    std::ranges::for_each(mDistoProcessors, [&](auto& proc) { proc.setSampleRate(sampleRate); });
    // The audio thread is not running yet: make sure the DSP starts with the current values.
    syncDspFromParameters();
    std::ranges::for_each(mDistoProcessors, [&](auto& proc) { proc.reset(); });
    return true;
}

void Disstortion::reset() noexcept {
    LOG_INFO("dsp", "[Disstortion::reset]");
    std::ranges::for_each(mDistoProcessors, [&](auto& proc) { proc.reset(); });
}

clap_process_status Disstortion::process(const clap_process* process) noexcept {
    const utils::ScopedNoDenormals no_denormals;
    mHasDirtyParams = false;

    // Changes coming from the UI are applied at the beginning of the block.
    handleEventsFromUIQueue(process->out_events);

    // Host events are sample accurate: render the audio up to each event, then apply it.
    // CLAP guarantees the events are sorted by time.
    const auto* in_events = process->in_events;
    const uint32_t frames = process->frames_count;
    const uint32_t nb_events = in_events->size(in_events);
    uint32_t current_frame = 0;
    for (uint32_t i = 0; i < nb_events; ++i) {
        const auto* hdr = in_events->get(in_events, i);
        const uint32_t event_frame = std::min(hdr->time, frames);
        if (event_frame > current_frame) {
            renderAudio(process, current_frame, event_frame);
            current_frame = event_frame;
        }
        handleInputEvent(hdr);
    }
    if (current_frame < frames) {
        renderAudio(process, current_frame, frames);
    }

    // Ask the host to call onMainThread() so that the UI reflects the automated values.
    if (mHasDirtyParams && !mMainThreadCallbackRequested.exchange(true, std::memory_order_acq_rel)) {
        _host.requestCallback();
    }

    // Lets the host stop calling process() once the output is silent (and wake us up when input comes back).
    return CLAP_PROCESS_CONTINUE_IF_NOT_QUIET;
}

void Disstortion::renderAudio(const clap_process* process, uint32_t start, uint32_t end) {
    if (process->audio_outputs_count == 0 || start >= end) {
        return;
    }
    const auto& out = process->audio_outputs[0];
    const auto* in = process->audio_inputs_count > 0 ? &process->audio_inputs[0] : nullptr;

    const uint32_t in_channels = in ? in->channel_count : 0;
    const uint32_t out_channels = out.channel_count;
    const uint32_t nb_frames = end - start;

    // If no input, output silence
    if (in_channels == 0) {
        for (uint32_t ch = 0; ch < out_channels; ++ch) {
            std::fill_n(out.data32[ch] + start, nb_frames, 0.0f);
        }
        return;
    }

    const uint32_t proc_channels = std::min({in_channels, out_channels, static_cast<uint32_t>(mDistoProcessors.size())});

    for (uint32_t ch = 0; ch < proc_channels; ++ch) {
        auto& proc = mDistoProcessors[ch];
        float* out_ch = out.data32[ch];
        const float* in_ch = in->data32[ch];
        for (uint32_t f = start; f < end; ++f) {
            out_ch[f] = static_cast<float>(proc.process(static_cast<double>(in_ch[f])));
        }
    }

    // If mono-in and more outputs, duplicate left to others
    if (in_channels == 1 && out_channels > 1) {
        const float* left = out.data32[0] + start;
        for (uint32_t ch = 1; ch < out_channels; ++ch) {
            std::copy_n(left, nb_frames, out.data32[ch] + start);
        }
    } else if (out_channels > proc_channels) {
        // Zero any remaining output channels to avoid garbage/noise
        for (uint32_t ch = proc_channels; ch < out_channels; ++ch) {
            std::fill_n(out.data32[ch] + start, nb_frames, 0.0f);
        }
    }
}

void Disstortion::handleInputEvent(const clap_event_header* hdr) {
    if (hdr->space_id != CLAP_CORE_EVENT_SPACE_ID || hdr->type != CLAP_EVENT_PARAM_VALUE) {
        return;
    }
    const auto* param_event = reinterpret_cast<const clap_event_param_value*>(hdr);
    auto* param = mParameters.getParamById(param_event->param_id);
    if (param == nullptr) {
        return;
    }
    // The value comes from the host: store it, apply it, and flag it for the UI.
    param->setValue(param_event->value);
    param->markDirty();
    mHasDirtyParams = true;
    applyParameterToDsp(param_event->param_id, param->getValue());
}

void Disstortion::handleEventsFromUIQueue(const clap_output_events* out_events) {
    // The parameter values have already been stored (and the UI notified) on the main thread,
    // here we only forward them to the DSP and to the host.
    UIEvent ui_event{};
    while (mEventsQueue.try_dequeue(ui_event)) {
        switch (ui_event.type) {
        case UIEvent::GESTURE_BEGIN:
        case UIEvent::GESTURE_END: {
            clap_event_param_gesture evt{};
            evt.header.size = sizeof(clap_event_param_gesture);
            evt.header.type = ui_event.type == UIEvent::GESTURE_BEGIN ? CLAP_EVENT_PARAM_GESTURE_BEGIN
                                                                      : CLAP_EVENT_PARAM_GESTURE_END;
            evt.header.time = 0;
            evt.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            evt.header.flags = 0;
            evt.param_id = ui_event.id;
            out_events->try_push(out_events, &evt.header);
            break;
        }
        case UIEvent::ADJUST_VALUE: {
            applyParameterToDsp(ui_event.id, ui_event.value);
            clap_event_param_value evt{};
            evt.header.size = sizeof(clap_event_param_value);
            evt.header.type = CLAP_EVENT_PARAM_VALUE;
            evt.header.time = 0;
            evt.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            evt.header.flags = 0;
            evt.param_id = ui_event.id;
            evt.cookie = nullptr;
            evt.note_id = -1;
            evt.port_index = -1;
            evt.channel = -1;
            evt.key = -1;
            evt.value = ui_event.value;
            out_events->try_push(out_events, &evt.header);
            break;
        }
        case UIEvent::SYNC_VALUE:
            applyParameterToDsp(ui_event.id, ui_event.value);
            break;
        }
    }
}

void Disstortion::applyParameterToDsp(clap_id param_id, double value) {
    for (auto& proc : mDistoProcessors) {
        proc.setParameter(param_id, value);
    }
}

void Disstortion::syncDspFromParameters() {
    for (const auto& param : mParameters.getParams()) {
        applyParameterToDsp(param->getInfo().id, param->getValue());
    }
}

void Disstortion::onMainThread() noexcept {
    // Reset the flag first so that changes happening during the notification trigger a new callback.
    mMainThreadCallbackRequested.store(false, std::memory_order_release);
    for (const auto& param : mParameters.getParams()) {
        if (param->consumeDirty()) {
            param->notifyAllListeners();
        }
    }
}

bool Disstortion::isValidParamId(clap_id paramId) const noexcept {
    return mParameters.isValidParamId(paramId);
}

void Disstortion::paramsFlush(const clap_input_events* in, const clap_output_events* out) noexcept {
    // Called on the audio thread when active (but not processing), or on the main thread when inactive.
    mHasDirtyParams = false;
    handleEventsFromUIQueue(out);
    const uint32_t nb_events = in->size(in);
    for (uint32_t i = 0; i < nb_events; ++i) {
        handleInputEvent(in->get(in, i));
    }
    if (mHasDirtyParams && !mMainThreadCallbackRequested.exchange(true, std::memory_order_acq_rel)) {
        _host.requestCallback();
    }
}

bool Disstortion::paramsInfo(uint32_t paramIndex, clap_param_info* info) const noexcept {
    const auto* param = mParameters.getParamByIndex(paramIndex);
    if (param == nullptr) {
        return false;
    }
    *info = param->getInfo();
    return true;
}

// These are noexcept: an unknown id (e.g. from an old project) or a text that can't be parsed must return
// false, never throw (an exception would call std::terminate and take the host down).
bool Disstortion::paramsValue(clap_id paramId, double* value) noexcept {
    const auto* param = mParameters.getParamById(paramId);
    if (param == nullptr) {
        return false;
    }
    *value = param->getValue();
    return true;
}

bool Disstortion::paramsValueToText(clap_id paramId, double value, char* display, uint32_t size) noexcept {
    const auto* param = mParameters.getParamById(paramId);
    if (param == nullptr) {
        return false;
    }
    snprintf(display, size, "%s", param->getValueType().toText(value).c_str());
    return true;
}

bool Disstortion::paramsTextToValue(clap_id paramId, const char* display, double* value) noexcept {
    const auto* param = mParameters.getParamById(paramId);
    if (param == nullptr || display == nullptr) {
        return false;
    }
    const auto parsed = param->getValueType().toValue(display);
    if (!parsed) {
        return false;
    }
    *value = *parsed;
    return true;
}

bool Disstortion::audioPortsInfo(uint32_t index, bool isInput, clap_audio_port_info* info) const noexcept {
    if (index != 0) {
        return false;
    }

    if (isInput) {
        // Input port configuration
        info->id = 0;
        snprintf(info->name, sizeof(info->name), "%s", "Audio Input");
        info->flags = CLAP_AUDIO_PORT_IS_MAIN;
        info->channel_count = kNbInChannels;
        info->port_type = CLAP_PORT_STEREO;
        info->in_place_pair = 0; // Paired with output port 0 for in-place processing
    } else {
        // Output port configuration
        info->id = 0;
        snprintf(info->name, sizeof(info->name), "%s", "Audio Output");
        info->flags = CLAP_AUDIO_PORT_IS_MAIN;
        info->channel_count = kNbOutChannels;
        info->port_type = CLAP_PORT_STEREO;
        info->in_place_pair = 0; // Paired with input port 0 for in-place processing
    }

    return true;
}

bool Disstortion::stateSave(const clap_ostream* stream) noexcept {
    const auto j = mPresetManager->getSessionState();
    LOG_DEBUG("param", "[stateSave] -> {}", j.dump(4));
    return utils::writeToClapStream(j.dump(), stream);
}

bool Disstortion::stateLoad(const clap_istream* stream) noexcept {
    const auto buffer = utils::readFromClapStream(stream);
    if (!buffer) {
        return false;
    }
    return mPresetManager->loadSessionState(buffer->data());
}

#ifdef __linux__
void Disstortion::onPosixFd(int fd, clap_posix_fd_flags_t flags) noexcept {
    if (mEditor && mEditor->window()) {
        mEditor->window()->processPluginFdEvents();
    }
}
#endif

bool Disstortion::guiIsApiSupported(const char* api, bool is_floating) noexcept {
    // Floating windows would need guiSetTransient/guiShow/guiHide and a parent-less visage window.
    if (is_floating) {
        return false;
    }
#ifdef _WIN32
    if (strcmp(api, CLAP_WINDOW_API_WIN32) == 0) {
        return true;
    }
#elif __APPLE__
    if (strcmp(api, CLAP_WINDOW_API_COCOA) == 0) {
        return true;
    }
#elif __linux__
    if (strcmp(api, CLAP_WINDOW_API_X11) == 0) {
        return true;
    }
#endif
    return false;
}

bool Disstortion::guiCreate(const char* api, bool is_floating) noexcept {
    LOG_INFO("ui", "[guiCreate]");
    if (is_floating) {
        return false;
    }
    if (mEditor) {
        return true;
    }
    mEditor = std::make_unique<gui::DisstortionEditor>(*this);
    mEditor->setWindowDimensions(gui::DisstortionEditor::kWidth, gui::DisstortionEditor::kHeight);
    mEditor->onWindowContentsResized() = [this] {
        _host.guiRequestResize(mEditor->pluginWidth(), mEditor->pluginHeight());
    };
    return true;
}

void Disstortion::guiDestroy() noexcept {
#if __linux__
    if (mEditor && mEditor->window() && _host.canUsePosixFdSupport()) {
        _host.posixFdSupportUnregister(mEditor->window()->posixFd());
    }
#endif
    if (mEditor) {
        mEditor->close();
        // Destroy it so that its parameter listeners are removed and a fresh editor is built on the next guiCreate.
        mEditor.reset();
    }
}

bool Disstortion::guiSetParent(const clap_window* window) noexcept {
    if (mEditor == nullptr) {
        return false;
    }
    mEditor->show(window->ptr);
#if __linux__
    if (_host.canUsePosixFdSupport() && mEditor->window()) {
        int fd_flags = CLAP_POSIX_FD_READ | CLAP_POSIX_FD_WRITE | CLAP_POSIX_FD_ERROR;
        return _host.posixFdSupportRegister(mEditor->window()->posixFd(), fd_flags);
    }
#endif
    return true;
}

bool Disstortion::guiGetResizeHints(clap_gui_resize_hints_t* hints) noexcept {
    if (mEditor == nullptr) {
        return false;
    }
    // The editor has a fixed size. If resizing is added, the aspect ratio is width:height (it was reported swapped).
    hints->can_resize_horizontally = false;
    hints->can_resize_vertically = false;
    hints->preserve_aspect_ratio = false;
    return true;
}

bool Disstortion::guiAdjustSize(uint32_t* width, uint32_t* height) noexcept {
    if (mEditor == nullptr) {
        return false;
    }
    if (mEditor->isFixedAspectRatio()) {
        mEditor->adjustWindowDimensions(width, height, false, false);
    } else {
        mEditor->setPluginDimensions(*width, *height);
    }
    return true;
}

bool Disstortion::guiSetSize(uint32_t width, uint32_t height) noexcept {
    if (mEditor == nullptr) {
        return false;
    }
    mEditor->setPluginDimensions(width, height);
    return true;
}

bool Disstortion::guiGetSize(uint32_t* width, uint32_t* height) noexcept {
    if (mEditor == nullptr) {
        return false;
    }
    *width = mEditor->pluginWidth();
    *height = mEditor->pluginHeight();
    return true;
}

void Disstortion::requestParamsFlush() const {
    if (_host.canUseParams()) {
        _host.paramsRequestFlush();
    }
}

// In/out link: when the input gain is changed from the UI, the output gain moves by the opposite amount
// (in dB), as its own gesture so the host records it. The output can still be changed alone, and host
// automation of the input doesn't move the output.
bool Disstortion::isGainLinkedTo(clap_id param_id) const {
    return param_id == params::eInGain && getParameter(params::eGainLink)->getValue() > .5;
}

void Disstortion::beginParameterChange(clap_id param_id) {
    mEventsQueue.enqueue(UIEvent{UIEvent::GESTURE_BEGIN, param_id, 0.0});
    if (isGainLinkedTo(param_id)) {
        mEventsQueue.enqueue(UIEvent{UIEvent::GESTURE_BEGIN, params::eOutGain, 0.0});
    }
    requestParamsFlush();
}

void Disstortion::updateParameterChange(clap_id param_id, double value) {
    auto* param = getParameter(param_id);
    if (param == nullptr) {
        return;
    }
    const double previous = param->getValue();
    param->setValue(value);
    // We're on the main thread: every UI element attached to this parameter can be updated right away.
    param->notifyAllListeners();
    mEventsQueue.enqueue(UIEvent{UIEvent::ADJUST_VALUE, param_id, param->getValue()});
    requestParamsFlush();

    if (isGainLinkedTo(param_id)) {
        const auto& in_type = param->getValueType();
        const double delta_db = in_type.denormalizedValue(param->getValue()) - in_type.denormalizedValue(previous);
        auto* out = getParameter(params::eOutGain);
        const auto& out_type = out->getValueType();
        // Stops at the end of the output range (setValue clamps): the two knobs are then out of step.
        updateParameterChange(params::eOutGain, out_type.normalizedValue(out_type.denormalizedValue(out->getValue()) - delta_db));
    }
}

void Disstortion::endParameterChange(clap_id param_id) {
    mEventsQueue.enqueue(UIEvent{UIEvent::GESTURE_END, param_id, 0.0});
    if (isGainLinkedTo(param_id)) {
        mEventsQueue.enqueue(UIEvent{UIEvent::GESTURE_END, params::eOutGain, 0.0});
    }
    requestParamsFlush();
}

void Disstortion::setParameterFromMainThread(clap_id param_id, double value) {
    auto* param = getParameter(param_id);
    if (param == nullptr) {
        return;
    }
    param->setValue(value);
    param->notifyAllListeners();
    mEventsQueue.enqueue(UIEvent{UIEvent::SYNC_VALUE, param_id, param->getValue()});
}

void Disstortion::endMainThreadParameterChanges() {
    if (_host.canUseParams()) {
        // The host re-reads all the values (without recording automation), and we get a chance
        // to forward the queued values to the DSP even if no audio is being processed.
        _host.paramsRescan(CLAP_PARAM_RESCAN_VALUES);
        _host.paramsRequestFlush();
    }
}

} // namespace stfefane
