#include <d3d11.h>
#include <d3dcompiler.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static const char source[] = R"(
struct VertexOut { float4 position : SV_Position; nointerpolation uint id : ID; nointerpolation uint instance : INSTANCE; float value : VALUE; };
struct LinearIn { float4 position : SV_Position; float id : ID; float instance : INSTANCE; float value : VALUE; };
struct LinearOut { float4 position : SV_Position; float id : ID; float instance : INSTANCE; float value : VALUE; };
VertexOut vs(float2 position : POSITION, float value : VALUE, uint id : SV_VertexID, uint instance : SV_InstanceID, float shift : SHIFT) {
  VertexOut o; o.position = float4(position.x + shift, position.y, 0, 1); o.id = id; o.instance = instance; o.value = value; return o;
}
LinearOut vs_linear(float2 position : POSITION, float value : VALUE, uint id : SV_VertexID, uint instance : SV_InstanceID, float shift : SHIFT) {
  LinearOut o; o.position = float4(position.x + shift, position.y, 0, 1); o.id = id; o.instance = instance; o.value = value; return o;
}
[maxvertexcount(3)] void gs_last(triangle VertexOut v[3], inout TriangleStream<VertexOut> s) {
  [unroll] for (int i = 0; i < 3; i++) { VertexOut o = v[i]; o.id = v[2].id; s.Append(o); }
}
[maxvertexcount(3)] void gs_first(triangle VertexOut v[3], inout TriangleStream<VertexOut> s) {
  [unroll] for (int i = 0; i < 3; i++) { VertexOut o = v[i]; o.id = v[0].id; s.Append(o); }
}
[maxvertexcount(3)] void gs_middle(triangle VertexOut v[3], inout TriangleStream<VertexOut> s) {
  [unroll] for (int i = 0; i < 3; i++) { VertexOut o = v[i]; o.id = v[1].id; s.Append(o); }
}
[maxvertexcount(3)] void gs_reversed(triangle VertexOut v[3], inout TriangleStream<VertexOut> s) {
  [unroll] for (int i = 0; i < 3; i++) { VertexOut o = v[2 - i]; o.id = v[2].id; s.Append(o); }
}
[maxvertexcount(3)] void gs_linear(triangle LinearOut v[3], inout TriangleStream<LinearOut> s) {
  [unroll] for (int i = 0; i < 3; i++) { LinearOut o = v[i]; o.id = v[2].id; s.Append(o); }
}
float4 ps(VertexOut v) : SV_Target { return float4(v.id, v.instance, v.value, 1); }
float4 ps_linear(LinearOut v) : SV_Target { return float4(v.id, v.instance, v.value, 1); }
)";

static int failures = 0;

static void check(HRESULT result, const char *what) {
  if (SUCCEEDED(result))
    return;
  std::printf("FAIL: %s %08lx\n", what, result);
  std::exit(1);
}

struct Vertex {
  float x, y, value;
};

static const int cells = 8, size = 128;

