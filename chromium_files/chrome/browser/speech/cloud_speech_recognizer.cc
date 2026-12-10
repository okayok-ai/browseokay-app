// Copyright 2026 Okayok AI

#include "chrome/browser/speech/cloud_speech_recognizer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>
#include <string_view>
#include <utility>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/sequence_checker.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/browseokay/account/browseokay_account_service.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/storage_partition.h"
#include "media/base/limits.h"
#include "media/mojo/mojom/speech_recognition_error.mojom.h"
#include "media/mojo/mojom/speech_recognition_result.mojom.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "mojo/public/cpp/system/simple_watcher.h"
#include "net/base/isolation_info.h"
#include "net/base/net_errors.h"
#include "net/http/http_request_headers.h"
#include "net/storage_access_api/status.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/constants.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/ip_address_space.mojom.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "services/network/public/mojom/websocket.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace speech {

namespace {

constexpr char kBrowseokayAsrEndpoint[] =
    "https://api.browseokay.okayok.ai/v1/asr";
constexpr char kBrowseokayAsrRealtimeTokenEndpoint[] =
    "https://api.browseokay.okayok.ai/v1/asr/realtime/token";
constexpr char kBrowseokayAsrRealtimeHeartbeatEndpoint[] =
    "https://api.browseokay.okayok.ai/v1/asr/realtime/heartbeat";

constexpr int kTargetSampleRate = 16000;
constexpr size_t kMinChunkSamples = 8000;           // 0.5s
constexpr size_t kSilenceFlushSamples = 11200;      // 0.7s trailing silence
constexpr size_t kMaxChunkSamples = 16000 * 5;      // 5s max buffer
constexpr size_t kWebSpeechMaxSamples = 16000 * 15; // 15s single-utterance cap
constexpr size_t kRealtimeChunkSamples = 1600;      // 100ms of 16kHz mono PCM
constexpr size_t kRealtimePreRollSamples = 4800;    // 0.3s pre-roll while idle
constexpr size_t kRealtimeMaxPendingSamples = 16000 * 3;   // 3s (96KB < 131KB Mojo pipe)
constexpr size_t kRealtimeSilenceCloseSamples = 16000 * 25; // 25s silence
constexpr base::TimeDelta kRealtimeIdleTimeout = base::Seconds(20);
constexpr double kRmsSpeechThreshold = 260.0;
constexpr size_t kMaxAsrResponseBytes = 256 * 1024;
constexpr size_t kMaxWsIncomingMessageSize = 1 << 20;

constexpr net::NetworkTrafficAnnotationTag kBrowseokayAsrAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_cloud_asr", R"(
      semantics {
        sender: "Browseokay Cloud Speech Recognition"
        description:
          "Uploads buffered 16kHz WAV speech clips or requests realtime "
          "streaming tokens/heartbeats via Browseokay's /v1/asr endpoints."
        trigger:
          "User enables Live Caption or Web Speech API with a cloud ASR model "
          "selected in Browseokay AI settings."
        data: "16kHz PCM audio or session telemetry, language tag, and model ID."
        destination: OTHER
        destination_other: "api.browseokay.okayok.ai"
      }
      policy {
        cookies_allowed: NO
        setting: "Configured in chrome://settings/ai."
      })");

constexpr net::NetworkTrafficAnnotationTag kBrowseokayRealtimeWsAnnotation =
    net::DefineNetworkTrafficAnnotation("browseokay_realtime_asr",
                                        R"(
      semantics {
        sender: "Browseokay Realtime Speech Recognition"
        description:
          "Streams 16kHz PCM audio frames directly to DashScope Qwen-Audio 3.1 "
          "or ElevenLabs Scribe Realtime WebSocket using a short-lived token."
        trigger:
          "User enables Live Caption with a realtime cloud ASR model selected."
        data: "16kHz mono PCM audio frames and short-lived session token."
        destination: OTHER
        destination_other: "maas.qianwenaiapi.com or api.elevenlabs.io"
      }
      policy {
        cookies_allowed: NO
        setting: "Configured in chrome://settings/ai."
      })");

bool SupportsRealtimeStreaming(const std::string& model_id) {
  return model_id.find("qwen-audio-3.1-asr") != std::string::npos ||
         model_id.find("dashscope/") != std::string::npos ||
         model_id.find("elevenlabs/scribe-v2") != std::string::npos ||
         model_id.find("elevenlabs/scribe_v2") != std::string::npos;
}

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
    double interp = mono[idx0] * (1.0 - frac) + mono[idx1] * frac;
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

bool StartJsonPost(
    content::BrowserContext* context,
    const char* endpoint_url,
    const std::string& token,
    const base::DictValue& req_dict,
    base::TimeDelta timeout,
    base::OnceCallback<void(std::unique_ptr<network::SimpleURLLoader>,
                            std::optional<std::string>)> done) {
  std::optional<std::string> req_json = base::WriteJson(req_dict);
  if (!req_json || !context) {
    return false;
  }

  auto req = std::make_unique<network::ResourceRequest>();
  req->url = GURL(endpoint_url);
  req->method = "POST";
  req->credentials_mode = network::mojom::CredentialsMode::kOmit;
  req->headers.SetHeader(net::HttpRequestHeaders::kAuthorization,
                         "Bearer " + token);

  auto loader =
      network::SimpleURLLoader::Create(std::move(req), kBrowseokayAsrAnnotation);
  loader->SetAllowHttpErrorResults(true);
  loader->AttachStringForUpload(*req_json, "application/json");
  loader->SetTimeoutDuration(timeout);

  network::SimpleURLLoader* raw_loader = loader.get();
  auto factory = context->GetDefaultStoragePartition()
                     ->GetURLLoaderFactoryForBrowserProcess();
  raw_loader->DownloadToString(
      factory.get(), base::BindOnce(std::move(done), std::move(loader)),
      kMaxAsrResponseBytes);
  return true;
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
  return StartJsonPost(context, kBrowseokayAsrEndpoint, token, req_dict,
                       base::Seconds(25), std::move(done));
}

}  // namespace

