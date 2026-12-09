// Copyright 2026 Okayok AI

#include "chrome/services/speech/soda/sherpa_soda_client.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/string_util.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "chrome/services/speech/soda/proto/soda_api.pb.h"
#include "third_party/sherpa_onnx/include/sherpa-onnx/c-api/c-api.h"

namespace soda {

namespace {

constexpr int32_t kTargetSampleRate = 16000;
constexpr int32_t kVadWindowSize = 512;
constexpr size_t kPartialDecodeIntervalSamples = 9600;   // ~600ms @ 16kHz
constexpr size_t kMinPartialSamples = 3200;            // ~200ms @ 16kHz
constexpr size_t kMaxActiveSpeechSamples = 16000 * 15; // 15s cap

struct SherpaApi {
  decltype(&SherpaOnnxCreateOfflineRecognizer) create_recognizer = nullptr;
  decltype(&SherpaOnnxDestroyOfflineRecognizer) destroy_recognizer = nullptr;
  decltype(&SherpaOnnxCreateOfflineStream) create_stream = nullptr;
  decltype(&SherpaOnnxDestroyOfflineStream) destroy_stream = nullptr;
  decltype(&SherpaOnnxAcceptWaveformOffline) accept_waveform = nullptr;
  decltype(&SherpaOnnxDecodeOfflineStream) decode_stream = nullptr;
  decltype(&SherpaOnnxGetOfflineStreamResult) get_result = nullptr;
  decltype(&SherpaOnnxDestroyOfflineRecognizerResult) destroy_result = nullptr;

  decltype(&SherpaOnnxCreateVoiceActivityDetector) create_vad = nullptr;
  decltype(&SherpaOnnxDestroyVoiceActivityDetector) destroy_vad = nullptr;
  decltype(&SherpaOnnxVoiceActivityDetectorAcceptWaveform) vad_accept = nullptr;
  decltype(&SherpaOnnxVoiceActivityDetectorEmpty) vad_empty = nullptr;
  decltype(&SherpaOnnxVoiceActivityDetectorDetected) vad_detected = nullptr;
  decltype(&SherpaOnnxVoiceActivityDetectorFront) vad_front = nullptr;
  decltype(&SherpaOnnxVoiceActivityDetectorPop) vad_pop = nullptr;
  decltype(&SherpaOnnxDestroySpeechSegment) destroy_segment = nullptr;
  decltype(&SherpaOnnxVoiceActivityDetectorFlush) vad_flush = nullptr;
  decltype(&SherpaOnnxVoiceActivityDetectorReset) vad_reset = nullptr;

