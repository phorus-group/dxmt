#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

static const char source[] = R"(
cbuffer Tested : register(b0) { uint4 values[WORDS / 4]; };
cbuffer Place : register(b1) { uint word; uint3 unused; };
Buffer<uint> typed : register(t0); StructuredBuffer<uint4> structured : register(t0); ByteAddressBuffer raw : register(t0);
struct V { float4 p : SV_Position; nointerpolation uint value : VALUE; };
float4 corner(uint id) { return float4(float2((id << 1) & 2, id & 2) * float2(2, -2) + float2(-1, 1), 0, 1); }
V vs(uint id : SV_VertexID) { V v; v.p = corner(id); v.value = 0; return v; }
V vsvertex(uint id : SV_VertexID, uint value : VALUE) { V v; v.p = corner(id); v.value = value; return v; }
V vsindex(uint id : SV_VertexID) { V v; v.p = corner(id & 3); v.value = id; return v; }
V vsconstant(uint id : SV_VertexID) { V v; v.p = corner(id); v.value = values[word / 4][word % 4]; return v; }
uint pspassed(V v) : SV_Target { return v.value; }
uint psconstant(V v) : SV_Target { return values[word / 4][word % 4]; }
uint pstyped(V v) : SV_Target { return typed[word]; }
uint psstructured(V v) : SV_Target { return structured[word / 4][word % 4]; }
uint psraw(V v) : SV_Target { return raw.Load(word * 4); }
)";

static void check(HRESULT r, const char *what) { if (FAILED(r)) { printf("FAIL %s %08lx\n", what, r); fflush(stdout); exit(1); } }
static uint32_t seed = 1;
static uint32_t next() { seed = seed * 1664525 + 1013904223; return seed >> 8; }

enum Kind { ConstantPixel, ConstantVertex, Typed, Structured, Raw, Vertex, Index, Kinds };
static const char *names[] = {"constant, pixel stage", "constant, vertex stage", "typed view", "structured view", "raw view", "vertex buffer", "index buffer"};