// ============================================================================
// CloudLiveCaptionRecognizer::RealtimeWsClient
// ============================================================================

class CloudLiveCaptionRecognizer::RealtimeWsClient
    : public network::mojom::WebSocketHandshakeClient,
      public network::mojom::WebSocketClient {
 public:
  explicit RealtimeWsClient(CloudLiveCaptionRecognizer* owner)
      : owner_(owner),
        readable_watcher_(FROM_HERE,
                          mojo::SimpleWatcher::ArmingPolicy::MANUAL) {}
  ~RealtimeWsClient() override { ClosePipe(); }

  RealtimeWsClient(const RealtimeWsClient&) = delete;
  RealtimeWsClient& operator=(const RealtimeWsClient&) = delete;

  void Connect(content::BrowserContext* context,
               const GURL& ws_url,
               const std::string& auth_bearer_token) {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    if (!context || !ws_url.is_valid()) {
      PostError("Invalid WebSocket URL");
      return;
    }
    network::mojom::NetworkContext* network_context =
        context->GetDefaultStoragePartition()->GetNetworkContext();
    if (!network_context) {
      PostError("Failed to get NetworkContext");
      return;
    }

    state_ = State::kConnecting;
    auto handshake_remote = handshake_receiver_.BindNewPipeAndPassRemote();
    handshake_receiver_.set_disconnect_handler(
        base::BindOnce(&RealtimeWsClient::OnMojoPipeDisconnect,
                       base::Unretained(this)));

    std::vector<std::string> requested_protocols;
    std::vector<network::mojom::HttpHeaderPtr> additional_headers;
    if (!auth_bearer_token.empty()) {
      additional_headers.push_back(network::mojom::HttpHeader::New(
          net::HttpRequestHeaders::kAuthorization,
          "Bearer " + auth_bearer_token));
    }
    network_context->CreateWebSocket(
        ws_url, requested_protocols, net::StorageAccessApiStatus::kNone,
        net::IsolationInfo::CreateForInternalRequest(
            url::Origin::Create(ws_url)),
        std::move(additional_headers), network::OriginatingProcessId::browser(),
        url::Origin::Create(ws_url), network::mojom::ClientSecurityState::New(),
        network::mojom::kWebSocketOptionBlockAllCookies,
        net::MutableNetworkTrafficAnnotationTag(kBrowseokayRealtimeWsAnnotation),
        std::move(handshake_remote),
        /*url_loader_network_observer=*/mojo::NullRemote(),
        /*auth_handler=*/mojo::NullRemote(),
        /*header_client=*/mojo::NullRemote(),
        /*throttling_profile_id=*/std::nullopt,
        network::GetNoOpNetworkRestrictionsId(),
        network::mojom::IPAddressSpace::kUnknown,
        /*target_network=*/std::nullopt);
  }

  void SendText(std::string utf8_json) {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    if (state_ == State::kDisconnected ||
        utf8_json.size() > std::numeric_limits<uint32_t>::max()) {
      return;
    }
    OutgoingFrame frame{
        network::mojom::WebSocketMessageType::TEXT,
        std::vector<uint8_t>(utf8_json.begin(), utf8_json.end())};
    if (state_ != State::kOpen) {
      pending_writes_.push(std::move(frame));
      return;
    }
    InternalWrite(frame);
  }

  void SendBinary(std::vector<uint8_t> bytes) {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    if (state_ == State::kDisconnected ||
        bytes.size() > std::numeric_limits<uint32_t>::max()) {
      return;
    }
    OutgoingFrame frame{network::mojom::WebSocketMessageType::BINARY,
                        std::move(bytes)};
    if (state_ != State::kOpen) {
      pending_writes_.push(std::move(frame));
      return;
    }
    InternalWrite(frame);
  }

  void Close() {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    ClosePipe();
  }

 private:
  enum class State {
    kInitialized,
    kConnecting,
    kOpen,
    kDisconnected,
  };

  struct OutgoingFrame {
    network::mojom::WebSocketMessageType type;
    std::vector<uint8_t> data;
  };

  void InternalWrite(const OutgoingFrame& frame) {
    if (state_ != State::kOpen || !websocket_.is_bound() ||
        !writable_.is_valid()) {
      return;
    }
    websocket_->SendMessage(frame.type, frame.data.size());
    MojoResult result =
        writable_->WriteAllData(base::span<const uint8_t>(frame.data));
    if (result != MOJO_RESULT_OK) {
      PostError("Failed to write WebSocket frame");
    }
  }

  // network::mojom::WebSocketHandshakeClient:
  void OnOpeningHandshakeStarted(
      network::mojom::WebSocketHandshakeRequestPtr /*request*/) override {}

  void OnFailure(const std::string& message,
                 int net_error,
                 int response_code) override {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    ClosePipe();
    PostError(base::StrCat({"WS handshake failed: ", message,
                            " net=", base::NumberToString(net_error),
                            " http=", base::NumberToString(response_code)}));
  }

  void OnConnectionEstablished(
      mojo::PendingRemote<network::mojom::WebSocket> socket,
      mojo::PendingReceiver<network::mojom::WebSocketClient> client_receiver,
      network::mojom::WebSocketHandshakeResponsePtr /*response*/,
      mojo::ScopedDataPipeConsumerHandle readable,
      mojo::ScopedDataPipeProducerHandle writable) override {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    if (state_ != State::kConnecting) {
      return;
    }
    websocket_.Bind(std::move(socket));
    readable_ = std::move(readable);
    MojoResult watch_res = readable_watcher_.Watch(
        readable_.get(), MOJO_HANDLE_SIGNAL_READABLE,
        MOJO_TRIGGER_CONDITION_SIGNALS_SATISFIED,
        base::BindRepeating(&RealtimeWsClient::ReadFromDataPipe,
                            base::Unretained(this)));
    if (watch_res != MOJO_RESULT_OK) {
      PostError("Failed to watch WS data pipe");
      return;
    }
    writable_ = std::move(writable);
    client_receiver_.Bind(std::move(client_receiver));

    handshake_receiver_.set_disconnect_handler(base::DoNothing());
    client_receiver_.set_disconnect_handler(
        base::BindOnce(&RealtimeWsClient::OnMojoPipeDisconnect,
                       base::Unretained(this)));

    websocket_->StartReceiving();
    state_ = State::kOpen;

    while (!pending_writes_.empty()) {
      InternalWrite(pending_writes_.front());
      if (state_ != State::kOpen) {
        return;
      }
      pending_writes_.pop();
    }

    if (state_ == State::kOpen && owner_) {
      // Post asynchronously in case owner destroys `this` inside callback.
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&CloudLiveCaptionRecognizer::OnRealtimeWsConnected,
                         owner_->weak_factory_.GetWeakPtr()));
    }
  }

  // network::mojom::WebSocketClient:
  void OnDataFrame(bool finish,
                   network::mojom::WebSocketMessageType type,
                   uint64_t data_len) override {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    if (state_ != State::kOpen) {
      return;
    }
    if (data_len == 0) {
      if (finish) {
        ProcessCompletedResponse();
      }
      return;
    }
    if ((type != network::mojom::WebSocketMessageType::TEXT &&
         type != network::mojom::WebSocketMessageType::CONTINUATION) ||
        data_len > std::numeric_limits<uint32_t>::max() ||
        pending_read_data_.size() + data_len > kMaxWsIncomingMessageSize) {
      PostError("Unexpected or oversized WS frame");
      return;
    }
    pending_read_data_.resize(pending_read_data_index_ + data_len);
    pending_read_finished_ = finish;
    client_receiver_.Pause();
    ReadFromDataPipe(MOJO_RESULT_OK, mojo::HandleSignalsState());
  }

  void OnDropChannel(bool /*was_clean*/,
                     uint16_t code,
                     const std::string& reason) override {
    DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
    ClosePipe();
    if (owner_) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&CloudLiveCaptionRecognizer::OnRealtimeWsClosed,
                         owner_->weak_factory_.GetWeakPtr()));
    }
    DVLOG(1) << "Realtime ASR WS dropped: code=" << code << " reason=" << reason;
  }

  void OnClosingHandshake() override {}

  void ReadFromDataPipe(MojoResult, const mojo::HandleSignalsState&) {
    if (pending_read_data_index_ >= pending_read_data_.size()) {
      return;
    }
    size_t actually_read = 0;
    const MojoResult result = readable_->ReadData(
        MOJO_READ_DATA_FLAG_NONE,
        base::as_writable_byte_span(pending_read_data_)
            .subspan(pending_read_data_index_),
        actually_read);
    if (result == MOJO_RESULT_OK) {
      pending_read_data_index_ += actually_read;
      if (pending_read_data_index_ < pending_read_data_.size()) {
        readable_watcher_.ArmOrNotify();
      } else {
        client_receiver_.Resume();
        if (pending_read_finished_) {
          ProcessCompletedResponse();
        }
      }
    } else if (result == MOJO_RESULT_SHOULD_WAIT) {
      readable_watcher_.ArmOrNotify();
    } else {
      PostError("Reading WebSocket data pipe failed");
    }
  }

  void ProcessCompletedResponse() {
    std::string payload;
    payload.swap(pending_read_data_);
    pending_read_data_index_ = 0;
    pending_read_finished_ = false;
    if (owner_) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&CloudLiveCaptionRecognizer::OnRealtimeWsMessage,
                         owner_->weak_factory_.GetWeakPtr(),
                         std::move(payload)));
    }
  }

  void ClosePipe() {
    if (state_ == State::kDisconnected) {
      return;
    }
    state_ = State::kDisconnected;
    websocket_.reset();
    readable_watcher_.Cancel();
    readable_.reset();
    writable_.reset();
    client_receiver_.reset();
    handshake_receiver_.reset();
    pending_writes_ = {};
    pending_read_data_index_ = 0;
    pending_read_finished_ = false;
    pending_read_data_.clear();
  }

  void PostError(const std::string& reason) {
    ClosePipe();
    if (owner_) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&CloudLiveCaptionRecognizer::OnRealtimeWsError,
                         owner_->weak_factory_.GetWeakPtr(), reason));
    }
  }

  void OnMojoPipeDisconnect() {
    ClosePipe();
    if (owner_) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&CloudLiveCaptionRecognizer::OnRealtimeWsClosed,
                         owner_->weak_factory_.GetWeakPtr()));
    }
  }

  raw_ptr<CloudLiveCaptionRecognizer> owner_;
  State state_ = State::kInitialized;
  std::string pending_read_data_;
  size_t pending_read_data_index_ = 0;
  bool pending_read_finished_ = false;
  std::queue<OutgoingFrame> pending_writes_;
  mojo::Receiver<network::mojom::WebSocketHandshakeClient> handshake_receiver_{
      this};
  mojo::Receiver<network::mojom::WebSocketClient> client_receiver_{this};
  mojo::Remote<network::mojom::WebSocket> websocket_;
  mojo::ScopedDataPipeConsumerHandle readable_;
  mojo::SimpleWatcher readable_watcher_;
  mojo::ScopedDataPipeProducerHandle writable_;

  SEQUENCE_CHECKER(sequence_checker_);
};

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
  CloseRealtimeSession(/*send_commit=*/true, /*send_final_heartbeat=*/true);
  if (!stopped_ && client_remote_.is_bound()) {
    stopped_ = true;
    client_remote_->OnSpeechRecognitionStopped();
  }
}

