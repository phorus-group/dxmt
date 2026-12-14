#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

static const char source[] = R"(
cbuffer Batch : register(b0) { float4 rect; float4 color; float depth; float rounds; float2 unused; };
cbuffer Shift : register(b1) { float4 shift; };
Texture2D<float4> earlier : register(t0);
float4 vs(uint id : SV_VertexID) : SV_Position { float2 c = float2(id & 1, id >> 1); return float4(lerp(rect.xy, rect.zw, c), depth, 1); }
float4 ps(float4 p : SV_Position) : SV_Target { return color + shift + earlier.Load(int3((int2(p.xy) + 7) % 256, 0)) * 0.25; }
float4 heavy(float4 p : SV_Position) : SV_Target { float v = p.x * 0.001; for (int i = 0; i < (int)rounds; i++) v = sin(v * 1.7 + p.y) + 0.3; return float4(v, v, v, 1); }
)";

static double now() { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return c.QuadPart * 1e3 / f.QuadPart; }
static void check(HRESULT r, const char *what) { if (FAILED(r)) { printf("FAIL %s %08lx\n", what, r); exit(1); } }

struct Batch { float rect[4], color[4], depth, rounds, unused[2]; };
enum Cut { None, Flush, EventAndFlush, Event, Poll, Wait, Timestamp, Occlusion, CutCount };
static const char *names[] = {"nothing", "flush", "event and flush", "event", "event polled", "event waited for", "timestamp", "occlusion query"};

static ID3D11Device *device; static ID3D11DeviceContext *context; static ID3D11VertexShader *vs; static ID3D11PixelShader *ps, *heavy;
static ID3D11Buffer *batches, *shift; static ID3D11BlendState *blend; static ID3D11DepthStencilState *depth; static int failed;

static ID3D11Texture2D *texture(int size, DXGI_FORMAT format, UINT bind, D3D11_USAGE usage = D3D11_USAGE_DEFAULT, UINT access = 0) {
  D3D11_TEXTURE2D_DESC d = {(UINT)size, (UINT)size, 1, 1, format, {1, 0}, usage, bind, access, 0}; ID3D11Texture2D *t = nullptr; check(device->CreateTexture2D(&d, nullptr, &t), "texture"); return t;
}
static ID3D11Query *query(D3D11_QUERY kind) { D3D11_QUERY_DESC d = {kind, 0}; ID3D11Query *q = nullptr; check(device->CreateQuery(&d, &q), "query"); return q; }
static void draw(const Batch &b) {
  D3D11_MAPPED_SUBRESOURCE m; check(context->Map(batches, 0, D3D11_MAP_WRITE_DISCARD, 0, &m), "map"); *(Batch *)m.pData = b; context->Unmap(batches, 0); context->Draw(4, 0);
}
static void result(bool ok, const char *what, const char *detail) { failed += !ok; printf("%s %-44s %s\n", ok ? "ok  " : "FAIL", what, detail); }
static void view(int size) { D3D11_VIEWPORT v = {0, 0, (float)size, (float)size, 0, 1}; context->RSSetViewports(1, &v); }

struct Target { int size; ID3D11Texture2D *color, *z; ID3D11RenderTargetView *rtv; ID3D11DepthStencilView *dsv; };
static Target target(int size) {
  Target t = {size, texture(size, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET), texture(size, DXGI_FORMAT_D32_FLOAT, D3D11_BIND_DEPTH_STENCIL)};
  check(device->CreateRenderTargetView(t.color, nullptr, &t.rtv), "rtv"); check(device->CreateDepthStencilView(t.z, nullptr, &t.dsv), "dsv"); return t;
}
static void clear(const Target &t) { float c[4] = {0.1f, 0.2f, 0.3f, 1}; context->ClearRenderTargetView(t.rtv, c); context->ClearDepthStencilView(t.dsv, D3D11_CLEAR_DEPTH, 1, 0); }
static void busy(const Target &t, float rounds) {
  context->OMSetRenderTargets(1, &t.rtv, t.dsv); view(t.size); context->PSSetShader(heavy, nullptr, 0); context->OMSetBlendState(nullptr, nullptr, ~0u); clear(t); draw({{-1, -1, 1, 1}, {}, 0.5f, rounds}); context->Flush();
}

