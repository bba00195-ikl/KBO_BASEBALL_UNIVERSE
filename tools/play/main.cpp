// kbu_play.exe — 6단계 2D 클라이언트 (18 §5). Win32 + DirectX 11 + Dear ImGui.
// GPU 가 없으면 DirectX 소프트웨어 렌더러(WARP)로 동작한다.
//   kbu_play.exe [--pack DIR] [--shot 파일.bmp --scenario setup|watch|pitch|swing|tactics --shot-after 초]
#include "play_app.hpp"

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <shellapi.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

ID3D11Device* gDevice = nullptr;
ID3D11DeviceContext* gContext = nullptr;
IDXGISwapChain* gSwapChain = nullptr;
ID3D11RenderTargetView* gRtv = nullptr;
bool gWarp = false;
UINT gResizeW = 0;
UINT gResizeH = 0;

void CreateRenderTarget()
{
    ID3D11Texture2D* back = nullptr;
    gSwapChain->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back != nullptr) {
        gDevice->CreateRenderTargetView(back, nullptr, &gRtv);
        back->Release();
    }
}

void CleanupRenderTarget()
{
    if (gRtv != nullptr) {
        gRtv->Release();
        gRtv = nullptr;
    }
}

bool CreateDevice(HWND hwnd)
{
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got{};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2,
                                               D3D11_SDK_VERSION, &sd, &gSwapChain, &gDevice, &got, &gContext);
    if (FAILED(hr)) { // GPU 없음 → 소프트웨어 렌더러
        gWarp = true;
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd,
                                           &gSwapChain, &gDevice, &got, &gContext);
    }
    if (FAILED(hr)) {
        return false;
    }
    CreateRenderTarget();
    return true;
}

void CleanupDevice()
{
    CleanupRenderTarget();
    if (gSwapChain != nullptr) {
        gSwapChain->Release();
    }
    if (gContext != nullptr) {
        gContext->Release();
    }
    if (gDevice != nullptr) {
        gDevice->Release();
    }
}

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) {
        return 1;
    }
    switch (msg) {
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            gResizeW = static_cast<UINT>(LOWORD(lParam));
            gResizeH = static_cast<UINT>(HIWORD(lParam));
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) {
            return 0;
        }
        break;
    case WM_DESTROY:
        ::PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}

// 백버퍼를 24비트 BMP 로 저장 (자동 확인용 화면 캡처)
bool SaveBackbufferBmp(const std::string& path)
{
    ID3D11Texture2D* back = nullptr;
    gSwapChain->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back == nullptr) {
        return false;
    }
    D3D11_TEXTURE2D_DESC desc{};
    back->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ID3D11Texture2D* staging = nullptr;
    if (FAILED(gDevice->CreateTexture2D(&desc, nullptr, &staging))) {
        back->Release();
        return false;
    }
    gContext->CopyResource(staging, back);
    back->Release();
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(gContext->Map(staging, 0, D3D11_MAP_READ, 0, &m))) {
        staging->Release();
        return false;
    }
    const int w = static_cast<int>(desc.Width);
    const int h = static_cast<int>(desc.Height);
    const int row = (w * 3 + 3) & ~3;
    std::vector<unsigned char> px(static_cast<std::size_t>(row) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        const auto* src = static_cast<const unsigned char*>(m.pData) + static_cast<std::size_t>(y) * m.RowPitch;
        unsigned char* dst = px.data() + static_cast<std::size_t>(h - 1 - y) * static_cast<std::size_t>(row);
        for (int x = 0; x < w; ++x) {
            dst[x * 3 + 0] = src[x * 4 + 2];
            dst[x * 3 + 1] = src[x * 4 + 1];
            dst[x * 3 + 2] = src[x * 4 + 0];
        }
    }
    gContext->Unmap(staging, 0);
    staging->Release();
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") != 0 || f == nullptr) {
        return false;
    }
    const std::uint32_t fileSize = 54u + static_cast<std::uint32_t>(px.size());
    unsigned char hdr[54] = {'B', 'M'};
    auto put32 = [&](int off, std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            hdr[off + i] = static_cast<unsigned char>((v >> (8 * i)) & 0xff);
        }
    };
    put32(2, fileSize);
    put32(10, 54);
    put32(14, 40);
    put32(18, static_cast<std::uint32_t>(w));
    put32(22, static_cast<std::uint32_t>(h));
    hdr[26] = 1;
    hdr[28] = 24;
    put32(34, static_cast<std::uint32_t>(px.size()));
    std::fwrite(hdr, 1, 54, f);
    std::fwrite(px.data(), 1, px.size(), f);
    std::fclose(f);
    return true;
}

