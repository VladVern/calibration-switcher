#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cJSON.h"
#define CONFIG_PATH "config/config.json"
#define DEFAULT_MIN_VALUE 0.50
#define DEFAULT_MAX_VALUE 2.00
typedef struct {
    double minValue;
    double maxValue;
    int toggleKey;
    char toggleKeyName[64];
} AppConfig;
static AppConfig g_config;
static HWND g_overlay = NULL;
static HBITMAP g_bitmap = NULL;
static HDC g_memoryDC = NULL;
static HGDIOBJ g_oldBitmap = NULL;
static BYTE *g_pixels = NULL;
static int g_screenWidth;
static int g_screenHeight;
static int g_screenX;
static int g_screenY;
static HHOOK g_keyboardHook;
static WORD g_originalGamma[3][256];
static BOOL g_originalGammaCaptured;
static BOOL g_gdiWasChanged;
static BOOL g_gdiAvailable;
static BOOL g_overlayAvailable;
static BOOL g_useGDI = TRUE;
static BOOL g_currentIsMax;
static double g_currentValue = 1.0;
static DWORD g_mainThreadId;
static DWORD g_targetScanCode;
static BOOL g_useScanCode;
static BOOL g_keyDown[256] = { FALSE };
static const char *g_displayMode = "GDI";

static int parse_key(const char *key) {
    if (!key || !*key)
        return 0;
    size_t len = strlen(key);
    if (len == 4 && memcmp(key, "Key", 3) == 0) {
        if (key[3] >= 'A' && key[3] <= 'Z')
            return key[3];
    }
    if (len == 6 && memcmp(key, "Digit", 5) == 0) {
        if (key[5] >= '0' && key[5] <= '9')
            return key[5];
    }
    if ((key[0] == 'F' || key[0] == 'f') && key[1]) {
        char *end = NULL;
        long n = strtol(key + 1, &end, 10);
        if (*end == '\0' && n >= 1 && n <= 24)
            return VK_F1 + (int)n - 1;
    }
    if (len == 7 && memcmp(key, "Numpad", 6) == 0) {
        if (key[6] >= '0' && key[6] <= '9')
            return VK_NUMPAD0 + key[6] - '0';
    }
    static const struct {
        const char *code;
        int vk;
    } keys[] = {
        {"Escape", VK_ESCAPE},
        {"Enter", VK_RETURN},
        {"Space", VK_SPACE},
        {"Tab", VK_TAB},
        {"Backspace", VK_BACK},
        {"Delete", VK_DELETE},
        {"Insert", VK_INSERT},
        {"ShiftLeft", VK_LSHIFT},
        {"ShiftRight", VK_RSHIFT},
        {"ControlLeft", VK_LCONTROL},
        {"ControlRight", VK_RCONTROL},
        {"AltLeft", VK_LMENU},
        {"AltRight", VK_RMENU},
        {"MetaLeft", VK_LWIN},
        {"MetaRight", VK_RWIN},
        {"ArrowUp", VK_UP},
        {"ArrowDown", VK_DOWN},
        {"ArrowLeft", VK_LEFT},
        {"ArrowRight", VK_RIGHT},
        {"Home", VK_HOME},
        {"End", VK_END},
        {"PageUp", VK_PRIOR},
        {"PageDown", VK_NEXT},
        {"CapsLock", VK_CAPITAL},
        {"NumLock", VK_NUMLOCK},
        {"ScrollLock", VK_SCROLL},
        {"Pause", VK_PAUSE},
        {"PrintScreen", VK_SNAPSHOT},
        {"ContextMenu", VK_APPS},
        {"NumpadAdd", VK_ADD},
        {"NumpadSubtract", VK_SUBTRACT},
        {"NumpadMultiply", VK_MULTIPLY},
        {"NumpadDivide", VK_DIVIDE},
        {"NumpadDecimal", VK_DECIMAL},
        {"NumpadEnter", VK_RETURN},
        {"NumpadEqual", VK_OEM_NEC_EQUAL},
        {"NumpadComma", VK_SEPARATOR},
        {"Backquote", VK_OEM_3},
        {"Minus", VK_OEM_MINUS},
        {"Equal", VK_OEM_PLUS},
        {"BracketLeft", VK_OEM_4},
        {"BracketRight", VK_OEM_6},
        {"Backslash", VK_OEM_5},
        {"Semicolon", VK_OEM_1},
        {"Quote", VK_OEM_7},
        {"Comma", VK_OEM_COMMA},
        {"Period", VK_OEM_PERIOD},
        {"Slash", VK_OEM_2},
        {"IntlBackslash", VK_OEM_102},
        {"IntlRo", VK_OEM_102},
        {"IntlYen", VK_OEM_5},
        {"Convert", VK_CONVERT},
        {"NonConvert", VK_NONCONVERT},
        {"KanaMode", VK_KANA},
        {"Lang1", VK_KANA},
        {"Lang2", VK_HANJA},
        {"Lang3", VK_JUNJA},
        {"Lang4", VK_FINAL},
        {"Lang5", VK_HANJA},
        {"AudioVolumeMute", VK_VOLUME_MUTE},
        {"AudioVolumeDown", VK_VOLUME_DOWN},
        {"AudioVolumeUp", VK_VOLUME_UP},
        {"MediaTrackNext", VK_MEDIA_NEXT_TRACK},
        {"MediaTrackPrevious", VK_MEDIA_PREV_TRACK},
        {"MediaStop", VK_MEDIA_STOP},
        {"MediaPlayPause", VK_MEDIA_PLAY_PAUSE},
        {"BrowserBack", VK_BROWSER_BACK},
        {"BrowserForward", VK_BROWSER_FORWARD},
        {"BrowserRefresh", VK_BROWSER_REFRESH},
        {"BrowserStop", VK_BROWSER_STOP},
        {"BrowserSearch", VK_BROWSER_SEARCH},
        {"BrowserFavorites", VK_BROWSER_FAVORITES},
        {"BrowserHome", VK_BROWSER_HOME},
        {"LaunchMail", VK_LAUNCH_MAIL},
        {"MediaSelect", VK_LAUNCH_MEDIA_SELECT},
        {"LaunchApp1", VK_LAUNCH_APP1},
        {"LaunchApp2", VK_LAUNCH_APP2},
        {"Help", VK_HELP},
        {"Select", VK_SELECT},
        {"Clear", VK_CLEAR},
        {"Execute", VK_EXECUTE}
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if (strcmp(key, keys[i].code) == 0)
            return keys[i].vk;
    }
    return 0;
}