static std::vector<uint32_t> scene(const Target &t, const Target &load, Cut cut, bool loaded, uint64_t *count) {
  static ID3D11Texture2D *earlier = texture(256, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE), *back = texture(256, DXGI_FORMAT_R8G8B8A8_UNORM, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ); static ID3D11ShaderResourceView *srv; if (!srv) check(device->CreateShaderResourceView(earlier, nullptr, &srv), "srv");
  std::vector<uint32_t> zero(256 * 256, 0); context->UpdateSubresource(earlier, 0, nullptr, zero.data(), 1024, 0);
  if (loaded) busy(load, 600);
  context->OMSetRenderTargets(1, &t.rtv, t.dsv); view(256); context->PSSetShader(ps, nullptr, 0); context->PSSetShaderResources(0, 1, &srv); context->OMSetBlendState(blend, nullptr, ~0u); clear(t);
  std::vector<ID3D11Query *> open; ID3D11Query *counting = nullptr; srand(1); *count = 0;
  auto r = [] { return rand() % 1000 / 1000.0f; };
  for (int i = 0; i < 48; i++) {
    ID3D11Query *q = nullptr;
    if (cut == Occlusion && i % 3 == 0) { counting = query(D3D11_QUERY_OCCLUSION); context->Begin(counting); }
    float x = r() * 1.6f - 1, y = r() * 1.6f - 1; Batch b = {{x, y, x + 0.4f, y + 0.4f}, {r(), r(), r(), r() * 0.7f + 0.2f}, r(), 0}; draw(b);
    if (i % 5 == 4) { float s[4] = {r() * 0.2f, 0, r() * 0.1f, 0}; context->UpdateSubresource(shift, 0, nullptr, s, 0, 0); }
    if (i % 11 == 10) context->CopyResource(earlier, t.color);
    switch (cut) {
    case Flush: context->Flush(); break;
    case EventAndFlush: q = query(D3D11_QUERY_EVENT); context->End(q); context->Flush(); break;
    case Event: q = query(D3D11_QUERY_EVENT); context->End(q); break;
    case Poll: q = query(D3D11_QUERY_EVENT); context->End(q); context->Flush(); for (auto o : open) context->GetData(o, nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH); break;
    case Wait: q = query(D3D11_QUERY_EVENT); context->End(q); if (i % 8 == 7) { double start = now(); while (context->GetData(q, nullptr, 0, 0) == S_FALSE) if (now() - start > 5000) { result(false, names[cut], "never finished"); return {}; } } break;
    case Timestamp: q = query(D3D11_QUERY_TIMESTAMP); context->End(q); if (i % 2) context->Flush(); break;
    case Occlusion: if (i % 3 == 2) { q = counting; context->End(q); } if (i % 2) context->Flush(); break;
    default: break;
    }
    if (q) open.push_back(q);
  }
  context->CopyResource(back, t.color); D3D11_MAPPED_SUBRESOURCE m; check(context->Map(back, 0, D3D11_MAP_READ, 0, &m), "read back"); std::vector<uint32_t> out;
  for (int y = 0; y < 256; y++) out.insert(out.end(), (uint32_t *)((uint8_t *)m.pData + y * m.RowPitch), (uint32_t *)((uint8_t *)m.pData + y * m.RowPitch) + 256);
  context->Unmap(back, 0); uint64_t before = 0;
  for (auto q : open) {
    uint64_t value = 0; double start = now(); bool data = cut == Timestamp || cut == Occlusion; HRESULT h;
    while ((h = context->GetData(q, data ? &value : nullptr, data ? 8 : 0, 0)) == S_FALSE && now() - start < 5000) {}
    if (h != S_OK) result(false, names[cut], "query without a result");
    if (cut == Timestamp) { if (value < before) result(false, names[cut], "time runs backwards"); before = value; } else *count += value;
    q->Release();
  }
  return out;
}

