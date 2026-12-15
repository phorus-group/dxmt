#include <d3d11.h>
#include <d3dcompiler.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

static const char common[] = R"(
cbuffer C : register(b0) { uint cells; uint3 unused; };
StructuredBuffer<float4> factors : register(t0);
struct P { float2 cell : CELL; uint id : ID; };
struct V { float4 p : SV_Position; nointerpolation float constant : CONSTANT; nointerpolation float id : ID; float2 place : PLACE; nointerpolation float run : RUN; };
P vs(uint vertex : SV_VertexID, uint run : SV_InstanceID) {
  uint number = vertex / POINTS, k = vertex % POINTS; P o; o.cell = float2(number % cells, number / cells);
  o.cell += POINTS == 4 ? float2(k & 1, k >> 1) : float2(k == 1, k == 2);
  o.id = number + run * 100000; return o; }
struct F { float edge[EDGES] : SV_TessFactor; float inside[INSIDES] : SV_InsideTessFactor; float constant : CONSTANT; };
F constants(InputPatch<P, POINTS> i, uint number : SV_PrimitiveID) {
  F o; float4 a = factors[(i[0].id % 100000) * 2], b = factors[(i[0].id % 100000) * 2 + 1]; for (uint k = 0; k < EDGES; k++) o.edge[k] = a[k];
  for (uint j = 0; j < INSIDES; j++) o.inside[j] = b[j]; o.constant = number * 3 + 1; return o; }
[domain(DOMAIN)] [partitioning(PARTITIONING)] [outputtopology(WINDING)] [outputcontrolpoints(POINTS)] [patchconstantfunc("constants")] LIMIT
P hs(InputPatch<P, POINTS> i, uint k : SV_OutputControlPointID) { return i[k]; }
V make(F f, float2 cell, uint id) { V o; o.place = cell; o.p = float4(cell / cells * float2(2, -2) + float2(-1, 1), 0.5, 1); o.constant = f.constant; o.id = id % 100000; o.run = id / 100000 + 1; return o; }
struct O { float4 one : SV_Target0; float4 two : SV_Target1; };
O ps(V v) { O o; o.one = float4(v.id + 1, v.constant, v.run, 1); o.two = float4(v.place, 0, 1); return o; }
)";
static const char triangle[] = R"([domain("tri")] V ds(F f, float3 u : SV_DomainLocation, const OutputPatch<P, 3> i) { return make(f, i[0].cell * u.x + i[1].cell * u.y + i[2].cell * u.z, i[2].id); })";
static const char quadrilateral[] = R"([domain("quad")] V ds(F f, float2 u : SV_DomainLocation, const OutputPatch<P, 4> i) { return make(f, lerp(lerp(i[0].cell, i[1].cell, u.x), lerp(i[2].cell, i[3].cell, u.x), u.y), i[3].id); })";

static void check(HRESULT r, const char *what) { if (FAILED(r)) { printf("FAIL %s %08lx\n", what, r); fflush(stdout); exit(1); } }
static uint32_t seed = 7;
static uint32_t next() { seed = seed * 1664525 + 1013904223; return seed >> 8; }

