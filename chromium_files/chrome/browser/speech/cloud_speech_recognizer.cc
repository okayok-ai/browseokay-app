// Copyright 2026 Okayok AI

#include "chrome/browser/speech/cloud_speech_recognizer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/storage_partition.h"
#include "media/base/limits.h"
#include "media/mojo/mojom/speech_recognition_error.mojom.h"
#include "media/mojo/mojom/speech_recognition_result.mojom.h"
#include "net/base/net_errors.h"
#include "net/http/http_request_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"

namespace speech {

namespace {

constexpr char kBrowseokayAsrEndpoint[] =
    "https://api.browseokay.okayok.ai/v1/asr";
constexpr int kTargetSampleRate = 16000;
constexpr size_t kMinChunkSamples = 8000;           // 0.5s
constexpr size_t kSilenceFlushSamples = 11200;      // 0.7s trailing silence
constexpr size_t kMaxChunkSamples = 16000 * 5;      // 5s max buffer
constexpr size_t kWebSpeechMaxSamples = 16000 * 15; // 15s single-utterance cap
constexpr double kRmsSpeechThreshold = 260.0;
constexpr size_t kMaxAsrResponseBytes = 256 * 1024;

constexpr net::NetworkTrafficAnnotationTag kBrowseokayAsrAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_cloud_asr", R"(
      semantics {
        sender: "Browseokay Cloud Speech Recognition"
        description:
          "Uploads buffered 16kHz WAV speech clips to Browseokay's /v1/asr "
          "endpoint when the user explicitly selects a cloud ASR model."
        trigger:
          "User enables Live Caption or Web Speech API with a cloud ASR model "
          "selected in Browseokay AI settings."
        data: "16kHz PCM audio WAV data URL, language tag, and model ID."
        destination: OTHER
        destination_other: "api.browseokay.okayok.ai"
      }
      policy {
        cookies_allowed: NO
        setting: "Configured in chrome://settings/ai."
      })");

void DownsampleToMono16k(const media::mojom::AudioDataS16Ptr& buffer,
                         std::vector<int16_t>* out) {
  if (!buffer || buffer->channel_count <= 0 || buffer->sample_rate <= 0 ||
      buffer->frame_count <= 0) {
    return;
  }
  const size_t channels = static_cast<size_t>(buffer->channel_count);
  const size_t frames = static_cast<size_t>(buffer->frame_count);
  if (frames * channels > buffer->data.size()) {
    return;
  }

  std::vector<float> mono(frames, 0.0f);
  base::span<const int16_t> raw(buffer->data);
  for (size_t f = 0; f < frames; ++f) {
    float acc = 0.0f;
    const size_t base_idx = f * channels;
    for (size_t c = 0; c < channels; ++c) {
      acc += static_cast<float>(raw[base_idx + c]);
    }
    mono[f] = acc / static_cast<float>(channels);
  }

  if (buffer->sample_rate == kTargetSampleRate) {
    out->reserve(out->size() + frames);
    for (float s : mono) {
      int32_t clamped = static_cast<int32_t>(
          std::lround(std::clamp(s, -32768.0f, 32767.0f)));
      out->push_back(static_cast<int16_t>(clamped));
    }
    return;
  }

  const double ratio =
      static_cast<double>(buffer->sample_rate) / kTargetSampleRate;
  const size_t out_frames = static_cast<size_t>(std::floor(frames / ratio));
  out->reserve(out->size() + out_frames);
  for (size_t i = 0; i < out_frames; ++i) {
    double src_pos = i * ratio;
    size_t idx0 = static_cast<size_t>(src_pos);
    size_t idx1 = std::min(idx0 + 1, frames - 1);
    double frac = src_pos - static_cast<double>(idx0);
    double interp =
        mono[idx0] * (1.0 - frac) + mono[idx1] * frac;
    int32_t clamped = static_cast<int32_t>(
        std::lround(std::clamp(interp, -32768.0, 32767.0)));
    out->push_back(static_cast<int16_t>(clamped));
  }
}

double ComputeRms(base::span<const int16_t> samples) {
  if (samples.empty()) {
    return 0.0;
  }
  double sum_sq = 0.0;
  for (int16_t s : samples) {
    double v = static_cast<double>(s);
    sum_sq += v * v;
  }
  return std::sqrt(sum_sq / static_cast<double>(samples.size()));
}

void WriteLe16(base::span<uint8_t> dst, uint16_t v) {
  dst[0] = static_cast<uint8_t>(v & 0xFF);
  dst[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

void WriteLe32(base::span<uint8_t> dst, uint32_t v) {
  dst[0] = static_cast<uint8_t>(v & 0xFF);
  dst[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
  dst[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
  dst[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}

std::vector<uint8_t> BuildWavBytes(base::span<const int16_t> mono_16k) {
  const uint32_t data_bytes = static_cast<uint32_t>(mono_16k.size() * 2);
  const uint32_t riff_size = 36u + data_bytes;
  std::vector<uint8_t> wav(44u + data_bytes, 0);
  base::span<uint8_t> s(wav);

  // RIFF chunk descriptor.
  s[0] = 'R';
  s[1] = 'I';
  s[2] = 'F';
  s[3] = 'F';
  WriteLe32(s.subspan(4u, 4u), riff_size);
  s[8] = 'W';
  s[9] = 'A';
  s[10] = 'V';
  s[11] = 'E';

  // fmt subchunk.
  s[12] = 'f';
  s[13] = 'm';
  s[14] = 't';
  s[15] = ' ';
  WriteLe32(s.subspan(16u, 4u), 16u);
  WriteLe16(s.subspan(20u, 2u), 1u);     // PCM
  WriteLe16(s.subspan(22u, 2u), 1u);     // Mono
  WriteLe32(s.subspan(24u, 4u), 16000u); // Sample rate
  WriteLe32(s.subspan(28u, 4u), 32000u); // Byte rate
  WriteLe16(s.subspan(32u, 2u), 2u);     // Block align
  WriteLe16(s.subspan(34u, 2u), 16u);    // Bits per sample

  // data subchunk.
  s[36] = 'd';
  s[37] = 'a';
  s[38] = 't';
  s[39] = 'a';
  WriteLe32(s.subspan(40u, 4u), data_bytes);
  if (data_bytes > 0) {
    s.subspan(44u).copy_from(base::as_bytes(mono_16k));
  }
  return wav;
}

bool StartAsrUpload(
    content::BrowserContext* context,
    const std::string& token,
    const std::string& model_id,
    const std::string& language,
    base::span<const int16_t> samples,
    base::OnceCallback<void(std::unique_ptr<network::SimpleURLLoader>,
                            std::optional<std::string>)> done) {
  std::vector<uint8_t> wav = BuildWavBytes(samples);
  std::string data_url =
      base::StrCat({"data:audio/wav;base64,", base::Base64Encode(wav)});

  base::DictValue req_dict;
  req_dict.Set("audioDataUrl", std::move(data_url));
  req_dict.Set("model", model_id);
  if (!language.empty()) {
    req_dict.Set("language", language);
  }
  std::optional<std::string> req_json = base::WriteJson(req_dict);
  if (!req_json || !context) {
    return false;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(kBrowseokayAsrEndpoint);
  req->method = "POST";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;
  req->headers.SetHeader(net::HttpRequestHeaders::kAuthorization,
                         "Bearer " + token);

  auto loader =
      network::SimpleURLLoader::Create(std::move(req), kBrowseokayAsrAnnotation);
  loader->SetAllowHttpErrorResults(true);
  loader->AttachStringForUpload(*req_json, "application/json");
  loader->SetTimeoutDuration(base::Seconds(25));

  network::SimpleURLLoader* raw_loader = loader.get();
  auto factory = context->GetDefaultStoragePartition()
                     ->GetURLLoaderFactoryForBrowserProcess();
  raw_loader->DownloadToString(
      factory.get(),
      base::BindOnce(std::move(done), std::move(loader)),
      kMaxAsrResponseBytes);
  return true;
}

}  // namespace

// ============================================================================
// CloudLiveCaptionRecognizer
// ============================================================================

CloudLiveCaptionRecognizer::CloudLiveCaptionRecognizer(
    content::BrowserContext* context,
    mojo::PendingRemote<media::mojom::SpeechRecognitionRecognizerClient> client,
    media::mojom::SpeechRecognitionOptionsPtr options,
    std::string model_id)
    : context_(context),
      client_remote_(std::move(client)),
      language_(options && options->language ? *options->language : ""),
      model_id_(std::move(model_id)) {
  if (client_remote_.is_bound()) {
    client_remote_.set_disconnect_handler(
        base::BindOnce(&CloudLiveCaptionRecognizer::OnClientDisconnected,
                       weak_factory_.GetWeakPtr()));
  }
}

CloudLiveCaptionRecognizer::~CloudLiveCaptionRecognizer() {
  if (!stopped_ && client_remote_.is_bound()) {
    stopped_ = true;
    client_remote_->OnSpeechRecognitionStopped();
  }
}

void CloudLiveCaptionRecognizer::SendAudioToSpeechRecognitionService(
    media::mojom::AudioDataS16Ptr buffer,
    std::optional<base::TimeDelta> /*media_start_pts*/) {
  if (!buffer || halted_ || stopped_ || !client_requesting_) {
    return;
  }
  const size_t before = pending_samples_.size();
  DownsampleToMono16k(buffer, &pending_samples_);
  if (pending_samples_.size() <= before) {
    return;
  }
  base::span<const int16_t> newly_added =
      base::span(pending_samples_).subspan(before);
  if (ComputeRms(newly_added) >= kRmsSpeechThreshold) {
    has_speech_in_chunk_ = true;
    trailing_silence_samples_ = 0;
  } else if (has_speech_in_chunk_) {
    trailing_silence_samples_ += newly_added.size();
  }

  MaybeFlushChunk(/*force=*/false);
}

void CloudLiveCaptionRecognizer::MarkDone() {
  if (halted_ || stopped_) {
    return;
  }
  MaybeFlushChunk(/*force=*/true);
}

void CloudLiveCaptionRecognizer::OnLanguageChanged(
    const std::string& language) {
  language_ = language;
}

void CloudLiveCaptionRecognizer::OnMaskOffensiveWordsChanged(
    bool /*mask_offensive_words*/) {}

void CloudLiveCaptionRecognizer::UpdateRecognitionContext(
    const media::SpeechRecognitionRecognitionContext& /*context*/) {}

void CloudLiveCaptionRecognizer::MaybeFlushChunk(bool force) {
  if (halted_ || stopped_) {
    return;
  }
  if (!has_speech_in_chunk_) {
    if (pending_samples_.size() > kTargetSampleRate) {
      // Keep only a short 0.25s pre-roll to avoid billing silent audio.
      pending_samples_.erase(
          pending_samples_.begin(),
          pending_samples_.end() - (kTargetSampleRate / 4));
    }
    if (force && client_remote_.is_bound()) {
      stopped_ = true;
      client_remote_->OnSpeechRecognitionStopped();
    }
    return;
  }

  const bool hit_silence_boundary =
      pending_samples_.size() >= kMinChunkSamples &&
      trailing_silence_samples_ >= kSilenceFlushSamples;
  const bool hit_max_duration = pending_samples_.size() >= kMaxChunkSamples;
  if (!force && !hit_silence_boundary && !hit_max_duration) {
    return;
  }

  std::vector<int16_t> chunk;
  chunk.swap(pending_samples_);
  trailing_silence_samples_ = 0;
  has_speech_in_chunk_ = false;

  if (inflight_) {
    queued_samples_.insert(queued_samples_.end(), chunk.begin(), chunk.end());
    if (queued_samples_.size() > kMaxChunkSamples * 2) {
      queued_samples_.erase(queued_samples_.begin(),
                            queued_samples_.end() - kMaxChunkSamples * 2);
    }
    queued_final_ = queued_final_ || force;
    return;
  }
  UploadChunk(std::move(chunk), force);
}

void CloudLiveCaptionRecognizer::UploadChunk(std::vector<int16_t> samples,
                                             bool final_flush) {
  if (halted_ || stopped_ || !context_) {
    return;
  }
  Profile* profile = Profile::FromBrowserContext(context_);
  if (!profile) {
    EmitCaptionAndHalt(
        "[Browseokay AI] 无法获取账号配置，请重新打开 Browseokay。");
    return;
  }
  inflight_ = true;
  browseokay::BrowseokayAccountService::GetInstance()->GetBearerToken(
      profile->GetOriginalProfile(),
      base::BindOnce(&CloudLiveCaptionRecognizer::OnTokenFetched,
                     weak_factory_.GetWeakPtr(), std::move(samples),
                     final_flush));
}

void CloudLiveCaptionRecognizer::OnTokenFetched(std::vector<int16_t> samples,
                                                bool final_flush,
                                                std::string token) {
  if (halted_ || stopped_ || !context_) {
    inflight_ = false;
    return;
  }
  if (token.empty()) {
    inflight_ = false;
    EmitCaptionAndHalt(
        "[Browseokay AI] 请先登录 Browseokay 账号以使用云端语音识别。");
    return;
  }

  if (!StartAsrUpload(
          context_, token, model_id_, language_, samples,
          base::BindOnce(
              [](base::WeakPtr<CloudLiveCaptionRecognizer> self, bool final_flush,
                 std::unique_ptr<network::SimpleURLLoader> loader,
                 std::optional<std::string> body) {
                if (self) {
                  self->OnUploadComplete(std::move(loader), final_flush,
                                         std::move(body));
                }
              },
              weak_factory_.GetWeakPtr(), final_flush))) {
    inflight_ = false;
  }
}

void CloudLiveCaptionRecognizer::OnUploadComplete(
    std::unique_ptr<network::SimpleURLLoader> loader,
    bool final_flush,
    std::optional<std::string> response_body) {
  inflight_ = false;
  if (halted_ || stopped_) {
    return;
  }

  int status_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status_code = loader->ResponseInfo()->headers->response_code();
  }

  if (status_code == 401) {
    EmitCaptionAndHalt(
        "[Browseokay AI] 登录已过期，请先登录 Browseokay 账号以使用云端语音识别。");
    return;
  }
  if (status_code == 402) {
    EmitCaptionAndHalt(
        "[Browseokay AI] 积分不足，请前往 browseokay.okayok.ai/settings/credits 充值。");
    return;
  }
  if (!response_body || status_code >= 400 ||
      (loader && loader->NetError() != net::OK && status_code == 0)) {
    LOG(WARNING) << "CloudLiveCaptionRecognizer /v1/asr failed: status="
                 << status_code
                 << " net_error=" << (loader ? loader->NetError() : 0);
    EmitCaptionAndHalt(
        "[Browseokay AI] 云端语音识别请求失败，请检查网络或切换模型。");
    return;
  }

  if (auto dict =
          base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC)) {
    if (const std::string* text = dict->FindString("text")) {
      std::string trimmed(base::TrimWhitespaceASCII(*text, base::TRIM_ALL));
      if (!trimmed.empty() && client_remote_.is_bound()) {
        client_remote_->OnSpeechRecognitionRecognitionEvent(
            media::SpeechRecognitionResult(std::move(trimmed),
                                           /*is_final=*/true),
            base::BindOnce(&CloudLiveCaptionRecognizer::OnClientEventReply,
                           weak_factory_.GetWeakPtr()));
      }
    }
  }

  if (!queued_samples_.empty()) {
    std::vector<int16_t> next;
    next.swap(queued_samples_);
    bool next_final = queued_final_;
    queued_final_ = false;
    UploadChunk(std::move(next), next_final);
    return;
  }

  if (final_flush && client_remote_.is_bound()) {
    stopped_ = true;
    client_remote_->OnSpeechRecognitionStopped();
  }
}

void CloudLiveCaptionRecognizer::OnClientEventReply(bool continue_recognition) {
  client_requesting_ = continue_recognition;
}

void CloudLiveCaptionRecognizer::EmitCaptionAndHalt(
    const std::string& message) {
  halted_ = true;
  queued_samples_.clear();
  pending_samples_.clear();
  if (client_remote_.is_bound()) {
    client_remote_->OnSpeechRecognitionRecognitionEvent(
        media::SpeechRecognitionResult(message, /*is_final=*/true),
        base::DoNothing());
  }
}

void CloudLiveCaptionRecognizer::OnClientDisconnected() {
  stopped_ = true;
  halted_ = true;
  weak_factory_.InvalidateWeakPtrs();
}

// ============================================================================
// CloudWebSpeechSession
// ============================================================================

CloudWebSpeechSession::CloudWebSpeechSession(
    content::BrowserContext* context,
    mojo::PendingRemote<media::mojom::SpeechRecognitionSessionClient> client,
    mojo::PendingReceiver<media::mojom::SpeechRecognitionAudioForwarder>
        audio_forwarder,
    std::string language,
    std::string model_id,
    bool continuous)
    : context_(context),
      session_client_(std::move(client)),
      language_(std::move(language)),
      model_id_(std::move(model_id)),
      continuous_(continuous) {
  if (audio_forwarder.is_valid()) {
    audio_forwarder_.Bind(std::move(audio_forwarder));
  }
  if (session_client_.is_bound()) {
    session_client_.set_disconnect_handler(
        base::BindOnce(&CloudWebSpeechSession::OnClientDisconnected,
                       weak_factory_.GetWeakPtr()));
    session_client_->Started();
  }
}

CloudWebSpeechSession::~CloudWebSpeechSession() {
  if (!ended_ && session_client_.is_bound()) {
    EndSession();
  }
}

void CloudWebSpeechSession::Abort() {
  if (ended_) {
    return;
  }
  weak_factory_.InvalidateWeakPtrs();
  captured_samples_.clear();
  EndSession();
}

void CloudWebSpeechSession::StopCapture() {
  if (ended_ || capture_stopped_) {
    return;
  }
  capture_stopped_ = true;
  audio_forwarder_.reset();
  if (sound_started_ && session_client_.is_bound()) {
    session_client_->SoundEnded();
    sound_started_ = false;
  }
  if (audio_started_ && session_client_.is_bound()) {
    session_client_->AudioEnded();
    audio_started_ = false;
  }
  if (!captured_samples_.empty()) {
    FlushCapturedAudio(/*finish_session=*/true);
  } else if (pending_uploads_ == 0) {
    EndSession();
  }
}

void CloudWebSpeechSession::UpdateRecognitionContext(
    const media::SpeechRecognitionRecognitionContext& /*context*/) {}

void CloudWebSpeechSession::AddAudioFromRenderer(
    media::mojom::AudioDataS16Ptr buffer) {
  if (ended_ || capture_stopped_ || !buffer) {
    return;
  }
  if (!audio_started_ && session_client_.is_bound()) {
    audio_started_ = true;
    session_client_->AudioStarted();
  }

  const size_t before = captured_samples_.size();
  DownsampleToMono16k(buffer, &captured_samples_);
  if (captured_samples_.size() <= before) {
    return;
  }
  base::span<const int16_t> newly_added =
      base::span(captured_samples_).subspan(before);
  if (ComputeRms(newly_added) >= kRmsSpeechThreshold) {
    if (!sound_started_ && session_client_.is_bound()) {
      sound_started_ = true;
      session_client_->SoundStarted();
    }
    trailing_silence_samples_ = 0;
  } else if (sound_started_) {
    trailing_silence_samples_ += newly_added.size();
  }

  if (sound_started_ && trailing_silence_samples_ >= kSilenceFlushSamples &&
      captured_samples_.size() >= kMinChunkSamples) {
    if (continuous_) {
      FlushCapturedAudio(/*finish_session=*/false);
    } else {
      StopCapture();
    }
    return;
  }

  if (continuous_ && captured_samples_.size() >= kMaxChunkSamples) {
    FlushCapturedAudio(/*finish_session=*/false);
  } else if (!continuous_ &&
             captured_samples_.size() >= kWebSpeechMaxSamples) {
    StopCapture();
  }
}

void CloudWebSpeechSession::FlushCapturedAudio(bool finish_session) {
  if (ended_ || captured_samples_.empty() || !context_) {
    if (finish_session && pending_uploads_ == 0) {
      EndSession();
    }
    return;
  }
  Profile* profile = Profile::FromBrowserContext(context_);
  if (!profile) {
    FinishWithError(media::mojom::SpeechRecognitionErrorCode::kServiceNotAllowed);
    return;
  }

  std::vector<int16_t> batch;
  batch.swap(captured_samples_);
  trailing_silence_samples_ = 0;
  pending_uploads_++;

  browseokay::BrowseokayAccountService::GetInstance()->GetBearerToken(
      profile->GetOriginalProfile(),
      base::BindOnce(&CloudWebSpeechSession::OnTokenFetched,
                     weak_factory_.GetWeakPtr(), std::move(batch),
                     finish_session));
}

void CloudWebSpeechSession::OnTokenFetched(std::vector<int16_t> samples,
                                           bool finish_session,
                                           std::string token) {
  if (ended_ || !context_) {
    if (pending_uploads_ > 0) pending_uploads_--;
    return;
  }
  if (token.empty()) {
    if (pending_uploads_ > 0) pending_uploads_--;
    FinishWithError(
        media::mojom::SpeechRecognitionErrorCode::kServiceNotAllowed);
    return;
  }

  if (!StartAsrUpload(
          context_, token, model_id_, language_, samples,
          base::BindOnce(
              [](base::WeakPtr<CloudWebSpeechSession> self, bool finish_session,
                 std::unique_ptr<network::SimpleURLLoader> loader,
                 std::optional<std::string> body) {
                if (self) {
                  self->OnUploadComplete(std::move(loader), finish_session,
                                         std::move(body));
                }
              },
              weak_factory_.GetWeakPtr(), finish_session))) {
    if (pending_uploads_ > 0) pending_uploads_--;
    FinishWithError(media::mojom::SpeechRecognitionErrorCode::kNetwork);
  }
}

void CloudWebSpeechSession::OnUploadComplete(
    std::unique_ptr<network::SimpleURLLoader> loader,
    bool finish_session,
    std::optional<std::string> response_body) {
  if (pending_uploads_ > 0) {
    pending_uploads_--;
  }
  if (ended_) {
    return;
  }

  int status_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status_code = loader->ResponseInfo()->headers->response_code();
  }

  if (status_code == 401 || status_code == 402) {
    FinishWithError(
        media::mojom::SpeechRecognitionErrorCode::kServiceNotAllowed);
    return;
  }
  if (!response_body || status_code >= 400 ||
      (loader && loader->NetError() != net::OK && status_code == 0)) {
    FinishWithError(media::mojom::SpeechRecognitionErrorCode::kNetwork);
    return;
  }

  if (auto dict =
          base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC)) {
    if (const std::string* text = dict->FindString("text")) {
      std::string trimmed(base::TrimWhitespaceASCII(*text, base::TRIM_ALL));
      if (!trimmed.empty() && session_client_.is_bound()) {
        std::vector<media::mojom::WebSpeechRecognitionResultPtr> results;
        auto res = media::mojom::WebSpeechRecognitionResult::New();
        res->is_provisional = false;
        res->hypotheses.push_back(media::mojom::SpeechRecognitionHypothesis::New(
            base::UTF8ToUTF16(trimmed), 0.95));
        results.push_back(std::move(res));
        session_client_->ResultRetrieved(std::move(results));
      }
    }
  }

  if ((finish_session || capture_stopped_) && pending_uploads_ == 0) {
    EndSession();
  }
}

void CloudWebSpeechSession::FinishWithError(
    media::mojom::SpeechRecognitionErrorCode code) {
  if (ended_) {
    return;
  }
  if (sound_started_ && session_client_.is_bound()) {
    session_client_->SoundEnded();
    sound_started_ = false;
  }
  if (audio_started_ && session_client_.is_bound()) {
    session_client_->AudioEnded();
    audio_started_ = false;
  }
  if (session_client_.is_bound()) {
    session_client_->ErrorOccurred(media::mojom::SpeechRecognitionError::New(
        code, media::mojom::SpeechAudioErrorDetails::kNone));
  }
  EndSession();
}

void CloudWebSpeechSession::EndSession() {
  if (ended_) {
    return;
  }
  ended_ = true;
  audio_forwarder_.reset();
  if (session_client_.is_bound()) {
    session_client_->Ended();
  }
}

void CloudWebSpeechSession::OnClientDisconnected() {
  ended_ = true;
  audio_forwarder_.reset();
  weak_factory_.InvalidateWeakPtrs();
}

}  // namespace speech
