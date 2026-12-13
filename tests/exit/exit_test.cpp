#include <d3d11.h>
#include <d3dcompiler.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

static const char source[] = "cbuffer c : register(b0) { float4 tint; };"
                             "float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i % 2 * 4.0 - 1, i / 2 * 4.0 - 1, 0, 1); }"
                             "float4 ps() : SV_Target { return tint; }";

static void check(HRESULT result, const char *what) {
  if (SUCCEEDED(result))
    return;
  std::printf("FAIL: %s %08lx\n", what, result);
  std::exit(1);
}

static ID3DBlob *compile(const char *entry, const char *target) {
  ID3DBlob *code = nullptr;
  check(D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr, entry, target, 0, 0, &code, nullptr), entry);
  return code;
}

int main(int argc, char **argv) {
  bool terminate = argc > 1 && !std::strcmp(argv[1], "terminate");
  int after = argc > 2 ? std::atoi(argv[2]) : 500;
  ID3D11Device *device;
  ID3D11DeviceContext *context;
  check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context), "device");
  D3D11_TEXTURE2D_DESC target = {64, 64, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
  ID3D11RenderTargetView *views[2];
  for (auto &view : views) {
    ID3D11Texture2D *texture;
    check(device->CreateTexture2D(&target, nullptr, &texture), "texture");
    check(device->CreateRenderTargetView(texture, nullptr, &view), "view");
  }
  auto vs_code = compile("vs", "vs_4_0"), ps_code = compile("ps", "ps_4_0");
  ID3D11VertexShader *vs;
  ID3D11PixelShader *ps;
  check(device->CreateVertexShader(vs_code->GetBufferPointer(), vs_code->GetBufferSize(), nullptr, &vs), "vertex shader");
  check(device->CreatePixelShader(ps_code->GetBufferPointer(), ps_code->GetBufferSize(), nullptr, &ps), "pixel shader");
  D3D11_BUFFER_DESC constants = {16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
  ID3D11Buffer *buffer;
  check(device->CreateBuffer(&constants, nullptr, &buffer), "buffer");

  std::atomic<int> frames = 0;
  std::thread draw([&] {
    D3D11_VIEWPORT viewport = {0, 0, 64, 64, 0, 1};
    for (;;) {
      for (int pass = 0; pass < 8; pass++) {
        context->OMSetRenderTargets(1, &views[pass % 2], nullptr);
        context->RSSetViewports(1, &viewport);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs, nullptr, 0);
        context->PSSetShader(ps, nullptr, 0);
        context->PSSetConstantBuffers(0, 1, &buffer);
        for (int i = 0; i < 2000; i++)
          context->Draw(3, i % 3);
      }
      context->Flush();
      frames++;
    }
  });
  while (!frames)
    Sleep(1);
  Sleep(after);
  std::printf("ends after %d frames\n", frames.load());
  std::fflush(stdout);
  if (terminate)
    TerminateProcess(GetCurrentProcess(), 0);
  ExitProcess(0);
}