bool CloudLiveCaptionRecognizer::UseRealtimeMode() const {
  return !rt_fallback_to_batch_ && SupportsRealtimeStreaming(model_id_);
}

void CloudLiveCaptionRecognizer::SendAudioToSpeechRecognitionService(
    media::mojom::AudioDataS16Ptr buffer,
    std::optional<base::TimeDelta> /*media_start_pts*/) {
  if (!buffer || halted_ || stopped_ || !client_requesting_) {
    return;
  }
  if (UseRealtimeMode()) {
    HandleRealtimeAudio(std::move(buffer));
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

void CloudLiveCaptionRecognizer::HandleRealtimeAudio(
    media::mojom::AudioDataS16Ptr buffer) {
  const size_t before = rt_pcm_buffer_.size();
  DownsampleToMono16k(buffer, &rt_pcm_buffer_);
  if (rt_pcm_buffer_.size() <= before) {
    return;
  }

  base::span<const int16_t> newly_added =
      base::span(rt_pcm_buffer_).subspan(before);
  const bool has_voice = ComputeRms(newly_added) >= kRmsSpeechThreshold;
  if (has_voice) {
    rt_consecutive_silence_samples_ = 0;
  } else {
    rt_consecutive_silence_samples_ += newly_added.size();
  }

  rt_idle_timer_.Start(
      FROM_HERE, kRealtimeIdleTimeout,
      base::BindOnce(&CloudLiveCaptionRecognizer::OnRealtimeIdleTimeout,
                     weak_factory_.GetWeakPtr()));

  if (rt_state_ == RealtimeState::kIdle) {
    if (rt_pcm_buffer_.size() > kRealtimePreRollSamples && !has_voice) {
      rt_pcm_buffer_.erase(rt_pcm_buffer_.begin(),
                           rt_pcm_buffer_.end() - kRealtimePreRollSamples);
    }
    if (has_voice) {
      StartRealtimeSession();
    }
    return;
  }

  if (rt_state_ != RealtimeState::kOpen || !rt_task_started_) {
    if (rt_pcm_buffer_.size() > kRealtimeMaxPendingSamples) {
      rt_pcm_buffer_.erase(rt_pcm_buffer_.begin(),
                           rt_pcm_buffer_.end() - kRealtimeMaxPendingSamples);
    }
    return;
  }

  FlushRealtimeAudioChunks(/*force_final_commit=*/false);

  if (rt_consecutive_silence_samples_ >= kRealtimeSilenceCloseSamples) {
    CloseRealtimeSession(/*send_commit=*/true, /*send_final_heartbeat=*/true);
  }
}

void CloudLiveCaptionRecognizer::StartRealtimeSession() {
  if (halted_ || stopped_ || !context_ || rt_state_ != RealtimeState::kIdle) {
    return;
  }
  Profile* profile = Profile::FromBrowserContext(context_);
  if (!profile) {
    EmitCaptionAndHalt(
        "[Browseokay AI] 无法获取账号配置，请重新打开 Browseokay。");
    return;
  }
  rt_state_ = RealtimeState::kFetchingBearer;
  rt_final_heartbeat_sent_ = false;
  rt_streamed_samples_ = 0;
  rt_last_partial_.clear();

  browseokay::BrowseokayAccountService::GetInstance()->GetBearerToken(
      profile->GetOriginalProfile(),
      base::BindOnce(&CloudLiveCaptionRecognizer::OnRealtimeBearerTokenFetched,
                     weak_factory_.GetWeakPtr()));
}

void CloudLiveCaptionRecognizer::OnRealtimeBearerTokenFetched(std::string token) {
  if (halted_ || stopped_ || !context_ ||
      rt_state_ != RealtimeState::kFetchingBearer) {
    return;
  }
  if (token.empty()) {
    rt_state_ = RealtimeState::kIdle;
    rt_pcm_buffer_.clear();
    EmitCaptionAndHalt(
        "[Browseokay AI] 请先登录 Browseokay 账号以使用云端语音识别。");
    return;
  }

  rt_bearer_token_ = std::move(token);
  rt_state_ = RealtimeState::kRequestingToken;

  base::DictValue req_dict;
  req_dict.Set("model", model_id_);
  if (!language_.empty()) {
    req_dict.Set("language", language_);
  }

  if (!StartJsonPost(
          context_, kBrowseokayAsrRealtimeTokenEndpoint, rt_bearer_token_,
          req_dict, base::Seconds(15),
          base::BindOnce(&CloudLiveCaptionRecognizer::OnRealtimeTokenResponse,
                         weak_factory_.GetWeakPtr()))) {
    rt_state_ = RealtimeState::kIdle;
    FallbackToBatchMode();
  }
}

void CloudLiveCaptionRecognizer::OnRealtimeTokenResponse(
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> response_body) {
  if (halted_ || stopped_ || rt_state_ != RealtimeState::kRequestingToken) {
    return;
  }

  int status_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status_code = loader->ResponseInfo()->headers->response_code();
  }

  if (status_code == 401) {
    rt_state_ = RealtimeState::kIdle;
    rt_pcm_buffer_.clear();
    EmitCaptionAndHalt(
        "[Browseokay AI] 登录已过期，请先登录 Browseokay 账号以使用云端语音识别。");
    return;
  }
  if (status_code == 402) {
    rt_state_ = RealtimeState::kIdle;
    rt_pcm_buffer_.clear();
    EmitCaptionAndHalt(
        "[Browseokay AI] 积分不足，请前往 browseokay.okayok.ai/settings/credits 充值。");
    return;
  }

  if (!response_body || status_code >= 400 ||
      (loader && loader->NetError() != net::OK && status_code == 0)) {
    LOG(WARNING) << "CloudLiveCaptionRecognizer /v1/asr/realtime/token failed: "
                    "status="
                 << status_code
                 << " net_error=" << (loader ? loader->NetError() : 0);
    rt_state_ = RealtimeState::kIdle;
    FallbackToBatchMode();
    return;
  }

  auto dict =
      base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC);
  if (!dict) {
    rt_state_ = RealtimeState::kIdle;
    FallbackToBatchMode();
    return;
  }

  const std::string* session_id = dict->FindString("sessionId");
  const std::string* ws_url = dict->FindString("wsUrl");
  const std::string* protocol = dict->FindString("protocol");
  const std::string* token = dict->FindString("token");
  const std::string* upstream_model = dict->FindString("model");
  if (!session_id || session_id->empty() || !ws_url || ws_url->empty()) {
    rt_state_ = RealtimeState::kIdle;
    FallbackToBatchMode();
    return;
  }

  rt_session_id_ = *session_id;
  if (std::optional<int> hb = dict->FindInt("heartbeatIntervalSec")) {
    rt_heartbeat_interval_sec_ = std::clamp(*hb, 5, 120);
  } else {
    rt_heartbeat_interval_sec_ = 30;
  }

  rt_task_started_ = false;
  rt_ws_token_.clear();
  rt_upstream_model_.clear();
  rt_task_id_.clear();

  if (protocol && *protocol == "dashscope-inference") {
    if (!token || token->empty()) {
      rt_state_ = RealtimeState::kIdle;
      FallbackToBatchMode();
      return;
    }
    rt_protocol_ = RealtimeProtocol::kDashScopeInference;
    rt_ws_token_ = *token;
    rt_upstream_model_ = (upstream_model && !upstream_model->empty())
                             ? *upstream_model
                             : "qwen-audio-3.1-asr-flash-streaming";
    std::string uuid = base::Uuid::GenerateRandomV4().AsLowercaseString();
    base::RemoveChars(uuid, "-", &rt_task_id_);
  } else {
    rt_protocol_ = RealtimeProtocol::kElevenLabs;
  }

  rt_state_ = RealtimeState::kConnecting;
  rt_ws_client_ = std::make_unique<RealtimeWsClient>(this);
  rt_ws_client_->Connect(context_, GURL(*ws_url), rt_ws_token_);
}

