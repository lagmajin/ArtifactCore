module;
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <string>

#include "../Define/DllExportMacro.hpp"
#include <vector>
#include <string>
#include <QString>
export module Codec.MFEncoder;





export namespace ArtifactCore {

 class MFEncoder {
 public:
  MFEncoder();

  ~MFEncoder();

  // GR[hp̌J\bhi: ⏑݁j
  void InitWriter(const std::wstring& outputPath);
  void close();
  // ̃GR[h상\bhɒǉ
  // : AddVideoStream(), WriteFrame(), Finalize() Ȃ

 private:
  bool com_initialized = false;
  bool mf_initialized = false;

  Microsoft::WRL::ComPtr<IMFSinkWriter> sinkWriter;
 };


 class LIBRARY_DLL_API MfEncoderEnumerator {
 public:
  struct EncoderInfo {
   std::wstring friendlyName;
   GUID clsid;
  };

  static std::vector<EncoderInfo> ListAvailableVideoEncoders(GUID subtype);
 };
}