static DWORD get_key_scan_code(const char *key) {
    static const DWORD letterScans[26] = {
        0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22,
        0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31,
        0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16,
        0x2F, 0x11, 0x2D, 0x15, 0x2C
    };
    static const DWORD digitScans[10] = {
        0x0B, 0x02, 0x03, 0x04, 0x05,
        0x06, 0x07, 0x08, 0x09, 0x0A
    };
    if (!key)
        return 0;
    if (strlen(key) == 4 && memcmp(key, "Key", 3) == 0) {
        char c = key[3];
        if (c >= 'A' && c <= 'Z')
            return letterScans[c - 'A'];
    }
    if (strlen(key) == 6 && memcmp(key, "Digit", 5) == 0) {
        char c = key[5];
        if (c >= '0' && c <= '9')
            return digitScans[c - '0'];
    }
    return 0;
}

static void load_config(void) {
    g_config.minValue = DEFAULT_MIN_VALUE;
    g_config.maxValue = DEFAULT_MAX_VALUE;
    g_config.toggleKey = VK_F1;
    strcpy(g_config.toggleKeyName, "F1");
    FILE *file = fopen(CONFIG_PATH, "rb");
    if (!file)
        return;
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    if (size <= 0 || size > 1024 * 1024) {
        fclose(file);
        return;
    }
    char *buffer = malloc((size_t)size + 1);
    if (!buffer) {
        fclose(file);
        return;
    }
    size_t readSize = fread(buffer, 1, (size_t)size, file);
    buffer[readSize] = '\0';
    fclose(file);
    cJSON *json = cJSON_Parse(buffer);
    free(buffer);
    if (!json)
        return;
    cJSON *minItem =
        cJSON_GetObjectItemCaseSensitive(json, "minValue");
    cJSON *maxItem =
        cJSON_GetObjectItemCaseSensitive(json, "maxValue");
    cJSON *keyItem =
        cJSON_GetObjectItemCaseSensitive(json, "toggleKey");
    if (cJSON_IsNumber(minItem))
        g_config.minValue = minItem->valuedouble;
    if (cJSON_IsNumber(maxItem))
        g_config.maxValue = maxItem->valuedouble;
    if (cJSON_IsString(keyItem) && keyItem->valuestring && strlen(keyItem->valuestring) < sizeof(g_config.toggleKeyName)) {
        int vk = parse_key(keyItem->valuestring);
        if (vk != 0) {
            g_config.toggleKey = vk;
            strcpy(
                g_config.toggleKeyName,
                keyItem->valuestring
            );
        }
    }
    cJSON_Delete(json);
    if (g_config.minValue < 0.50 || g_config.minValue > 1.00)
        g_config.minValue = DEFAULT_MIN_VALUE;
    if (g_config.maxValue < 1.00 || g_config.maxValue > 2.00)
        g_config.maxValue = DEFAULT_MAX_VALUE;
    if (g_config.minValue >= g_config.maxValue) {
        g_config.minValue = DEFAULT_MIN_VALUE;
        g_config.maxValue = DEFAULT_MAX_VALUE;
    }
}