  bool IsComplete() const {
    return create_recognizer && destroy_recognizer && create_stream &&
           destroy_stream && accept_waveform && decode_stream && get_result &&
           destroy_result && create_vad && destroy_vad && vad_accept &&
           vad_empty && vad_detected && vad_front && vad_pop &&
           destroy_segment && vad_flush && vad_reset;
  }
};

template <typename Fn>
bool LoadSymbol(const base::ScopedNativeLibrary& lib,
                const char* name,
                Fn* out) {
  *out = reinterpret_cast<Fn>(lib.GetFunctionPointer(name));
  return *out != nullptr;
}

bool LoadSherpaApi(const base::ScopedNativeLibrary& lib, SherpaApi* api) {
  if (!lib.is_valid()) {
    return false;
  }
  return LoadSymbol(lib, "SherpaOnnxCreateOfflineRecognizer",
                    &api->create_recognizer) &&
         LoadSymbol(lib, "SherpaOnnxDestroyOfflineRecognizer",
                    &api->destroy_recognizer) &&
         LoadSymbol(lib, "SherpaOnnxCreateOfflineStream",
                    &api->create_stream) &&
         LoadSymbol(lib, "SherpaOnnxDestroyOfflineStream",
                    &api->destroy_stream) &&
         LoadSymbol(lib, "SherpaOnnxAcceptWaveformOffline",
                    &api->accept_waveform) &&
         LoadSymbol(lib, "SherpaOnnxDecodeOfflineStream",
                    &api->decode_stream) &&
         LoadSymbol(lib, "SherpaOnnxGetOfflineStreamResult",
                    &api->get_result) &&
         LoadSymbol(lib, "SherpaOnnxDestroyOfflineRecognizerResult",
                    &api->destroy_result) &&
         LoadSymbol(lib, "SherpaOnnxCreateVoiceActivityDetector",
                    &api->create_vad) &&
         LoadSymbol(lib, "SherpaOnnxDestroyVoiceActivityDetector",
                    &api->destroy_vad) &&
         LoadSymbol(lib, "SherpaOnnxVoiceActivityDetectorAcceptWaveform",
                    &api->vad_accept) &&
         LoadSymbol(lib, "SherpaOnnxVoiceActivityDetectorEmpty",
                    &api->vad_empty) &&
         LoadSymbol(lib, "SherpaOnnxVoiceActivityDetectorDetected",
                    &api->vad_detected) &&
         LoadSymbol(lib, "SherpaOnnxVoiceActivityDetectorFront",
                    &api->vad_front) &&
         LoadSymbol(lib, "SherpaOnnxVoiceActivityDetectorPop",
                    &api->vad_pop) &&
         LoadSymbol(lib, "SherpaOnnxDestroySpeechSegment",
                    &api->destroy_segment) &&
         LoadSymbol(lib, "SherpaOnnxVoiceActivityDetectorFlush",
                    &api->vad_flush) &&
         LoadSymbol(lib, "SherpaOnnxVoiceActivityDetectorReset",
                    &api->vad_reset);
}

std::string ExtractModelDirectory(
    const speech::soda::chrome::ExtendedSodaConfigMsg& cfg) {
  if (!cfg.language_pack_directory().empty()) {
    return cfg.language_pack_directory();
  }
  if (cfg.has_multilang_config()) {
    for (const auto& entry :
         cfg.multilang_config().multilang_language_pack_directory()) {
      if (!entry.second.empty()) {
        return entry.second;
      }
    }
  }
  return std::string();
}

}  // namespace

struct SherpaSodaClient::WorkerState {
  SherpaApi api;
  SerializedSodaEventHandler callback = nullptr;
  raw_ptr<void> callback_handle = nullptr;
  std::atomic<bool> aborted{false};

  int input_sample_rate = 16000;
  int input_channel_count = 1;

  raw_ptr<const SherpaOnnxOfflineRecognizer> recognizer = nullptr;
  raw_ptr<const SherpaOnnxVoiceActivityDetector> vad = nullptr;

  // Linear resampler state (fractional position in input mono samples).
  bool has_prev_sample = false;
  float prev_sample = 0.0f;
  double resample_phase = 0.0;

  std::vector<float> vad_buffer;
  std::vector<float> active_speech;
  size_t samples_since_partial = 0;
  int64_t total_16k_samples = 0;
  int64_t speech_start_sample = -1;
  std::string last_partial_text;

  void Init(const std::string& model_dir) {
    if (aborted.load()) {
      return;
    }

    base::FilePath dir = base::FilePath::FromUTF8Unsafe(model_dir);
    std::string model_path = dir.AppendASCII("model.int8.onnx").AsUTF8Unsafe();
    std::string tokens_path = dir.AppendASCII("tokens.txt").AsUTF8Unsafe();
    std::string vad_path = dir.AppendASCII("silero_vad.onnx").AsUTF8Unsafe();

    if (!base::PathExists(base::FilePath::FromUTF8Unsafe(model_path)) ||
        !base::PathExists(base::FilePath::FromUTF8Unsafe(tokens_path)) ||
        !base::PathExists(base::FilePath::FromUTF8Unsafe(vad_path))) {
      LOG(ERROR) << "SherpaSodaClient missing model files in " << model_dir;
      return;
    }

    SherpaOnnxOfflineRecognizerConfig rcfg;
    std::memset(&rcfg, 0, sizeof(rcfg));
    rcfg.feat_config.sample_rate = kTargetSampleRate;
    rcfg.feat_config.feature_dim = 80;
    rcfg.model_config.sense_voice.model = model_path.c_str();
    rcfg.model_config.sense_voice.language = "auto";
    rcfg.model_config.sense_voice.use_itn = 1;
    rcfg.model_config.tokens = tokens_path.c_str();
    rcfg.model_config.num_threads = 2;
    rcfg.model_config.provider = "cpu";
    rcfg.decoding_method = "greedy_search";
    recognizer = api.create_recognizer(&rcfg);
    if (!recognizer) {
      LOG(ERROR) << "SherpaOnnxCreateOfflineRecognizer failed";
      return;
    }

    SherpaOnnxVadModelConfig vcfg;
    std::memset(&vcfg, 0, sizeof(vcfg));
    vcfg.silero_vad.model = vad_path.c_str();
    vcfg.silero_vad.threshold = 0.5f;
    vcfg.silero_vad.min_silence_duration = 0.45f;
    vcfg.silero_vad.min_speech_duration = 0.20f;
    vcfg.silero_vad.max_speech_duration = 12.0f;
    vcfg.silero_vad.window_size = kVadWindowSize;
    vcfg.sample_rate = kTargetSampleRate;
    vcfg.num_threads = 1;
    vcfg.provider = "cpu";
    vad = api.create_vad(&vcfg, 30.0f);
    if (!vad) {
      LOG(ERROR) << "SherpaOnnxCreateVoiceActivityDetector failed";
      api.destroy_recognizer(recognizer.ExtractAsDangling());
      recognizer = nullptr;
    }
  }

