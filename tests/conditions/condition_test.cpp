#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

static void check(HRESULT r, const char *what) { if (FAILED(r)) { printf("FAIL %s %08lx\n", what, r); exit(1); } }
static double now() { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return c.QuadPart * 1e3 / f.QuadPart; }

static const int size = 256, parts = 24;
struct Constants { float f[16]; int i[8]; uint32_t u[8]; };
static ID3D11Device *device; static ID3D11DeviceContext *context; static ID3D11DeviceContext1 *context1; static ID3D11Texture2D *color, *back; static ID3D11Buffer *dynamic, *plain, *large, *upload, *numbers; static ID3D11PixelShader *ps, *reference_ps; static int failed;

static std::string source(bool reference) {
  std::string s = reference ? "ByteAddressBuffer b : register(t0);\nstatic float4 f[4] = {asfloat(b.Load4(0)), asfloat(b.Load4(16)), asfloat(b.Load4(32)), asfloat(b.Load4(48))};\nstatic int4 i[2] = {asint(b.Load4(64)), asint(b.Load4(80))};\nstatic uint4 u[2] = {b.Load4(96), b.Load4(112)};\n" : "cbuffer C : register(b1) { float4 f[4]; int4 i[2]; uint4 u[2]; };\n";
  s += "float4 vs(uint id : SV_VertexID) : SV_Position { return float4(float2(id & 1, id >> 1) * 4 - 1, 0, 1); }\nfloat3 mixin(float3 v, float2 p, int n) { [unroll] for (int k = 0; k < 4; k++) v = frac(sin(v.yzx * (1.7 + n) + p.xyx * 0.31) * 3.7 + v * 0.5); return v; }\nfloat4 ps(float4 p : SV_Position) : SV_Target { float3 v = frac(p.xyx * 0.013);\n";
  const char *tests[] = {"f[0].x > 0", "f[0].y >= 0.5", "f[0].z < 1", "f[0].w <= -2", "f[1].x == 3", "f[1].y != 4", "!(f[1].z > 0)", "!(f[1].w < 0)", "i[0].x > 2", "i[0].y >= -1", "i[0].z < 0", "i[0].w == 7", "u[0].x > 2", "u[0].y <= 5", "u[0].z != 0", "f[2].x > f[2].y", "i[1].x < i[1].y", "f[2].z > 0 && v.x > 0.3", "f[2].w > 0 || v.y > 0.6", "f[3].x * 2 > 1", "f[3].y + f[3].z > 0", "asuint(f[3].w) != 0", "u[1].x > u[1].y", "i[1].z != i[1].w"};
  char line[400]; for (int k = 0; k < parts; k++) { snprintf(line, sizeof(line), "  [branch] if (%s) { v = mixin(v + float3(%d, 1, 2) * 0.01, p.xy, %d); v = mixin(v.zxy, p.yx, %d); v += mixin(v * 0.7, p.xy * 0.5, %d) * 0.3; } else { v = v.yzx * 0.9 + %d * 0.001; }\n", tests[k], k, k + 1, k + 2, k + 3, k); s += line; }
  return s + "  return float4(frac(v), 1); }\n";
}

static float number() { uint32_t bits; float special[] = {0, -0.0f, 1, -1, 0.5f, 3, 4, -2, 1e-40f, -1e-40f, 1e30f}; switch (rand() % 8) { case 0: bits = 0x7fc00000; break; case 1: bits = 0xff800000; break; case 2: case 3: case 4: return special[rand() % 11]; default: return (rand() % 2000 - 1000) / 100.0f; } float f; memcpy(&f, &bits, 4); return f; }
static Constants random_constants() { Constants c; for (auto &f : c.f) f = number(); for (auto &i : c.i) i = rand() % 3 ? rand() % 10 - 5 : 7; for (auto &u : c.u) u = rand() % 3 ? rand() % 8 : 0x80000000u + rand(); return c; }