int main(int argc, char **argv) {
  auto library = LoadLibraryA(argc > 1 ? argv[1] : "d3dcompiler_47.dll");
  auto compiler = library ? reinterpret_cast<pD3DCompile>(reinterpret_cast<void *>(GetProcAddress(library, "D3DCompile"))) : nullptr;
  if (!compiler) {
    std::printf("FAIL: no D3DCompile\n");
    return 1;
  }
  auto compile = [&](const char *entry, const char *target) {
    ID3DBlob *code = nullptr, *errors = nullptr;
    auto result = compiler(source, std::strlen(source), nullptr, nullptr, nullptr, entry, target, 0, 0, &code, &errors);
    if (FAILED(result) && errors)
      std::printf("%s\n", static_cast<const char *>(errors->GetBufferPointer()));
    check(result, entry);
    return code;
  };
  ID3D11Device *device;
  ID3D11DeviceContext *context;
  check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context), "device");

  D3D11_TEXTURE2D_DESC target = {size, size, 1, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
  ID3D11Texture2D *texture, *staging;
  check(device->CreateTexture2D(&target, nullptr, &texture), "texture");
  target.Usage = D3D11_USAGE_STAGING;
  target.BindFlags = 0;
  target.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  check(device->CreateTexture2D(&target, nullptr, &staging), "staging");
  ID3D11RenderTargetView *view;
  check(device->CreateRenderTargetView(texture, nullptr, &view), "view");

  std::vector<Vertex> vertices;
  std::vector<uint32_t> wide;
  for (int y = 0; y <= cells; y++)
    for (int x = 0; x <= cells; x++)
      vertices.push_back({-1.0f + 2.0f * x / cells, 1.0f - 2.0f * y / cells, float(x * 3 + y * 5)});
  for (int y = 0; y < cells; y++)
    for (int x = 0; x < cells; x++) {
      uint32_t a = y * (cells + 1) + x, b = a + 1, c = a + cells + 1, d = c + 1;
      for (uint32_t index : {a, b, c, b, d, c})
        wide.push_back(index);
    }
  std::vector<uint16_t> narrow(wide.begin(), wide.end());
  const uint32_t base = 5;
  std::vector<uint32_t> shifted = {7, 7, 7, 7, 7, 7};
  std::vector<Vertex> loose(3, Vertex{9, 9, 9});
  for (auto index : wide)
    loose.push_back(vertices[index]);
  std::vector<Vertex> offset(base, Vertex{9, 9, 9});
  offset.insert(offset.end(), vertices.begin(), vertices.end());
  shifted.insert(shifted.end(), wide.begin(), wide.end());

  auto buffer = [&](const void *data, size_t bytes, UINT bind) {
    D3D11_BUFFER_DESC desc = {UINT(bytes), D3D11_USAGE_DEFAULT, bind, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA initial = {data, 0, 0};
    ID3D11Buffer *result;
    check(device->CreateBuffer(&desc, &initial, &result), "buffer");
    return result;
  };
  auto plain_vertices = buffer(vertices.data(), vertices.size() * sizeof(Vertex), D3D11_BIND_VERTEX_BUFFER);
  auto offset_vertices = buffer(offset.data(), offset.size() * sizeof(Vertex), D3D11_BIND_VERTEX_BUFFER);
  auto loose_vertices = buffer(loose.data(), loose.size() * sizeof(Vertex), D3D11_BIND_VERTEX_BUFFER);
  auto narrow_indices = buffer(narrow.data(), narrow.size() * 2, D3D11_BIND_INDEX_BUFFER);
  auto shifted_indices = buffer(shifted.data(), shifted.size() * 4, D3D11_BIND_INDEX_BUFFER);
  float shifts[] = {0, 0, 0, 9, 0};
  auto instances = buffer(shifts, sizeof(shifts), D3D11_BIND_VERTEX_BUFFER);

  auto vs_code = compile("vs", "vs_5_0"), vs_linear_code = compile("vs_linear", "vs_5_0");
  ID3D11VertexShader *vs, *vs_linear;
  check(device->CreateVertexShader(vs_code->GetBufferPointer(), vs_code->GetBufferSize(), nullptr, &vs), "vertex shader");
  check(device->CreateVertexShader(vs_linear_code->GetBufferPointer(), vs_linear_code->GetBufferSize(), nullptr, &vs_linear), "vertex shader");
  auto geometry = [&](const char *entry) {
    auto code = compile(entry, "gs_5_0");
    ID3D11GeometryShader *shader;
    check(device->CreateGeometryShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader), entry);
    return shader;
  };
  auto pixel = [&](const char *entry) {
    auto code = compile(entry, "ps_5_0");
    ID3D11PixelShader *shader;
    check(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader), entry);
    return shader;
  };
  auto last = geometry("gs_last"), first = geometry("gs_first"), middle = geometry("gs_middle"), reversed = geometry("gs_reversed"), linear = geometry("gs_linear");
  auto ps = pixel("ps"), ps_linear = pixel("ps_linear");
  D3D11_INPUT_ELEMENT_DESC elements[] = {
      {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
      {"VALUE", 0, DXGI_FORMAT_R32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
      {"SHIFT", 0, DXGI_FORMAT_R32_FLOAT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1},
  };
  ID3D11InputLayout *layout;
  check(device->CreateInputLayout(elements, 3, vs_code->GetBufferPointer(), vs_code->GetBufferSize(), &layout), "layout");
  auto rasterizer = [&](D3D11_CULL_MODE cull) {
    D3D11_RASTERIZER_DESC desc = {D3D11_FILL_SOLID, cull, FALSE, 0, 0, 0, TRUE, FALSE, FALSE, FALSE};
    ID3D11RasterizerState *state;
    check(device->CreateRasterizerState(&desc, &state), "rasterizer");
    return state;
  };
  auto cull_back = rasterizer(D3D11_CULL_BACK), cull_none = rasterizer(D3D11_CULL_NONE);

  enum Kind { Narrow, Wide, Loose, Instanced };
  auto draw = [&](Kind kind) {
    UINT strides[] = {sizeof(Vertex), 4}, offsets[] = {0, 0};
    ID3D11Buffer *buffers[] = {kind == Loose ? loose_vertices : kind == Wide ? offset_vertices : plain_vertices, instances};
    context->IASetVertexBuffers(0, 2, buffers, strides, offsets);
    if (kind == Wide)
      context->IASetIndexBuffer(shifted_indices, DXGI_FORMAT_R32_UINT, 8);
    else if (kind != Loose)
      context->IASetIndexBuffer(narrow_indices, DXGI_FORMAT_R16_UINT, 0);
    UINT count = UINT(wide.size());
    if (kind == Narrow)
      context->DrawIndexed(count, 0, 0);
    else if (kind == Wide)
      context->DrawIndexed(count, 4, base);
    else if (kind == Loose)
      context->Draw(count, 3);
    else
      context->DrawIndexedInstanced(count, 2, 0, 0, 3);
  };
  auto verify = [&](const std::string &name, Kind kind, int corner) {
    context->CopyResource(staging, texture);
    D3D11_MAPPED_SUBRESOURCE map;
    check(context->Map(staging, 0, D3D11_MAP_READ, 0, &map), "map");
    int wrong = 0;
    for (size_t triangle = 0; triangle < wide.size() / 3; triangle++) {
      auto index = &wide[triangle * 3];
      float x = 0, y = 0, value = 0;
      for (int i = 0; i < 3; i++) {
        x += (vertices[index[i]].x + 1) / 2 * size / 3;
        y += (1 - vertices[index[i]].y) / 2 * size / 3;
        value += vertices[index[i]].value / 3;
      }
      auto pixel = reinterpret_cast<const float *>(static_cast<const char *>(map.pData) + int(y) * map.RowPitch) + int(x) * 4;
      float id = kind == Loose ? float(triangle * 3 + corner) : float(index[corner]), instance = kind == Instanced ? 1.0f : 0.0f;
      if (pixel[0] != id || pixel[1] != instance || std::fabs(pixel[2] - value) > 0.35f || pixel[3] != 1) {
        if (!wrong++)
          std::printf("  %s triangle %zu: id %g instead of %g, instance %g, value %g instead of %g\n", name.c_str(), triangle, pixel[0], id, pixel[1], pixel[2], value);
      }
    }
    context->Unmap(staging, 0);
    std::printf("%s: %s, %d of %zu triangles wrong\n", wrong ? "FAIL" : "ok", name.c_str(), wrong, wide.size() / 3);
    failures += wrong != 0;
  };

  D3D11_VIEWPORT viewport = {0, 0, size, size, 0, 1};
  context->IASetInputLayout(layout);
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context->RSSetViewports(1, &viewport);
  struct Case {
    const char *name;
    ID3D11GeometryShader *shader;
    int corner;
    bool is_linear;
    bool cull;
  } cases[] = {
      {"last corner", last, 2, false, true},         {"first corner", first, 0, false, true},
      {"middle corner", middle, 1, false, true},     {"reversed order", reversed, 2, false, false},
      {"last corner, interpolated", linear, 2, true, true},
  };
  const char *kinds[] = {"16 bit indices", "32 bit indices with offsets", "no indices", "instances"};
  for (auto &test : cases)
    for (Kind kind : {Narrow, Wide, Loose, Instanced}) {
      const float clear[4] = {-1, -1, -1, -1};
      context->ClearRenderTargetView(view, clear);
      context->OMSetRenderTargets(1, &view, nullptr);
      context->RSSetState(test.cull ? cull_back : cull_none);
      context->VSSetShader(test.is_linear ? vs_linear : vs, nullptr, 0);
      context->GSSetShader(test.shader, nullptr, 0);
      context->PSSetShader(test.is_linear ? ps_linear : ps, nullptr, 0);
      draw(kind == Narrow ? Wide : Narrow);
      context->ClearRenderTargetView(view, clear);
      draw(kind);
      verify(std::string(test.name) + ", " + kinds[kind], kind, test.corner);
    }
  std::printf(failures ? "FAILED %d\n" : "PASS\n", failures);
  return failures != 0;
}