  void ProcessAudio(std::vector<int16_t> samples) {
    if (aborted.load() || !recognizer || !vad || samples.empty() ||
        input_sample_rate <= 0 || input_channel_count <= 0) {
      return;
    }

    const size_t frame_count = samples.size() / input_channel_count;
    if (frame_count == 0) {
      return;
    }

    std::vector<float> mono(frame_count);
    const float inv_norm = 1.0f / (32768.0f * input_channel_count);
    for (size_t i = 0; i < frame_count; ++i) {
      float sum = 0.0f;
      for (int c = 0; c < input_channel_count; ++c) {
        sum += static_cast<float>(samples[i * input_channel_count + c]);
      }
      mono[i] = sum * inv_norm;
    }

    if (input_sample_rate == kTargetSampleRate) {
      vad_buffer.insert(vad_buffer.end(), mono.begin(), mono.end());
    } else {
      const double step =
          static_cast<double>(input_sample_rate) / kTargetSampleRate;
      if (!has_prev_sample) {
        prev_sample = mono[0];
        has_prev_sample = true;
      }
      double pos = resample_phase;
      while (pos < static_cast<double>(frame_count)) {
        float interpolated = 0.0f;
        if (pos < 0.0) {
          double frac = pos + 1.0;
          interpolated =
              prev_sample + static_cast<float>(frac) * (mono[0] - prev_sample);
        } else {
          size_t idx0 = static_cast<size_t>(pos);
          double frac = pos - static_cast<double>(idx0);
          float s0 = mono[idx0];
          float s1 = (idx0 + 1 < frame_count) ? mono[idx0 + 1] : s0;
          interpolated = s0 + static_cast<float>(frac) * (s1 - s0);
        }
        vad_buffer.push_back(interpolated);
        pos += step;
      }
      resample_phase = pos - static_cast<double>(frame_count);
      prev_sample = mono.back();
    }

    FeedVadWindows(/*allow_partial=*/true);
  }

  void MarkDone() {
    if (aborted.load() || !recognizer || !vad) {
      return;
    }

    if (!vad_buffer.empty()) {
      vad_buffer.resize(kVadWindowSize, 0.0f);
      FeedVadWindows(/*allow_partial=*/false);
    }

    api.vad_flush(vad);
    bool emitted_final = DrainVadSegments();

    if (!emitted_final && active_speech.size() >= kMinPartialSamples / 2) {
      std::string text = DecodeSamples(active_speech.data(), active_speech.size());
      if (!text.empty()) {
        int64_t start_sample =
            speech_start_sample >= 0 ? speech_start_sample : 0;
        int64_t end_sample =
            start_sample + static_cast<int64_t>(active_speech.size());
        EmitRecognition(text, /*is_final=*/true, start_sample, end_sample);
      }
    }

    active_speech.clear();
    last_partial_text.clear();
    samples_since_partial = 0;
    speech_start_sample = -1;
    vad_buffer.clear();
    api.vad_reset(vad);

    EmitStop();
  }

  void DestroyOnWorker(base::WaitableEvent* done) {
    callback = nullptr;
    callback_handle = nullptr;
    if (vad) {
      api.destroy_vad(vad.ExtractAsDangling());
      vad = nullptr;
    }
    if (recognizer) {
      api.destroy_recognizer(recognizer.ExtractAsDangling());
      recognizer = nullptr;
    }
    vad_buffer.clear();
    active_speech.clear();
    if (done) {
      done->Signal();
    }
  }