int main(int argc, char **argv) {
  auto library = LoadLibraryA(argc > 1 ? argv[1] : "d3dcompiler_47.dll"); auto compile = library ? (pD3DCompile)(void *)GetProcAddress(library, "D3DCompile") : nullptr; if (!compile) { printf("FAIL no D3DCompile\n"); return 1; }
  check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context), "device");
  ID3DBlob *v, *p, *h; check(compile(source, sizeof(source) - 1, nullptr, nullptr, nullptr, "vs", "vs_5_0", 0, 0, &v, nullptr), "vs"); check(compile(source, sizeof(source) - 1, nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0, &p, nullptr), "ps"); check(compile(source, sizeof(source) - 1, nullptr, nullptr, nullptr, "heavy", "ps_5_0", 0, 0, &h, nullptr), "heavy");
  device->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs); device->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps); device->CreatePixelShader(h->GetBufferPointer(), h->GetBufferSize(), nullptr, &heavy);
  D3D11_BUFFER_DESC d = {sizeof(Batch), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE}; check(device->CreateBuffer(&d, nullptr, &batches), "buffer"); d = {16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0}; check(device->CreateBuffer(&d, nullptr, &shift), "buffer");
  D3D11_BLEND_DESC bd = {}; bd.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, 15}; device->CreateBlendState(&bd, &blend);
  D3D11_RASTERIZER_DESC rd = {D3D11_FILL_SOLID, D3D11_CULL_NONE}; rd.DepthClipEnable = TRUE; ID3D11RasterizerState *rs; device->CreateRasterizerState(&rd, &rs); context->RSSetState(rs);
  D3D11_DEPTH_STENCIL_DESC dd = {TRUE, D3D11_DEPTH_WRITE_MASK_ALL, D3D11_COMPARISON_LESS_EQUAL}; device->CreateDepthStencilState(&dd, &depth); context->OMSetDepthStencilState(depth, 0);
  context->VSSetShader(vs, nullptr, 0); context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); ID3D11Buffer *cbs[2] = {batches, shift}; context->VSSetConstantBuffers(0, 2, cbs); context->PSSetConstantBuffers(0, 2, cbs);
  Target small = target(256), big = target(2048); uint64_t samples, seen = 0; char text[200];
  for (int warm = 0; warm < 3; warm++) { float s[4] = {}; context->UpdateSubresource(shift, 0, nullptr, s, 0, 0); scene(small, big, None, true, &samples); }
  float s[4] = {}; context->UpdateSubresource(shift, 0, nullptr, s, 0, 0); auto reference = scene(small, big, None, false, &samples);
  for (int cut = None; cut < CutCount; cut++) for (int loaded = 0; loaded < 2; loaded++) {
    int wrong = 0, runs = 10; for (int run = 0; run < runs; run++) { context->UpdateSubresource(shift, 0, nullptr, s, 0, 0); auto out = scene(small, big, (Cut)cut, loaded, &samples); if (out.size() != reference.size()) { wrong++; continue; } int bad = 0; for (size_t i = 0; i < out.size(); i++) bad += out[i] != reference[i]; wrong += bad != 0; if (cut == Occlusion) { if (!seen) seen = samples; if (samples != seen || !samples) wrong++; } }
    snprintf(text, sizeof(text), "%d of %d pictures differ%s", wrong, runs, cut == Occlusion ? ", samples counted" : ""); char name[80]; snprintf(name, sizeof(name), "picture with %s%s", names[cut], loaded ? ", GPU busy" : ""); result(wrong == 0, name, text);
  }
  busy(big, 3000); context->OMSetRenderTargets(1, &small.rtv, small.dsv); view(256); context->PSSetShader(ps, nullptr, 0); draw({{-1, -1, 1, 1}, {1, 1, 1, 1}, 0.5f, 0}); auto done = query(D3D11_QUERY_EVENT); context->End(done); context->Flush(); Sleep(3000);
  result(context->GetData(done, nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK, "flushed work ends without another call", "asked once after 3 seconds");
  double time[2]; for (int flush = 0; flush < 2; flush++) { double start = 0; ID3D11Query *marks[44]; for (int frame = 0; frame < 44; frame++) { if (frame == 4) { while (context->GetData(marks[3], nullptr, 0, 0) == S_FALSE) {} start = now(); }
      context->OMSetRenderTargets(1, &big.rtv, big.dsv); view(2048); context->PSSetShader(heavy, nullptr, 0); context->OMSetBlendState(nullptr, nullptr, ~0u); clear(big);
      for (int layer = 0; layer < 4; layer++) { draw({{-1, -1, 1, 1}, {}, 0.8f - layer * 0.2f, 200}); if (flush) context->Flush(); }
      context->OMSetRenderTargets(1, &small.rtv, small.dsv); clear(small); marks[frame] = query(D3D11_QUERY_EVENT); context->End(marks[frame]); context->Flush(); if (frame >= 3) while (context->GetData(marks[frame - 3], nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_FALSE) Sleep(0); }
    while (context->GetData(marks[43], nullptr, 0, 0) == S_FALSE) {} time[flush] = (now() - start) / 40; }
  snprintf(text, sizeof(text), "%.2f ms per frame without a flush, %.2f with four", time[0], time[1]); result(time[1] < time[0] * 1.5, "cost of a flush inside a scene", text);
  double waited = 0; for (int i = 0; i < 50; i++) { context->OMSetRenderTargets(1, &small.rtv, small.dsv); view(256); draw({{-1, -1, 1, 1}, {}, 0.5f, 1}); auto q = query(D3D11_QUERY_EVENT); context->End(q); double start = now(); while (context->GetData(q, nullptr, 0, 0) == S_FALSE) {} waited += now() - start; q->Release(); }
  snprintf(text, sizeof(text), "%.3f ms", waited / 50); result(waited / 50 < 5, "wait for one small draw", text);
  printf("%s\n", failed ? "FAIL" : "PASS"); return failed != 0;
}
