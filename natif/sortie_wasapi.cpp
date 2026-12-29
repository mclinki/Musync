#include "commun.hpp"
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <thread>
struct Wasapi : Sortie {
  std::thread th; std::atomic<bool> fin{false}, ok{false}, echec{false}; std::atomic<int> retard_ms{0}; std::atomic<long> code{0};
  void boucle(Rendu& r) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr; IMMDevice* dev = nullptr; IAudioClient* c = nullptr; IAudioRenderClient* rc = nullptr; IAudioClock* ck = nullptr;
    HANDLE ev = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    WAVEFORMATEX f{}; f.wFormatTag = 3; f.nChannels = 2; f.nSamplesPerSec = 48000; f.wBitsPerSample = 32; f.nBlockAlign = 8; f.nAvgBytesPerSec = 384000;
    const DWORD drap = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | 0x80000000 | 0x08000000;   // conversion de format automatique
    HRESULT h = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en);
    if (SUCCEEDED(h)) h = en->GetDefaultAudioEndpoint(eRender, eConsole, &dev);
    if (SUCCEEDED(h)) h = dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c);
    if (SUCCEEDED(h)) h = c->Initialize(AUDCLNT_SHAREMODE_SHARED, drap, 400000, 0, &f, nullptr);
    if (SUCCEEDED(h)) h = c->SetEventHandle(ev);
    if (SUCCEEDED(h)) h = c->GetService(__uuidof(IAudioRenderClient), (void**)&rc);
    if (SUCCEEDED(h)) h = c->GetService(__uuidof(IAudioClock), (void**)&ck);
    UINT32 taille = 0; UINT64 freq = 1;
    if (SUCCEEDED(h)) h = c->GetBufferSize(&taille);
    if (SUCCEEDED(h)) h = ck->GetFrequency(&freq);
    if (SUCCEEDED(h)) h = c->Start();
    code = h;
    if (FAILED(h)) { echec = true; return; }
    ok = true;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    int64_t ecrites = 0;
    while (!fin) {
      WaitForSingleObject(ev, 100);
      UINT32 pris = 0; if (FAILED(c->GetCurrentPadding(&pris))) { ok = false; echec = true; break; }
      UINT32 n = taille - pris; if (!n) continue;
      UINT64 pos = 0, qpc = 0; int64_t quand = 0;
      if (ck->GetPosition(&pos, &qpc) == S_OK && pos > 0) {
        quand = int64_t(qpc) * 100 + int64_t((ecrites - double(pos) * 48000 / freq) * 1e9 / 48000);
        retard_ms = int((quand - maintenant()) / 1000000);
      }
      BYTE* b; if (FAILED(rc->GetBuffer(n, &b))) continue;
      r.rendre(reinterpret_cast<float*>(b), int(n), quand, 48000);
      rc->ReleaseBuffer(n, 0); ecrites += n;
    }
    c->Stop();
  }
  bool demarre(Rendu& r) override {
    th = std::thread([this, &r] { boucle(r); });
    for (int i = 0; i < 300 && !ok && !echec; i++) Sleep(10);
    if (!ok) fprintf(stderr, "WASAPI : echec 0x%lx\n", (unsigned long)code.load());
    return ok;
  }
  bool perdue() override { return echec; }
  void arrete() override { fin = true; if (th.joinable()) th.join(); }
  std::string info() override { return "wasapi retard=" + std::to_string(retard_ms) + "ms" + (echec ? " PERDU" : ""); }
};
Sortie* cree_sortie() { return new Wasapi; }
struct MicroWasapi : Micro {
  bool enregistre(double d, std::vector<float>& x, int64_t& t0) override {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr; IMMDevice* dev = nullptr; IAudioClient* c = nullptr; IAudioCaptureClient* cc = nullptr;
    WAVEFORMATEX f{}; f.wFormatTag = 3; f.nChannels = 1; f.nSamplesPerSec = 48000; f.wBitsPerSample = 32; f.nBlockAlign = 4; f.nAvgBytesPerSec = 192000;
    HRESULT h = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en);
    if (SUCCEEDED(h)) h = en->GetDefaultAudioEndpoint(eCapture, eConsole, &dev);
    if (SUCCEEDED(h)) h = dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c);
    if (SUCCEEDED(h)) h = c->Initialize(AUDCLNT_SHAREMODE_SHARED, 0x80000000 | 0x08000000, 1000000, 0, &f, nullptr);
    if (SUCCEEDED(h)) h = c->GetService(__uuidof(IAudioCaptureClient), (void**)&cc);
    if (SUCCEEDED(h)) h = c->Start();
    size_t n = size_t(d * 48000); x.clear(); t0 = 0; int64_t limite = maintenant() + int64_t((d + 3) * 1e9);
    while (SUCCEEDED(h) && x.size() < n && maintenant() < limite) {
      UINT32 k = 0; if (FAILED(cc->GetNextPacketSize(&k))) break;
      if (!k) { Sleep(5); continue; }
      BYTE* b; DWORD fl; if (FAILED(cc->GetBuffer(&b, &k, &fl, nullptr, nullptr))) break;
      if (!t0) t0 = maintenant() - int64_t(k * 1e9 / 48000);
      auto* z = reinterpret_cast<float*>(b);
      if (fl & AUDCLNT_BUFFERFLAGS_SILENT) x.insert(x.end(), k, 0.0f); else x.insert(x.end(), z, z + k);
      cc->ReleaseBuffer(k);
    }
    if (c) c->Stop();
    if (cc) cc->Release();
    if (c) c->Release();
    if (dev) dev->Release();
    if (en) en->Release();
    if (x.size() < n) return false;
    x.resize(n); return true;
  }
};
Micro* cree_micro() { return new MicroWasapi; }
