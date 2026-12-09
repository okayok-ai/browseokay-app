// Copyright 2026 Okayok AI

#ifndef CHROME_SERVICES_SPEECH_SODA_SHERPA_SODA_CLIENT_H_
#define CHROME_SERVICES_SPEECH_SODA_SHERPA_SODA_CLIENT_H_

#include <cstdint>
#include <memory>

#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"
#include "base/scoped_native_library.h"
#include "chrome/services/speech/soda/soda_client.h"

namespace base {
class SequencedTaskRunner;
}  // namespace base

namespace soda {

// On-device multilingual speech client backed by sherpa-onnx (SenseVoice +
// Silero VAD), implementing the SodaClient interface without proprietary Google
// SODA binaries.
class SherpaSodaClient : public SodaClient {
 public:
  explicit SherpaSodaClient(base::FilePath library_path);
  SherpaSodaClient(const SherpaSodaClient&) = delete;
  SherpaSodaClient& operator=(const SherpaSodaClient&) = delete;
  ~SherpaSodaClient() override;

  // SodaClient:
  void AddAudio(const char* audio_buffer, int audio_buffer_size) override;
  void MarkDone() override;
  bool DidAudioPropertyChange(int sample_rate, int channel_count) override;
  void Reset(const SerializedSodaConfig config,
             int sample_rate,
             int channel_count) override;
  void Destroy() override;
  void UpdateRecognitionContext(const RecognitionContext context) override;
  bool IsInitialized() override;
  bool BinaryLoadedSuccessfully() override;

 private:
  struct WorkerState;

  bool binary_loaded_successfully_ = false;
  bool is_initialized_ = false;
  int sample_rate_ = 0;
  int channel_count_ = 0;

  base::ScopedNativeLibrary lib_;
  scoped_refptr<base::SequencedTaskRunner> worker_runner_;
  std::unique_ptr<WorkerState> worker_;
};

}  // namespace soda

#endif  // CHROME_SERVICES_SPEECH_SODA_SHERPA_SODA_CLIENT_H_