enum Way { Discard, NoOverwrite, Offset, Update, GpuCopy, WayCount }; static const char *ways[] = {"written with discard", "written without overwrite", "bound with an offset", "updated", "copied by the GPU"};
static void bind(Way way, const Constants &c, int turn) {
  D3D11_MAPPED_SUBRESOURCE m; ID3D11Buffer *b = dynamic;
  if (way == GpuCopy) { context->Map(upload, 0, D3D11_MAP_WRITE, 0, &m); memcpy(m.pData, &c, sizeof(c)); context->Unmap(upload, 0); context->CopyResource(large, upload); UINT first = 0, count = 16; context1->PSSetConstantBuffers1(1, 1, &large, &first, &count); return; }
  if (way == Update) { context->UpdateSubresource(plain, 0, nullptr, &c, 0, 0); context->PSSetConstantBuffers(1, 1, &plain); return; }
  if (way == Discard) { context->Map(dynamic, 0, D3D11_MAP_WRITE_DISCARD, 0, &m); memcpy(m.pData, &c, sizeof(c)); context->Unmap(dynamic, 0); context->PSSetConstantBuffers(1, 1, &b); return; }
  UINT slot = turn % 16, first = slot * 16, count = 16; b = dynamic;
  if (way == NoOverwrite) context1->PSSetConstantBuffers1(1, 1, &b, &first, &count);
  context->Map(dynamic, 0, slot ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD, 0, &m); memcpy((char *)m.pData + slot * 256, &c, sizeof(c)); context->Unmap(dynamic, 0);
  if (way == Offset) context1->PSSetConstantBuffers1(1, 1, &b, &first, &count);
}
static std::vector<uint32_t> picture() {
  std::vector<uint32_t> out; context->CopyResource(back, color); D3D11_MAPPED_SUBRESOURCE m; check(context->Map(back, 0, D3D11_MAP_READ, 0, &m), "read back"); for (int y = 0; y < size; y++) out.insert(out.end(), (uint32_t *)((char *)m.pData + y * m.RowPitch), (uint32_t *)((char *)m.pData + y * m.RowPitch) + size); context->Unmap(back, 0); return out;
}

static std::vector<uint32_t> reference(const Constants &c) {
  D3D11_BOX box = {0, 0, 0, sizeof(c), 1, 1}; context->UpdateSubresource(numbers, 0, &box, &c, 0, 0); context->PSSetShader(reference_ps, nullptr, 0); context->Draw(4, 0); auto out = picture(); context->PSSetShader(ps, nullptr, 0); return out;
}

