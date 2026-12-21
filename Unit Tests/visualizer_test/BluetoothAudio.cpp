#include "BluetoothAudio.h"
#include "VisualizerAssets.h"
#include <BluetoothA2DPSink.h>
#include <driver/i2s_std.h>
#include <math.h>

namespace {

const int FFT_N = 512;                  // samples per measurement: 11.6 ms at 44.1 kHz, 86 Hz per bin
const float LOW_HZ = 50, HIGH_HZ = 14000;
const float SILENCE_RMS = 0.003f;       // below this (about -50 dB) it counts as silence
const float GAIN_DECAY = 0.997f;        // the "loudest lately" level forgets slowly: halves in about 3 s
const float GAIN_FLOOR = 2.0f;          // so faint noise is never stretched to full bars
const uint32_t PAUSE_MS = 1500;         // a gap shorter than this doesn't end the "sound for" count

i2s_chan_handle_t speakerOut = nullptr;
uint32_t sampleRate = 44100;

// Used only by the Bluetooth task
float re[FFT_N], im[FFT_N], window[FFT_N];
float mono[FFT_N];
int filled = 0;
int bandLo[VIS_BANDS], bandHi[VIS_BANDS];   // FFT bins of each band
float loudest = GAIN_FLOOR;

// Written by the Bluetooth task, read by loop(): only inside the lock
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
float sharedBands[VIS_BANDS] = {};
uint32_t soundSince = 0;   // millis() when the current stretch of sound began, 0 if none
uint32_t lastSound = 0;    // millis() of the last loud enough measurement, 0 if never
volatile bool streaming = false;

void setBands() {
  float binHz = (float)sampleRate / FFT_N;
  for (int b = 0; b < VIS_BANDS; b++) {
    float from = LOW_HZ * powf(HIGH_HZ / LOW_HZ, (float)b / VIS_BANDS);
    float to = LOW_HZ * powf(HIGH_HZ / LOW_HZ, (float)(b + 1) / VIS_BANDS);
    int after = b == 0 ? 1 : bandHi[b - 1];                // bin 0 is the DC offset, not sound
    bandLo[b] = max(after, (int)(from / binHz));          // never share a bin with the bar on the left
    bandHi[b] = min(FFT_N / 2, max(bandLo[b] + 1, (int)(to / binHz)));
  }
}

// In-place radix-2 FFT
void fft(float *x, float *y, int n) {
  for (int i = 1, j = 0; i < n; i++) {   // bit-reversed order
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { float t = x[i]; x[i] = x[j]; x[j] = t; t = y[i]; y[i] = y[j]; y[j] = t; }
  }
  for (int len = 2; len <= n; len <<= 1) {
    float a = -2 * PI / len, wr = cosf(a), wi = sinf(a);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int p = i + k, q = p + len / 2;
        float tr = x[q] * cr - y[q] * ci, ti = x[q] * ci + y[q] * cr;
        x[q] = x[p] - tr; y[q] = y[p] - ti;
        x[p] += tr; y[p] += ti;
        float nr = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = nr;
      }
    }
  }
}

// One measurement: loudness and the bands, from the last FFT_N samples
void measure() {
  float sum = 0;
  for (int i = 0; i < FFT_N; i++) {
    sum += mono[i] * mono[i];
    re[i] = mono[i] * window[i];
    im[i] = 0;
  }
  float rms = sqrtf(sum / FFT_N);
  fft(re, im, FFT_N);

  float band[VIS_BANDS], peak = 0;
  for (int b = 0; b < VIS_BANDS; b++) {
    float m = 0;
    for (int k = bandLo[b]; k < bandHi[b]; k++) m = max(m, sqrtf(re[k] * re[k] + im[k] * im[k]));
    band[b] = m;
    peak = max(peak, m);
  }
  loudest = max(max(peak, GAIN_FLOOR), loudest * GAIN_DECAY);   // auto gain: phone volume doesn't change bar height
  bool sound = rms >= SILENCE_RMS;
  for (int b = 0; b < VIS_BANDS; b++) band[b] = sound ? sqrtf(band[b] / loudest) : 0;   // sqrt: quiet bands still show

  uint32_t now = millis();
  portENTER_CRITICAL(&lock);
  memcpy(sharedBands, band, sizeof(band));
  if (sound) {
    if (soundSince == 0 || now - lastSound > PAUSE_MS) soundSince = now;
    lastSound = now;
  }
  portEXIT_CRITICAL(&lock);
}

