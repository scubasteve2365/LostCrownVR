// Map fix (build 12, 2026-12-23), included by LostCrownVRNative.cpp after Probe.inc.
// Report: GitHub issue #1 and a Quest 3 user on 1.0: the map screen is black in VR, its icons, labels and legend show.
// Static read of GameAssembly.dll (buildid 17528300, RE_NOTES.md "Map fix"): URP's PostProcessPass.Execute
// (RVA 0x25B09E0) runs RenderMinimap (RVA 0x25B1E50) instead of the normal post chain for a camera whose cullingMask is
// exactly 0x20 (the UI layer; IsMinimapFinalPass, RVA 0x25B0970, tests the same). That pass draws the map picture
// (minimap cameras' textures, fog, outline). In the flat game that camera is the UICamera, and the map's icons come from
// the 'UIManager' canvas (Screen Space Overlay, layer 0) drawn on top. The mod moves that canvas to its own HUD camera
// (cullingMask 0x7FFFFFFF, post-processing off), and the UICamera's picture never reaches the headset, so the icons show
// over black. While the map is open:
//   1 "On": the mod's own map camera (cullingMask 0x20, post-processing on, the UICamera's renderer and volume layers)
//     draws into the HUD texture just before the HUD camera, which then draws the canvases over it without clearing.
//   2 "On, copy view": the same, with the UICamera's position, rotation and projection (Camera.CopyFrom), in case the
//     pass places the map with the camera's matrices.
//   3 lab only: the HUD camera itself gets cullingMask 0x20 and post-processing (canvases on layer 0 then vanish).
// Everything is put back when the map closes or the setting is Off.
namespace mapfix {

struct Saved { int mask, renderer, volMask; bool post; Il2CppObject* volTrig; };
static Saved g_saved{}; static int g_applied = 0;  // 0 not applied, else the mode applied
static Il2CppObject* g_mapCam = nullptr;

static void PlaceLikeHud(Il2CppObject* c) {
    P<void (*)(Il2CppObject*, bool, MethodInfo*)>(mCamSetOrtho)(c, true, mCamSetOrtho);
    SetIF(mCamSetOrthoSize, c, g_hudH * 0.5f);
    SetIF(mCamSetNear, c, 0.5f); SetIF(mCamSetFar, c, 2.0f);
    P<void (*)(Il2CppObject*, Vec3, Quat, MethodInfo*)>(mTrSetPosRot)(Transform(c), Vec3{g_hudW * 0.5f, g_hudH * 0.5f - 100000.0f, -1.0f}, Quat{0, 0, 0, 1}, mTrSetPosRot);
}
static void MapCamOn(int mode) {
    Il2CppObject* ui = UiCamera();
    Il2CppObject* ud = ui ? GetComp(ui, kUrpCam) : nullptr;
    if (!g_mapCam || !Alive(g_mapCam)) {
        Il2CppObject* go = NewGameObject("LCVR_MapCam");
        g_mapCam = AddComp(go, kCamera); AddComp(go, kUrpCam);
        Log("MAPFIX map camera made");
    }
    if (mode == 2 && ui) P<void (*)(Il2CppObject*, Il2CppObject*, MethodInfo*)>(mCamCopyFrom)(g_mapCam, ui, mCamCopyFrom);
    else PlaceLikeHud(g_mapCam);
    SetIO(mCamSetTarget, g_mapCam, g_hudRT);
    P<void (*)(Il2CppObject*, float, MethodInfo*)>(mCamSetDepth)(g_mapCam, 49, mCamSetDepth);
    SetII(mCamSetClearFlags, g_mapCam, 2 /*SolidColor*/);
    P<void (*)(Il2CppObject*, Color, MethodInfo*)>(mCamSetBg)(g_mapCam, Color{0, 0, 0, 0}, mCamSetBg);
    SetII(mCamSetMask, g_mapCam, 0x20);
    Il2CppObject* md = GetComp(g_mapCam, kUrpCam);
    if (md) {
        if (oUrpRenderer >= 0) Fld<int>(md, oUrpRenderer) = ud ? Fld<int>(ud, oUrpRenderer) : 0;
        if (oUrpPost >= 0) Fld<bool>(md, oUrpPost) = true;
        if (oUrpAA >= 0) Fld<int>(md, oUrpAA) = 0;
        if (oUrpShadows >= 0) Fld<bool>(md, oUrpShadows) = false;
        if (oUrpVolMask >= 0) Fld<int>(md, oUrpVolMask) = ud ? Fld<int>(ud, oUrpVolMask) : -1;
        if (oUrpVolTrig >= 0) Fld<Il2CppObject*>(md, oUrpVolTrig) = ui ? Transform(ui) : nullptr;
    }
    SetIB(mBehSetEnabled, g_mapCam, true);
    SetII(mCamSetClearFlags, g_hudCam, 4 /*Nothing: draw the canvases over the map picture*/);
    Log("MAPFIX map open: map camera on (mode %d%s), cullingMask 0x20, post-processing on, renderer %d, into the HUD texture before the HUD camera (HUD no longer clears); UICamera %s (renderer %d, post %d, volume layers 0x%X, cullingMask 0x%X, enabled %d)",
        mode, mode == 2 ? ", UICamera's view copied" : "", md && oUrpRenderer >= 0 ? Fld<int>(md, oUrpRenderer) : -1,
        ui ? ("'" + Name(ui) + "'").c_str() : "NOT FOUND", ud && oUrpRenderer >= 0 ? Fld<int>(ud, oUrpRenderer) : -1, ud && oUrpPost >= 0 ? (int)Fld<bool>(ud, oUrpPost) : -1,
        ud && oUrpVolMask >= 0 ? Fld<int>(ud, oUrpVolMask) : 0, ui ? II(mCamGetMask, ui) : 0, ui && probe::mGetEnabled ? (int)IB(probe::mGetEnabled, ui) : -1);
}
static void MapCamOff() {
    if (g_mapCam && Alive(g_mapCam)) SetIB(mBehSetEnabled, g_mapCam, false);
    SetII(mCamSetClearFlags, g_hudCam, 2);
    P<void (*)(Il2CppObject*, Color, MethodInfo*)>(mCamSetBg)(g_hudCam, Color{0, 0, 0, 0}, mCamSetBg);
}

// Mode 1 (the fix, 2026-12-23 RigB evidence): the map's rooms and icons are scene objects under the 'UIManager' canvas
// that the game's MiniMapCanvasCamera films into MiniMapRT, at the canvas's Screen Space Overlay place (centre at
// half the screen size, z 0). The mod's HUD camera sits 100000 units lower, so a canvas it draws moves there too and
// MiniMapRT stays empty (dumped: all zero in VR, the map in flat). While the map is open the HUD camera goes to the
// overlay place, so the canvas lands where the game expects it.
static void HudAt(float yOffset) {
    P<void (*)(Il2CppObject*, Vec3, Quat, MethodInfo*)>(mTrSetPosRot)(Transform(g_hudCam), Vec3{g_hudW * 0.5f, g_hudH * 0.5f + yOffset, -1.0f}, Quat{0, 0, 0, 1}, mTrSetPosRot);
}
static void Apply(int mode) {
    if (mode == 1) { HudAt(0); g_applied = 1; Log("MAPFIX map open: HUD camera moved to the overlay place (%d, %d, -1) so the map canvas lands where the game's map camera films it", g_hudW / 2, g_hudH / 2); return; }
    if (mode == 2) { MapCamOn(2); g_applied = mode; return; }
    Il2CppObject* ui = UiCamera();
    Il2CppObject* ud = ui ? GetComp(ui, kUrpCam) : nullptr;
    Il2CppObject* hd = GetComp(g_hudCam, kUrpCam);
    g_saved.mask = II(mCamGetMask, g_hudCam);
    if (hd) {
        g_saved.renderer = oUrpRenderer >= 0 ? Fld<int>(hd, oUrpRenderer) : 0;
        g_saved.post = oUrpPost >= 0 ? Fld<bool>(hd, oUrpPost) : false;
        g_saved.volMask = oUrpVolMask >= 0 ? Fld<int>(hd, oUrpVolMask) : 0;
        g_saved.volTrig = oUrpVolTrig >= 0 ? Fld<Il2CppObject*>(hd, oUrpVolTrig) : nullptr;
    }
    SetII(mCamSetMask, g_hudCam, 0x20);
    if (hd) {
        if (ud && oUrpRenderer >= 0) Fld<int>(hd, oUrpRenderer) = Fld<int>(ud, oUrpRenderer);
        if (oUrpPost >= 0) Fld<bool>(hd, oUrpPost) = true;
        if (oUrpVolMask >= 0) Fld<int>(hd, oUrpVolMask) = ud ? Fld<int>(ud, oUrpVolMask) : -1;
        if (oUrpVolTrig >= 0 && ui) Fld<Il2CppObject*>(hd, oUrpVolTrig) = Transform(ui);
    }
    g_applied = mode;
    Log("MAPFIX map open: HUD camera set up for the game's map pass (mode %d, lab: HUD camera itself): cullingMask 0x20, post-processing on, renderer %d, volume layers 0x%X; UICamera %s (its renderer %d, post %d, volume layers 0x%X, cullingMask 0x%X)",
        mode, hd && oUrpRenderer >= 0 ? Fld<int>(hd, oUrpRenderer) : -1, hd && oUrpVolMask >= 0 ? Fld<int>(hd, oUrpVolMask) : 0,
        ui ? ("'" + Name(ui) + "'").c_str() : "NOT FOUND", ud && oUrpRenderer >= 0 ? Fld<int>(ud, oUrpRenderer) : -1, ud && oUrpPost >= 0 ? (int)Fld<bool>(ud, oUrpPost) : -1,
        ud && oUrpVolMask >= 0 ? Fld<int>(ud, oUrpVolMask) : 0, ui ? II(mCamGetMask, ui) : 0);
}

static void Undo(const char* why) {
    if (!g_applied) return;
    if (g_applied == 1) HudAt(-100000.0f);
    else if (g_applied == 2) MapCamOff();
    else {
        SetII(mCamSetMask, g_hudCam, g_saved.mask);
        Il2CppObject* hd = GetComp(g_hudCam, kUrpCam);
        if (hd) {
            if (oUrpRenderer >= 0) Fld<int>(hd, oUrpRenderer) = g_saved.renderer;
            if (oUrpPost >= 0) Fld<bool>(hd, oUrpPost) = g_saved.post;
            if (oUrpVolMask >= 0) Fld<int>(hd, oUrpVolMask) = g_saved.volMask;
            if (oUrpVolTrig >= 0) Fld<Il2CppObject*>(hd, oUrpVolTrig) = g_saved.volTrig;
        }
    }
    Log("MAPFIX put back (mode %d): %s", g_applied, why);
    g_applied = 0;
}

// Every frame while VR runs; cheap (the map's open state comes from the probe's scan).
static void Tick() {
    if (!g_hudCam || !Alive(g_hudCam)) { g_applied = 0; return; }
    int want = (probe::g_mapOpen && g_set.mapFix) ? g_set.mapFix : 0;
    if (want == g_applied) return;
    if (g_applied) Undo(!probe::g_mapOpen ? "map closed" : g_set.mapFix ? "mode changed" : "Map fix is Off");
    if (want) Apply(want);
}

}  // namespace mapfix