int main(int argc, char **argv) {
  auto library = LoadLibraryA(argc > 1 ? argv[1] : "d3dcompiler_47.dll"); auto compile = library ? (pD3DCompile)(void *)GetProcAddress(library, "D3DCompile") : nullptr; if (!compile) { printf("FAIL no D3DCompile\n"); return 1; }
  ID3D11Device *d; ID3D11DeviceContext *c; check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, nullptr, &c), "device");
  const UINT S = 64; D3D11_TEXTURE2D_DESC td = {S, S, 1, 1, DXGI_FORMAT_R32_UINT, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET}; ID3D11Texture2D *target, *back[3]; check(d->CreateTexture2D(&td, nullptr, &target), "target"); td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; for (auto &b : back) check(d->CreateTexture2D(&td, nullptr, &b), "staging"); ID3D11RenderTargetView *view; check(d->CreateRenderTargetView(target, nullptr, &view), "view");
  D3D11_BUFFER_DESC pd = {16, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE}; ID3D11Buffer *place; check(d->CreateBuffer(&pd, nullptr, &place), "place");
  int failed = 0;
  for (UINT words : {4u, 24u, 64u, 68u, 256u, 1024u, 1028u, 4096u}) {
    char count[16]; snprintf(count, 16, "%u", words); D3D_SHADER_MACRO macros[] = {{"WORDS", count}, {}};
    auto build = [&](const char *entry, const char *profile) { ID3DBlob *code = nullptr, *error = nullptr; HRESULT r = compile(source, strlen(source), nullptr, macros, nullptr, entry, profile, 0, 0, &code, &error); if (FAILED(r) && error) printf("%s\n", (char *)error->GetBufferPointer()); check(r, entry); return code; };
    auto vertex = [&](const char *e, ID3DBlob **code = nullptr) { auto b = build(e, "vs_5_0"); if (code) *code = b; ID3D11VertexShader *s; check(d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &s), e); return s; };
    auto pixel = [&](const char *e) { auto b = build(e, "ps_5_0"); ID3D11PixelShader *s; check(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &s), e); return s; };
    ID3DBlob *fetch; auto plain = vertex("vs"), fetched = vertex("vsvertex", &fetch), indexed = vertex("vsindex"), constant = vertex("vsconstant"); auto passed = pixel("pspassed"); ID3D11PixelShader *readers[] = {pixel("psconstant"), passed, pixel("pstyped"), pixel("psstructured"), pixel("psraw"), passed, passed};
    D3D11_INPUT_ELEMENT_DESC element = {"VALUE", 0, DXGI_FORMAT_R32_UINT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1}; ID3D11InputLayout *layout; check(d->CreateInputLayout(&element, 1, fetch->GetBufferPointer(), fetch->GetBufferSize(), &layout), "layout");
    for (int kind = 0; kind < Kinds; kind++) for (int dynamic = 0; dynamic < 2; dynamic++) {
      UINT bind = kind <= ConstantVertex ? D3D11_BIND_CONSTANT_BUFFER : kind == Vertex ? D3D11_BIND_VERTEX_BUFFER : kind == Index ? D3D11_BIND_INDEX_BUFFER : D3D11_BIND_SHADER_RESOURCE;
      D3D11_BUFFER_DESC bd = {words * 4, dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT, bind, dynamic ? (UINT)D3D11_CPU_ACCESS_WRITE : 0u, kind == Structured ? (UINT)D3D11_RESOURCE_MISC_BUFFER_STRUCTURED : kind == Raw ? (UINT)D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS : 0u, kind == Structured ? 16u : 0u};
      auto fill = [&](std::vector<uint32_t> &v) { for (auto &x : v) x = kind == Index ? next() << 2 : next() * 2654435761u; if (kind == Index) for (size_t i = 0; i < v.size(); i++) v[i] = (v[i - i % 4] & ~3u) | (i % 4); };
      std::vector<uint32_t> model(words), other(words), data(words); fill(model); fill(other); D3D11_SUBRESOURCE_DATA first = {model.data()}, second = {other.data()}; ID3D11Buffer *tested, *from; check(d->CreateBuffer(&bd, &first, &tested), "tested"); D3D11_BUFFER_DESC fd = bd; fd.Usage = D3D11_USAGE_DEFAULT; fd.CPUAccessFlags = 0; check(d->CreateBuffer(&fd, &second, &from), "from");
      ID3D11ShaderResourceView *srv = nullptr; if (bind == D3D11_BIND_SHADER_RESOURCE) { D3D11_SHADER_RESOURCE_VIEW_DESC v = {}; if (kind == Raw) { v.Format = DXGI_FORMAT_R32_TYPELESS; v.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX; v.BufferEx = {0, words, D3D11_BUFFEREX_SRV_FLAG_RAW}; } else { v.Format = kind == Typed ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_UNKNOWN; v.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; v.Buffer.FirstElement = 0; v.Buffer.NumElements = kind == Typed ? words : words / 4; } check(d->CreateShaderResourceView(tested, &v, &srv), "srv"); }
      std::vector<uint32_t> expected[3]; int wrong = 0, drawn = 0, updates = 0, copies = 0; uint32_t shown = 0, wanted = 0;
      auto compare = [&](int slot) { D3D11_MAPPED_SUBRESOURCE m; check(c->Map(back[slot], 0, D3D11_MAP_READ, 0, &m), "read"); for (UINT i = 0; i < S * S; i++) { auto got = ((uint32_t *)((char *)m.pData + i / S * m.RowPitch))[i % S]; drawn++; if (got != expected[slot][i] && !wrong++) { shown = got; wanted = expected[slot][i]; } } c->Unmap(back[slot], 0); };
      const int frames = words > 1024 ? 4 : 8;
      for (int frame = 0; frame < frames; frame++) {
        int slot = frame % 3; if (frame >= 3) compare(slot); expected[slot].assign(S * S, 0); c->OMSetRenderTargets(1, &view, nullptr); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(kind == Vertex ? fetched : kind == Index ? indexed : kind == ConstantVertex ? constant : plain, nullptr, 0); c->PSSetShader(readers[kind], nullptr, 0); c->IASetInputLayout(kind == Vertex ? layout : nullptr); ID3D11Buffer *both[] = {bind == D3D11_BIND_CONSTANT_BUFFER ? tested : nullptr, place}; c->VSSetConstantBuffers(0, 2, both); c->PSSetConstantBuffers(0, 2, both); c->PSSetShaderResources(0, 1, &srv); UINT stride = 4, zero = 0; ID3D11Buffer *vertices = kind == Vertex ? tested : nullptr; c->IASetVertexBuffers(0, 1, &vertices, &stride, &zero); c->IASetIndexBuffer(kind == Index ? tested : nullptr, DXGI_FORMAT_R32_UINT, 0);
        for (UINT i = 0; i < S * S; i++) {
          uint32_t action = next() % 64;
          if (action < 40) { fill(model); if (dynamic) { D3D11_MAPPED_SUBRESOURCE m; check(c->Map(tested, 0, D3D11_MAP_WRITE_DISCARD, 0, &m), "map"); memcpy(m.pData, model.data(), words * 4); c->Unmap(tested, 0); } else c->UpdateSubresource(tested, 0, nullptr, model.data(), 0, 0); updates++; }
          else if (action == 40) { c->CopyResource(tested, from); model = other; copies++; }
          else if (action == 41 && bind != D3D11_BIND_CONSTANT_BUFFER && !dynamic) { fill(data); UINT a = next() % words & ~3u, b = a + 4 + (next() % (words - a) & ~3u); if (b > words) b = words; D3D11_BOX box = {a * 4, 0, 0, b * 4, 1, 1}; c->UpdateSubresource(tested, 0, &box, data.data() + a, 0, 0); memcpy(model.data() + a, data.data() + a, (b - a) * 4); copies++; }
          else if (action == 42) { c->CopyResource(from, tested); other = model; copies++; }
          else if (action == 43 && i % 7 == 0) c->Flush();
          uint32_t word = next() % words; D3D11_MAPPED_SUBRESOURCE m; check(c->Map(place, 0, D3D11_MAP_WRITE_DISCARD, 0, &m), "place"); *(uint32_t *)m.pData = word; c->Unmap(place, 0);
          D3D11_VIEWPORT port = {float(i % S), float(i / S), 1, 1, 0, 1}; c->RSSetViewports(1, &port);
          if (kind == Index) { word &= ~3u; c->DrawIndexed(3, word, 0); expected[slot][i] = model[word]; } else { if (kind == Vertex) c->DrawInstanced(3, 1, 0, word); else c->Draw(3, 0); expected[slot][i] = model[word]; }
        }
        c->CopyResource(back[slot], target); c->Flush();
      }
      for (int slot = 0; slot < 3; slot++) compare(slot);
      failed += wrong != 0; printf("%s %-22s %s %5u bytes, %d of %d draws wrong, %d updates, %d copies", wrong ? "FAIL" : "ok  ", names[kind], dynamic ? "dynamic" : "default", words * 4, wrong, drawn, updates, copies); if (wrong) printf(", shows %08x, should be %08x", shown, wanted); printf("\n"); fflush(stdout);
      if (srv) srv->Release(); tested->Release(); from->Release();
    }
  }
  printf("%s, %d of %d cases wrong\n", failed ? "FAIL" : "PASS", failed, 8 * Kinds * 2); return failed != 0;
}
