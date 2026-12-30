#include "app.h"

#include <functional>

#include "common.h"
#include "memory/settings.h"
#include "hw/hardware.h"
#include "ui/core.ui.h"
#include "core/core.h"
#include "memory/storage.h"
#include "transfer/usb.transfer.h"
#include "core/governor.h"
#include "expose.h"

// #define METER
#ifdef METER
#include "meter.h"
#endif

using namespace daisy;
using namespace infrasonic;

namespace spotykach {

class AppImpl {
  public:
    AppImpl():
    _ui     { CoreUI(_hw, _core, _settings, _storage) }
    {}

    ~AppImpl() = default;

    void Init();
    void Loop();
    void mod_src(float& out0, float& out1) {
        _core.mod(Deck::A).process(out0);
        _core.mod(Deck::B).process(out1);

        _ui.set_lfo(out0, out1);
    }
    Core& core() { return _core; }
    CoreUI& ui() { return _ui; }
    bool is_transfer() const { return _usb_transfer.is_active(); }

    void ProcessAudio(AudioHandle::InputBuffer  in,
                      AudioHandle::OutputBuffer out,
                      size_t                    size);

  private:
    NOCOPY(AppImpl)

    static constexpr uint32_t kBootMuteSamples = 2304; // 48 ms @ 48 kHz (masks codec startup/HPF settling & initial dry-path step)
    static constexpr uint32_t kBootFadeSamples = 1152; // 24 ms smoothstep fade-in
    static constexpr uint32_t kBootFadeEnd     = kBootMuteSamples + kBootFadeSamples;

    __attribute__((noinline))
    void _apply_boot_fade(AudioHandle::OutputBuffer out, size_t size);

    #if DEBUG
    StopwatchTimer _log_timer;
    void logDebugInfo();
    #endif
    bool _log_enabled;
    uint32_t _block_cycles_budget;
    uint32_t _boot_samples { 0 };

    Core        _core;
    CoreUI      _ui;
    Hardware    _hw;
    Settings    _settings;
    Storage     _storage;
    USBTransfer _usb_transfer { _hw, _core, _ui, _storage };
};
};

using namespace spotykach;

static AppImpl impl;

static int8_t leds_update_counter = 0;
void T5Callback(void* data) 
{
    if (!impl.is_transfer()) {
        impl.ui().process_gate_in();
        impl.core().prepare();
        impl.ui().midi().transmit();
    }
    if (leds_update_counter++ == 3) {
        leds_update_counter = 0;
        impl.ui().render_leds();
    }
};

//According to GetPClk2Freq docs, timers run at the frequency twice faster
//as their peripheral frequency. So call_freq_hz should be twise smaller 
//then synclock period.
TimerHandle tim5_handle;
void StartT5Callback(TimerHandle::PeriodElapsedCallback cb, uint32_t call_freq_hz) {
    TimerHandle::Config timcfg;
    timcfg.periph = TimerHandle::Config::Peripheral::TIM_5;
    timcfg.dir = TimerHandle::Config::CounterDir::UP;
    timcfg.period = System::GetPClk2Freq() / call_freq_hz;
    timcfg.enable_irq = true;
    tim5_handle.Init(timcfg);
    tim5_handle.SetCallback(cb);
    tim5_handle.Start();
};

void DACCallback(uint16_t **out, size_t size) 
{
    for (size_t i = 0; i < size; i++) {
        float out_a = 0;
        float out_b = 0;
        impl.mod_src(out_a, out_b);
        uint16_t a = __USAT(out_a * (1 << 12), 12);
        uint16_t b = __USAT(out_b * (1 << 12), 12);

        out[0][i] = a;
        out[1][i] = b;
    }
};

static void AudioCallback(AudioHandle::InputBuffer  in,
                          AudioHandle::OutputBuffer out,
                          size_t                    size)
{
    impl.ProcessAudio(in, out, size);
};

// The DWT cycle counter measures the audio callback's load for the governor.
static void EnableCycleCounter()
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR = 0xC5ACCE55; // unlock, needed on the Cortex-M7
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