void CloudLiveCaptionRecognizer::OnRealtimeWsConnected() {
  if (halted_ || stopped_ || rt_state_ != RealtimeState::kConnecting) {
    return;
  }
  rt_state_ = RealtimeState::kOpen;
  rt_heartbeat_failures_ = 0;

  if (rt_protocol_ == RealtimeProtocol::kDashScopeInference) {
    SendDashScopeRunTask();
    return;
  }

  rt_task_started_ = true;
  rt_heartbeat_timer_.Start(
      FROM_HERE, base::Seconds(rt_heartbeat_interval_sec_),
      base::BindRepeating(&CloudLiveCaptionRecognizer::SendRealtimeHeartbeat,
                          weak_factory_.GetWeakPtr(), /*is_final=*/false));
  FlushRealtimeAudioChunks(/*force_final_commit=*/false);
}

void CloudLiveCaptionRecognizer::SendDashScopeRunTask() {
  if (rt_state_ != RealtimeState::kOpen || !rt_ws_client_) {
    return;
  }
  base::DictValue header;
  header.Set("action", "run-task");
  header.Set("task_id", rt_task_id_);
  header.Set("streaming", "duplex");

  base::DictValue params;
  params.Set("format", "pcm");
  params.Set("sample_rate", kTargetSampleRate);
  params.Set("vad_model", "near_meeting_16k");
  params.Set("max_sentence_silence", 600);

  base::DictValue payload;
  payload.Set("task_group", "audio");
  payload.Set("task", "asr");
  payload.Set("function", "recognition");
  payload.Set(
      "model", rt_upstream_model_.empty()
                   ? std::string("qwen-audio-3.1-asr-flash-streaming")
                   : rt_upstream_model_);
  payload.Set("parameters", std::move(params));
  payload.Set("input", base::DictValue());

  base::DictValue msg;
  msg.Set("header", std::move(header));
  msg.Set("payload", std::move(payload));

  if (std::optional<std::string> json = base::WriteJson(msg)) {
    rt_ws_client_->SendText(std::move(*json));
  }
}

