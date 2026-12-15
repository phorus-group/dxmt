#include <d3d11.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static double now() { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return c.QuadPart * 1e9 / f.QuadPart; }

static double widen(volatile uint8_t *out, const uint8_t *in, int count) {
  double best = 1e18;
  for (int round = 0; round < 5; round++) {
    double start = now();
    for (int i = 0; i < count; i++) { out[i * 4 + 2] = in[i * 12 + 2]; *(volatile uint16_t *)(out + i * 4) = *(const uint16_t *)(in + i * 12); out[i * 4 + 3] = 0x7f; }
    double time = (now() - start) / count;
    if (time < best) best = time;
  }
  return best;
}

int main() {
  const int count = 100000;
  ID3D11Device *device = nullptr; ID3D11DeviceContext *context = nullptr;
  if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))) { printf("FAIL no device\n"); return 1; }
  uint8_t *in = (uint8_t *)malloc(count * 12); for (int i = 0; i < count * 12; i++) in[i] = (uint8_t)(i * 31);
  uint8_t *plain = (uint8_t *)malloc(count * 4);
  double reference = widen(plain, in, count); int failed = 0;
  struct { const char *name; D3D11_USAGE usage; UINT bind, access; D3D11_MAP map; } cases[] = {
    {"dynamic vertex buffer", D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, D3D11_MAP_WRITE_DISCARD},
    {"dynamic constant buffer", D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, D3D11_MAP_WRITE_DISCARD},
    {"staging buffer", D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_WRITE, D3D11_MAP_WRITE}};
  for (auto &c : cases) {
    int n = c.bind == D3D11_BIND_CONSTANT_BUFFER ? 16384 : count; D3D11_BUFFER_DESC desc = {(UINT)n * 4, c.usage, c.bind, c.access}; ID3D11Buffer *buffer = nullptr; D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(device->CreateBuffer(&desc, nullptr, &buffer)) || FAILED(context->Map(buffer, 0, c.map, 0, &mapped))) { printf("FAIL %s not mapped\n", c.name); failed++; continue; }
    double time = widen((volatile uint8_t *)mapped.pData, in, n); context->Unmap(buffer, 0); buffer->Release();
    bool slow = time > reference * 8 + 2; failed += slow; printf("%s %-24s %7.2f ns per vertex, plain memory %.2f\n", slow ? "FAIL" : "ok  ", c.name, time, reference);
  }
  D3D11_TEXTURE2D_DESC t = {512, 512, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DYNAMIC, D3D11_BIND_SHADER_RESOURCE, D3D11_CPU_ACCESS_WRITE, 0}; ID3D11Texture2D *texture = nullptr; D3D11_MAPPED_SUBRESOURCE mapped;
  if (FAILED(device->CreateTexture2D(&t, nullptr, &texture)) || FAILED(context->Map(texture, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) { printf("FAIL texture not mapped\n"); failed++; }
  else { double time = widen((volatile uint8_t *)mapped.pData, in, 100000); context->Unmap(texture, 0); bool slow = time > reference * 8 + 2; failed += slow; printf("%s %-24s %7.2f ns per vertex, plain memory %.2f\n", slow ? "FAIL" : "ok  ", "dynamic texture", time, reference); }
  printf("%s\n", failed ? "FAIL" : "PASS"); return failed != 0;
}
