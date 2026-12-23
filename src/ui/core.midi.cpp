#include "core.midi.h"
#include "core/config.h"
#include "daisy.h"
#include "core/config.h"
#include "expose.h"
#include "transfer/protocol.h"

using namespace spotykach;
using namespace daisy;

CoreMIDI::CoreMIDI(Hardware& hw, Core& core):
_hw     { hw },
_core   { core }
{}

void CoreMIDI::send_clock()
{
    _hw.midi_uart.EnqueueMessage(MidiTxMessage::SystemRealtimeClock());
    _hw.midi_usb.EnqueueMessage(MidiTxMessage::SystemRealtimeClock());
}
void CoreMIDI::send_start()
{
    _hw.midi_uart.EnqueueMessage(MidiTxMessage::SystemRealtimeStart());
    _hw.midi_usb.EnqueueMessage(MidiTxMessage::SystemRealtimeStart());
}
void CoreMIDI::send_stop()
{
    _hw.midi_uart.EnqueueMessage(MidiTxMessage::SystemRealtimeStop());
    _hw.midi_usb.EnqueueMessage(MidiTxMessage::SystemRealtimeStop());
}
void CoreMIDI::transmit()
{
    // Modified libDaisy MIDI handlers require explicit call to transmit
    // enqueued messages instead of blocking every time a message is sent
    _hw.midi_uart.TransmitEnqueuedMessages();
    #ifndef DEBUG
    _hw.midi_usb.TransmitEnqueuedMessages();
    #endif
}


uint8_t CoreMIDI::process()
{
    uint8_t clocks = 0;

    _hw.midi_uart.Listen();
    while(_hw.midi_uart.HasEvents()) {
        auto event = _hw.midi_uart.PopEvent();
        if (_process_event(event, false) && clocks < UINT8_MAX) ++clocks;
    }

    #ifndef DEBUG
    _hw.midi_usb.Listen();
    while(_hw.midi_usb.HasEvents()) {
        auto event = _hw.midi_usb.PopEvent();
        if (_process_event(event, true) && clocks < UINT8_MAX) ++clocks;
    }

    if (_transfer_reply >= 0) {
        uint8_t reply[usb_transfer::sysex::kReplySize];
        auto size = usb_transfer::sysex::reply(transfer::kSysExSignature, static_cast<uint8_t>(_transfer_reply), reply);
        _hw.midi_usb.SendMessage(reply, size);
        _transfer_reply = -1;
    }
    #endif
    
    return clocks;
}
bool CoreMIDI::_process_event(daisy::MidiEvent& event, const bool is_usb)
{
    switch(event.type) {
        case MidiMessageType::SystemCommon: {
            if (is_usb && event.sc_type == SystemCommonType::SystemExclusive) _process_sysex(event);
            return false;
        }

        case MidiMessageType::SystemRealTime: {
            return _process_realtime(event); 
        }
        
        case MidiMessageType::NoteOn: {
            auto e = event.AsNoteOn();
            _process_note_on(e);
            return false;
        }

        case MidiMessageType::ControlChange: {
            auto e = event.AsControlChange();
            _process_cc(e);
            return false;
        }

        default: 
            return false;
    }
}

void CoreMIDI::_process_note_on(daisy::NoteOnEvent& note_on)
{
    if (!_on_note_on) return;
    // Both decks can share a channel: each one that matches gets the note.
    auto& c = Config::dynamic();
    for (auto ref: { Deck::A, Deck::B }) {
        if (note_on.channel == c.midi_channel(ref)) _on_note_on(ref, note_on.note);
    }
}

void CoreMIDI::_process_sysex(daisy::MidiEvent& event)
{
    // Data comes without the F0/F7 framing
    if (usb_transfer::sysex::is_enter(transfer::kSysExSignature, event.sysex_data, event.sysex_message_len)) {
        _transfer_requested = true;
    }
}

bool CoreMIDI::_process_realtime(daisy::MidiEvent& event)
{
    auto& c = Config::dynamic();

    switch (event.srt_type) {
        case SystemRealTimeType::TimingClock: return true;
        case SystemRealTimeType::Start:
        case SystemRealTimeType::Continue: {
            _core.driver().reset();
            if (c.midi_play_stop(Deck::A) && !_core.deck(Deck::A).is_empty()) _core.deck(Deck::A).play();
            if (c.midi_play_stop(Deck::B) && !_core.deck(Deck::B).is_empty()) _core.deck(Deck::B).play();    
            break;
        }

        case SystemRealTimeType::Stop: {
            if (c.midi_play_stop(Deck::A)) _core.deck(Deck::A).stop();
            if (c.midi_play_stop(Deck::B)) _core.deck(Deck::B).stop();
            break;
        }

        default: break;
    }
    
    return false;
}

void CoreMIDI::_process_cc(daisy::ControlChangeEvent& event)
{
    // Crossfade has no deck: it works from any channel and is applied once.
    if (event.control_number == CC::CrossFade) {
        if (_on_cc) _on_cc(Deck::Count, CC::CrossFade, std::clamp(event.value / 127.f, 0.f, 1.f));
        return;
    }
    // Both decks can share a channel: each one that matches gets the CC.
    // A channel neither deck uses is ignored, as the handlers index
    // per-deck arrays with the deck.
    auto& c = Config::dynamic();
    for (auto ref: { Deck::A, Deck::B }) {
        if (event.channel == c.midi_channel(ref)) _process_deck_cc(ref, event);
    }
}

void CoreMIDI::_process_deck_cc(const Deck::Ref ref, const daisy::ControlChangeEvent& event)
{
    switch (event.control_number) {
        case CC::RecExt: {
            if (event.value > 0 && _on_record) _on_record(ref, false); 
            break;
        }
        case CC::RecInt: {
            if (event.value > 0 && _on_record) _on_record(ref, true); 
            break;
        }
        case CC::Fwd: {
            if (event.value > 0 && _on_play) _on_play(ref, false); 
            break;
        }
        case CC::Rev: {
            if (event.value > 0 && _on_play) _on_play(ref, true); 
            break;
        }
        default: 
            if (_on_cc) _on_cc(ref, (CC)event.control_number, std::clamp(event.value / 127.f, 0.f, 1.f));
    }
}
