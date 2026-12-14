#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

static const char common[] = R"(
cbuffer C : register(b0) { uint first; uint3 unused; };
float hash(uint n) { n = (n << 13) ^ n; n = n * (n * n * 15731 + 789221) + 1376312589; return (n & 0x7fffffff) / 2147483648.0; }
uint count(uint id) { return id % 8; }
bool cuts(uint id) { return id & 1; }
float4 corner(uint id, uint run, uint k) { float2 c = float2(hash(id * 3 + 1), hash(id * 3 + 2)) * 2 - 1; return float4(c + float2(k & 1, k >> 1) * 0.05 + float2(hash(id + run * 77), hash(id + 5)) * 0.03, hash(id + 9), 1); }
struct V { float4 p : SV_Position; nointerpolation float4 c : C; uint layer : SV_RenderTargetArrayIndex; };
V make(uint id, uint run, uint k, uint lead) { V v; v.p = corner(id, run, k); v.c = float4(hash(id * 7 + run), lead / 8.0, run / 2.0, 1); v.layer = (id + run) & 1; return v; }
float4 ps(V v) : SV_Target { return v.c; }
)";
static const char geometry[] = R"(
struct P { uint id : ID; };
P vs(uint id : SV_VertexID) { P p; p.id = id; return p; }
[instance(RUNS)] [maxvertexcount(MAXV)] void gs(IN P p[N], uint prim : SV_PrimitiveID, uint run : SV_GSInstanceID, inout TriangleStream<V> s) {
  uint id = p[N - 1].id - p[0].id == LAST ? prim : 0; uint n = min(count(id), MAXV);
  for (uint k = 0; k < n; k++) { if (cuts(id) && k == 3) s.RestartStrip(); s.Append(make(id, run, k, k)); }
}
)";
static const char plain[] = R"(
V vs(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
  uint id = instance / RUNS, run = instance % RUNS, t = vertex / 3, corner3 = vertex % 3, n = min(count(id), MAXV); bool cut = cuts(id); bool valid = t + 2 < n && !(cut && (t == 1 || t == 2));
  uint start = cut && t >= 3 ? 3 : 0, odd = (t - start) & 1; uint k = corner3 == 0 ? t : corner3 == 1 ? t + 1 + odd : t + 2 - odd; V v = make(id, run, valid ? k : 0, t); if (!valid) v.p = float4(0, 0, 0, 1); return v;
}
)";

