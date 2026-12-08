#pragma once
inline Com<IDirect3DSurface9> fgFixtureTarget;
inline uint32_t fgFixtureUid=0;
inline void fgFixtureReset() { fgFixtureTarget.reset(); }
void fgFixtureScene(IDirect3DDevice9 *device, uint32_t frame, uint32_t width,
                    uint32_t height) {
  Com<IDirect3DSurface9> back;
  hr(device->GetRenderTarget(0, back.put()), "FG fixture RT");
  if (!fgFixtureTarget.get())
    hr(device->CreateRenderTarget(width, height, D3DFMT_A16B16G16R16F,
                                  D3DMULTISAMPLE_NONE, 0, FALSE,
                                  fgFixtureTarget.put(), nullptr),
       "FG fixture HDR");
  ldb_fg::boundary(device, ++fgFixtureUid);
  hr(device->SetRenderTarget(0, fgFixtureTarget.get()), "FG fixture bind HDR");
  D3DVIEWPORT9 full{0, 0, width, height, 0, 1};
  ldb_fg::viewport(device, &full, ++fgFixtureUid);
  hr(device->SetViewport(&full), "FG fixture viewport");
  ldb_fg::boundary(device, ++fgFixtureUid);
  hr(device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER,
                   D3DCOLOR_XRGB(16 + frame, 32, 120), 1, 0),
     "FG fixture clear");
  ldb_fg::clear(device, ++fgFixtureUid, S_OK);
  Com<IDirect3DVertexShader9> vs;
  const DWORD code[] = {
      0xfffe0200, 0x0010fffe, 0x42415443, 0x1c,       0,          0xfffe0200,
      1,          0x1c,       0,          0,          0x30,       0x40002,
      4,          0,          0,          0x65695663, 0x6f725077, 0x6a,
      0x0200001f, 0x80000000, 0x900f0000, 0x03000014, 0xc00f0000, 0x90e40000,
      0xa0e40004, 0xffff};
  hr(device->CreateVertexShader(code, vs.put()), "FG fixture VS");
  hr(device->SetVertexShader(vs.get()), "FG fixture bind VS");
  Com<IDirect3DVertexDeclaration9> declaration;
  const D3DVERTEXELEMENT9 elements[] = {{0, 0, D3DDECLTYPE_FLOAT4,
                                         D3DDECLMETHOD_DEFAULT,
                                         D3DDECLUSAGE_POSITION, 0},
                                        D3DDECL_END()};
  hr(device->CreateVertexDeclaration(elements, declaration.put()),
     "FG fixture declaration");
  hr(device->SetVertexDeclaration(declaration.get()),
     "FG fixture bind declaration");
  Com<IDirect3DPixelShader9> ps;
  const DWORD pixel[] = {0xffff0200, 0x02000001, 0x800f0800, 0xa0e40000,
                         0xffff};
  hr(device->CreatePixelShader(pixel, ps.put()), "FG fixture PS");
  hr(device->SetPixelShader(ps.get()), "FG fixture bind PS");
  struct Vertex {
    float x, y, z, w;
  };
  bool occlusionCase = ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"occlusion";
  bool perspectiveScene = occlusionCase || dxvk_capture::ResidentFg::wantsFsr();
  auto quad = [&](float x0, float y0, float x1, float y1, float z,
                  std::array<float, 4> color) {
    if (perspectiveScene) {
      if (dxvk_capture::ResidentFg::wantsFsr()) {
        if (!occlusionCase)
          z = 1;
        float fy = 1.f / std::tan(.5f), fx = fy / (float(width) / height);
        x0 = (2 * x0 / width - 1) * z * 100 / fx;
        x1 = (2 * x1 / width - 1) * z * 100 / fx;
        y0 = (1 - 2 * y0 / height) * z * 100 / fy;
        y1 = (1 - 2 * y1 / height) * z * 100 / fy;
        z *= 100;
      } else {
        x0 = z * x0 + .5f * width * (1 - z);
        x1 = z * x1 + .5f * width * (1 - z);
        y0 = z * y0 + .5f * height * (1 - z);
        y1 = z * y1 + .5f * height * (1 - z);
      }
    }
    Vertex vertices[] = {
        {x0, y0, z, 1}, {x1, y0, z, 1}, {x0, y1, z, 1}, {x1, y1, z, 1}};
    hr(device->SetPixelShaderConstantF(0, color.data(), 1), "FG fixture color");
    ldb_fg::beforeDraw(device, ++fgFixtureUid);
    HRESULT result = device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices,
                                             sizeof(Vertex));
    ldb_fg::afterDraw(device, ++fgFixtureUid, result);
    hr(result, "FG fixture Draw");
  };
  auto projection = [&](float shift) {
    ldb_camera::Matrix m{2.f / width, 0, 0, -1 + shift, 0, -2.f / height,
                         0,           1, 0, 0,          1, 0,
                         0,           0, 0, 1};
    if (perspectiveScene) {
      m[11] = -.1f;
      m[14] = 1;
      m[15] = 0;
      if (dxvk_capture::ResidentFg::wantsFsr()) {
        m = {};
        m[5] = 1.f / std::tan(.5f);
        m[0] = m[5] / (float(width) / height);
        m[3] = shift * 100;
        m[10] = 10000.f / 9990.f;
        m[11] = -100000.f / 9990.f;
        m[14] = 1;
      }
    }
    hr(device->SetVertexShaderConstantF(4, m.data(), 4),
       "FG fixture projection");
  };
  hr(device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE), "FG fixture z");
  hr(device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE), "FG fixture zw");
  hr(device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL), "FG fixture zfunc");
  hr(device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE), "FG fixture cull");
  hr(device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE), "FG fixture blend");
  hr(device->BeginScene(), "FG fixture begin");
  bool qualityCase = ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"quality";
  projection(qualityCase && frame == 2 ? 3.4f : .02f * frame);
  quad((qualityCase ? -10.f : -.1f) * width,
       (qualityCase ? -10.f : .15f) * height,
       (qualityCase ? 10.f : 1.1f) * width, (qualityCase ? 10.f : 1.f) * height,
       .75f, {.08f, .3f, .12f, 1});
  quad(.2f * width, .2f * height, .35f * width, .65f * height, .5f,
       {.9f, .05f, .03f, 1});
  float objectShift = frame % 2 ? .025f * width : 0;
  quad(.55f * width + objectShift, .32f * height, .68f * width + objectShift,
       .55f * height, .4f,
       frame % 2 ? std::array<float, 4>{.1f, .9f, .2f, 1}
                 : std::array<float, 4>{.1f, .1f, .9f, 1});
  if (ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"motion") {
    float objectX = .38f * width + (frame % 2 ? 6.f : 0.f);
    float objectY = .72f * height + (frame % 2 ? 4.f : 0.f);
    for (uint32_t ty = 0; ty < 10; ty++)
      for (uint32_t tx = 0; tx < 12; tx++) {
        uint32_t hash = (tx + ty * 17u) * 747796405u + 2891336453u;
        hash = ((hash >> ((hash >> 28u) + 4u)) ^ hash) * 277803737u;
        hash = (hash >> 22u) ^ hash;
        std::array<float, 4> color{float(40 + (hash & 127u)) / 255.f,
                                   float(40 + ((hash >> 8) & 127u)) / 255.f,
                                   float(40 + ((hash >> 16) & 127u)) / 255.f,
                                   1};
        quad(objectX + tx * 4, objectY + ty * 4, objectX + (tx + 1) * 4,
             objectY + (ty + 1) * 4, .35f, color);
      }
  }
  if (ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"thin_effect") {
    hr(device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE),
       "Thin effect no depth writes");
    hr(device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE),
       "Thin effect alpha");
    hr(device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA),
       "Thin effect src blend");
    hr(device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA),
       "Thin effect dst blend");
    float cx = .43f * width + (frame % 2 ? 20.f : 0.f),
          cy = .76f * height + (frame % 2 ? 6.f : 0.f);
    for (int i = 0; i < 120; i++) {
      double angle = 6.283185307179586 * i / 120;
      float x = cx + 24.f * float(std::cos(angle)),
            y = cy + 24.f * float(std::sin(angle));
      quad(x - 1.5f, y - 1.5f, x + 1.5f, y + 1.5f, .35f,
           {.95f, .95f, .95f, .85f});
    }
    hr(device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE),
       "Thin effect restore depth writes");
    hr(device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE),
       "Thin effect restore blend");
  }
  if (dxvk_capture::ResidentFg::wantsFsr() && qualityCase &&
      (frame == 2 || frame == 3))
    hr(device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 0, 0),
       "FG fixture deliberately unusable world depth");
  perspectiveScene = false;
  D3DVIEWPORT9 nearView{0, 0, width, height, 0, .1f};
  // Deliberate generic boundary before the near request: old capture remains
  // valid for legacy FG, but the new direct gate must reject this frame.
  if(frame==2&&ldb_fg::readEnv(L"LDGF_FIXTURE_GENERIC_BOUNDARY")==L"1")
    ldb_fg::boundary(device,++fgFixtureUid);
  ldb_fg::viewport(device, &nearView, ++fgFixtureUid);
  hr(device->SetViewport(&nearView), "FG fixture near");
  bool mixedNear = ldb_fg::readEnv(L"LDB_FG_FIXTURE_NEAR_CASE") != L"normal";
  bool zeroDepth =
      ldb_fg::readEnv(L"LDB_FG_FIXTURE_NEAR_CASE") == L"depth_clear_zero";
  if (frame == 0)
    std::cout << "{\"event\":\"near_fixture_selection\",\"mixed\":"
              << (mixedNear ? "true" : "false") << ",\"env_size\":"
              << ldb_fg::readEnv(L"LDB_FG_FIXTURE_NEAR_CASE").size() << "}\n"
              << std::flush;
  if (mixedNear) {
    // A real near pass may clear before drawing and repeat a target boundary.
    ldb_fg::boundary(device, ++fgFixtureUid);
    HRESULT clear = device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0,
                                  zeroDepth ? 0.f : 1.f, 0);
    ldb_fg::clear(device, ++fgFixtureUid, clear);
    hr(clear, "FG fixture near clear");
    hr(device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE),
       "FG fixture near no depth writes");
    if (zeroDepth)
      hr(device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE),
         "FG fixture zero depth test");
  }
  if (dxvk_capture::ResidentFg::wantsFsr() && qualityCase &&
      (frame == 2 || frame == 3))
    hr(device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE),
       "FG fixture draw near over deliberately invalid world depth");
  projection(0);
  bool contaminated =
      ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"mask_contamination" &&
      (frame == 2 || frame == 3);
  if (contaminated) {
    hr(device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE),
       "FG fixture colour contamination z");
    quad(0, 0, float(width), float(height), .02f, {.12f, .21f, .34f, 1});
  }
  quad(.72f * width, .7f * height, .9f * width, .95f * height, .05f,
       {.9f, .9f, .08f, 1});
  if (mixedNear) {
    ldb_fg::boundary(device, ++fgFixtureUid);
    hr(device->SetRenderTarget(0, fgFixtureTarget.get()),
       "FG fixture same near target rebind");
    // SetRenderTarget resets the D3D9 viewport; re-enter the near range.
    ldb_fg::viewport(device, &nearView, ++fgFixtureUid);
    hr(device->SetViewport(&nearView), "FG fixture near viewport after rebind");
    quad(.73f * width, .73f * height, .87f * width, .9f * height, .04f,
         {.95f, .95f, .04f, 1});
    // Low-contrast stripes stay below the temporal rejection threshold. A
    // depth-only mask wrongly camera-warps this texture even if flat colour
    // samples happen to match.
    uint32_t stripeStart = uint32_t(width * .74f);
    for (uint32_t i = 0; i < 16; i++)
      quad(float(stripeStart + i * 4), height * .74f,
           float(stripeStart + (i + 1) * 4), height * .89f, .03f,
           {i % 2 ? .98f : .9f, .9f, .08f, 1});
  }
  ldb_fg::viewport(device, &full, ++fgFixtureUid);
  hr(device->SetViewport(&full), "FG fixture full");
  hr(device->EndScene(), "FG fixture end");
  ldb_fg::boundary(device, ++fgFixtureUid);
  hr(device->SetRenderTarget(0, back.get()), "FG fixture restore backbuffer");
  hr(device->StretchRect(fgFixtureTarget.get(), nullptr, back.get(), nullptr,
                         D3DTEXF_NONE),
     "FG fixture final color blit");
  hr(device->SetVertexShader(nullptr), "FG fixture fixed HUD");
  hr(device->SetFVF(D3DFVF_XYZRHW), "FG fixture HUD FVF");
  hr(device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE), "FG fixture HUD z");
  hr(device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE), "FG fixture HUD zw");
  hr(device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE),
     "FG fixture HUD blend");
  hr(device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE),
     "FG fixture HUD src");
  hr(device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO),
     "FG fixture HUD dst");
  hr(device->BeginScene(), "FG fixture HUD begin");
  quad(10, 10, 100, 35, 0, {.05f, .8f, .95f, 1});
  hr(device->EndScene(), "FG fixture HUD end");
  hr(device->SetPixelShader(nullptr), "FG fixture reset PS");
}
void fgFixtureCheck(IDirect3DDevice9 *device, uint32_t frame, uint32_t width,
                    uint32_t height, bool generated, uint32_t index) {
  Com<IDirect3DSurface9> back, read;
  hr(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put()),
     "FG fixture actual backbuffer");
  hr(device->CreateOffscreenPlainSurface(width, height, D3DFMT_A8R8G8B8,
                                         D3DPOOL_SYSTEMMEM, read.put(),
                                         nullptr),
     "FG fixture readback");
  hr(device->GetRenderTargetData(back.get(), read.get()),
     "FG fixture read actual present pixels");
  D3DLOCKED_RECT lock{};
  hr(read->LockRect(&lock, nullptr, D3DLOCK_READONLY), "FG fixture lock");
  auto rgb = [&](uint32_t x, uint32_t y) {
    auto p = static_cast<const uint8_t *>(lock.pBits) + size_t(y) * lock.Pitch +
             x * 4;
    return std::array<int, 3>{p[2], p[1], p[0]};
  };
  bool contaminated =
      ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"mask_contamination" &&
      (frame == 2 || frame == 3);
  bool occlusionCase = ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"occlusion";
  float occlusionRight =
      .35f * width + .02f * width * (float(frame) - (generated ? .5f : 0.f));
  auto revealedBackground =
      rgb(uint32_t(occlusionRight + 2), uint32_t(height * .4f));
  auto originalBackground = rgb(uint32_t(width * .4f), uint32_t(height * .4f));
  auto nearColor = rgb(uint32_t(width * .8f), uint32_t(height * .8f));
  auto ui = rgb(20, 20);
  auto dynamic =
      rgb(uint32_t(width * (.61f + .01f * frame)), uint32_t(height * .43f));
  if (ldb_fg::readEnv(L"LDB_FG_FIXTURE_NEAR_CASE") != L"normal") {
    uint32_t stripeStart = uint32_t(width * .74f);
    for (uint32_t i = 0; i < 16; i++) {
      auto pixel = rgb(stripeStart + i * 4 + 2, uint32_t(height * .8f));
      if (std::abs(pixel[0] - (i % 2 ? 250 : 230)) > 2 ||
          std::abs(pixel[1] - 230) > 2 || std::abs(pixel[2] - 20) > 2) {
        read->UnlockRect();
        throw std::runtime_error(
            "Near texture was camera-warped despite disabled depth writes");
      }
    }
  }
  bool qualityCase = ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"quality";
  uint32_t edge = width, redPixels = 0;
  for (uint32_t x = 0; x < width; x++) {
    auto c = rgb(x, uint32_t(height * .4f));
    if (c[0] > 180 && c[1] < 60 && c[2] < 30) {
      if (edge == width)
        edge = x;
      redPixels++;
    }
  }
  if (!occlusionCase && !contaminated && !(qualityCase && frame == 2)) {
    for (uint32_t x = uint32_t(width * .5f); x < uint32_t(width * .92f); x++) {
      auto old = rgb(x, uint32_t(height * .4f));
      bool ghost = frame % 2 ? (old[0] < 40 && old[1] < 40 && old[2] > 220)
                             : (old[0] < 40 && old[1] > 220 && old[2] < 65);
      if (ghost) {
        read->UnlockRect();
        throw std::runtime_error("Previous dynamic object left a ghost");
      }
    }
  }
  if (ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"thin_effect") {
    float cx = .43f * width + .01f * width * frame + (frame % 2 ? 20.f : 0.f),
          cy = .76f * height + (frame % 2 ? 6.f : 0.f);
    for (int i = 0; i < 24; i++) {
      double angle = 6.283185307179586 * i / 24;
      auto point = rgb(uint32_t(cx + 24.f * float(std::cos(angle))),
                       uint32_t(cy + 24.f * float(std::sin(angle))));
      if (point[0] < 190 || point[1] < 190 || point[2] < 190) {
        read->UnlockRect();
        throw std::runtime_error(
            "Thin ring mixed camera poses instead of restoring original");
      }
    }
    if (generated && dxvk_capture::ResidentFg::wantsFsr()) {
      float oldX =
          .43f * width + .01f * width * (frame - 1) + (frame % 2 ? 0.f : 20.f);
      float oldY = .76f * height + (frame % 2 ? 0.f : 6.f);
      for (int i = 0; i < 24; i++) {
        double angle = 6.283185307179586 * i / 24;
        float x = oldX + 24.f * float(std::cos(angle));
        float y = oldY + 24.f * float(std::sin(angle));
        if (std::abs(std::hypot(x - cx, y - cy) - 24.f) < 5.f)
          continue;
        auto point = rgb(uint32_t(x), uint32_t(y));
        if (point[0] > 150 && point[1] > 150 && point[2] > 150) {
          read->UnlockRect();
          throw std::runtime_error("Previous thin ring left a bright ghost");
        }
      }
    }
  }
  if (ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE") == L"motion") {
    float objectX = .38f * width +
                    .01f * width * (float(frame) - (generated ? .5f : 0.f)) +
                    (generated ? 3.f : (frame % 2 ? 6.f : 0.f));
    if (dxvk_capture::ResidentFg::wantsFsr()) {
      // SDK filtering can change RGB by a few levels. Verify actual spatial
      // phase with independent correlation, and reject displaced peaks. Keep
      // the original exact-colour oracle for the custom reconstruction below.
      float midpointX =
          .38f * width + .01f * width * (float(frame) - .5f) + 3.f;
      float midpointY = .72f * height + 2.f;
      auto correlation = [&](int sx, int sy) {
        double sumA = 0, sumB = 0, sumAA = 0, sumBB = 0, sumAB = 0;
        int n = 0;
        for (uint32_t ty = 2; ty < 8; ++ty)
          for (uint32_t tx = 2; tx < 10; ++tx) {
            uint32_t hash = (tx + ty * 17u) * 747796405u + 2891336453u;
            hash = ((hash >> ((hash >> 28u) + 4u)) ^ hash) * 277803737u;
            hash = (hash >> 22u) ^ hash;
            auto actual = rgb(uint32_t(int(midpointX + tx * 4 + 2) + sx),
                              uint32_t(int(midpointY + ty * 4 + 2) + sy));
            for (int k = 0; k < 3; ++k) {
              double a = 40 + ((hash >> (k * 8)) & 127u), b = actual[k];
              sumA += a;
              sumB += b;
              sumAA += a * a;
              sumBB += b * b;
              sumAB += a * b;
              ++n;
            }
          }
        double a = sumAA - sumA * sumA / n, b = sumBB - sumB * sumB / n;
        return a > 0 && b > 0 ? (sumAB - sumA * sumB / n) / std::sqrt(a * b)
                              : -1.0;
      };
      double center = correlation(0, 0), displaced = -1;
      for (int sy = -6; sy <= 6; ++sy)
        for (int sx = -8; sx <= 8; ++sx)
          if (std::abs(sx) >= 3 || std::abs(sy) >= 3)
            displaced = std::max(displaced, correlation(sx, sy));
      bool midpoint = center > .985 && displaced < center - .02;
      if ((generated && !midpoint) || (!generated && frame > 0 && midpoint)) {
        read->UnlockRect();
        throw std::runtime_error(
            "FSR texture phase/correlation control failed: center=" +
            std::to_string(center) + " displaced=" + std::to_string(displaced));
      }
      if (frame > 0)
        std::cout << "{\"event\":\"fsr_motion_phase\",\"frame\":" << frame
                  << ",\"generated\":" << (generated ? "true" : "false")
                  << ",\"center_ncc\":" << center
                  << ",\"displaced_ncc\":" << displaced
                  << ",\"source_control\":" << (!generated ? "true" : "false")
                  << "}\n";
    } else
      for (uint32_t ty = 2; ty < 8; ty++)
        for (uint32_t tx = 2; tx < 10; tx++) {
          uint32_t hash = (tx + ty * 17u) * 747796405u + 2891336453u;
          hash = ((hash >> ((hash >> 28u) + 4u)) ^ hash) * 277803737u;
          hash = (hash >> 22u) ^ hash;
          auto pixel =
              rgb(uint32_t(objectX + tx * 4 + 2),
                  uint32_t(.72f * height +
                           (generated ? 2.f : (frame % 2 ? 4.f : 0.f)) +
                           ty * 4 + 2));
          if (std::abs(pixel[0] - int(40 + (hash & 127u))) > 2 ||
              std::abs(pixel[1] - int(40 + ((hash >> 8) & 127u))) > 2 ||
              std::abs(pixel[2] - int(40 + ((hash >> 16) & 127u))) > 2) {
            int sampleX=int(objectX+tx*4+2);
            int sampleY=int(.72f*height+(generated?2.f:(frame%2?4.f:0.f))+ty*4+2);
            int bestDx=0,bestDy=0,bestError=100000;
            const int wantR=int(40+(hash&127u)),wantG=int(40+((hash>>8)&127u)),wantB=int(40+((hash>>16)&127u));
            for(int dy=-10;dy<=10;++dy)for(int dx=-10;dx<=10;++dx){
              int xx=sampleX+dx,yy=sampleY+dy;
              if(xx<0||yy<0||xx>=int(width)||yy>=int(height))continue;
              auto test=rgb(uint32_t(xx),uint32_t(yy));
              int error=std::abs(test[0]-wantR)+std::abs(test[1]-wantG)+std::abs(test[2]-wantB);
              if(error<bestError){bestError=error;bestDx=dx;bestDy=dy;}
            }
            read->UnlockRect();
            throw std::runtime_error(
                "Textured moving object is not at the midpoint: expected="+
                std::to_string(wantR)+","+std::to_string(wantG)+","+std::to_string(wantB)+
                " best_error="+std::to_string(bestError)+
                " offset="+std::to_string(bestDx)+","+std::to_string(bestDy)+
                " frame=" +
                std::to_string(frame) + " tile=" + std::to_string(tx) + "," +
                std::to_string(ty) + " rgb=" + std::to_string(pixel[0]) + "," +
                std::to_string(pixel[1]) + "," + std::to_string(pixel[2]));
          }
        }
  }
  read->UnlockRect();
  if (qualityCase && frame == 3 && redPixels > uint32_t(width * .15f) + 3)
    throw std::runtime_error("Quality fallback duplicated scene geometry");
  if (!occlusionCase && !contaminated && !(qualityCase && frame == 2) &&
      (dynamic[0] > 35 || (frame % 2 ? (dynamic[1] < 220 || dynamic[2] > 65)
                                     : (dynamic[1] > 35 || dynamic[2] < 220))))
    throw std::runtime_error(
        "Changing object was blended or camera-warped instead of preserved");
  float expected = .2f * width +
                   .01f * float(width) * (float(frame) - (generated ? .5f : 0));
  if (occlusionCase)
    expected =
        .2f * width + .02f * width * (float(frame) - (generated ? .5f : 0.f));
  if (contaminated || (qualityCase && frame == 2))
    expected = float(width);
  if (std::abs(float(edge) - expected) > 2)
    throw std::runtime_error("Generated image was not the expected midpoint in "
                             "the actual backbuffer");
  if (occlusionCase &&
      (revealedBackground[0] > 35 || revealedBackground[1] < 65 ||
       revealedBackground[1] > 90 || revealedBackground[2] > 45 ||
       std::abs(float(redPixels) - .15f * width) > 3))
    throw std::runtime_error(
        "Parallax occlusion edge mixed the source camera poses: rgb=" +
        std::to_string(revealedBackground[0]) + "," +
        std::to_string(revealedBackground[1]) + "," +
        std::to_string(revealedBackground[2]) +
        " width=" + std::to_string(redPixels));
  if (contaminated && (std::abs(originalBackground[0] - 31) > 2 ||
                       std::abs(originalBackground[1] - 54) > 2 ||
                       std::abs(originalBackground[2] - 87) > 2))
    throw std::runtime_error(
        "Contaminated near mask did not preserve original backbuffer");
  if (nearColor[0] < 220 || nearColor[1] < 220 || nearColor[2] > 30)
    throw std::runtime_error(
        "Near weapon pixels were altered by frame generation");
  if (ui[0] > 20 || ui[1] < 195 || ui[2] < 235)
    throw std::runtime_error("UI pixels were altered by frame generation");
  std::cout << "{\"event\":\"fixture_present\",\"source_frame\":" << frame
            << ",\"present_index\":" << index
            << ",\"generated_verified\":" << (generated ? "true" : "false")
            << ",\"bar_edge\":" << edge << ",\"expected_bar_edge\":" << expected
            << ",\"ui_preserved\":true,\"near_preserved\":true,\"dynamic_"
               "preserved\":true}\n"
            << std::flush;
}
