// Copyright 2026 Okayok AI
// Browser-process strict cloud ASR recognizers backed by
// https://api.browseokay.okayok.ai/v1/asr (and DashScope Qwen-Audio 3.1 /
// ElevenLabs Scribe realtime WebSocket via short-lived tokens). Keeps
// speech_recognition.sb air-gapped and Browseokay bearer tokens strictly
// inside the browser process.
// Never silently falls back to local on-device SODA/Sherpa models.

#ifndef CHROME_BROWSER_SPEECH_CLOUD_SPEECH_RECOGNIZER_H_
#define CHROME_BROWSER_SPEECH_CLOUD_SPEECH_RECOGNIZER_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "media/mojo/mojom/audio_data.mojom.h"
#include "media/mojo/mojom/speech_recognition.mojom.h"
#include "media/mojo/mojom/speech_recognition_audio_forwarder.mojom.h"
#include "media/mojo/mojom/speech_recognizer.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace base {
class DictValue;
}  // namespace base

namespace content {
class BrowserContext;
}

namespace network {
class SimpleURLLoader;
}

namespace speech {

// Browser-side Live Caption recognizer. Uses realtime WebSocket streaming
// (DashScope Qwen-Audio 3.1 or ElevenLabs Scribe v2, authenticated via
// Browseokay short-lived token + 30s heartbeat billing) when selected, and
// falls back to buffered 16kHz WAV uploads to /v1/asr for other cloud models.
class CloudLiveCaptionRecognizer
    : public media::mojom::SpeechRecognitionRecognizer {
 public:
  CloudLiveCaptionRecognizer(
      content::BrowserContext* context,
      mojo::PendingRemote<media::mojom::SpeechRecognitionRecognizerClient>
          client,
      media::mojom::SpeechRecognitionOptionsPtr options,
      std::string model_id);
  ~CloudLiveCaptionRecognizer() override;

  CloudLiveCaptionRecognizer(const CloudLiveCaptionRecognizer&) = delete;
  CloudLiveCaptionRecognizer& operator=(const CloudLiveCaptionRecognizer&) =
      delete;

  // media::mojom::SpeechRecognitionRecognizer:
  void SendAudioToSpeechRecognitionService(
      media::mojom::AudioDataS16Ptr buffer,
      std::optional<base::TimeDelta> media_start_pts) override;
  void MarkDone() override;
  void OnLanguageChanged(const std::string& language) override;
  void OnMaskOffensiveWordsChanged(bool mask_offensive_words) override;
  void UpdateRecognitionContext(
      const media::SpeechRecognitionRecognitionContext& recognition_context)
      override;

 private:
  class RealtimeWsClient;

  enum class RealtimeState {
    kIdle,
    kFetchingBearer,
    kRequestingToken,
    kConnecting,
    kOpen,
  };

  enum class RealtimeProtocol {
    kElevenLabs,
    kDashScopeInference,
  };

  // Realtime streaming path (DashScope Qwen-Audio 3.1 / ElevenLabs Scribe WS).
  bool UseRealtimeMode() const;
  void HandleRealtimeAudio(media::mojom::AudioDataS16Ptr buffer);
  void StartRealtimeSession();
  void OnRealtimeBearerTokenFetched(std::string token);
  void OnRealtimeTokenResponse(std::unique_ptr<network::SimpleURLLoader> loader,
                               std::optional<std::string> response_body);
  void OnRealtimeWsConnected();
  void OnRealtimeWsMessage(std::string payload);
  void HandleDashScopeWsMessage(const base::DictValue& dict);
  void HandleElevenLabsWsMessage(const base::DictValue& dict);
  void SendDashScopeRunTask();
  void SendDashScopeFinishTask();
  void OnRealtimeWsError(const std::string& reason);
  void OnRealtimeWsClosed();
  void FlushRealtimeAudioChunks(bool force_final_commit);
  void SendRealtimeHeartbeat(bool is_final);
  void OnRealtimeHeartbeatComplete(
      std::unique_ptr<network::SimpleURLLoader> loader,
      std::optional<std::string> response_body);
  void OnRealtimeIdleTimeout();
  void CloseRealtimeSession(bool send_commit, bool send_final_heartbeat);
  void FallbackToBatchMode();

  // Chunked batch upload path (/v1/asr).
  void MaybeFlushChunk(bool force);
  void UploadChunk(std::vector<int16_t> samples, bool final_flush);
  void OnTokenFetched(std::vector<int16_t> samples,
                      bool final_flush,
                      std::string token);
  void OnUploadComplete(std::unique_ptr<network::SimpleURLLoader> loader,
                        bool final_flush,
                        std::optional<std::string> response_body);

  void EmitRecognitionResult(const std::string& text, bool is_final);
  void OnClientEventReply(bool continue_recognition);
  void EmitCaptionAndHalt(const std::string& message);
  void OnClientDisconnected();

  raw_ptr<content::BrowserContext> context_;
  mojo::Remote<media::mojom::SpeechRecognitionRecognizerClient> client_remote_;
  std::string language_;
  std::string model_id_;

  // Realtime WS state.
  RealtimeState rt_state_ = RealtimeState::kIdle;
  RealtimeProtocol rt_protocol_ = RealtimeProtocol::kElevenLabs;
  bool rt_fallback_to_batch_ = false;
  std::string rt_bearer_token_;
  std::string rt_session_id_;
  std::string rt_ws_token_;
  std::string rt_upstream_model_;
  std::string rt_task_id_;
  bool rt_task_started_ = false;
  int rt_heartbeat_interval_sec_ = 30;
  std::vector<int16_t> rt_pcm_buffer_;
  uint64_t rt_streamed_samples_ = 0;
  size_t rt_consecutive_silence_samples_ = 0;
  std::string rt_last_partial_;
  int rt_heartbeat_failures_ = 0;
  bool rt_final_heartbeat_sent_ = false;
  bool rt_has_received_transcript_ = false;
  std::unique_ptr<RealtimeWsClient> rt_ws_client_;
  base::RepeatingTimer rt_heartbeat_timer_;
  base::OneShotTimer rt_idle_timer_;

  // Chunked fallback / non-ElevenLabs batch state.
  std::vector<int16_t> pending_samples_;
  size_t trailing_silence_samples_ = 0;
  bool has_speech_in_chunk_ = false;
  bool inflight_ = false;
  bool halted_ = false;
  bool stopped_ = false;
  bool client_requesting_ = true;

  std::vector<int16_t> queued_samples_;
  bool queued_final_ = false;

  base::WeakPtrFactory<CloudLiveCaptionRecognizer> weak_factory_{this};
};

// Browser-side WebSpeech session (`window.SpeechRecognition` / NTP mic) that
// uploads buffered 16kHz WAV speech segments to /v1/asr without falling back.
class CloudWebSpeechSession
    : public media::mojom::SpeechRecognitionSession,
      public media::mojom::SpeechRecognitionAudioForwarder {
 public:
  CloudWebSpeechSession(
      content::BrowserContext* context,
      mojo::PendingRemote<media::mojom::SpeechRecognitionSessionClient> client,
      mojo::PendingReceiver<media::mojom::SpeechRecognitionAudioForwarder>
          audio_forwarder,
      std::string language,
      std::string model_id,
      bool continuous);
  ~CloudWebSpeechSession() override;

  CloudWebSpeechSession(const CloudWebSpeechSession&) = delete;
  CloudWebSpeechSession& operator=(const CloudWebSpeechSession&) = delete;

  // media::mojom::SpeechRecognitionSession:
  void Abort() override;
  void StopCapture() override;
  void UpdateRecognitionContext(
      const media::SpeechRecognitionRecognitionContext& recognition_context)
      override;

  // media::mojom::SpeechRecognitionAudioForwarder:
  void AddAudioFromRenderer(media::mojom::AudioDataS16Ptr buffer) override;

 private:
  void FlushCapturedAudio(bool finish_session);
  void OnTokenFetched(std::vector<int16_t> samples,
                      bool finish_session,
                      std::string token);
  void OnUploadComplete(std::unique_ptr<network::SimpleURLLoader> loader,
                      bool finish_session,
                      std::optional<std::string> response_body);
  void FinishWithError(media::mojom::SpeechRecognitionErrorCode code);
  void EndSession();
  void OnClientDisconnected();

  raw_ptr<content::BrowserContext> context_;
  mojo::Remote<media::mojom::SpeechRecognitionSessionClient> session_client_;
  mojo::Receiver<media::mojom::SpeechRecognitionAudioForwarder>
      audio_forwarder_{this};
  std::string language_;
  std::string model_id_;
  bool continuous_ = false;

  std::vector<int16_t> captured_samples_;
  size_t trailing_silence_samples_ = 0;
  bool audio_started_ = false;
  bool sound_started_ = false;
  bool capture_stopped_ = false;
  bool ended_ = false;
  size_t pending_uploads_ = 0;

  base::WeakPtrFactory<CloudWebSpeechSession> weak_factory_{this};
};

}  // namespace speech

#endif  // CHROME_BROWSER_SPEECH_CLOUD_SPEECH_RECOGNIZER_H_
