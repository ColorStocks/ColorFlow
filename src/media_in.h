// Paste and drag & drop from browsers and Explorer (Windows OLE)
#pragma once
#ifdef _WIN32
#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <urlmon.h>
#include <atomic>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace mi {
using Bytes = std::vector<unsigned char>;
// files: ready on disk; url: http(s) still to be downloaded; text: plain text
struct In { std::vector<std::string> files; std::string url, text; bool image = false;
    bool empty() const { return files.empty() && url.empty() && text.empty(); } };

inline std::vector<In> dropped; // filled by the drop target, read by the main loop

inline std::string narrow(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, 0);
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}
inline const char* kind(const Bytes& b) {
    auto is = [&](size_t at, const char* m, size_t n) { return b.size() >= at + n && !memcmp(b.data() + at, m, n); };
    if (is(0, "\x89PNG", 4)) return "png";
    if (is(0, "\xFF\xD8\xFF", 3)) return "jpg";
    if (is(0, "GIF8", 4)) return "gif";
    if (is(0, "BM", 2)) return "bmp";
    if (is(0, "RIFF", 4) && is(8, "WEBP", 4)) return "webp";
    return nullptr;
}
inline std::string newName(const char* ext) {
    static std::atomic<int> n{0};
    std::error_code e; std::filesystem::create_directories("pasted", e);
    return "pasted/img_" + std::to_string((long long)time(nullptr)) + "_" + std::to_string(n++) + "." + ext;
}
inline std::string store(const Bytes& b) { // "" if the bytes are not an image
    const char* ext = kind(b); if (!ext) return "";
    std::string path = newName(ext);
    std::ofstream f(path, std::ios::binary); f.write((const char*)b.data(), b.size());
    return f ? path : "";
}
inline std::string decodeData(const std::string& url) { // data:image/...;base64,....
    size_t at = url.find("base64,"); if (at == std::string::npos) return "";
    Bytes out; unsigned acc = 0; int bits = 0;
    for (size_t i = at + 7; i < url.size(); i++) {
        char c = url[i];
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26
              : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) continue;
        acc = (acc << 6) | v; bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((acc >> bits) & 255); }
    }
    return store(out);
}
inline std::string download(const std::string& url) { // runs on a worker thread; no shell involved
    int n = MultiByteToWideChar(CP_UTF8, 0, url.c_str(), -1, nullptr, 0);
    std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, url.c_str(), -1, &w[0], n);
    wchar_t tmp[MAX_PATH], file[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, tmp) || !GetTempFileNameW(tmp, L"cfl", 0, file)) return "";
    std::string path;
    HRESULT com = CoInitialize(nullptr);
    if (SUCCEEDED(URLDownloadToFileW(nullptr, w.c_str(), file, 0, nullptr))) {
        std::ifstream f(std::filesystem::path(file), std::ios::binary);
        path = store(Bytes(std::istreambuf_iterator<char>(f), {}));
    }
    DeleteFileW(file);
    if (SUCCEEDED(com)) CoUninitialize();
    return path;
}

inline Bytes read(IDataObject* d, UINT format, LONG index = -1) {
    Bytes out;
    FORMATETC fe{(CLIPFORMAT)format, nullptr, DVASPECT_CONTENT, index, TYMED_HGLOBAL | TYMED_ISTREAM};
    STGMEDIUM m{};
    if (FAILED(d->GetData(&fe, &m))) return out;
    if (m.tymed == TYMED_HGLOBAL) {
        if (auto* p = (unsigned char*)GlobalLock(m.hGlobal)) { out.assign(p, p + GlobalSize(m.hGlobal)); GlobalUnlock(m.hGlobal); }
    } else if (m.tymed == TYMED_ISTREAM) {
        unsigned char buf[65536]; ULONG got = 0;
        while (SUCCEEDED(m.pstm->Read(buf, sizeof buf, &got)) && got) out.insert(out.end(), buf, buf + got);
    }
    ReleaseStgMedium(&m);
    return out;
}
inline std::string wideText(const Bytes& b) {
    std::wstring w((const wchar_t*)b.data(), b.size() / 2);
    return narrow(w.c_str());
}
inline std::string imgSrc(const std::string& html) {
    size_t tag = html.find("<img"); if (tag == std::string::npos) return "";
    size_t at = html.find(" src=\"", tag); if (at == std::string::npos) return "";
    at += 6; size_t end = html.find('"', at); if (end == std::string::npos) return "";
    std::string s = html.substr(at, end - at);
    for (size_t p = 0; (p = s.find("&amp;", p)) != std::string::npos; p++) s.erase(p + 1, 4);
    return s;
}
inline std::string dibToFile(const Bytes& d) { // clipboard bitmap -> .bmp
    if (d.size() < sizeof(BITMAPINFOHEADER)) return "";
    BITMAPINFOHEADER h; memcpy(&h, d.data(), sizeof h);
    size_t colors = h.biClrUsed ? h.biClrUsed : h.biBitCount <= 8 ? size_t(1) << h.biBitCount : 0;
    size_t off = 14 + h.biSize + colors * 4 + (h.biSize == 40 && h.biCompression == BI_BITFIELDS ? 12 : 0);
    Bytes out(14, 0); out[0] = 'B'; out[1] = 'M';
    DWORD size = DWORD(14 + d.size()), start = DWORD(off);
    memcpy(&out[2], &size, 4); memcpy(&out[10], &start, 4);
    out.insert(out.end(), d.begin(), d.end());
    return store(out);
}

