#include "capture.h"

#include <cmath>

// PipeWire's headers trip -Wextra in C++.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>

namespace {

const pw_stream_events &streamEvents() {
    static const pw_stream_events events = [] {
        pw_stream_events e{};
        e.version = PW_VERSION_STREAM_EVENTS;
        e.state_changed = [](void *data, pw_stream_state, pw_stream_state state, const char *error) {
            static_cast<Capture *>(data)->stateChanged(state, error);
        };
        e.process = [](void *data) { static_cast<Capture *>(data)->process(); };
        return e;
    }();
    return events;
}

} // namespace

Capture::Capture(QObject *parent) : QObject(parent) {
    pw_init(nullptr, nullptr);
    // PipeWire restarts with an update or a crash; come back when it does.
    m_retry.setSingleShot(true);
    m_retry.setInterval(2000);
    connect(&m_retry, &QTimer::timeout, this, &Capture::start);
    connect(this, &Capture::failed, &m_retry, qOverload<>(&QTimer::start));
}

Capture::~Capture() {
    stop();
    pw_deinit();
}

void Capture::start() {
    stop();
    m_loop = pw_thread_loop_new("wavelay-audio", nullptr);
    if (!m_loop) {
        emit failed("pw_thread_loop_new");
        return;
    }
    pw_thread_loop_lock(m_loop);
    pw_thread_loop_start(m_loop);
    m_stream = pw_stream_new_simple(
        pw_thread_loop_get_loop(m_loop), "Wavelay",
        pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Music",
                          PW_KEY_APP_NAME, "Wavelay", PW_KEY_APP_ICON_NAME, "wavelay",
                          // The output's sound rather than a microphone's, without keeping it awake.
                          PW_KEY_STREAM_CAPTURE_SINK, "true", PW_KEY_NODE_PASSIVE, "true", nullptr),
        &streamEvents(), this);

    int result = -1;
    if (m_stream) {
        uint8_t buffer[1024];
        spa_pod_builder builder;
        spa_pod_builder_init(&builder, buffer, sizeof buffer);
        spa_audio_info_raw info{};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.rate = 48000;
        info.channels = 2;
        info.position[0] = SPA_AUDIO_CHANNEL_FL;
        info.position[1] = SPA_AUDIO_CHANNEL_FR;
        const spa_pod *params[] = {spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &info)};
        // Without RT_PROCESS the callbacks come on the loop's own thread, where
        // emitting a signal is fine.
        result = pw_stream_connect(m_stream, PW_DIRECTION_INPUT, PW_ID_ANY,
                                   pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), params, 1);
    }
    pw_thread_loop_unlock(m_loop);
    if (result < 0)
        emit failed("PipeWire");
}

void Capture::stop() {
    if (!m_loop)
        return;
    pw_thread_loop_lock(m_loop);
    if (m_stream)
        pw_stream_destroy(m_stream);
    pw_thread_loop_unlock(m_loop);
    pw_thread_loop_stop(m_loop);
    pw_thread_loop_destroy(m_loop);
    m_stream = nullptr;
    m_loop = nullptr;
}

void Capture::stateChanged(int state, const char *error) {
    if (state == PW_STREAM_STATE_ERROR)
        emit failed(QString::fromUtf8(error));
    else if (state == PW_STREAM_STATE_PAUSED || state == PW_STREAM_STATE_STREAMING)
        emit running();
}

void Capture::process() {
    pw_buffer *buffer = pw_stream_dequeue_buffer(m_stream);
    if (!buffer)
        return;
    const spa_data &data = buffer->buffer->datas[0];
    if (data.data && data.chunk) {
        const uint32_t offset = std::min(data.chunk->offset, data.maxsize);
        const uint32_t size = std::min(data.chunk->size, data.maxsize - offset);
        const auto *samples = reinterpret_cast<const float *>(static_cast<const uint8_t *>(data.data) + offset);
        const int64_t frames = size / (2 * sizeof(float));
        m_ring.write(samples, frames);
        if (m_waiting) {
            for (int64_t i = 0; i < frames * 2; ++i) {
                if (std::abs(samples[i]) > .0008f) {
                    m_waiting = false;
                    emit soundStarted();
                    break;
                }
            }
        }
    }
    pw_stream_queue_buffer(m_stream, buffer);
}
#pragma GCC diagnostic pop