static BOOL capture_original_gamma(void) {
    HDC hdc = GetDC(NULL);
    if (!hdc)
        return FALSE;
    BOOL result = GetDeviceGammaRamp(hdc, g_originalGamma);
    ReleaseDC(NULL, hdc);
    if (result)
        g_originalGammaCaptured = TRUE;
    return result;
}
static BOOL restore_original_gamma(void) {
    if (!g_originalGammaCaptured)
        return FALSE;
    HDC hdc = GetDC(NULL);
    if (!hdc)
        return FALSE;
    BOOL result = SetDeviceGammaRamp(hdc, g_originalGamma);
    ReleaseDC(NULL, hdc);
    if (result)
        g_gdiWasChanged = FALSE;
    return result;
}
static BOOL apply_gdi_gamma(double value) {
    if (!g_originalGammaCaptured || value <= 0.0)
        return FALSE;
    if (fabs(value - 1.0) < 0.001)
        return restore_original_gamma();
    WORD ramp[3][256];
    for (int channel = 0; channel < 3; channel++) {
        for (int i = 0; i < 256; i++) {
            double original =
                (double)g_originalGamma[channel][i];
            double normalized = original / 65535.0;
            double corrected =
                pow(normalized, 1.0 / value);
            if (corrected < 0.0)
                corrected = 0.0;
            if (corrected > 1.0)
                corrected = 1.0;
            ramp[channel][i] =
                (WORD)(corrected * 65535.0);
        }
    }
    HDC hdc = GetDC(NULL);
    if (!hdc)
        return FALSE;
    BOOL result = SetDeviceGammaRamp(hdc, ramp);
    ReleaseDC(NULL, hdc);
    if (result)
        g_gdiWasChanged = TRUE;
    return result;
}