void CloudLiveCaptionRecognizer::SendDashScopeFinishTask() {
  if (rt_state_ != RealtimeState::kOpen || !rt_ws_client_ ||
      rt_task_id_.empty()) {
    return;
  }
  base::DictValue header;
  header.Set("action", "finish-task");
  header.Set("task_id", rt_task_id_);
  header.Set("streaming", "duplex");

  base::DictValue payload;
  payload.Set("input", base::DictValue());

  base::DictValue msg;
  msg.Set("header", std::move(header));
  msg.Set("payload", std::move(payload));

  if (std::optional<std::string> json = base::WriteJson(msg)) {
    rt_ws_client_->SendText(std::move(*json));
  }
}

void CloudLiveCaptionRecognizer::FlushRealtimeAudioChunks(
    bool force_final_commit) {
  if (rt_state_ != RealtimeState::kOpen || !rt_task_started_ ||
      !rt_ws_client_) {
    return;
  }

  if (rt_protocol_ == RealtimeProtocol::kDashScopeInference) {
    size_t offset = 0;
    while (rt_pcm_buffer_.size() - offset >= kRealtimeChunkSamples) {
      base::span<const int16_t> chunk =
          base::span(rt_pcm_buffer_).subspan(offset, kRealtimeChunkSamples);
      auto bytes_span = base::as_bytes(chunk);
      rt_ws_client_->SendBinary(
          std::vector<uint8_t>(bytes_span.begin(), bytes_span.end()));
      rt_streamed_samples_ += kRealtimeChunkSamples;
      offset += kRealtimeChunkSamples;
    }
    if (offset > 0) {
      rt_pcm_buffer_.erase(rt_pcm_buffer_.begin(),
                           rt_pcm_buffer_.begin() + offset);
    }
    if (force_final_commit) {
      if (!rt_pcm_buffer_.empty()) {
        auto bytes_span = base::as_bytes(base::span(rt_pcm_buffer_));
        rt_ws_client_->SendBinary(
            std::vector<uint8_t>(bytes_span.begin(), bytes_span.end()));
        rt_streamed_samples_ += rt_pcm_buffer_.size();
        rt_pcm_buffer_.clear();
      }
      SendDashScopeFinishTask();
    }
    return;
  }

  size_t offset = 0;
  while (rt_pcm_buffer_.size() - offset >= kRealtimeChunkSamples) {
    base::span<const int16_t> chunk =
        base::span(rt_pcm_buffer_).subspan(offset, kRealtimeChunkSamples);
    base::DictValue msg;
    msg.Set("message_type", "input_audio_chunk");
    msg.Set("audio_base_64", base::Base64Encode(base::as_bytes(chunk)));
    msg.Set("commit", false);
    msg.Set("sample_rate", kTargetSampleRate);
    if (std::optional<std::string> json = base::WriteJson(msg)) {
      rt_ws_client_->SendText(std::move(*json));
      rt_streamed_samples_ += kRealtimeChunkSamples;
    }
    offset += kRealtimeChunkSamples;
  }

  if (offset > 0) {
    rt_pcm_buffer_.erase(rt_pcm_buffer_.begin(),
                         rt_pcm_buffer_.begin() + offset);
  }

  if (force_final_commit) {
    if (!rt_pcm_buffer_.empty()) {
      base::DictValue msg;
      msg.Set("message_type", "input_audio_chunk");
      msg.Set("audio_base_64",
              base::Base64Encode(base::as_bytes(base::span(rt_pcm_buffer_))));
      msg.Set("commit", true);
      msg.Set("sample_rate", kTargetSampleRate);
      if (std::optional<std::string> json = base::WriteJson(msg)) {
        rt_ws_client_->SendText(std::move(*json));
        rt_streamed_samples_ += rt_pcm_buffer_.size();
      }
      rt_pcm_buffer_.clear();
    } else {
      base::DictValue msg;
      msg.Set("message_type", "input_audio_chunk");
      msg.Set("audio_base_64", "");
      msg.Set("commit", true);
      msg.Set("sample_rate", kTargetSampleRate);
      if (std::optional<std::string> json = base::WriteJson(msg)) {
        rt_ws_client_->SendText(std::move(*json));
      }
    }
  }
}