// Reads the best thing available from the clipboard or from a drag
inline In grab(IDataObject* d) {
    In in;
    Bytes b = read(d, CF_HDROP);
    if (b.size() > sizeof(DROPFILES)) {
        HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, b.size());
        if (g) {
            memcpy(GlobalLock(g), b.data(), b.size()); GlobalUnlock(g);
            UINT n = DragQueryFileW((HDROP)g, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < n; i++) { wchar_t p[4096]; if (DragQueryFileW((HDROP)g, i, p, 4096)) {
                std::string path = narrow(p);
                if (path.find("\\AppData\\Local\\Temp\\") != std::string::npos) { // browsers delete these later
                    std::error_code e; std::string ext = std::filesystem::path(p).extension().string();
                    std::string keep = newName(ext.empty() ? "png" : ext.c_str() + 1);
                    if (std::filesystem::copy_file(p, keep, e)) path = keep;
                }
                in.files.push_back(path); } }
            GlobalFree(g);
        }
        if (!in.files.empty()) return in;
    }
    in.image = true;
    auto take = [&](const std::string& path) { if (path.empty()) return false; in.files.push_back(path); return true; };
    if (take(store(read(d, RegisterClipboardFormatW(L"PNG"))))) return in;          // keeps transparency
    if (take(store(read(d, RegisterClipboardFormatW(L"FileContents"), 0)))) return in; // image dragged from a page
    if (take(dibToFile(read(d, CF_DIB)))) return in;
    auto link = [&](const std::string& u) {
        if (u.rfind("data:image/", 0) == 0) return take(decodeData(u));
        if (u.rfind("https://", 0) && u.rfind("http://", 0)) return false;
        if (u.find_first_of(" \r\n\t") != std::string::npos) return false;
        in.url = u; return true;
    };
    Bytes h = read(d, RegisterClipboardFormatW(L"HTML Format"));
    if (link(imgSrc(std::string(h.begin(), h.end())))) return in;
    if (link(wideText(read(d, RegisterClipboardFormatW(L"UniformResourceLocatorW"))))) return in;
    std::string t = wideText(read(d, CF_UNICODETEXT));
    if (link(t)) return in;
    in.image = false; in.text = t;
    return in;
}
inline In clipboard() {
    IDataObject* d = nullptr;
    if (FAILED(OleGetClipboard(&d)) || !d) return {};
    In in = grab(d); d->Release(); return in;
}

struct DropTarget : IDropTarget {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** p) override {
        if (id == IID_IUnknown || id == IID_IDropTarget) { *p = this; return S_OK; }
        *p = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; } // static lifetime
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    static void copyEffect(DWORD* e) { *e = (*e & DROPEFFECT_COPY) ? DROPEFFECT_COPY : (*e & DROPEFFECT_LINK); }
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject*, DWORD, POINTL, DWORD* e) override { copyEffect(e); return S_OK; }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* e) override { copyEffect(e); return S_OK; }
    HRESULT STDMETHODCALLTYPE DragLeave() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* d, DWORD, POINTL, DWORD* e) override {
        In in = grab(d); if (!in.empty()) dropped.push_back(in);
        copyEffect(e); return S_OK;
    }
};
inline void registerDrop(HWND w) {
    static DropTarget target;
    RevokeDragDrop(w);
    RegisterDragDrop(w, &target);
}
}
#endif