void AppImpl::Init() 
{
    auto sample_rate = 48000;
    auto block_size = 96;
    _hw.Init(sample_rate, block_size);
    // After _hw.Init: it sets the clock to 480 MHz, SystemCoreClock is the 64 MHz reset value before.
    EnableCycleCounter();
    _block_cycles_budget = SystemCoreClock / sample_rate * block_size;
    _core.init(sample_rate, block_size);
    _ui.init();
    
    _storage.init(_core.deck(Deck::A), _core.deck(Deck::B));
    _storage.read_settigs();
    _usb_transfer.init();

    Log::StartLog(false);
#if DEBUG
    _log_timer.Init();
#endif

    StartT5Callback(T5Callback, 250);

    
    _hw.StartDAC(DACCallback);

    _settings.init(_hw);
    _settings.read();
    _ui.calibrate(false);

    auto& audio = _hw.seed.audio_handle;
    audio.SetSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    audio.SetBlockSize(block_size);
    audio.Start(AudioCallback);

    #ifdef METER
    Meter::cpu().load.Init(sample_rate, block_size);
    #endif
}

void AppImpl::Loop()
{
    while(true) {
        // If boot button held for 3s, reset into bootloader mode for update
        if (_hw.GetBootButtonHeldTime() >= 3000)
        {
            System::ResetToBootloader(System::BootloaderMode::DAISY_INFINITE_TIMEOUT);
        }

        if (_usb_transfer.is_active()) {
            _usb_transfer.process();
            continue;
        }

        _ui.process();
        _storage.process();

        #ifndef DEBUG
        _usb_transfer.check_request();
        #endif
        
        #if DEBUG
        if(_log_timer.HasPassedMs(250))
        {
            logDebugInfo();
            _log_timer.Restart();

            #ifdef METER
            auto& loadMeter = Meter::cpu().load;
            const float avgLoad = loadMeter.GetAvgCpuLoad();
            const float maxLoad = loadMeter.GetMaxCpuLoad();
            const float minLoad = loadMeter.GetMinCpuLoad();
            Log::PrintLine("Processing Load %:");
            Log::PrintLine("Max: " FLT_FMT3, FLT_VAR3(maxLoad * 100.0f));
            Log::PrintLine("Avg: " FLT_FMT3, FLT_VAR3(avgLoad * 100.0f));
            Log::PrintLine("Min: " FLT_FMT3, FLT_VAR3(minLoad * 100.0f));
            #endif
        }
        #endif
    }
}

void AppImpl::ProcessAudio(AudioHandle::InputBuffer  in,
                           AudioHandle::OutputBuffer out,
                           size_t                    size)
{
    if (_usb_transfer.is_active()) {
        auto channels = _hw.seed.audio_handle.GetChannels();
        for (size_t ch = 0; ch < channels; ch++) std::fill(out[ch], out[ch] + size, 0.f);
        return;
    }

    #ifdef METER
    Meter::cpu().load.OnBlockStart();
    #endif
    
    const uint32_t block_start = DWT->CYCCNT;

    _hw.ProcessAnalogControls();
    _ui.tick();
    _ui.read_cv();
    _core.process(in, out, size);

    if (_boot_samples < kBootFadeEnd) {
        _apply_boot_fade(out, size);
    }

    const uint32_t block_cycles = DWT->CYCCNT - block_start;
    governor.report(static_cast<float>(block_cycles) / _block_cycles_budget, static_cast<int32_t>(size));

    #ifdef METER
    Meter::cpu().load.OnBlockEnd();
    #endif
}

void AppImpl::_apply_boot_fade(AudioHandle::OutputBuffer out, size_t size)
{
    static constexpr float kInvBootFade = 1.0f / static_cast<float>(kBootFadeSamples);
    #pragma GCC unroll 1
    for (size_t i = 0; i < size; ++i) {
        if (_boot_samples < kBootMuteSamples) {
            out[0][i] = 0.0f;
            out[1][i] = 0.0f;
        }
        else {
            const float t = static_cast<float>(_boot_samples - kBootMuteSamples) * kInvBootFade;
            const float g = t * t * (3.0f - 2.0f * t);
            out[0][i] *= g;
            out[1][i] *= g;
        }
        if (++_boot_samples >= kBootFadeEnd) break;
    }
}

#if DEBUG
void AppImpl::logDebugInfo()
{
    Expose::values().print();

    // float val = hw.GetAnalogControlValue(Hardware::CTRL_PITCH_A);
    // float val = hw.GetControlVoltageValue(Hardware::CV_V_OCT_A);
    // Log::PrintLine(FLT_FMT(5), FLT_VAR(5, val));
    // uint16_t touch = hw.GetMpr121TouchStates();
}
#endif

void Application::Init() 
{
    impl.Init();
}

void Application::Loop() 
{
    impl.Loop();
}
