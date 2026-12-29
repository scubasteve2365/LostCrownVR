// Probe 1.0.1-probe1 (2026-11-29), included by LostCrownVRNative.cpp. Two user reports (Quest 3, Virtual Desktop):
// some hand-drawn art cutscenes show upside down, and the map screen is not visible. Log only, nothing changes, except
// the Picture tab's "Flip UI videos" row (off by default). Everything is found by name; anything missing only turns
// that probe off (HOOKMAP ... not found (optional)); VR never depends on it.
// Static read of GameAssembly.dll (buildid 17528300, RE_NOTES.md 2026-11-29):
// - VideoCanvasController (plain C# class, not a Unity object) lives in UIManager.m_videoCanvasController. It has no
//   display space field: SetDisplaySpace(World) sets the video material's float _InverseY to 1, SetDisplaySpace(UI)
//   sets it to 0. So "UI space" is read as _InverseY == 0.
// - WorldMapMenu is a plain C# class (BaseMenu), so it cannot be found as an object; its WorldMapMenuData is a
//   MonoBehaviour and is found while active, which is read as "map open".

namespace probe {

struct Rect { float x, y, w, h; };
static void *kWmMenu, *kWmData, *kVcc, *kVidCtl, *kUiMgr, *kMaterial;
static void* fUiInst;
static int oUiVcc = -1, oVccImage = -1, oVccWait = -1, oWmdCams = -1, oWmdCamObjs = -1, oVcPlayer = -1, oVcApplyScene = -1, oVcDisplay = -1, oVcAlpha = -1;
static MethodInfo *mGetEnabled, *mCompGo, *mGoActive, *mCamOrtho, *mGraphicCanvas, *mMatForRender, *mGraphicMat, *mMatHas, *mMatGetF,
    *mRawTex, *mRawGetUv, *mRawSetUv, *mMatSetF, *mGraphicColor, *mRootCanvas, *mInParent, *mVpPlaying, *mVpUrl, *mVpClip, *mVpMode, *mVpCam, *mVpTex;
static Il2CppObject *g_sInverseY, *g_sEnableAlpha;
static bool g_camOk = false, g_mapOk = false, g_vidOk = false, g_vcOk = false;

static MethodInfo* OptM(void* k, const char* kn, const char* name, int argc, const char* types = nullptr) {
    MethodInfo* m = k ? FindMethod(k, name, argc, types) : nullptr;
    Log("HOOKMAP probe %s.%s %s", kn, name, m ? "found" : "not found (optional)");
    return m;
}
static int OptF(void* k, const char* kn, const char* name) {
    void* f = k ? il2cpp_class_get_field_from_name(k, name) : nullptr;
    int off = f ? (int)il2cpp_field_get_offset(f) : -1;
    Log("HOOKMAP probe field %s.%s %s (offset 0x%X)", kn, name, f ? "found" : "not found (optional)", off);
    return off;
}
static void* OptC(const char* ns, const char* name) {
    void* k = FindClass(ns, name);
    Log("HOOKMAP probe class %s%s%s %s", ns, ns[0] ? "." : "", name, k ? "found" : "not found (optional)");
    return k;
}

static void Setup() {
    void* kBeh = FindClass("UnityEngine", "Behaviour");
    mGetEnabled = OptM(kBeh, "Behaviour", "get_enabled", 0);
    mCompGo = OptM(FindClass("UnityEngine", "Component"), "Component", "get_gameObject", 0);
    mGoActive = OptM(kGameObject, "GameObject", "get_activeInHierarchy", 0);
    mCamOrtho = OptM(kCamera, "Camera", "get_orthographic", 0);
    mRootCanvas = OptM(kCanvas, "Canvas", "get_rootCanvas", 0);
    mInParent = OptM(FindClass("UnityEngine", "Component"), "Component", "GetComponentInParent", 2, "System.Type,System.Boolean");
    g_camOk = mGetEnabled != nullptr;

    // Map
    kWmMenu = OptC("Alkawa.Gameplay", "WorldMapMenu");
    if (kWmMenu) Log("HOOKMAP probe WorldMapMenu is a plain C# class (BaseMenu): map open/close is read from WorldMapMenuData being active");
    kWmData = OptC("Alkawa.Gameplay", "WorldMapMenuData");
    oWmdCams = OptF(kWmData, "WorldMapMenuData", "m_minimapCameraComponentsCache");
    oWmdCamObjs = OptF(kWmData, "WorldMapMenuData", "m_minimapCameras");
    g_mapOk = kWmData && mCompGo && mGoActive;

    // UI videos
    kUiMgr = OptC("Alkawa.Gameplay", "UIManager");
    void* par = kUiMgr ? il2cpp_class_get_parent(kUiMgr) : nullptr;
    fUiInst = par ? il2cpp_class_get_field_from_name(par, "m_instance") : nullptr;
    Log("HOOKMAP probe field Singleton<UIManager>.m_instance %s", fUiInst ? "found" : "not found (optional)");
    oUiVcc = OptF(kUiMgr, "UIManager", "m_videoCanvasController");
    kVcc = OptC("", "VideoCanvasController");
    oVccImage = OptF(kVcc, "VideoCanvasController", "m_videoImage");
    oVccWait = OptF(kVcc, "VideoCanvasController", "m_videoToWaitCount");
    void* kGraphic = FindClass("UnityEngine.UI", "Graphic");
    void* kRaw = FindClass("UnityEngine.UI", "RawImage");
    mGraphicCanvas = OptM(kGraphic, "Graphic", "get_canvas", 0);
    mMatForRender = OptM(kGraphic, "Graphic", "get_materialForRendering", 0);
    mGraphicMat = OptM(kGraphic, "Graphic", "get_material", 0);
    mRawTex = OptM(kRaw, "RawImage", "get_texture", 0);
    mRawGetUv = OptM(kRaw, "RawImage", "get_uvRect", 0);
    mRawSetUv = OptM(kRaw, "RawImage", "set_uvRect", 1);
    kMaterial = FindClass("UnityEngine", "Material");
    mMatHas = OptM(kMaterial, "Material", "HasProperty", 1, "System.String");
    mMatGetF = OptM(kMaterial, "Material", "GetFloat", 1, "System.String");
    mMatSetF = OptM(kMaterial, "Material", "SetFloat", 2, "System.String,System.Single");
    mGraphicColor = OptM(kGraphic, "Graphic", "get_color", 0);
    g_sInverseY = Keep(il2cpp_string_new("_InverseY"));
    g_sEnableAlpha = Keep(il2cpp_string_new("_EnableAlpha"));
    g_vidOk = fUiInst && oUiVcc >= 0 && oVccImage >= 0 && mCompGo && mGoActive && mGetEnabled && mGraphicCanvas && mRawGetUv && mRawTex;

    // VideoController / VideoPlayer
    kVidCtl = OptC("Alkawa.Gameplay", "VideoController");
    oVcPlayer = OptF(kVidCtl, "VideoController", "m_videoPlayer");
    oVcApplyScene = OptF(kVidCtl, "VideoController", "m_applyVideoOnSceneObject");
    oVcDisplay = OptF(kVidCtl, "VideoController", "m_displayObject");
    oVcAlpha = OptF(kVidCtl, "VideoController", "m_usedForAlpha");
    void* kVp = FindClass("UnityEngine.Video", "VideoPlayer");
    mVpPlaying = OptM(kVp, "VideoPlayer", "get_isPlaying", 0);
    mVpUrl = OptM(kVp, "VideoPlayer", "get_url", 0);
    mVpClip = OptM(kVp, "VideoPlayer", "get_clip", 0);
    mVpMode = OptM(kVp, "VideoPlayer", "get_renderMode", 0);
    mVpCam = OptM(kVp, "VideoPlayer", "get_targetCamera", 0);
    mVpTex = OptM(kVp, "VideoPlayer", "get_targetTexture", 0);
    g_vcOk = kVidCtl && oVcPlayer >= 0 && mVpPlaying;
    Log("PROBE ready: cameras %s, map %s, UI videos %s, video players %s", g_camOk ? "on" : "off", g_mapOk ? "on" : "off", g_vidOk ? "on" : "off", g_vcOk ? "on" : "off");
}

static std::string TargetName(Il2CppObject* t) { return t ? "'" + Name(t) + "'" : std::string("screen"); }
static bool ActiveGo(Il2CppObject* comp) { Il2CppObject* go = GetObj(mCompGo, comp); return go && IB(mGoActive, go); }

// ---------------------------------------------------------------- 1. cameras in each Render call
enum { KGame, KGameSkipped, KTarget, KUi, KNotSent };
static const char* KindName(int k) {
    return k == KGame ? "game camera (sent as the eyes)" : k == KGameSkipped ? "game camera (its flat render skipped, the eyes replace it)" : k == KTarget ? "has a target texture (left alone)"
         : k == KUi ? "the game's UICamera (screen only; its canvases are moved to the HUD camera)" : "NOT SENT TO HEADSET (draws to the screen only)";
}
struct CamEntry { Il2CppObject* cam; uint32_t frames; int kind; };
static CamEntry g_cams[48]; static int g_camN = 0; static bool g_camFull = false;
static double g_camReportAt = 0;
static void LogCam(Il2CppObject* c, int kind, const char* what) {
    Il2CppObject* t = GetObj(mCamGetTarget, c);
    Log("CAMPROBE %s '%s': depth %.1f, target %s, cullingMask 0x%X, enabled %d: %s", what, Name(c).c_str(), IF(mCamGetDepth, c), TargetName(t).c_str(),
        II(mCamGetMask, c), (int)IB(mGetEnabled, c), KindName(kind));
}
static void Cameras(Il2CppArray* items, int n, Il2CppObject* game, bool gameSkipped, Il2CppObject* uiCam) {
    if (!g_camOk) return;
    for (int i = 0; i < n; i++) {
        Il2CppObject* c = (Il2CppObject*)items->data[i];
        if (!c || c == g_eyeCam[0] || c == g_eyeCam[1] || c == g_hudCam) continue;
        int kind = c == game ? (gameSkipped ? KGameSkipped : KGame) : GetObj(mCamGetTarget, c) ? KTarget : (uiCam && c == uiCam) ? KUi : KNotSent;
        int k = 0;
        for (; k < g_camN; k++) if (g_cams[k].cam == c) break;
        if (k == g_camN) {
            if (g_camN == 48) { if (!g_camFull) { g_camFull = true; Log("CAMPROBE table full (48 cameras): later cameras not logged"); } continue; }
            g_cams[g_camN++] = {c, 0, kind};
            LogCam(c, kind, "new camera");
        } else if (g_cams[k].kind != kind && !(g_cams[k].kind <= KGameSkipped && kind <= KGameSkipped)) {
            g_cams[k].kind = kind;
            LogCam(c, kind, "camera changed");
        }
        g_cams[k].frames++;
    }
    double now = Now();
    if (now < g_camReportAt) return;
    g_camReportAt = now + 5.0;
    for (int k = 0; k < g_camN; k++) {
        if (g_cams[k].kind == KNotSent && g_cams[k].frames && Alive(g_cams[k].cam))
            Log("CAMPROBE NOT SENT TO HEADSET '%s' rendered %u times in the last 5 s", Name(g_cams[k].cam).c_str(), g_cams[k].frames);
        g_cams[k].frames = 0;
    }
}

// ---------------------------------------------------------------- 2. map
static bool g_mapOpen = false;
struct MapCam { Il2CppObject* cam; int enabled; };
static MapCam g_mapCams[16]; static int g_mapCamN = 0;
static Il2CppObject* g_mapData = nullptr;
static void LogCanvas(const char* what, Il2CppObject* cv) {
    if (!cv || !Alive(cv)) { Log("MAPPROBE %s: none", what); return; }
    Il2CppObject* wc = GetObj(mCanvasGetCam, cv);
    int mode = II(mCanvasMode, cv);
    Log("MAPPROBE %s '%s': root %d, render mode %d (%s), worldCamera %s%s", what, Name(cv).c_str(), (int)IB(mCanvasRoot, cv), mode,
        mode == 0 ? "Screen Space Overlay" : mode == 1 ? "Screen Space Camera" : "World Space", wc ? ("'" + Name(wc) + "'").c_str() : "none",
        (wc && wc == g_hudCam) ? " (moved to the HUD camera by MoveCanvases)" : "");
}
static void Map() {
    if (!g_mapOk) return;
    Il2CppArray* all = FindAll(kWmData);
    Il2CppObject* d = nullptr;
    for (uintptr_t i = 0; all && i < all->max_length; i++) { Il2CppObject* o = (Il2CppObject*)all->data[i]; if (o && Alive(o) && ActiveGo(o)) { d = o; break; } }
    bool open = d != nullptr;
    if (open != g_mapOpen) {
        g_mapOpen = open; g_mapCamN = 0; g_mapData = d;
        Log("MAPPROBE map menu %s%s%s", open ? "OPEN (WorldMapMenuData '" : "closed", open ? Name(d).c_str() : "", open ? "' active)" : "");
        if (open) {
            Il2CppObject* cv = mInParent ? P<Il2CppObject* (*)(Il2CppObject*, Il2CppObject*, bool, MethodInfo*)>(mInParent)(d, TypeOf(kCanvas), true, mInParent) : nullptr;
            LogCanvas("map's own canvas", cv);
            if (cv && mRootCanvas) LogCanvas("map's root canvas", GetObj(mRootCanvas, cv));
            Il2CppArray* cvs = FindAll(kCanvas);
            int roots = 0;
            for (uintptr_t i = 0; cvs && i < cvs->max_length; i++) { Il2CppObject* c = (Il2CppObject*)cvs->data[i]; if (c && IB(mCanvasRoot, c)) { roots++; LogCanvas("active root canvas", c); } }
            Log("MAPPROBE %d active root canvases while the map is open; GameObject[] m_minimapCameras has %d", roots,
                oWmdCamObjs >= 0 && Fld<Il2CppArray*>(d, oWmdCamObjs) ? (int)Fld<Il2CppArray*>(d, oWmdCamObjs)->max_length : -1);
        }
    }
    if (!open || oWmdCams < 0) return;
    Il2CppArray* cams = Fld<Il2CppArray*>(d, oWmdCams);
    if (!cams) { static int noCache = 0; if (noCache++ < 3) Log("MAPPROBE m_minimapCameraComponentsCache is empty (null)"); return; }
    for (uintptr_t i = 0; i < cams->max_length; i++) {
        Il2CppObject* c = (Il2CppObject*)cams->data[i];
        if (!c || !Alive(c)) continue;
        int en = (int)IB(mGetEnabled, c) + 2 * (int)ActiveGo(c);
        int k = 0; for (; k < g_mapCamN; k++) if (g_mapCams[k].cam == c) break;
        if (k < g_mapCamN && g_mapCams[k].enabled == en) continue;
        if (k == g_mapCamN) { if (g_mapCamN == 16) continue; g_mapCams[g_mapCamN++] = {c, en}; } else g_mapCams[k].enabled = en;
        Il2CppObject* t = GetObj(mCamGetTarget, c);
        Log("MAPPROBE minimap camera %d '%s': enabled %d, object active %d, depth %.1f, target %s, cullingMask 0x%X, orthographic %d",
            (int)i, Name(c).c_str(), en & 1, en >> 1, IF(mCamGetDepth, c), TargetName(t).c_str(), II(mCamGetMask, c), mCamOrtho ? (int)IB(mCamOrtho, c) : -1);
    }
}

// ---------------------------------------------------------------- 3. UI videos (VideoCanvasController) and the flip test
struct VidState { int active; Il2CppObject* root; int mode; Rect uv; int hasInv; float inv; Il2CppObject* tex; int w, h; int wait; Il2CppObject* cam; };
static VidState g_vid{-1};
static Il2CppObject* g_flipImg = nullptr; static Rect g_flipOrig{0, 0, 1, 1};
static Il2CppObject* g_invMat = nullptr;  // video material whose _InverseY the fix set to 1 (game wrote 0)
static bool g_opaqueOn = false;
static Il2CppObject* UiManager() { Il2CppObject* o = nullptr; if (fUiInst) il2cpp_field_static_get_value(fUiInst, &o); return o; }
static int TexDim(Il2CppObject* t, const char* which) {
    if (!t) return 0;
    MethodInfo* m = FindMethod(il2cpp_object_get_class(t), which, 0);
    return m ? II(m, t) : -1;
}
static void Restore(const char* why) {
    if (!g_flipImg) return;
    if (Alive(g_flipImg) && mRawSetUv) { P<void (*)(Il2CppObject*, Rect, MethodInfo*)>(mRawSetUv)(g_flipImg, g_flipOrig, mRawSetUv);
        Log("VIDEOFIX uvRect put back (%.2f %.2f %.2f %.2f): %s", g_flipOrig.x, g_flipOrig.y, g_flipOrig.w, g_flipOrig.h, why); }
    g_flipImg = nullptr;
}
static void SetInv(Il2CppObject* mat, float v) { P<void (*)(Il2CppObject*, Il2CppObject*, float, MethodInfo*)>(mMatSetF)(mat, g_sInverseY, v, mMatSetF); }
static void RestoreInv(const char* why) {
    if (!g_invMat) return;
    if (Alive(g_invMat)) { SetInv(g_invMat, 0.0f); Log("VIDEOFIX _InverseY put back to 0 on '%s': %s", Name(g_invMat).c_str(), why); }
    g_invMat = nullptr;
}
static void SetOpaque(bool on, const char* why) {
    if (on == g_opaqueOn) return;
    g_opaqueOn = on; lcxr::SetHudOpaque(on);
    Log("VIDEOFIX HUD layer %s: %s", on ? "OPAQUE (covers the stage, no see-through)" : "normal (see-through where the HUD is clear)", why);
}
static void Video() {
    if (!g_vidOk) return;
    Il2CppObject* ui = UiManager();
    Il2CppObject* vcc = (ui && Alive(ui)) ? Fld<Il2CppObject*>(ui, oUiVcc) : nullptr;
    Il2CppObject* img = vcc ? Fld<Il2CppObject*>(vcc, oVccImage) : nullptr;
    if (img && !Alive(img)) img = nullptr;
    VidState s{};
    Il2CppObject* mat = nullptr;
    if (img) {
        s.active = (IB(mGetEnabled, img) && ActiveGo(img)) ? 1 : 0;
        Il2CppObject* cv = GetObj(mGraphicCanvas, img);
        s.root = (cv && mRootCanvas) ? GetObj(mRootCanvas, cv) : cv;
        s.mode = (s.root && Alive(s.root)) ? II(mCanvasMode, s.root) : -1;
        s.uv = P<Rect (*)(Il2CppObject*, MethodInfo*)>(mRawGetUv)(img, mRawGetUv);
        mat = mMatForRender ? GetObj(mMatForRender, img) : nullptr;
        if (mat && Alive(mat) && mMatHas && mMatGetF) {
            s.hasInv = P<bool (*)(Il2CppObject*, Il2CppObject*, MethodInfo*)>(mMatHas)(mat, g_sInverseY, mMatHas) ? 1 : 0;
            s.inv = s.hasInv ? P<float (*)(Il2CppObject*, Il2CppObject*, MethodInfo*)>(mMatGetF)(mat, g_sInverseY, mMatGetF) : -1;
        } else { s.hasInv = -1; s.inv = -1; }
        s.tex = GetObj(mRawTex, img);
        if (s.tex && !Alive(s.tex)) s.tex = nullptr;
        if (s.tex && (s.tex != g_vid.tex)) { s.w = TexDim(s.tex, "get_width"); s.h = TexDim(s.tex, "get_height"); } else { s.w = g_vid.w; s.h = g_vid.h; }
        s.wait = oVccWait >= 0 ? Fld<int>(vcc, oVccWait) : -1;
        s.cam = (s.root && Alive(s.root)) ? GetObj(mCanvasGetCam, s.root) : nullptr;
    } else s.active = -1;
    bool changed = s.active != g_vid.active || s.root != g_vid.root || s.mode != g_vid.mode || memcmp(&s.uv, &g_vid.uv, sizeof(Rect)) != 0 ||
                   s.hasInv != g_vid.hasInv || s.inv != g_vid.inv || s.tex != g_vid.tex || s.wait != g_vid.wait;
    if (changed) {
        if (!img) Log("VIDEOPROBE VideoCanvasController: %s", ui ? (vcc ? "no live m_videoImage" : "UIManager has no m_videoCanvasController") : "no UIManager yet");
        else {
            Il2CppObject* wc = (s.root && Alive(s.root)) ? GetObj(mCanvasGetCam, s.root) : nullptr;
            Il2CppObject* baseMat = mGraphicMat ? GetObj(mGraphicMat, img) : nullptr;
            float ea = (mat && Alive(mat) && mMatHas && mMatGetF && P<bool (*)(Il2CppObject*, Il2CppObject*, MethodInfo*)>(mMatHas)(mat, g_sEnableAlpha, mMatHas))
                ? P<float (*)(Il2CppObject*, Il2CppObject*, MethodInfo*)>(mMatGetF)(mat, g_sEnableAlpha, mMatGetF) : -1;
            Color col = mGraphicColor ? P<Color (*)(Il2CppObject*, MethodInfo*)>(mGraphicColor)(img, mGraphicColor) : Color{-1, -1, -1, -1};
            Log("VIDEOPROBE video image colour %.2f %.2f %.2f alpha %.2f, material _EnableAlpha %.2f (-1 = none)", col.r, col.g, col.b, col.a, ea);
            Log("VIDEOPROBE VideoCanvasController image '%s': active %d, display space %s (_InverseY %s %.2f on material '%s'%s), root canvas '%s' render mode %d worldCamera %s%s, uvRect %.2f %.2f %.2f %.2f, texture %s %dx%d, videos to wait %d",
                Name(img).c_str(), s.active, s.hasInv == 1 ? (s.inv > 0.5f ? "World (game flips Y)" : "UI (no flip)") : "unknown",
                s.hasInv == 1 ? "present" : s.hasInv == 0 ? "MISSING" : "unread", s.inv, mat ? Name(mat).c_str() : "none",
                (baseMat && baseMat != mat) ? (", base material '" + Name(baseMat) + "'").c_str() : "",
                s.root ? Name(s.root).c_str() : "none", s.mode, wc ? ("'" + Name(wc) + "'").c_str() : "none", (wc && wc == g_hudCam) ? " (the HUD camera)" : "",
                s.uv.x, s.uv.y, s.uv.w, s.uv.h, s.tex ? ("'" + Name(s.tex) + "'").c_str() : "none", s.w, s.h, s.wait);
        }
    }
    g_vid = s;
    // Build 15 fix. The game flips a UI video itself (_InverseY 1) when a camera draws it (World display space) and not
    // when it is drawn as a Screen Space Overlay (UI space, _InverseY 0). In VR the mod moves that overlay canvas onto
    // its HUD camera, so the picture is drawn by a camera but keeps the overlay setting: upside down. Mode 1 does what
    // the game does for camera-drawn video (sets _InverseY to 1), mode 2 flips the RawImage's uvRect instead.
    bool onHud = img && s.active == 1 && s.cam && s.cam == g_hudCam;
    bool uiSpace = onHud && s.hasInv == 1 && (s.inv < 0.5f || (g_invMat && g_invMat == mat));
    if (!(onHud && g_set.videoFix == 1 && mMatSetF && mat)) RestoreInv(!onHud ? "video not shown on the HUD camera" : "video fix not 1");
    else if (g_invMat && g_invMat != mat) RestoreInv("another material");
    if (onHud && g_set.videoFix == 1 && mMatSetF && mat && uiSpace && s.inv < 0.5f) {
        static int sets = 0;
        SetInv(mat, 1.0f); g_invMat = mat; g_vid.inv = 1.0f;
        if (sets++ < 20) Log("VIDEOFIX _InverseY set to 1 on '%s' (the game's own flip for camera-drawn video): video drawn by the HUD camera", Name(mat).c_str());
    }
    SetOpaque(onHud && g_set.videoOpaque != 0, !onHud ? "no video on the HUD camera" : g_set.videoOpaque ? "story video shown" : "video opaque off");
    bool want = onHud && g_set.videoFix == 2 && s.hasInv == 1 && s.inv < 0.5f && mRawSetUv;
    if (!want) { Restore(g_set.videoFix != 2 ? "video fix not 2" : "video not shown on the HUD camera"); return; }
    if (g_flipImg && g_flipImg != img) Restore("another image");
    if (g_flipImg == img && s.uv.h < 0) return;  // still flipped
    if (s.uv.h > 0) g_flipOrig = s.uv;
    Rect f{g_flipOrig.x, g_flipOrig.y + g_flipOrig.h, g_flipOrig.w, -g_flipOrig.h};
    P<void (*)(Il2CppObject*, Rect, MethodInfo*)>(mRawSetUv)(img, f, mRawSetUv);
    g_flipImg = img;
    Log("VIDEOFIX uvRect flipped (video fix 2): %.2f %.2f %.2f %.2f -> %.2f %.2f %.2f %.2f",
        g_flipOrig.x, g_flipOrig.y, g_flipOrig.w, g_flipOrig.h, f.x, f.y, f.w, f.h);
}

// ---------------------------------------------------------------- 3b. VideoController: a VideoPlayer starts or stops
struct VcEntry { Il2CppObject* vc; bool playing; };
static VcEntry g_vcs[24]; static int g_vcN = 0;
static void Players() {
    if (!g_vcOk) return;
    Il2CppArray* all = FindAll(kVidCtl);
    for (uintptr_t i = 0; all && i < all->max_length; i++) {
        Il2CppObject* vc = (Il2CppObject*)all->data[i]; if (!vc || !Alive(vc)) continue;
        Il2CppObject* vp = Fld<Il2CppObject*>(vc, oVcPlayer);
        bool playing = vp && Alive(vp) && IB(mVpPlaying, vp);
        int k = 0; for (; k < g_vcN; k++) if (g_vcs[k].vc == vc) break;
        if (k == g_vcN) { if (g_vcN == 24) { k = i % 24; } else g_vcN++; g_vcs[k] = {vc, false}; }
        if (playing == g_vcs[k].playing) continue;
        g_vcs[k].playing = playing;
        if (!playing) { Log("VIDEOPROBE VideoController '%s': video stopped", Name(vc).c_str()); continue; }
        Il2CppObject* clip = mVpClip ? GetObj(mVpClip, vp) : nullptr;
        Il2CppObject* url = mVpUrl ? GetObj(mVpUrl, vp) : nullptr;
        int mode = mVpMode ? II(mVpMode, vp) : -1;
        Il2CppObject* tt = mVpTex ? GetObj(mVpTex, vp) : nullptr;
        Il2CppObject* tc = mVpCam ? GetObj(mVpCam, vp) : nullptr;
        Il2CppObject* disp = oVcDisplay >= 0 ? Fld<Il2CppObject*>(vc, oVcDisplay) : nullptr;
        static const char* modes[] = {"CameraFarPlane", "CameraNearPlane", "RenderTexture", "MaterialOverride", "APIOnly"};
        Log("VIDEOPROBE VideoController '%s': video STARTED, clip %s, url '%s', renderMode %d (%s), targetTexture %s, targetCamera %s, applyVideoOnSceneObject %d, displayObject %s, usedForAlpha %d",
            Name(vc).c_str(), clip ? ("'" + Name(clip) + "'").c_str() : "none", url ? Str(url).c_str() : "", mode, mode >= 0 && mode < 5 ? modes[mode] : "?",
            tt ? ("'" + Name(tt) + "'").c_str() : "none", tc ? ("'" + Name(tc) + "'").c_str() : "none",
            oVcApplyScene >= 0 ? (int)Fld<bool>(vc, oVcApplyScene) : -1, (disp && Alive(disp)) ? ("'" + Name(disp) + "'").c_str() : "none",
            oVcAlpha >= 0 ? (int)Fld<bool>(vc, oVcAlpha) : -1);
    }
}

static void Tick(int framesSeen) {
    bool slow = (framesSeen % 36) == 0;
    if (slow) { Map(); Players(); }
    if (slow || g_set.videoFix || g_set.videoOpaque || g_flipImg || g_invMat) Video();
}

}  // namespace probe