void CloudLiveCaptionRecognizer::OnRealtimeWsMessage(std::string payload) {
  if (halted_ || stopped_) {
    return;
  }
  auto dict = base::JSONReader::ReadDict(payload, base::JSON_PARSE_RFC);
  if (!dict) {
    return;
  }
  if (rt_protocol_ == RealtimeProtocol::kDashScopeInference) {
    HandleDashScopeWsMessage(*dict);
  } else {
    HandleElevenLabsWsMessage(*dict);
  }
}

void CloudLiveCaptionRecognizer::HandleDashScopeWsMessage(
    const base::DictValue& dict) {
  const base::DictValue* header = dict.FindDict("header");
  if (!header) {
    return;
  }
  const std::string* event = header->FindString("event");
  if (!event) {
    return;
  }

  if (*event == "task-started") {
    DVLOG(1) << "DashScope realtime task-started";
    rt_task_started_ = true;
    if (!rt_heartbeat_timer_.IsRunning()) {
      rt_heartbeat_timer_.Start(
          FROM_HERE, base::Seconds(rt_heartbeat_interval_sec_),
          base::BindRepeating(&CloudLiveCaptionRecognizer::SendRealtimeHeartbeat,
                              weak_factory_.GetWeakPtr(), /*is_final=*/false));
    }
    FlushRealtimeAudioChunks(/*force_final_commit=*/false);
    return;
  }

  if (*event == "result-generated") {
    const base::DictValue* payload = dict.FindDict("payload");
    const base::DictValue* output =
        payload ? payload->FindDict("output") : nullptr;
    const base::DictValue* sentence =
        output ? output->FindDict("sentence") : nullptr;
    if (!sentence) {
      return;
    }
    if (sentence->FindBool("heartbeat") == std::optional<bool>(true)) {
      return;
    }
    const std::string* text = sentence->FindString("text");
    if (!text) {
      return;
    }
    std::string trimmed(base::TrimWhitespaceASCII(*text, base::TRIM_ALL));
    bool sentence_end = sentence->FindBool("sentence_end").value_or(false);
    if (sentence_end) {
      rt_last_partial_.clear();
      if (!trimmed.empty()) {
        rt_has_received_transcript_ = true;
        EmitRecognitionResult(trimmed, /*is_final=*/true);
      }
    } else if (!trimmed.empty() && trimmed != rt_last_partial_) {
      rt_last_partial_ = trimmed;
      rt_has_received_transcript_ = true;
      EmitRecognitionResult(trimmed, /*is_final=*/false);
    }
    return;
  }

  if (*event == "task-finished") {
    DVLOG(1) << "DashScope realtime task-finished";
    return;
  }

  if (*event == "task-failed") {
    const std::string* err_code = header->FindString("error_code");
    const std::string* err_msg = header->FindString("error_message");
    LOG(WARNING) << "DashScope realtime WS task-failed: code="
                 << (err_code ? *err_code : "")
                 << " message=" << (err_msg ? *err_msg : "");
    CloseRealtimeSession(/*send_commit=*/false, /*send_final_heartbeat=*/true);
    if (!rt_has_received_transcript_) {
      FallbackToBatchMode();
    }
  }
}

