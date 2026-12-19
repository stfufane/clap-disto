#pragma once

#include <array>
#include <atomic>
#include <clap/helpers/plugin.hh>
#include <readerwriterqueue.h>

#include "dsp/MultiDisto.h"
#include "gui/DisstortionEditor.h"
#include "params/Parameters.h"

namespace stfefane {

namespace presets {
class PresetManager;
}

using ClapPluginBase =
    clap::helpers::Plugin<clap::helpers::MisbehaviourHandler::Terminate, clap::helpers::CheckingLevel::Maximal>;

class Disstortion : public ClapPluginBase {
public:
    static clap_plugin_descriptor descriptor;

    explicit Disstortion(const clap_host* host);
    ~Disstortion() override = default;

    presets::PresetManager& getPresetManager() const;

#ifdef __linux__
    bool implementsPosixFdSupport() const noexcept override { return true; }
    void onPosixFd(int fd, clap_posix_fd_flags_t flags) noexcept override;
#endif

protected:
    bool activate(double sampleRate, uint32_t /*minFrames*/, uint32_t maxFrames) noexcept override;
    void reset() noexcept override;
    clap_process_status process(const clap_process* process) noexcept override;
    void onMainThread() noexcept override;

    /**
     * @name params related methods
     * @{
     */
    [[nodiscard]] bool implementsParams() const noexcept override { return true; }
    [[nodiscard]] bool isValidParamId(clap_id paramId) const noexcept override;
    [[nodiscard]] uint32_t paramsCount() const noexcept override { return mParameters.count(); }
    void paramsFlush(const clap_input_events* in, const clap_output_events* out) noexcept override;
    bool paramsInfo(uint32_t paramIndex, clap_param_info* info) const noexcept override;
    bool paramsValue(clap_id paramId, double* value) noexcept override;
    bool paramsValueToText(clap_id paramId, double value, char *display,
                           uint32_t size) noexcept override;
    bool paramsTextToValue(clap_id paramId, const char *display, double *value) noexcept override;

    /**
     * @name audio ports related methods
     * @{
     */
    [[nodiscard]] bool implementsAudioPorts() const noexcept override { return true; }
    [[nodiscard]] uint32_t audioPortsCount(bool /* isInput */) const noexcept override { return 1; }
    bool audioPortsInfo(uint32_t index, bool isInput, clap_audio_port_info* info) const noexcept override;
    /** @} */

    /**
     * @name state related methods
     * @{
     */
    [[nodiscard]] bool implementsState() const noexcept override { return true; }
    bool stateSave(const clap_ostream* stream) noexcept override;
    bool stateLoad(const clap_istream* stream) noexcept override;
    /** @} */

    /**
     * @name GUI related methods
     * @{
     */
    [[nodiscard]] bool implementsGui() const noexcept override { return true; }

    bool guiIsApiSupported(const char* api, bool is_floating) noexcept override;
    bool guiCreate(const char* api, bool is_floating) noexcept override;
    void guiDestroy() noexcept override;
    bool guiSetParent(const clap_window* window) noexcept override;
    bool guiSetScale(double scale) noexcept override { return false; }
    [[nodiscard]] bool guiCanResize() const noexcept override { return false; }
    bool guiGetResizeHints(clap_gui_resize_hints_t* hints) noexcept override;
    bool guiAdjustSize(uint32_t* width, uint32_t* height) noexcept override;
    bool guiSetSize(uint32_t width, uint32_t height) noexcept override;
    bool guiGetSize(uint32_t* width, uint32_t* height) noexcept override;
    /** @} */

public:
    [[nodiscard]] const params::Parameters& getParameters() const noexcept { return mParameters; }
    [[nodiscard]] params::Parameter* getParameter(clap_id param_id) const noexcept {
        return mParameters.getParamById(param_id);
    }

    /**
     * @name [main-thread] parameter changes coming from the UI (user gestures).
     * The value is stored and the UI notified immediately, then the change is forwarded
     * to the audio thread which applies it to the DSP and reports it to the host.
     * @{
     */
    void beginParameterChange(clap_id param_id);
    void updateParameterChange(clap_id param_id, double value);
    void endParameterChange(clap_id param_id);
    [[nodiscard]] bool isGainLinkedTo(clap_id param_id) const;
    /** @} */

    /**
     * @name [main-thread] bulk parameter changes (preset or state loading).
     * Call setParameterFromMainThread() for every value, then endMainThreadParameterChanges() once.
     * The host is told to rescan the values instead of receiving automation-like events.
     * @{
     */
    void setParameterFromMainThread(clap_id param_id, double value);
    void endMainThreadParameterChanges();
    /** @} */

    struct UIEvent
    {
        enum EventType
        {
            GESTURE_BEGIN,
            GESTURE_END,
            ADJUST_VALUE, // Applied to the DSP and reported to the host
            SYNC_VALUE    // Applied to the DSP only (the host is notified through a params rescan)
        } type;
        uint32_t id;
        double value;
    };
    typedef moodycamel::ReaderWriterQueue<UIEvent, 4096> UIEventsQueue;

    static constexpr uint32_t kNbInChannels = 2;
    static constexpr uint32_t kNbOutChannels = 2;

private:
    void requestParamsFlush() const;

    // [audio-thread] or [main-thread] while not active
    void handleInputEvent(const clap_event_header* hdr);
    void handleEventsFromUIQueue(const clap_output_events* out_events);
    void applyParameterToDsp(clap_id param_id, double value);
    void renderAudio(const clap_process* process, uint32_t start, uint32_t end);

    // [main-thread] while not active
    void syncDspFromParameters();

    params::Parameters mParameters;
    std::unique_ptr<presets::PresetManager> mPresetManager;

    std::unique_ptr<gui::DisstortionEditor> mEditor;

    UIEventsQueue mEventsQueue;
    // Set by the audio thread when some parameters have been flagged dirty and the main thread
    // has to notify the UI. Avoids flooding the host with callback requests.
    std::atomic<bool> mMainThreadCallbackRequested{false};
    bool mHasDirtyParams = false; // [audio-thread] local to a process/flush call

    std::array<dsp::MultiDisto, kNbOutChannels> mDistoProcessors;

};
} // namespace stfefane