std::string ToUtf8(const wchar_t* w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n > 0 ? n - 1 : 0), '\0');
    if (n > 1) {
        WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    }
    return s;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int)
{
    // 실행 파일 폴더 기준으로 데이터 팩을 찾는다 (바로가기·더블클릭 실행)
    {
        wchar_t exe[MAX_PATH];
        const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring dir(exe, n);
        const auto slash = dir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            dir.resize(slash);
            SetCurrentDirectoryW(dir.c_str());
        }
    }
    // 인자
    kbu::play::AppOptions opt;
    std::string shotPath;
    double shotAfter = 3.0;
    {
        int argc = 0;
        wchar_t** wargv = CommandLineToArgvW(GetCommandLineW(), &argc);
        for (int i = 1; i + 1 < argc; ++i) {
            const std::string k = ToUtf8(wargv[i]);
            const std::string v = ToUtf8(wargv[i + 1]);
            if (k == "--pack") {
                opt.packDir = v;
                ++i;
            } else if (k == "--shot") {
                shotPath = v;
                ++i;
            } else if (k == "--scenario") {
                opt.scenario = v;
                ++i;
            } else if (k == "--shot-after") {
                shotAfter = std::atof(v.c_str());
                ++i;
            }
        }
        LocalFree(wargv);
    }

    WNDCLASSEXW wc = {sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInst, nullptr, nullptr, nullptr, nullptr,
                      L"KbuPlay", nullptr};
    ::RegisterClassExW(&wc);
    HWND hwnd = ::CreateWindowW(wc.lpszClassName, L"KBO BASEBALL UNIVERSE", WS_OVERLAPPEDWINDOW, 60, 40, 1440, 900,
                                nullptr, nullptr, wc.hInstance, nullptr);
    if (!CreateDevice(hwnd)) {
        CleanupDevice();
        ::MessageBoxW(nullptr, L"DirectX 11 장치를 만들 수 없습니다.", L"KBO BASEBALL UNIVERSE", MB_OK);
        return 1;
    }
    ::ShowWindow(hwnd, SW_SHOWDEFAULT);
    ::UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    // 한글 글꼴: Windows 기본 맑은 고딕. 한글 + 문장부호(—·…)·화살표(→)·도형(★●) 범위
    static ImVector<ImWchar> ranges;
    {
        ImFontGlyphRangesBuilder rb;
        rb.AddRanges(io.Fonts->GetGlyphRangesKorean());
        static const ImWchar extra[] = {0x2000, 0x206F, 0x2190, 0x21FF, 0x2460, 0x24FF, 0x25A0, 0x25FF, 0x2600, 0x26FF, 0};
        rb.AddRanges(extra);
        rb.BuildRanges(&ranges);
    }
    ImFont* font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\malgun.ttf", 17.0f, nullptr, ranges.Data);
    ImFont* big = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\malgunbd.ttf", 26.0f, nullptr, ranges.Data);
    if (font == nullptr) {
        io.Fonts->AddFontDefault();
    }
    opt.bigFont = big;
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.ItemSpacing = ImVec2(8, 6);
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(gDevice, gContext);

    opt.warp = gWarp;
    kbu::play::PlayApp app(opt);

    const auto t0 = std::chrono::steady_clock::now();
    bool done = false;
    bool shotTaken = false;
    while (!done) {
        MSG msg;
        while (::PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) {
                done = true;
            }
        }
        if (done) {
            break;
        }
        if (gResizeW != 0 && gResizeH != 0) {
            CleanupRenderTarget();
            gSwapChain->ResizeBuffers(0, gResizeW, gResizeH, DXGI_FORMAT_UNKNOWN, 0);
            gResizeW = gResizeH = 0;
            CreateRenderTarget();
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (!app.Frame()) {
            done = true;
        }
        ImGui::Render();
        const float clear[4] = {0.07f, 0.09f, 0.08f, 1.0f};
        gContext->OMSetRenderTargets(1, &gRtv, nullptr);
        gContext->ClearRenderTargetView(gRtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (!shotPath.empty() && !shotTaken && elapsed >= shotAfter && app.ReadyForShot()) {
            SaveBackbufferBmp(shotPath);
            shotTaken = true;
            done = true;
        }
        gSwapChain->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDevice();
    ::DestroyWindow(hwnd);
    ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