 private:
  void FeedVadWindows(bool allow_partial) {
    size_t offset = 0;
    while (offset + kVadWindowSize <= vad_buffer.size() && !aborted.load()) {
      auto window_span = base::span(vad_buffer)
                             .subspan(offset, static_cast<size_t>(kVadWindowSize));
      api.vad_accept(vad, window_span.data(), kVadWindowSize);
      offset += kVadWindowSize;

      bool detected = api.vad_detected(vad) != 0;
      if (detected) {
        if (speech_start_sample < 0) {
          speech_start_sample = total_16k_samples;
        }
        if (active_speech.size() + kVadWindowSize <= kMaxActiveSpeechSamples) {
          active_speech.insert(active_speech.end(), window_span.begin(),
                               window_span.end());
          samples_since_partial += kVadWindowSize;
        }
      }
      total_16k_samples += kVadWindowSize;

      if (DrainVadSegments()) {
        continue;
      }

      if (allow_partial && detected &&
          samples_since_partial >= kPartialDecodeIntervalSamples &&
          active_speech.size() >= kMinPartialSamples) {
        samples_since_partial = 0;
        std::string text =
            DecodeSamples(active_speech.data(), active_speech.size());
        if (!text.empty() && text != last_partial_text) {
          last_partial_text = text;
          int64_t start_sample =
              speech_start_sample >= 0 ? speech_start_sample : 0;
          EmitRecognition(text, /*is_final=*/false, start_sample,
                          total_16k_samples);
        }
      }
    }
    if (offset > 0) {
      vad_buffer.erase(vad_buffer.begin(), vad_buffer.begin() + offset);
    }
  }

  bool DrainVadSegments() {
    bool emitted = false;
    while (!aborted.load() && api.vad_empty(vad) == 0) {
      const SherpaOnnxSpeechSegment* seg = api.vad_front(vad);
      if (seg && seg->samples && seg->n > 0) {
        std::string text = DecodeSamples(seg->samples, seg->n);
        if (!text.empty()) {
          EmitRecognition(text, /*is_final=*/true, seg->start,
                          seg->start + seg->n);
          emitted = true;
        }
      }
      if (seg) {
        api.destroy_segment(seg);
      }
      api.vad_pop(vad);
      active_speech.clear();
      last_partial_text.clear();
      samples_since_partial = 0;
      speech_start_sample = -1;
    }
    return emitted;
  }

  std::string DecodeSamples(const float* samples, size_t n) {
    if (aborted.load() || !recognizer || !samples || n == 0) {
      return std::string();
    }
    const SherpaOnnxOfflineStream* stream = api.create_stream(recognizer);
    if (!stream) {
      return std::string();
    }
    api.accept_waveform(stream, kTargetSampleRate, samples,
                         static_cast<int32_t>(n));
    api.decode_stream(recognizer, stream);
    const SherpaOnnxOfflineRecognizerResult* res = api.get_result(stream);
    std::string text;
    if (res && res->text) {
      text = std::string(base::TrimWhitespaceASCII(res->text, base::TRIM_ALL));
    }
    if (res) {
      api.destroy_result(res);
    }
    api.destroy_stream(stream);
    return text;
  }

  void EmitRecognition(const std::string& text,
                       bool is_final,
                       int64_t start_sample,
                       int64_t end_sample) {
    if (aborted.load() || !callback) {
      return;
    }
    speech::soda::chrome::SodaResponse response;
    response.set_soda_type(speech::soda::chrome::SodaResponse::RECOGNITION);
    auto* result = response.mutable_recognition_result();
    result->add_hypothesis(text);
    result->set_result_type(
        is_final ? speech::soda::chrome::SodaRecognitionResult::FINAL
                 : speech::soda::chrome::SodaRecognitionResult::PARTIAL);
    auto* timing = result->mutable_timing_metrics();
    timing->set_audio_start_time_usec(
        (start_sample * 1000000LL) / kTargetSampleRate);
    timing->set_event_end_time_usec(
        (end_sample * 1000000LL) / kTargetSampleRate);
    std::string serialized = response.SerializeAsString();
    callback(serialized.data(), static_cast<int>(serialized.size()),
             callback_handle);
  }