void CloudLiveCaptionRecognizer::HandleElevenLabsWsMessage(
    const base::DictValue& dict) {
  const std::string* msg_type = dict.FindString("message_type");
  if (!msg_type) {
    return;
  }

  if (*msg_type == "session_started") {
    DVLOG(1) << "ElevenLabs realtime session_started";
    return;
  }

  if (*msg_type == "partial_transcript") {
    if (const std::string* text = dict.FindString("text")) {
      std::string trimmed(base::TrimWhitespaceASCII(*text, base::TRIM_ALL));
      if (!trimmed.empty() && trimmed != rt_last_partial_) {
        rt_last_partial_ = trimmed;
        rt_has_received_transcript_ = true;
        EmitRecognitionResult(trimmed, /*is_final=*/false);
      }
    }
    return;
  }

  if (*msg_type == "committed_transcript" ||
      *msg_type == "committed_transcript_with_timestamps") {
    rt_last_partial_.clear();
    if (const std::string* text = dict.FindString("text")) {
      std::string trimmed(base::TrimWhitespaceASCII(*text, base::TRIM_ALL));
      if (!trimmed.empty()) {
        rt_has_received_transcript_ = true;
        EmitRecognitionResult(trimmed, /*is_final=*/true);
      }
    }
    return;
  }

  if (*msg_type == "auth_error" || *msg_type == "error" ||
      *msg_type == "quota_exceeded" || *msg_type == "rate_limited") {
    const std::string* err_msg = dict.FindString("error");
    LOG(WARNING) << "ElevenLabs realtime WS message error type=" << *msg_type
                 << " error=" << (err_msg ? *err_msg : "");
    CloseRealtimeSession(/*send_commit=*/false, /*send_final_heartbeat=*/true);
    if (!rt_has_received_transcript_) {
      FallbackToBatchMode();
    }
  }
}

void CloudLiveCaptionRecognizer::OnRealtimeWsError(const std::string& reason) {
  if (halted_ || stopped_) {
    return;
  }
  LOG(WARNING) << "Realtime ASR WS error: " << reason;
  CloseRealtimeSession(/*send_commit=*/false, /*send_final_heartbeat=*/true);
  if (!rt_has_received_transcript_) {
    FallbackToBatchMode();
  }
}

void CloudLiveCaptionRecognizer::OnRealtimeWsClosed() {
  if (rt_state_ == RealtimeState::kIdle) {
    return;
  }
  CloseRealtimeSession(/*send_commit=*/false, /*send_final_heartbeat=*/true);
}

void CloudLiveCaptionRecognizer::SendRealtimeHeartbeat(bool is_final) {
  if (rt_session_id_.empty() || rt_bearer_token_.empty() ||
      rt_final_heartbeat_sent_ || !context_) {
    return;
  }
  if (is_final) {
    rt_final_heartbeat_sent_ = true;
  }

  base::DictValue req_dict;
  req_dict.Set("sessionId", rt_session_id_);
  req_dict.Set("audioSeconds",
               static_cast<double>(rt_streamed_samples_) / kTargetSampleRate);
  req_dict.Set("final", is_final);

  if (is_final) {
    StartJsonPost(
        context_, kBrowseokayAsrRealtimeHeartbeatEndpoint, rt_bearer_token_,
        req_dict, base::Seconds(10),
        base::BindOnce(
            [](std::unique_ptr<network::SimpleURLLoader> /*loader*/,
               std::optional<std::string> /*body*/) {}));
    return;
  }

  StartJsonPost(
      context_, kBrowseokayAsrRealtimeHeartbeatEndpoint, rt_bearer_token_,
      req_dict, base::Seconds(10),
      base::BindOnce(&CloudLiveCaptionRecognizer::OnRealtimeHeartbeatComplete,
                     weak_factory_.GetWeakPtr()));
}

void CloudLiveCaptionRecognizer::OnRealtimeHeartbeatComplete(
    std::unique_ptr<network::SimpleURLLoader> loader,
    std::optional<std::string> response_body) {
  if (halted_ || stopped_ || rt_state_ == RealtimeState::kIdle) {
    return;
  }

  int status_code = 0;
  if (loader && loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status_code = loader->ResponseInfo()->headers->response_code();
  }

  if (status_code == 402) {
    rt_final_heartbeat_sent_ = true;
    EmitCaptionAndHalt(
        "[Browseokay AI] 积分不足，实时字幕已停止。请前往 browseokay.okayok.ai/settings/credits 充值。");
    return;
  }
  if (status_code == 401) {
    rt_final_heartbeat_sent_ = true;
    EmitCaptionAndHalt(
        "[Browseokay AI] 登录已过期，请先登录 Browseokay 账号以使用云端语音识别。");
    return;
  }
  if (status_code == 403 || status_code == 404) {
    rt_final_heartbeat_sent_ = true;
    CloseRealtimeSession(/*send_commit=*/false, /*send_final_heartbeat=*/false);
    return;
  }

  if (!response_body || status_code >= 400 ||
      (loader && loader->NetError() != net::OK && status_code == 0)) {
    rt_heartbeat_failures_++;
    LOG(WARNING) << "Realtime ASR heartbeat failed (#" << rt_heartbeat_failures_
                 << "): status=" << status_code
                 << " net_error=" << (loader ? loader->NetError() : 0);
    if (rt_heartbeat_failures_ >= 2) {
      CloseRealtimeSession(/*send_commit=*/true,
                           /*send_final_heartbeat=*/true);
    }
    return;
  }

  rt_heartbeat_failures_ = 0;
  if (auto dict =
          base::JSONReader::ReadDict(*response_body, base::JSON_PARSE_RFC)) {
    if (dict->FindBool("continue") == std::optional<bool>(false)) {
      rt_final_heartbeat_sent_ = true;
      EmitCaptionAndHalt(
          "[Browseokay AI] 积分不足，实时字幕已停止。请前往 browseokay.okayok.ai/settings/credits 充值。");
    }
  }
}