int main(int argc, char **argv) {
  auto library = LoadLibraryA(argc > 1 ? argv[1] : "d3dcompiler_47.dll"); auto compile = library ? (pD3DCompile)(void *)GetProcAddress(library, "D3DCompile") : nullptr; if (!compile) { printf("FAIL no D3DCompile\n"); return 1; }
  check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context), "device"); check(context->QueryInterface(__uuidof(ID3D11DeviceContext1), (void **)&context1), "context1");
  auto text = source(false), reference_text = source(true); ID3DBlob *v, *p, *e = nullptr; check(compile(text.data(), text.size(), nullptr, nullptr, nullptr, "vs", "vs_5_0", 0, 0, &v, &e), "vs"); if (FAILED(compile(text.data(), text.size(), nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0, &p, &e))) { printf("FAIL ps %s\n", e ? (char *)e->GetBufferPointer() : ""); return 1; }
  bool tested = p->GetBufferSize() >= 32768; failed += !tested; printf("%s bytecode %zu bytes\n", tested ? "ok  " : "FAIL", (size_t)p->GetBufferSize()); ID3D11VertexShader *vs; ID3DBlob *q; check(compile(reference_text.data(), reference_text.size(), nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0, &q, &e), "reference ps"); device->CreatePixelShader(q->GetBufferPointer(), q->GetBufferSize(), nullptr, &reference_ps); device->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs); device->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps);
  D3D11_TEXTURE2D_DESC t = {size, size, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET}; check(device->CreateTexture2D(&t, nullptr, &color), "texture"); t.Usage = D3D11_USAGE_STAGING; t.BindFlags = 0; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ; check(device->CreateTexture2D(&t, nullptr, &back), "texture"); ID3D11RenderTargetView *rtv; device->CreateRenderTargetView(color, nullptr, &rtv);
  D3D11_BUFFER_DESC d = {4096, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE}; check(device->CreateBuffer(&d, nullptr, &dynamic), "buffer"); check(device->CreateBuffer(&d, nullptr, &large), "buffer"); d.Usage = D3D11_USAGE_DEFAULT; d.CPUAccessFlags = 0; d.ByteWidth = sizeof(Constants); check(device->CreateBuffer(&d, nullptr, &plain), "buffer"); d = {4096, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_WRITE}; check(device->CreateBuffer(&d, nullptr, &upload), "buffer"); d = {256, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS}; check(device->CreateBuffer(&d, nullptr, &numbers), "buffer"); D3D11_SHADER_RESOURCE_VIEW_DESC sd = {DXGI_FORMAT_R32_TYPELESS, D3D11_SRV_DIMENSION_BUFFEREX}; sd.BufferEx = {0, 64, D3D11_BUFFEREX_SRV_FLAG_RAW}; ID3D11ShaderResourceView *srv; check(device->CreateShaderResourceView(numbers, &sd, &srv), "srv"); context->PSSetShaderResources(0, 1, &srv);
  D3D11_RASTERIZER_DESC rd = {D3D11_FILL_SOLID, D3D11_CULL_NONE}; rd.DepthClipEnable = TRUE; ID3D11RasterizerState *rs; device->CreateRasterizerState(&rd, &rs); context->RSSetState(rs); D3D11_VIEWPORT view = {0, 0, size, size, 0, 1}; context->RSSetViewports(1, &view); context->OMSetRenderTargets(1, &rtv, nullptr); context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); context->VSSetShader(vs, nullptr, 0); context->PSSetShader(ps, nullptr, 0);
  for (int way = 0; way < WayCount; way++) {
    int wrong = 0, sets = way == Discard ? 5 : 2, checks = 0; srand(way + 1);
    for (int set = 0; set < sets; set++) {
      std::vector<Constants> c; for (int k = 0; k < 2; k++) c.push_back(random_constants()); if (!set) { float tiny[16] = {1e-40f, 0.5f, 1, -2, 3, 4, 1e-40f, -1e-40f, 1e-40f, -1e-40f, 1e-40f, -1e-40f, 1, 1, 1, 1e-40f}, plain_numbers[16] = {1, 0, 2, 0, 0, 4, 0, 1, 2, 1, 1, 1, 0, 0, -1, 0}; int whole[2][16] = {{3, 1, -2, 7, 1, 2, 4, 5, 3, 4, 1, 0, 6, 5, 0, 0}, {1, -4, 3, 6, 3, 2, 4, 4, 1, 9, 0, 0, 5, 6, 0, 0}}; memcpy(c[0].f, tiny, 64); memcpy(c[1].f, plain_numbers, 64); for (int k = 0; k < 2; k++) memcpy(c[k].i, whole[k], 64); } std::vector<std::vector<uint32_t>> expected;
      for (auto &x : c) expected.push_back(reference(x));
      double start = now(); int turn = 0; while (now() - start < 4000) { int k = turn % 2; bind((Way)way, c[k], turn); context->Draw(4, 0); if (turn % 37 < 2) { wrong += picture() != expected[k]; checks++; } if (turn % 16 == 15) context->Flush(); turn++; }
      for (int k = 0; k < 40; k++) { auto other = random_constants(); auto right = reference(other); bind((Way)way, other, turn++); context->Draw(4, 0); wrong += picture() != right; }
    }
    failed += wrong != 0; printf("%s constants %-26s %d of %d pictures differ\n", wrong ? "FAIL" : "ok  ", ways[way], wrong, checks + 40 * sets); fflush(stdout);
  }
  printf("%s\n", failed ? "FAIL" : "PASS"); return failed != 0;
}
