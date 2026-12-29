// PS5 DualSense and DualSense Edge for the mod menu, included by LostCrownVRNative.cpp before Menu.inc. The game plays
// with a DualSense by itself (Unity's Input System, <DualSenseGamepadHID>), and the menu's action block covers that pad
// too. XInput never shows one though, so the mod reads the pad over HID, USB or Bluetooth, for its own menu only.
// It only reads: nothing is sent to the pad and no feature report is asked for, because that would switch a Bluetooth pad's
// report format for every program. Own thread, a look for a new pad once a second, no work for the game when there is none.
// From No Rest for the Wicked VR (same author, MIT). Report layouts are the public ones (SDL, Linux hid-playstation).
#include <hidsdi.h>
#include <cfgmgr32.h>

namespace ds {

// Buttons in XInput's bits, so the menu treats both pads alike; sticks up and right positive.
struct Pad { uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
static std::mutex g_mx; static Pad g_pad = {};
static std::atomic<bool> g_here{false};      // a pad is connected and has sent a report
static std::atomic<bool> g_lab{false};       // made-up reports from the lab command; the reader keeps off meanwhile
static const char* g_format = nullptr; static bool g_firstPress = false;  // for the log, once each time a pad connects

static int16_t Axis(uint8_t v, bool flip) { int c = ((int)v - 128) * 258; if (flip) c = -c; return (int16_t)(c < -32768 ? -32768 : c > 32767 ? 32767 : c); }

// One input report, id included. USB is id 01 at 64 bytes; full Bluetooth is id 31 with the same fields one byte later;
// simple Bluetooth is also id 01, 10 bytes, which Windows pads to the pad's longest report (78). So size tells the two
// 01s apart, and only exactly 64 bytes is USB.
static const char* Decode(const uint8_t* r, DWORD n, Pad* o) {
    const uint8_t *stick, *trig, *btn; const char* format;
    if (n < 10) return nullptr;
    if (r[0] == 0x31 && n >= 12) { stick = r + 2; trig = r + 6; btn = r + 9; format = "Bluetooth, full"; }
    else if (r[0] == 0x01 && n == 64) { stick = r + 1; trig = r + 5; btn = r + 8; format = "USB"; }
    else if (r[0] == 0x01) { stick = r + 1; trig = r + 8; btn = r + 5; format = "Bluetooth, simple"; }
    else return nullptr;
    static const uint16_t hat[8] = {0x1, 0x1 | 0x8, 0x8, 0x2 | 0x8, 0x2, 0x2 | 0x4, 0x4, 0x1 | 0x4};
    static const struct { int at; uint8_t bit; uint16_t to; } map[] = {
        {0, 0x10, 0x4000}, {0, 0x20, 0x1000}, {0, 0x40, 0x2000}, {0, 0x80, 0x8000},   // Square X, Cross A, Circle B, Triangle Y
        {1, 0x01, 0x0100}, {1, 0x02, 0x0200}, {1, 0x10, 0x0020}, {1, 0x20, 0x0010},   // L1, R1, Create, Options
        {1, 0x40, 0x0040}, {1, 0x80, 0x0080}, {2, 0x02, 0x0020}};                     // L3, R3, touchpad click
    uint16_t b = (btn[0] & 15) < 8 ? hat[btn[0] & 15] : 0;
    for (auto& m : map) if (btn[m.at] & m.bit) b |= m.to;
    *o = {b, trig[0], trig[1], Axis(stick[0], false), Axis(stick[1], true), Axis(stick[2], false), Axis(stick[3], true)};
    return format;
}
static bool Take(const uint8_t* r, DWORD n) {
    Pad p; const char* f = Decode(r, n, &p); if (!f) return false;
    if (f != g_format) { g_format = f; Log("DUALSENSE report format: %s (id %02X, %lu bytes)", f, r[0], n); }
    if (p.buttons && !g_firstPress) { g_firstPress = true; Log("DUALSENSE first press %04X", p.buttons); }
    { std::lock_guard<std::mutex> lk(g_mx); g_pad = p; }
    g_here = true; return true;
}
static void Gone() { g_here = false; { std::lock_guard<std::mutex> lk(g_mx); g_pad = {}; } g_format = nullptr; g_firstPress = false; }
static bool Read(Pad* o) { if (!g_here) return false; std::lock_guard<std::mutex> lk(g_mx); *o = g_pad; return true; }

// Windows lists the HID paths; each new one is asked once who it is. The path text is not searched: it reads
// vid_054c&pid_0ce6 on USB but vid&0002054c_pid&0ce6 on Bluetooth.
static std::set<std::wstring> g_notOurs;
enum class Who { NotOurs, Ours, AskAgain };
static Who Ask(const wchar_t* path) {
    HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return Who::AskAgain;
    HIDD_ATTRIBUTES a{sizeof a}; PHIDP_PREPARSED_DATA pp = nullptr; HIDP_CAPS c{}; Who who = Who::AskAgain;
    if (HidD_GetAttributes(h, &a)) {
        if (a.VendorID != 0x054C || (a.ProductID != 0x0CE6 && a.ProductID != 0x0DF2)) who = Who::NotOurs;
        else if (HidD_GetPreparsedData(h, &pp)) {
            HidP_GetCaps(pp, &c); HidD_FreePreparsedData(pp);
            who = c.UsagePage == 1 && c.Usage == 5 ? Who::Ours : Who::NotOurs;
            if (who == Who::Ours) Log("DUALSENSE found: %s, %s, reports of %u bytes", a.ProductID == 0x0DF2 ? "DualSense Edge" : "DualSense", c.InputReportByteLength > 64 ? "Bluetooth" : "USB", c.InputReportByteLength);
        }
    }
    CloseHandle(h); return who;
}
static std::wstring Find() {
    GUID hid; HidD_GetHidGuid(&hid); ULONG n = 0;
    if (CM_Get_Device_Interface_List_SizeW(&n, &hid, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS || n < 2) return {};
    std::vector<wchar_t> l(n + 256);
    if (CM_Get_Device_Interface_ListW(&hid, nullptr, l.data(), (ULONG)l.size(), CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS) return {};
    std::set<std::wstring> not_ours; std::wstring found;  // built afresh: a path that went away is asked again when it returns
    for (const wchar_t* p = l.data(); *p; p += wcslen(p) + 1) {
        if (g_notOurs.count(p)) { not_ours.insert(p); continue; }
        if (!found.empty()) continue;
        Who w = Ask(p);
        if (w == Who::Ours) found = p; else if (w == Who::NotOurs) not_ours.insert(p);
    }
    g_notOurs.swap(not_ours);
    return found;
}
static void Use(const std::wstring& path) {  // until the pad goes away
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE) { static int told = 0; if (told++ < 3) Log("DUALSENSE found but Windows would not open it (error %lu)", GetLastError()); Sleep(2000); return; }
    OVERLAPPED ov{}; ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    uint8_t rep[1024]; DWORD got = 0, err = 0; int unknown = 0; bool stop = false;
    while (!stop) {
        ResetEvent(ov.hEvent);
        if (!ReadFile(h, rep, sizeof rep, nullptr, &ov) && (err = GetLastError()) != ERROR_IO_PENDING) break;
        while (WaitForSingleObject(ov.hEvent, 500) == WAIT_TIMEOUT) if (g_lab) { CancelIoEx(h, &ov); stop = true; break; }  // a quiet Bluetooth pad is not gone
        if (!GetOverlappedResult(h, &ov, &got, TRUE)) { err = GetLastError(); break; }
        if (g_lab) stop = true;
        else if (!Take(rep, got) && unknown++ < 3) Log("DUALSENSE unknown report %02X, %lu bytes", rep[0], got);
    }
    CloseHandle(ov.hEvent); CloseHandle(h);
    if (!g_lab) Gone();
    Log("DUALSENSE gone (error %lu)", err);
}
static DWORD WINAPI Reader(void*) {
    double cost = 0; int looks = 0;
    for (;;) {
        if (!g_lab) {
            double t = Now(); std::wstring path = Find(); cost += Now() - t;
            if (++looks == 10) Log("DUALSENSE looking for a pad: %.2f ms a second on its own thread", cost * 100);
            if (!path.empty()) Use(path);
        }
        Sleep(1000);
    }
}
static void Start() { CloseHandle(CreateThread(nullptr, 0, Reader, nullptr, 0, nullptr)); }

// Lab only: "ds usb|bt|short|pad78 cross l3 r3 up lx=255 ..." puts a made-up report through the same decoder and holds it
// until the next one; "ds off" unplugs it.
static void Lab(std::istream& in) {
    std::string kind, w; in >> kind;
    if (kind == "off") { Gone(); g_lab = false; Log("DUALSENSE lab pad off"); return; }
    uint8_t s[10] = {128, 128, 128, 128, 0, 0, 0, 8, 0, 0};  // the USB fields after the id
    static const struct { const char* n; int at; uint8_t bit; } names[] = {{"square", 7, 0x10}, {"cross", 7, 0x20}, {"circle", 7, 0x40}, {"triangle", 7, 0x80},
        {"l1", 8, 0x01}, {"r1", 8, 0x02}, {"create", 8, 0x10}, {"options", 8, 0x20}, {"l3", 8, 0x40}, {"r3", 8, 0x80}, {"touch", 9, 0x02}};
    static const char* hats[] = {"up", "", "right", "", "down", "", "left"}; static const char* axes[] = {"lx=", "ly=", "rx=", "ry=", "l2=", "r2="};
    while (in >> w) {
        for (auto& e : names) if (w == e.n) s[e.at] |= e.bit;
        for (int i = 0; i < 7; i += 2) if (w == hats[i]) s[7] = (uint8_t)((s[7] & 0xF0) | i);
        for (int i = 0; i < 6; i++) if (w.rfind(axes[i], 0) == 0) s[i] = (uint8_t)atoi(w.c_str() + 3);
    }
    uint8_t r[78] = {}; DWORD n;
    if (kind == "bt") { r[0] = 0x31; memcpy(r + 2, s, 10); n = 78; }
    else if (kind == "short" || kind == "pad78") { const uint8_t q[10] = {1, s[0], s[1], s[2], s[3], s[7], s[8], s[9], s[4], s[5]}; memcpy(r, q, 10); n = kind == "short" ? 10 : 78; }
    else { r[0] = 1; memcpy(r + 1, s, 10); n = 64; }
    g_lab = true; bool ok = Take(r, n);
    Log("DUALSENSE lab report %s: buttons %04X, sticks %d %d %d %d, triggers %d %d", ok ? "read" : "NOT read", g_pad.buttons, g_pad.lx, g_pad.ly, g_pad.rx, g_pad.ry, g_pad.lt, g_pad.rt);
}

}  // namespace ds