// The Bluetooth library hands us the music here: 16-bit stereo samples
class SpeakerOutput : public Print {
public:
  size_t write(uint8_t) override { return 1; }
  size_t write(const uint8_t *data, size_t len) override {
    const int16_t *s = (const int16_t *)data;
    for (size_t f = 0; f < len / 4; f++) {
      mono[filled++] = (s[2 * f] + s[2 * f + 1]) / 65536.0f;   // left + right, scaled to -1..1
      if (filled == FFT_N) { measure(); filled = 0; }
    }
    size_t written = 0;
    if (speakerOut) i2s_channel_write(speakerOut, data, len, &written, portMAX_DELAY);
    return len;
  }
};

SpeakerOutput speaker;
BluetoothA2DPSink sink(speaker);

void onSampleRate(uint16_t rate) {
  sampleRate = rate;
  setBands();
  if (!speakerOut) return;
  i2s_std_clk_config_t clock = I2S_STD_CLK_DEFAULT_CONFIG(rate);
  i2s_channel_disable(speakerOut);
  i2s_channel_reconfig_std_clock(speakerOut, &clock);
  i2s_channel_enable(speakerOut);
}

void onAudioState(esp_a2d_audio_state_t state, void *) {
  streaming = state == ESP_A2D_AUDIO_STATE_STARTED;
  if (streaming) return;
  portENTER_CRITICAL(&lock);   // paused or stopped: the bars fall to nothing
  memset(sharedBands, 0, sizeof(sharedBands));
  portEXIT_CRITICAL(&lock);
}

bool startSpeaker(int bclk, int lrc, int din) {
  i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  channel.auto_clear = true;   // send silence when no music comes, instead of repeating the last bit (a buzz)
  if (i2s_new_channel(&channel, &speakerOut, nullptr) != ESP_OK) return false;

  i2s_std_clk_config_t clock = I2S_STD_CLK_DEFAULT_CONFIG(44100);
  i2s_std_slot_config_t slots = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  i2s_std_config_t config = {};
  config.clk_cfg = clock;
  config.slot_cfg = slots;
  config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  config.gpio_cfg.bclk = (gpio_num_t)bclk;
  config.gpio_cfg.ws = (gpio_num_t)lrc;
  config.gpio_cfg.dout = (gpio_num_t)din;
  config.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(speakerOut, &config) != ESP_OK || i2s_channel_enable(speakerOut) != ESP_OK) {
    i2s_del_channel(speakerOut);
    speakerOut = nullptr;
    return false;
  }
  return true;
}

}  // namespace

namespace BluetoothAudio {

bool begin(const char *name, int bclkPin, int lrcPin, int dinPin) {
  for (int i = 0; i < FFT_N; i++) window[i] = 0.5f - 0.5f * cosf(2 * PI * i / (FFT_N - 1));   // Hann window
  setBands();
  bool speakerOk = startSpeaker(bclkPin, lrcPin, dinPin);   // without it the bars still work, just silently
  sink.set_sample_rate_callback(onSampleRate);
  sink.set_on_audio_state_changed(onAudioState);
  sink.start(name);
  return speakerOk;
}

bool connected() { return sink.is_connected(); }
bool playing() { return streaming && sink.is_connected(); }

void bands(float *out) {
  portENTER_CRITICAL(&lock);
  memcpy(out, sharedBands, sizeof(sharedBands));
  portEXIT_CRITICAL(&lock);
}

uint32_t soundForMs() {
  portENTER_CRITICAL(&lock);
  uint32_t since = soundSince, last = lastSound;
  portEXIT_CRITICAL(&lock);
  uint32_t now = millis();
  if (since == 0 || now - last > PAUSE_MS) return 0;
  return now - since;
}

uint32_t quietForMs() {
  portENTER_CRITICAL(&lock);
  uint32_t last = lastSound;
  portEXIT_CRITICAL(&lock);
  return last == 0 ? UINT32_MAX : millis() - last;
}

}  // namespace BluetoothAudio