// Lab: dump a texture's pixels (the minimap cameras' targets, the HUD) to LostCrownVR\snaps\<name>.raw on the render
// thread: 16-byte header (width, height, DXGI format, row pitch), then the rows. Read only.
namespace rtdump {
struct Job { ID3D11Texture2D* tex; char name[64]; };
static Job g_jobs[8]; static int g_n = 0;
static void __stdcall OnEvent(int) {
    for (int i = 0; i < g_n; i++) {
        Job& j = g_jobs[i]; if (!j.tex || !g_gameDev || !g_gameCtx) continue;
        D3D11_TEXTURE2D_DESC d; j.tex->GetDesc(&d);
        ID3D11Texture2D* src = j.tex; ID3D11Texture2D* res = nullptr;
        if (d.SampleDesc.Count > 1) {
            D3D11_TEXTURE2D_DESC r = d; r.SampleDesc = {1, 0}; r.BindFlags = 0; r.MiscFlags = 0;
            if (SUCCEEDED(g_gameDev->CreateTexture2D(&r, nullptr, &res))) { g_gameCtx->ResolveSubresource(res, 0, j.tex, 0, d.Format); src = res; }
        }
        D3D11_TEXTURE2D_DESC s = d; s.SampleDesc = {1, 0}; s.Usage = D3D11_USAGE_STAGING; s.BindFlags = 0; s.CPUAccessFlags = D3D11_CPU_ACCESS_READ; s.MiscFlags = 0; s.MipLevels = 1; s.ArraySize = 1;
        ID3D11Texture2D* st = nullptr;
        if (SUCCEEDED(g_gameDev->CreateTexture2D(&s, nullptr, &st))) {
            g_gameCtx->CopySubresourceRegion(st, 0, 0, 0, 0, src, 0, nullptr);
            D3D11_MAPPED_SUBRESOURCE m;
            if (SUCCEEDED(g_gameCtx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
                wchar_t p[MAX_PATH]; swprintf_s(p, L"%lsLostCrownVR\\snaps\\%hs.raw", g_gameDir.c_str(), j.name);
                FILE* f = _wfopen(p, L"wb");
                if (f) { uint32_t hdr[4] = {d.Width, d.Height, (uint32_t)d.Format, m.RowPitch}; fwrite(hdr, 4, 4, f); fwrite(m.pData, 1, (size_t)m.RowPitch * d.Height, f); fclose(f); }
                g_gameCtx->Unmap(st, 0);
                Log("RTDUMP %s: %ux%u format %u, %u samples, row pitch %u, written %d", j.name, d.Width, d.Height, (unsigned)d.Format, d.SampleDesc.Count, m.RowPitch, f != nullptr);
            }
            st->Release();
        }
        if (res) res->Release();
        j.tex->Release(); j.tex = nullptr;
    }
    g_n = 0;
}
static void Add(Il2CppObject* rt, const char* name) {
    if (!rt || !Alive(rt) || g_n >= 8) return;
    ID3D11Texture2D* t = (ID3D11Texture2D*)TexPtr(rt);
    if (!t) { Log("RTDUMP %s: no native texture", name); return; }
    t->AddRef(); g_jobs[g_n].tex = t; strcpy_s(g_jobs[g_n].name, name); g_n++;
}
static void Request(const char* label) {
    if (!g_gameDev) for (int k = 0; k < probe::g_mapCamN && !g_gameDev; k++) {  // device from any live texture (eyes may not exist yet)
        Il2CppObject* c = probe::g_mapCams[k].cam; Il2CppObject* t = (c && Alive(c)) ? GetObj(mCamGetTarget, c) : nullptr;
        ID3D11Texture2D* tx = t ? (ID3D11Texture2D*)TexPtr(t) : nullptr;
        if (tx) { tx->GetDevice(&g_gameDev); g_gameDev->GetImmediateContext(&g_gameCtx); }
    }
    for (int k = 0; k < probe::g_mapCamN; k++) {
        Il2CppObject* c = probe::g_mapCams[k].cam; if (!c || !Alive(c)) continue;
        Il2CppObject* t = GetObj(mCamGetTarget, c);
        char n[64]; sprintf_s(n, "%s_%s", label, Name(c).c_str()); Add(t, n);
    }
    char n[64]; sprintf_s(n, "%s_HUD", label); Add(g_hudRT, n);
    if (g_n) g_issue((void*)&OnEvent, 4); else Log("RTDUMP nothing to dump (map open %d)", (int)probe::g_mapOpen);
}

// Lab "uilist": every active Canvas (root or nested: render mode, worldCamera, layer, sorting) and every active
// RawImage (texture, its canvas, material), to see what shows the minimap's textures.
static void UiList() {
    static void* kRaw = FindClass("UnityEngine.UI", "RawImage");
    static MethodInfo* mLayer = FindMethod(kGameObject, "get_layer", 0);
    Il2CppArray* cvs = FindAll(kCanvas);
    for (uintptr_t i = 0; cvs && i < cvs->max_length; i++) {
        Il2CppObject* c = (Il2CppObject*)cvs->data[i]; if (!c) continue;
        Il2CppObject* go = GetObj(probe::mCompGo, c); Il2CppObject* wc = GetObj(mCanvasGetCam, c);
        Log("UILIST canvas '%s': root %d, mode %d, worldCamera %s, layer %d", Name(c).c_str(), (int)IB(mCanvasRoot, c), II(mCanvasMode, c),
            wc ? ("'" + Name(wc) + "'").c_str() : "none", go && mLayer ? II(mLayer, go) : -1);
    }
    Il2CppArray* raws = kRaw ? FindAll(kRaw) : nullptr;
    for (uintptr_t i = 0; raws && i < raws->max_length; i++) {
        Il2CppObject* r = (Il2CppObject*)raws->data[i]; if (!r) continue;
        Il2CppObject* t = GetObj(probe::mRawTex, r); Il2CppObject* cv = GetObj(probe::mGraphicCanvas, r);
        Il2CppObject* mat = probe::mMatForRender ? GetObj(probe::mMatForRender, r) : nullptr;
        Il2CppObject* go = GetObj(probe::mCompGo, r);
        Log("UILIST rawimage '%s': texture %s, canvas %s, material %s, layer %d, enabled %d", Name(r).c_str(), t ? ("'" + Name(t) + "'").c_str() : "none",
            cv ? ("'" + Name(cv) + "'").c_str() : "none", mat ? ("'" + Name(mat) + "'").c_str() : "none", go && mLayer ? II(mLayer, go) : -1, (int)IB(probe::mGetEnabled, r));
    }
    Log("UILIST %d canvases, %d raw images", cvs ? (int)cvs->max_length : 0, raws ? (int)raws->max_length : 0);
}
}  // namespace rtdump
