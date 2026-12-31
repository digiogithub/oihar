// Plain C face of the WebRTC audio processor: echo cancellation, noise suppression, high pass.
// 16 kHz mono, frames of 10 ms (160 samples).
#include <cstdint>
#include "api/scoped_refptr.h"
#include "modules/audio_processing/include/audio_processing.h"

using webrtc::AudioProcessing;
using webrtc::StreamConfig;

struct apm {
    rtc::scoped_refptr<AudioProcessing> p;
};

extern "C" void *oh_apm_new(int echo, int noise) {
    webrtc::AudioProcessing::Config c;
    c.high_pass_filter.enabled = true;
    c.echo_canceller.enabled = echo != 0;
    c.noise_suppression.enabled = noise != 0;
    c.noise_suppression.level = AudioProcessing::Config::NoiseSuppression::kModerate;
    auto *a = new apm{webrtc::AudioProcessingBuilder().SetConfig(c).Create()};
    if (!a->p) {
        delete a;
        return nullptr;
    }
    return a;
}

extern "C" void oh_apm_free(void *h) { delete static_cast<apm *>(h); }

// `far` is what the loudspeakers play and `near` is the microphone, cleaned in place.
extern "C" int oh_apm_frame(void *h, float *near, const float *far) {
    auto *a = static_cast<apm *>(h);
    const StreamConfig s(16000, 1);
    float unused[160];
    const float *f = far;
    float *u = unused, *n = near;
    int e = a->p->ProcessReverseStream(&f, s, s, &u);
    a->p->set_stream_delay_ms(0);
    int r = a->p->ProcessStream(&n, s, s, &n);
    return e ? e : r;
}