static void check(HRESULT r, const char *what) { if (FAILED(r)) { printf("FAIL %s %08lx\n", what, r); exit(1); } }
int main(int argc, char **argv) {
  auto library = LoadLibraryA(argc > 1 ? argv[1] : "d3dcompiler_47.dll"); auto compile = library ? (pD3DCompile)(void *)GetProcAddress(library, "D3DCompile") : nullptr; if (!compile) { printf("FAIL no D3DCompile\n"); return 1; }
  ID3D11Device *device; ID3D11DeviceContext *c; check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &c), "device");
  auto build = [&](const std::string &s, const char *entry, const char *target, std::vector<D3D_SHADER_MACRO> m) { m.push_back({0, 0}); ID3DBlob *b = nullptr, *e = nullptr; if (FAILED(compile(s.data(), s.size(), nullptr, m.data(), nullptr, entry, target, 0, 0, &b, &e))) { printf("FAIL %s %s\n", entry, e ? (char *)e->GetBufferPointer() : ""); exit(1); } return b; };
  const int size = 256; D3D11_TEXTURE2D_DESC t = {size, size, 1, 2, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET}; ID3D11Texture2D *color, *back, *z; check(device->CreateTexture2D(&t, nullptr, &color), "texture"); t.Usage = D3D11_USAGE_STAGING; t.BindFlags = 0; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ; check(device->CreateTexture2D(&t, nullptr, &back), "texture"); ID3D11RenderTargetView *rtv; check(device->CreateRenderTargetView(color, nullptr, &rtv), "rtv"); (void)z;
  D3D11_RASTERIZER_DESC rd = {D3D11_FILL_SOLID, D3D11_CULL_NONE}; rd.DepthClipEnable = TRUE; ID3D11RasterizerState *both, *front; device->CreateRasterizerState(&rd, &both); rd.CullMode = D3D11_CULL_BACK; device->CreateRasterizerState(&rd, &front); D3D11_VIEWPORT view = {0, 0, size, size, 0, 1}; c->RSSetViewports(1, &view); c->OMSetRenderTargets(1, &rtv, nullptr);
  struct { const char *name, *in, *n, *last; D3D11_PRIMITIVE_TOPOLOGY topology; int vertices, step; } inputs[] = {
    {"points", "point", "1", "0", D3D11_PRIMITIVE_TOPOLOGY_POINTLIST, 1, 1}, {"lines", "line", "2", "1", D3D11_PRIMITIVE_TOPOLOGY_LINELIST, 2, 2}, {"triangles", "triangle", "3", "2", D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, 3, 3}, {"line strip", "line", "2", "1", D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP, 2, 1}};
  int failed = 0; const char *limits[] = {"3", "4", "7", "40"}, *runs[] = {"1", "3"};
  for (auto &in : inputs) for (auto limit : limits) for (auto run : runs) for (int cull = 0; cull < 2; cull++) {
    std::vector<D3D_SHADER_MACRO> m = {{"MAXV", limit}, {"RUNS", run}, {"N", in.n}, {"LAST", in.last}, {"IN", in.in}}; auto gv = build(std::string(common) + geometry, "vs", "vs_5_0", m), gg = build(std::string(common) + geometry, "gs", "gs_5_0", m), pv = build(std::string(common) + plain, "vs", "vs_5_0", m), pp = build(std::string(common), "ps", "ps_5_0", m);
    ID3D11VertexShader *vs, *reference; ID3D11GeometryShader *gs; ID3D11PixelShader *ps; check(device->CreateVertexShader(gv->GetBufferPointer(), gv->GetBufferSize(), nullptr, &vs), "vs"); check(device->CreateVertexShader(pv->GetBufferPointer(), pv->GetBufferSize(), nullptr, &reference), "reference"); check(device->CreateGeometryShader(gg->GetBufferPointer(), gg->GetBufferSize(), nullptr, &gs), "gs"); check(device->CreatePixelShader(pp->GetBufferPointer(), pp->GetBufferSize(), nullptr, &ps), "ps"); c->PSSetShader(ps, nullptr, 0); c->RSSetState(cull ? front : both);
    for (int primitives : {1, 31, 33, 1000}) {
      std::vector<uint32_t> out[2]; for (int way = 0; way < 2; way++) { float black[4] = {}; c->ClearRenderTargetView(rtv, black); if (way) { c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->VSSetShader(reference, nullptr, 0); c->GSSetShader(nullptr, nullptr, 0); c->DrawInstanced(18, primitives * atoi(run), 0, 0); } else { c->IASetPrimitiveTopology(in.topology); c->VSSetShader(vs, nullptr, 0); c->GSSetShader(gs, nullptr, 0); c->Draw(in.vertices + (primitives - 1) * in.step, 0); }
        c->CopyResource(back, color); for (int layer = 0; layer < 2; layer++) { D3D11_MAPPED_SUBRESOURCE p; check(c->Map(back, layer, D3D11_MAP_READ, 0, &p), "read back"); for (int y = 0; y < size; y++) out[way].insert(out[way].end(), (uint32_t *)((char *)p.pData + y * p.RowPitch), (uint32_t *)((char *)p.pData + y * p.RowPitch) + size); c->Unmap(back, layer); } }
      int bad = 0, drawn = 0; for (size_t i = 0; i < out[0].size(); i++) { bad += out[0][i] != out[1][i]; drawn += out[1][i] != 0; } failed += bad != 0; if (bad) printf("FAIL %s, at most %s vertices, %s runs, %s, %d primitives: %d of %d pixels differ\n", in.name, limit, run, cull ? "culled" : "both sides", primitives, bad, drawn); }
    vs->Release(); reference->Release(); gs->Release(); ps->Release(); }
  printf("%s, %d of 256 pictures differ\n", failed ? "FAIL" : "PASS", failed); return failed != 0;
}