static LRESULT CALLBACK OverlayProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_DESTROY:
            return 0;
    }
    return DefWindowProc(hwnd, message, wParam, lParam);
}
static BOOL create_overlay(void) {
    HINSTANCE instance = GetModuleHandle(NULL);
    WNDCLASSA wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = OverlayProc;
    wc.hInstance = instance;
    wc.lpszClassName = "DisplayCalibrationOverlay";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassA(&wc);
    g_screenX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    g_screenY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    g_screenWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    g_screenHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (g_screenWidth <= 0 || g_screenHeight <= 0)
        return FALSE;
    g_memoryDC = CreateCompatibleDC(NULL);
    if (!g_memoryDC)
        return FALSE;
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = g_screenWidth;
    bmi.bmiHeader.biHeight = -g_screenHeight;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    g_bitmap = CreateDIBSection(
        g_memoryDC,
        &bmi,
        DIB_RGB_COLORS,
        (void **)&g_pixels,
        NULL,
        0
    );
    if (!g_bitmap || !g_pixels)
        return FALSE;
    g_oldBitmap = SelectObject(g_memoryDC, g_bitmap);
    g_overlay = CreateWindowExA(
        WS_EX_LAYERED |
        WS_EX_TRANSPARENT |
        WS_EX_TOOLWINDOW |
        WS_EX_TOPMOST,
        wc.lpszClassName,
        "Display Calibration Overlay",
        WS_POPUP,
        g_screenX,
        g_screenY,
        g_screenWidth,
        g_screenHeight,
        NULL,
        NULL,
        instance,
        NULL
    );
    if (!g_overlay)
        return FALSE;
    ShowWindow(g_overlay, SW_HIDE);
    g_overlayAvailable = TRUE;
    return TRUE;
}
static void update_overlay(double value) {
    if (!g_overlayAvailable || !g_overlay)
        return;
    if (fabs(value - 1.0) < 0.001) {
        ShowWindow(g_overlay, SW_HIDE);
        return;
    }
    BYTE alpha;
    BYTE color;
    if (value < 1.0) {
        alpha = (BYTE)((1.0 - value) * 255.0);
        color = 0;
    } else {
        double intensity = (value - 1.0) / value;
        alpha = (BYTE)(intensity * 100.0);
        color = 255;
    }
    DWORD component = (DWORD)color * alpha / 255;
    DWORD pixel =
        ((DWORD)alpha << 24) |
        (component << 16) |
        (component << 8) |
        component;
    size_t count =
        (size_t)g_screenWidth * (size_t)g_screenHeight;
    DWORD *pixels = (DWORD *)g_pixels;
    for (size_t i = 0; i < count; i++)
        pixels[i] = pixel;
    POINT destination = { g_screenX, g_screenY };
    POINT source = { 0, 0 };
    SIZE size = { g_screenWidth, g_screenHeight };
    BLENDFUNCTION blend;
    blend.BlendOp = AC_SRC_OVER;
    blend.BlendFlags = 0;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    if (!UpdateLayeredWindow( g_overlay, NULL, &destination, &size, g_memoryDC, &source, 0, &blend, ULW_ALPHA ))
        return;
    SetWindowPos(
        g_overlay,
        HWND_TOPMOST,
        g_screenX,
        g_screenY,
        g_screenWidth,
        g_screenHeight,
        SWP_NOACTIVATE | SWP_SHOWWINDOW
    );
}

static BOOL apply_state(double value) {
    if (value < g_config.minValue)
        value = g_config.minValue;
    if (value > g_config.maxValue)
        value = g_config.maxValue;
    g_currentValue = value;
    if (g_useGDI) {
        if (apply_gdi_gamma(value))
            return TRUE;
        g_useGDI = FALSE;
        g_displayMode = "Overlay";
    }
    update_overlay(value);
    return g_overlayAvailable;
}
static void toggle_calibration(void) {
    if (!g_currentIsMax) {
        g_currentIsMax = TRUE;
        apply_state(g_config.maxValue);
    } else {
        g_currentIsMax = FALSE;
        apply_state(g_config.minValue);
    }
}