void CloudLiveCaptionRecognizer::OnRealtimeIdleTimeout() {
  if (rt_state_ != RealtimeState::kIdle) {
    CloseRealtimeSession(/*send_commit=*/true, /*send_final_heartbeat=*/true);
  }
}

void CloudLiveCaptionRecognizer::CloseRealtimeSession(bool send_commit,
                                                      bool send_final_heartbeat) {
  rt_heartbeat_timer_.Stop();
  rt_idle_timer_.Stop();

  if (send_commit && rt_state_ == RealtimeState::kOpen && rt_task_started_ &&
      rt_ws_client_) {
    FlushRealtimeAudioChunks(/*force_final_commit=*/true);
  }

  if (rt_ws_client_) {
    rt_ws_client_->Close();
    rt_ws_client_.reset();
  }

  if (send_final_heartbeat && !rt_session_id_.empty()) {
    SendRealtimeHeartbeat(/*is_final=*/true);
  }

  rt_state_ = RealtimeState::kIdle;
  rt_session_id_.clear();
  rt_ws_token_.clear();
  rt_upstream_model_.clear();
  rt_task_id_.clear();
  rt_task_started_ = false;
  rt_streamed_samples_ = 0;
  rt_consecutive_silence_samples_ = 0;
  rt_last_partial_.clear();
  rt_heartbeat_failures_ = 0;
  rt_final_heartbeat_sent_ = false;
}

void CloudLiveCaptionRecognizer::FallbackToBatchMode() {
  if (rt_fallback_to_batch_) {
    return;
  }
  LOG(WARNING) << "CloudLiveCaptionRecognizer falling back to chunked /v1/asr";
  CloseRealtimeSession(/*send_commit=*/false, /*send_final_heartbeat=*/false);
  rt_fallback_to_batch_ = true;

  if (!rt_pcm_buffer_.empty()) {
    pending_samples_.insert(pending_samples_.end(), rt_pcm_buffer_.begin(),
                            rt_pcm_buffer_.end());
    rt_pcm_buffer_.clear();
    if (ComputeRms(pending_samples_) >= kRmsSpeechThreshold) {
      has_speech_in_chunk_ = true;
    }
    MaybeFlushChunk(/*force=*/false);
  }
}

void CloudLiveCaptionRecognizer::MarkDone() {
  if (halted_ || stopped_) {
    return;
  }
  if (UseRealtimeMode()) {
    CloseRealtimeSession(/*send_commit=*/true, /*send_final_heartbeat=*/true);
    rt_pcm_buffer_.clear();
    if (client_remote_.is_bound()) {
      stopped_ = true;
      client_remote_->OnSpeechRecognitionStopped();
    }
    return;
  }
  MaybeFlushChunk(/*force=*/true);
}

void CloudLiveCaptionRecognizer::OnLanguageChanged(
    const std::string& language) {
  if (language == language_) {
    return;
  }
  language_ = language;
  if (UseRealtimeMode() && rt_state_ != RealtimeState::kIdle) {
    CloseRealtimeSession(/*send_commit=*/true, /*send_final_heartbeat=*/true);
  }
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
      pending_samples_.erase(pending_samples_.begin(),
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
      if (!trimmed.empty()) {
        EmitRecognitionResult(trimmed, /*is_final=*/true);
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

void CloudLiveCaptionRecognizer::EmitRecognitionResult(const std::string& text,
                                                       bool is_final) {
  if (!client_remote_.is_bound() || text.empty()) {
    return;
  }
  client_remote_->OnSpeechRecognitionRecognitionEvent(
      media::SpeechRecognitionResult(text, is_final),
      base::BindOnce(&CloudLiveCaptionRecognizer::OnClientEventReply,
                     weak_factory_.GetWeakPtr()));
}

void CloudLiveCaptionRecognizer::OnClientEventReply(bool continue_recognition) {
  client_requesting_ = continue_recognition;
  if (!client_requesting_ && UseRealtimeMode() &&
      rt_state_ != RealtimeState::kIdle) {
    CloseRealtimeSession(/*send_commit=*/true, /*send_final_heartbeat=*/true);
  }
}

void CloudLiveCaptionRecognizer::EmitCaptionAndHalt(
    const std::string& message) {
  CloseRealtimeSession(/*send_commit=*/false, /*send_final_heartbeat=*/true);
  halted_ = true;
  queued_samples_.clear();
  pending_samples_.clear();
  rt_pcm_buffer_.clear();
  if (client_remote_.is_bound()) {
    client_remote_->OnSpeechRecognitionRecognitionEvent(
        media::SpeechRecognitionResult(message, /*is_final=*/true),
        base::DoNothing());
  }
}

void CloudLiveCaptionRecognizer::OnClientDisconnected() {
  CloseRealtimeSession(/*send_commit=*/true, /*send_final_heartbeat=*/true);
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