  void EmitStop() {
    if (aborted.load() || !callback) {
      return;
    }
    speech::soda::chrome::SodaResponse response;
    response.set_soda_type(speech::soda::chrome::SodaResponse::STOP);
    std::string serialized = response.SerializeAsString();
    callback(serialized.data(), static_cast<int>(serialized.size()),
             callback_handle);
  }
};

SherpaSodaClient::SherpaSodaClient(base::FilePath library_path)
    : lib_(library_path) {
  SherpaApi api;
  binary_loaded_successfully_ = LoadSherpaApi(lib_, &api);
  if (!binary_loaded_successfully_) {
    LOG(ERROR) << "SherpaSodaClient failed to load sherpa-onnx C-API from "
               << library_path.value();
  }
}

SherpaSodaClient::~SherpaSodaClient() {
  Destroy();
}

void SherpaSodaClient::AddAudio(const char* audio_buffer,
                                int audio_buffer_size) {
  if (!binary_loaded_successfully_ || !is_initialized_ || !worker_runner_ ||
      !worker_ || !audio_buffer || audio_buffer_size < 2) {
    return;
  }
  size_t count = static_cast<size_t>(audio_buffer_size) / sizeof(int16_t);
  std::vector<int16_t> samples(count);
  // SAFETY: `audio_buffer` is a caller-supplied PCM buffer of at least
  // `audio_buffer_size` bytes from SODA's AddAudio interface.
  auto src_bytes = UNSAFE_BUFFERS(
      base::as_bytes(base::span(audio_buffer, count * sizeof(int16_t))));
  base::as_writable_byte_span(samples).copy_from(src_bytes);
  worker_runner_->PostTask(
      FROM_HERE, base::BindOnce(&WorkerState::ProcessAudio,
                                base::Unretained(worker_.get()),
                                std::move(samples)));
}

void SherpaSodaClient::MarkDone() {
  if (!is_initialized_ || !worker_runner_ || !worker_) {
    return;
  }
  worker_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(&WorkerState::MarkDone, base::Unretained(worker_.get())));
}

bool SherpaSodaClient::DidAudioPropertyChange(int sample_rate,
                                              int channel_count) {
  return sample_rate != sample_rate_ || channel_count != channel_count_;
}

void SherpaSodaClient::Reset(const SerializedSodaConfig config,
                             int sample_rate,
                             int channel_count) {
  if (!binary_loaded_successfully_) {
    return;
  }
  Destroy();

  speech::soda::chrome::ExtendedSodaConfigMsg cfg;
  if (config.soda_config && config.soda_config_size > 0 &&
      !cfg.ParseFromArray(config.soda_config, config.soda_config_size)) {
    LOG(ERROR) << "SherpaSodaClient failed to parse ExtendedSodaConfigMsg";
    return;
  }

  std::string model_dir = ExtractModelDirectory(cfg);
  if (model_dir.empty()) {
    LOG(ERROR) << "SherpaSodaClient missing language_pack_directory";
    return;
  }

  SherpaApi api;
  if (!LoadSherpaApi(lib_, &api)) {
    return;
  }

  sample_rate_ = sample_rate > 0 ? sample_rate : kTargetSampleRate;
  channel_count_ = channel_count > 0 ? channel_count : 1;

  worker_ = std::make_unique<WorkerState>();
  worker_->api = api;
  worker_->callback = config.callback;
  worker_->callback_handle = config.callback_handle;
  worker_->input_sample_rate = sample_rate_;
  worker_->input_channel_count = channel_count_;

  worker_runner_ = base::ThreadPool::CreateSequencedTaskRunner(
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN});
  is_initialized_ = true;

  worker_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(&WorkerState::Init, base::Unretained(worker_.get()),
                     std::move(model_dir)));
}

void SherpaSodaClient::Destroy() {
  if (worker_) {
    worker_->aborted.store(true);
    if (worker_runner_) {
      base::WaitableEvent done;
      worker_runner_->PostTask(
          FROM_HERE, base::BindOnce(&WorkerState::DestroyOnWorker,
                                    base::Unretained(worker_.get()), &done));
      done.Wait();
    } else {
      worker_->DestroyOnWorker(nullptr);
    }
    worker_.reset();
  }
  worker_runner_.reset();
  is_initialized_ = false;
  sample_rate_ = 0;
  channel_count_ = 0;
}

void SherpaSodaClient::UpdateRecognitionContext(
    const RecognitionContext /*context*/) {}

bool SherpaSodaClient::IsInitialized() {
  return is_initialized_;
}

bool SherpaSodaClient::BinaryLoadedSuccessfully() {
  return binary_loaded_successfully_;
}

}  // namespace soda