int main(int argc, char **argv) {
  auto library = LoadLibraryA(argc > 1 ? argv[1] : "d3dcompiler_47.dll"); auto compile = library ? (pD3DCompile)(void *)GetProcAddress(library, "D3DCompile") : nullptr; if (!compile) { printf("FAIL no D3DCompile\n"); return 1; }
  ID3D11Device *d; ID3D11DeviceContext *c; check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, &c), "device");
  const UINT S = 1024; D3D11_TEXTURE2D_DESC td = {S, S, 1, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET}; ID3D11Texture2D *target[2], *back[2]; ID3D11RenderTargetView *view[2];
  for (int t = 0; t < 2; t++) { check(d->CreateTexture2D(&td, nullptr, &target[t]), "target"); check(d->CreateRenderTargetView(target[t], nullptr, &view[t]), "view"); }
  td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; for (auto &b : back) check(d->CreateTexture2D(&td, nullptr, &b), "staging");
  D3D11_BLEND_DESC bd = {}; bd.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, 15}; ID3D11BlendState *add; check(d->CreateBlendState(&bd, &add), "blend");
  ID3D11RasterizerState *front[2]; for (int k = 0; k < 2; k++) { D3D11_RASTERIZER_DESC rd = {D3D11_FILL_SOLID, D3D11_CULL_BACK, k}; rd.DepthClipEnable = TRUE; check(d->CreateRasterizerState(&rd, &front[k]), "rasterizer"); }
  D3D11_BUFFER_DESC cd = {16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER}; ID3D11Buffer *constants; check(d->CreateBuffer(&cd, nullptr, &constants), "constants");
  const char *parts[] = {"integer", "pow2", "fractional_odd", "fractional_even"}; int cases = 0, failed = 0;
  for (int quad = 0; quad < 2; quad++) for (int part = 0; part < 4; part++) for (int ccw = 0; ccw < 2; ccw++) for (int limited = 0; limited < 2; limited++) {
    std::string partitioning = std::string("\"") + parts[part] + "\"", source = std::string(common) + (quad ? quadrilateral : triangle);
    D3D_SHADER_MACRO macros[] = {{"POINTS", quad ? "4" : "3"}, {"EDGES", quad ? "4" : "3"}, {"INSIDES", quad ? "2" : "1"}, {"DOMAIN", quad ? "\"quad\"" : "\"tri\""}, {"PARTITIONING", partitioning.c_str()}, {"WINDING", ccw ? "\"triangle_ccw\"" : "\"triangle_cw\""}, {"LIMIT", limited ? "[maxtessfactor(8.0)]" : ""}, {}};
    auto build = [&](const char *entry, const char *profile) { ID3DBlob *code = nullptr, *error = nullptr; HRESULT r = compile(source.data(), source.size(), nullptr, macros, nullptr, entry, profile, 0, 0, &code, &error); if (FAILED(r) && error) printf("%s\n", (char *)error->GetBufferPointer()); check(r, entry); return code; };
    ID3D11VertexShader *vs; ID3D11HullShader *hs; ID3D11DomainShader *ds; ID3D11PixelShader *ps; ID3DBlob *b;
    b = build("vs", "vs_5_0"); check(d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs), "vs"); b = build("hs", "hs_5_0"); check(d->CreateHullShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &hs), "hs");
    b = build("ds", "ds_5_0"); check(d->CreateDomainShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ds), "ds"); b = build("ps", "ps_5_0"); check(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps), "ps");
    for (int kind = 0; kind < 6; kind++) for (UINT cells : {8u, 32u, 64u}) for (int indexed = 0; indexed < 2; indexed++) {
      UINT patches = cells * cells, points = quad ? 4 : 3, runs = indexed ? 2 : 1; std::vector<float> f(patches * 8); std::vector<bool> culled(patches);
      for (UINT p = 0; p < patches; p++) {
        for (int k = 0; k < 8; k++) f[p * 8 + k] = kind == 0 ? 1.f : kind == 1 ? 2.f : kind == 2 ? 8.f : kind == 3 ? float(1 + next() % 8) : 0.25f + (next() % 775) / 100.f;
        if (kind == 5 && next() % 3 == 0) { culled[p] = true; f[p * 8 + next() % points] = next() % 2 ? 0.f : next() % 2 || limited ? -1.f : NAN; }
      }
      D3D11_BUFFER_DESC fd = {patches * 32, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 16}; D3D11_SUBRESOURCE_DATA fi = {f.data()}; ID3D11Buffer *fb, *ib; check(d->CreateBuffer(&fd, &fi, &fb), "factors"); ID3D11ShaderResourceView *fv; check(d->CreateShaderResourceView(fb, nullptr, &fv), "factors view");
      std::vector<uint32_t> index(patches * points); for (UINT i = 0; i < index.size(); i++) index[i] = i; D3D11_BUFFER_DESC id = {UINT(index.size() * 4), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER}; D3D11_SUBRESOURCE_DATA ii = {index.data()}; check(d->CreateBuffer(&id, &ii, &ib), "indices");
      UINT k4[4] = {cells}; c->UpdateSubresource(constants, 0, nullptr, k4, 0, 0); float black[4] = {}; for (auto v : view) c->ClearRenderTargetView(v, black); c->OMSetRenderTargets(2, view, nullptr); c->OMSetBlendState(add, nullptr, ~0u); D3D11_VIEWPORT port = {0, 0, float(S), float(S), 0, 1}; c->RSSetViewports(1, &port);
      c->RSSetState(front[ccw]); c->IASetPrimitiveTopology(quad ? D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST : D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST); c->IASetIndexBuffer(ib, DXGI_FORMAT_R32_UINT, 0);
      c->VSSetShader(vs, nullptr, 0); c->HSSetShader(hs, nullptr, 0); c->DSSetShader(ds, nullptr, 0); c->PSSetShader(ps, nullptr, 0); c->VSSetConstantBuffers(0, 1, &constants); c->HSSetConstantBuffers(0, 1, &constants); c->DSSetConstantBuffers(0, 1, &constants); c->HSSetShaderResources(0, 1, &fv);
      if (indexed) c->DrawIndexedInstanced(index.size(), runs, 0, 0, 0); else c->Draw(index.size(), 0);
      D3D11_MAPPED_SUBRESOURCE m[2]; for (int t = 0; t < 2; t++) c->CopyResource(back[t], target[t]); for (int t = 0; t < 2; t++) check(c->Map(back[t], 0, D3D11_MAP_READ, 0, &m[t]), "map");
      int wrong = 0, seen = 0; UINT patch = 0; float shown[8] = {}, wanted[8] = {}, at[2] = {}, size = float(S) / cells;
      for (UINT y = 0; y < S; y++) for (UINT x = 0; x < S; x++) {
        float px = (x + 0.5f) / size, py = (y + 0.5f) / size, u = px - floorf(px), v = py - floorf(py); UINT p = UINT(py) * cells + UINT(px); if (!quad && fabsf(u + v - 1) * size < 1.5f) continue;
        float n = (quad || u + v < 1) && !culled[p] ? runs : 0, want[8] = {n * (p + 1), n * (p * 3 + 1), n == 2 ? 3 : n, n, n * px, n * py, 0, n};
        auto a = (float *)((char *)m[0].pData + y * m[0].RowPitch) + x * 4, z = (float *)((char *)m[1].pData + y * m[1].RowPitch) + x * 4; bool bad = false; for (int k = 0; k < 8; k++) bad |= !(fabsf((k < 4 ? a[k] : z[k - 4]) - want[k]) < (k == 4 || k == 5 ? 0.01f : 0.001f)); seen++;
        if (bad && !wrong++) { patch = p; at[0] = x; at[1] = y; for (int k = 0; k < 8; k++) { shown[k] = k < 4 ? a[k] : z[k - 4]; wanted[k] = want[k]; } }
      }
      for (int t = 0; t < 2; t++) c->Unmap(back[t], 0); cases++; failed += wrong != 0;
      if (wrong) { printf("FAIL %s %s %s%s kind %d, %u patches, %s: %d of %d pixels, first %.0f %.0f shows %g %g %g %g at %g %g, should be %g %g %g %g at %g %g, edges %g %g %g %g\n", quad ? "quad" : "tri", parts[part], ccw ? "ccw" : "cw", limited ? " limit 8" : "", kind, patches, indexed ? "indexed, 2 instances" : "plain", wrong, seen, at[0], at[1], shown[0], shown[1], shown[2], shown[3], shown[4], shown[5], wanted[0], wanted[1], wanted[2], wanted[3], wanted[4], wanted[5], f[patch * 8], f[patch * 8 + 1], f[patch * 8 + 2], f[patch * 8 + 3]); fflush(stdout); }
      fv->Release(); fb->Release(); ib->Release();
    }
  }
  printf("%s, %d of %d pictures wrong\n", failed ? "FAIL" : "PASS", failed, cases); return failed != 0;
}