static LRESULT CALLBACK KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION) {
        KBDLLHOOKSTRUCT *key =
            (KBDLLHOOKSTRUCT *)lParam;
        BOOL keyDown =
            (wParam == WM_KEYDOWN ||
             wParam == WM_SYSKEYDOWN);
        BOOL keyUp =
            (wParam == WM_KEYUP ||
             wParam == WM_SYSKEYUP);
        BOOL isInjected =
            (key->flags & LLKHF_INJECTED) != 0;
        DWORD vk = key->vkCode;
        if (vk < 256) {
            BOOL matches = FALSE;
            if (g_useScanCode) {
                matches =
                    (key->scanCode == g_targetScanCode);
            } else {
                matches =
                    ((int)key->vkCode == g_config.toggleKey);
            }
            if (keyDown && !isInjected) {
                if (!g_keyDown[vk]) {
                    g_keyDown[vk] = TRUE;
                    if (matches)
                        toggle_calibration();
                }
            }
            if (keyUp) {
                g_keyDown[vk] = FALSE;
            }
        }
    }
    return CallNextHookEx(
        g_keyboardHook,
        nCode,
        wParam,
        lParam
    );
}

static void cleanup(void) {
    if (g_keyboardHook) {
        UnhookWindowsHookEx(g_keyboardHook);
        g_keyboardHook = NULL;
    }
    if (g_gdiWasChanged)
        restore_original_gamma();
    if (g_overlay)
        DestroyWindow(g_overlay);
    if (g_memoryDC && g_oldBitmap)
        SelectObject(g_memoryDC, g_oldBitmap);
    if (g_bitmap)
        DeleteObject(g_bitmap);
    if (g_memoryDC)
        DeleteDC(g_memoryDC);
    g_overlay = NULL;
    g_bitmap = NULL;
    g_memoryDC = NULL;
    g_pixels = NULL;
}

static BOOL WINAPI console_handler(DWORD type) {
    switch (type) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
            PostThreadMessage(
                g_mainThreadId,
                WM_QUIT,
                0,
                0
            );
            return TRUE;
        case CTRL_CLOSE_EVENT:
        case CTRL_LOGOFF_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            if (g_gdiWasChanged)
                restore_original_gamma();
            return FALSE;
    }
    return FALSE;
}

int main(void) {
    g_mainThreadId = GetCurrentThreadId();
    MSG initialMessage;
    PeekMessage(
        &initialMessage,
        NULL,
        0,
        0,
        PM_NOREMOVE
    );
    load_config();
    g_targetScanCode =
        get_key_scan_code(g_config.toggleKeyName);
    g_useScanCode =
        (g_targetScanCode != 0);
    SetConsoleCtrlHandler(console_handler, TRUE);
    capture_original_gamma();
    g_gdiAvailable = g_originalGammaCaptured;
    create_overlay();
    if (g_gdiAvailable) {
        g_useGDI = TRUE;
        g_displayMode = "GDI";
    } else {
        g_useGDI = FALSE;
        g_displayMode = "Overlay";
    }
    if (!g_gdiAvailable && !g_overlayAvailable)
        return 1;
    g_currentValue = 1.0;
    g_currentIsMax = FALSE;
    if (g_useGDI && !apply_gdi_gamma(1.0)) {
        g_useGDI = FALSE;
        g_displayMode = "Overlay";
    }
    if (!g_useGDI && !g_overlayAvailable) {
        cleanup();
        return 1;
    }
    g_keyboardHook = SetWindowsHookExA(
        WH_KEYBOARD_LL,
        KeyboardProc,
        GetModuleHandle(NULL),
        0
    );
    if (!g_keyboardHook) {
        cleanup();
        return 1;
    }
    printf("====================================\n");
    printf("     DISPLAY CALIBRATION SWITCHER\n");
    printf("====================================\n");
    printf("\n\n");
    printf("Minimum: %.2f\n", g_config.minValue);
    printf("Maximum: %.2f\n", g_config.maxValue);
    printf("Toggle key: %s\n", g_config.toggleKeyName);
    printf("\n");
    printf("Display mode: %s\n", g_displayMode);
    printf("\n");
    printf("====================================\n");
    printf("Calibration switcher is working\n");
    printf("Press %s to toggle calibration\n",
        g_config.toggleKeyName);
    printf("====================================");
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    cleanup();
    return 0;
}

// Compile
// /mingw64/bin/gcc main.c cJSON.c -o switcher.exe -luser32 -lgdi32 -static -static-libgcc