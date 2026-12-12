#pragma once

#ifndef NEVERLOSE_SDK_HPP
#define NEVERLOSE_SDK_HPP

#include <cstdint>
#include <cstring>
#include <cstddef>
#include <cmath>
#include <algorithm>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

namespace nl {

struct NLString {
    union {
        char     buf[16];
        char*    heap_ptr;
    };
    uint32_t length;
    uint32_t capacity;

    const char* c_str() const {
        if (capacity <= 15)
            return buf;
        return heap_ptr;
    }

    bool is_sso() const { return capacity <= 15; }

    bool empty() const { return length == 0; }

    bool write_sso(const char* text) {
        if (!text) text = "";
        size_t len = strlen(text);
        if (len > 15) len = 15;

        memset(buf, 0, 16);
        memcpy(buf, text, len);
        length   = static_cast<uint32_t>(len);
        capacity = 15;
        return true;
    }
};
static_assert(sizeof(NLString) == 0x18, "NLString must be 0x18 bytes (MSVC SSO layout)");

struct Vec2 {
    float x, y;
    Vec2() : x(0.f), y(0.f) {}
    Vec2(float x_, float y_) : x(x_), y(y_) {}
};

struct Vec4 {
    float x, y, w, h;
    Vec4() : x(0.f), y(0.f), w(0.f), h(0.f) {}
    Vec4(float x_, float y_, float w_, float h_) : x(x_), y(y_), w(w_), h(h_) {}
};

struct Color {
    uint8_t r, g, b, a;
    Color() : r(255), g(255), b(255), a(255) {}
    Color(uint8_t r_, uint8_t g_, uint8_t b_, uint8_t a_ = 255)
        : r(r_), g(g_), b(b_), a(a_) {}
};

namespace addr {

    constexpr uintptr_t GLOBAL_CONTEXT_PTR      = 0x4252194C;
    constexpr uintptr_t SECURITY_COOKIE         = 0x42262700;

    constexpr uint32_t  CTX_MEMBER_1528         = 0x1528;
    constexpr uint32_t  CTX_UI_STATE            = 0x1E58;
    constexpr uint32_t  CTX_TEXT_CONTAINER      = 0x3D2C;

    constexpr uintptr_t FN_TEXT_LABEL_RENDER    = 0x41CA67C0;
    constexpr uintptr_t FN_PROFILE_TILL_VALUE   = 0x41CBCDF0;
    constexpr uintptr_t FN_UI_ELEMENT_INSERT    = 0x41C60520;
    constexpr uintptr_t FN_UI_ELEMENT_FINALIZE  = 0x41CC42C0;
    constexpr uintptr_t FN_UI_TREE_NODE_CREATE  = 0x42010242;
    constexpr uintptr_t FN_UI_CURSOR_BEGIN      = 0x41C61BC0;
    constexpr uintptr_t FN_UI_CURSOR_Y_ADVANCE  = 0x41C78E60;
    constexpr uintptr_t FN_UI_SET_CURSOR_Y      = 0x41C77110;
    constexpr uintptr_t FN_UI_GROUP_SEPARATOR   = 0x41C96EB0;
    constexpr uintptr_t FN_TEXT_WIDTH_MEASURE   = 0x41CB0090;
    constexpr uintptr_t FN_GET_CURRENT_NODE     = 0x412E95B0;
    constexpr uintptr_t FN_TEXTURE_DRAW         = 0x41C58C10;

    constexpr uintptr_t IAT_SHELL_EXECUTE_A     = 0x421B8FD8;

    constexpr uintptr_t CHAT_BACKEND_PTR        = 0x4250064C;
    constexpr uintptr_t CHAT_INPUT_BUFFER       = 0x42507810;
    constexpr uintptr_t CHAT_SEND_CLEAR_SITE    = 0x4152609A;
    constexpr uintptr_t CHAT_SEND_CLEAR_RETURN  = 0x415260A1;
    constexpr uintptr_t CHAT_ARROW_SITE         = 0x41525F58;
    constexpr uintptr_t CHAT_ARROW_RETURN       = 0x41525FA2;

    constexpr uint32_t  CHAT_ENTRY_SIZE         = 0x50;
    constexpr uint32_t  CHAT_ENTRY_USERNAME     = 0x00;
    constexpr uint32_t  CHAT_ENTRY_MESSAGE      = 0x18;
    constexpr uint32_t  CHAT_ENTRY_TIME         = 0x30;
    constexpr uint32_t  CHAT_ENTRY_COLOR        = 0x48;
    constexpr uint32_t  CHAT_VEC_BEGIN_OFFSET   = 0x18;
    constexpr uint32_t  CHAT_VEC_END_OFFSET     = 0x1C;
    constexpr uint32_t  CHAT_VEC_CAP_OFFSET     = 0x20;

    constexpr uintptr_t CLANTAG_FRAME_BEGIN     = 0x42506C04;
    constexpr uintptr_t CLANTAG_FRAME_END       = 0x42506C08;

    constexpr uintptr_t CHAT_WIDGET_LOAD        = 0x41607EED;
    constexpr uintptr_t CHAT_WIDGET_VISIBILITY  = 0x41607F22;
    constexpr uintptr_t CHAT_WIDGET_RENDER      = 0x41607F72;
    constexpr uintptr_t CHAT_MSG_HANDLER        = 0x41CC400C;
    constexpr uintptr_t CHAT_UI_CALLBACK        = 0x41CC41CD;
    constexpr uintptr_t CHAT_WIDGET_OBJ_PTR     = 0x424B4710;

    namespace orig {
        constexpr uint8_t CHAT_WIDGET_LOAD[]       = { 0xA1, 0x10, 0x47, 0x4B, 0x42 };
        constexpr uint8_t CHAT_WIDGET_VISIBILITY[] = { 0x80, 0xB0, 0xE0, 0x10, 0x00, 0x00, 0x01 };
        constexpr uint8_t CHAT_WIDGET_RENDER[]     = { 0xE8, 0x29, 0x3A, 0x6A, 0x00 };
        constexpr uint8_t CHAT_MSG_HANDLER[]       = { 0xE8, 0x8F, 0x79, 0xF9, 0xFF };
        constexpr uint8_t CHAT_UI_CALLBACK[]       = { 0xE8, 0x0E, 0xF6, 0xF9, 0xFF };
        constexpr uint8_t CHAT_SEND_CLEAR[]        = { 0xC6, 0x05, 0x10, 0x78, 0x50, 0x42, 0x00 };
        constexpr uint8_t CHAT_ARROW[]             = { 0x84, 0xC0, 0x74, 0x46, 0xB8 };
    }

    constexpr uintptr_t MAIN_LOGO_ADDR_0        = 0x4160555E;
    constexpr uintptr_t MAIN_LOGO_ADDR_1        = 0x41605558;
    constexpr uintptr_t MAIN_LOGO_ADDR_2        = 0x41605576;
    constexpr uintptr_t MAIN_LOGO_ADDR_3        = 0x41605570;
    constexpr uint32_t  MAIN_LOGO_KEY_0         = 0xD7E76FF9;
    constexpr uint32_t  MAIN_LOGO_KEY_1         = 0xBA5A7287;
    constexpr uint32_t  MAIN_LOGO_KEY_2         = 0x2D725D76;
    constexpr uint32_t  MAIN_LOGO_KEY_3         = 0x4066CCAE;

    constexpr uintptr_t ABOUT_LOGO_ADDR_0       = 0x4151B301;
    constexpr uintptr_t ABOUT_LOGO_ADDR_1       = 0x4151B2FA;
    constexpr uintptr_t ABOUT_LOGO_ADDR_2       = 0x4151B31B;
    constexpr uint32_t  ABOUT_LOGO_KEY_0        = 0x4EE22AB1;
    constexpr uint32_t  ABOUT_LOGO_KEY_1        = 0x2DB6684B;
    constexpr uint32_t  ABOUT_LOGO_KEY_2        = 0xF8009786;

    constexpr uintptr_t PROFILE_PADDING_0       = 0x420A4800;
    constexpr uintptr_t PROFILE_PADDING_1       = 0x420A4804;
    constexpr uintptr_t PROFILE_TILL_LABEL_FN   = 0x41CA67C0;
    constexpr uintptr_t PROFILE_TILL_VALUE_FN   = 0x41CBCDF0;

    struct PatchSite {
        uintptr_t address;
        uint8_t   size;
    };

    constexpr PatchSite ABOUT_PATCHES[] = {
        { 0x4151B37E, 5 },
        { 0x4151B3A1, 8 },
        { 0x4151B3D3, 8 },
        { 0x4151B3BB, 5 },
        { 0x4151B4DE, 5 },
        { 0x4151B53B, 5 },
        { 0x4151B50C, 5 },
        { 0x4151B698, 5 },
        { 0x4151B6F2, 5 },
        { 0x4151B6C6, 5 },
        { 0x4151B8BA, 5 },
        { 0x4151B915, 5 },
        { 0x4151B8E8, 5 },
        { 0x4151BA4F, 5 },
        { 0x4151BAAC, 5 },
        { 0x4151BA7D, 5 },
        { 0x4151BD3E, 18 },
        { 0x4151BD6F, 5 },
        { 0x4151BDB5, 5 },
    };
    constexpr size_t ABOUT_PATCH_COUNT = sizeof(ABOUT_PATCHES) / sizeof(ABOUT_PATCHES[0]);

    constexpr PatchSite PROFILE_PATCHES[] = {
        { 0x41606BCD, 5 },
        { 0x41605B77, 4 },
        { 0x41606F3C, 5 },
        { 0x41606D28, 5 },
        { 0x41606DE6, 5 },
        { 0x41606E7C, 5 },
    };
    constexpr size_t PROFILE_PATCH_COUNT = sizeof(PROFILE_PATCHES) / sizeof(PROFILE_PATCHES[0]);

    struct URLSite {
        uintptr_t address;
        uintptr_t return_addr;
        uint8_t   patch_size;
    };

    constexpr URLSite URL_SITES[] = {
        { 0x415395BD, 0x415395CE, 17 },
        { 0x41B5EC30, 0x41B5EC44, 20 },
        { 0x41B5EE67, 0x41B5EE7B, 20 },
    };
    constexpr size_t URL_SITE_COUNT = sizeof(URL_SITES) / sizeof(URL_SITES[0]);

    constexpr uintptr_t NADE_INDICATOR_CALL     = 0x413D68B0;
    constexpr uintptr_t NADE_OFFSCREEN_PLATE    = 0x413D69D2;
    constexpr uintptr_t NADE_TEXT_CALL          = 0x413D6CC5;
    constexpr uintptr_t NADE_ICON_OFFSET        = 0x413D6FAB;
    constexpr uintptr_t NADE_ICON_SIZE          = 0x413D6FB2;
    constexpr uintptr_t NADE_ARC_STORE          = 0x413D713C;
    constexpr uintptr_t NADE_ARC_THICKNESS      = 0x413D714F;
    constexpr uintptr_t NADE_ARC_ENDPOINT       = 0x413D7157;
    constexpr uintptr_t NADE_ARC_RADIUS         = 0x413D715F;
    constexpr uintptr_t NADE_ARC_CAP_1          = 0x41C56C9E;
    constexpr uintptr_t NADE_ARC_CAP_2          = 0x41C56D64;

    constexpr uintptr_t FLOAT_CONST_UI_SCALE    = 0x4205A518;

}

namespace ui_hash {

    constexpr uint32_t MAIN_WINDOW              = 0x00000000;
    constexpr uint32_t SIDEBAR                  = 0x270DB796;
    constexpr uint32_t MAIN_CONTENT             = 0x59E439ED;
    constexpr uint32_t HEADER                   = 0x34EE1377;
    constexpr uint32_t LOGO_HEADER              = 0x3B8D65F8;
    constexpr uint32_t SIDEBAR_AVATAR           = 0x41E021CA;
    constexpr uint32_t SIDEBAR_LIST             = 0x4E37DF28;

    constexpr uint32_t TAB_RAGEBOT              = 0x8E7D5B74;
    constexpr uint32_t TAB_ANTI_AIM             = 0x0E8B7643;
    constexpr uint32_t TAB_LEGITBOT             = 0x5E9E2857;

    constexpr uint32_t TAB_WORLD                = 0xD793AD59;

    constexpr uint32_t TAB_MAIN                 = 0xE317F7E4;

    constexpr uint32_t TAB_SCRIPTS              = 0xAFE47FA6;
    constexpr uint32_t TAB_CONFIGS              = 0x309390AB;

    constexpr uint32_t RAGEBOT_MAIN             = 0x3182A7B3;
    constexpr uint32_t RAGEBOT_ACCURACY         = 0x00CDA449;
    constexpr uint32_t RAGEBOT_SAFETY           = 0x4CBC149B;
    constexpr uint32_t RAGEBOT_SELECTION        = 0xED87AFDE;

    constexpr uint32_t ANTIAIM_ANGLES           = 0x3292AE91;
    constexpr uint32_t ANTIAIM_FAKELAG          = 0xB27F6A9C;
    constexpr uint32_t ANTIAIM_MISC             = 0x89BC1F97;

    constexpr uint32_t LEGITBOT_MAIN            = 0x7781FE71;
    constexpr uint32_t LEGITBOT_ACCURACY        = 0x46CEFD8B;
    constexpr uint32_t LEGITBOT_MISC            = 0x3021D01E;

    constexpr uint32_t WORLD_MAIN               = 0x45A27F03;
    constexpr uint32_t WORLD_OTHER              = 0x0A744B69;
    constexpr uint32_t WORLD_ESP                = 0xA175D250;
    constexpr uint32_t WORLD_AMBIENT            = 0xD5179993;

    constexpr uint32_t MAIN_BUYBOT              = 0x6CA35BAB;
    constexpr uint32_t MAIN_OTHER               = 0x4EAF8229;
    constexpr uint32_t MAIN_INGAME              = 0xAE7718E8;
    constexpr uint32_t MAIN_MOVEMENT            = 0x7351F12F;

    constexpr uint32_t SCRIPTS_GETNAME          = 0xF5B45EDC;
    constexpr uint32_t CONFIGS_GETNAME          = 0xAD57F8EF;

}

namespace mem {

    inline DWORD protect(uintptr_t address, size_t size) {
        DWORD old_protect = 0;
        VirtualProtect(reinterpret_cast<void*>(address), size,
                       PAGE_EXECUTE_READWRITE, &old_protect);
        return old_protect;
    }

    inline void unprotect(uintptr_t address, size_t size, DWORD old_prot) {
        DWORD tmp = 0;
        VirtualProtect(reinterpret_cast<void*>(address), size, old_prot, &tmp);
    }

    inline void flush(uintptr_t address, size_t size) {
        FlushInstructionCache(GetCurrentProcess(),
                              reinterpret_cast<const void*>(address), size);
    }

    inline void read(uintptr_t address, void* buffer, size_t size) {
        memcpy(buffer, reinterpret_cast<const void*>(address), size);
    }

    inline bool write(uintptr_t address, const void* data, size_t size) {
        DWORD old = protect(address, size);
        memcpy(reinterpret_cast<void*>(address), data, size);
        unprotect(address, size, old);
        flush(address, size);
        return true;
    }

    inline uint32_t read_u32(uintptr_t address) {
        return *reinterpret_cast<uint32_t*>(address);
    }

    inline bool write_u32(uintptr_t address, uint32_t value) {
        return write(address, &value, sizeof(value));
    }

    inline float read_float(uintptr_t address) {
        return *reinterpret_cast<float*>(address);
    }

    inline bool write_float(uintptr_t address, float value) {
        return write(address, &value, sizeof(value));
    }

    inline uintptr_t read_ptr(uintptr_t address) {
        return static_cast<uintptr_t>(read_u32(address));
    }

    inline uintptr_t read_ptr_chain(uintptr_t base, std::initializer_list<uint32_t> offsets) {
        uintptr_t addr = base;
        for (auto off : offsets) {
            addr = read_ptr(addr);
            if (addr == 0) return 0;
            addr += off;
        }
        return addr;
    }

    inline bool nop(uintptr_t address, size_t count) {
        DWORD old = protect(address, count);
        memset(reinterpret_cast<void*>(address), 0x90, count);
        unprotect(address, count, old);
        flush(address, count);
        return true;
    }

    inline bool write_jmp(uintptr_t from, uintptr_t to, size_t patch_size = 5) {
        if (patch_size < 5) return false;
        uint8_t buf[32] = {};
        buf[0] = 0xE9;
        *reinterpret_cast<int32_t*>(&buf[1]) =
            static_cast<int32_t>(to - (from + 5));
        for (size_t i = 5; i < patch_size && i < sizeof(buf); i++)
            buf[i] = 0x90;
        return write(from, buf, patch_size);
    }

    inline bool write_call(uintptr_t from, uintptr_t to) {
        uint8_t buf[5];
        buf[0] = 0xE8;
        *reinterpret_cast<int32_t*>(&buf[1]) =
            static_cast<int32_t>(to - (from + 5));
        return write(from, buf, 5);
    }

    inline uintptr_t alloc(size_t size, bool executable = true) {
        DWORD prot = executable ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE;
        void* p = VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, prot);
        return reinterpret_cast<uintptr_t>(p);
    }

    inline void free(uintptr_t address) {
        if (address)
            VirtualFree(reinterpret_cast<void*>(address), 0, MEM_RELEASE);
    }

    inline void zero(uintptr_t address, size_t size) {
        memset(reinterpret_cast<void*>(address), 0, size);
    }

    inline size_t read_ascii(uintptr_t address, char* out, size_t max_len) {
        if (!address || address < 0x10000) { out[0] = '\0'; return 0; }
        const uint8_t* p = reinterpret_cast<const uint8_t*>(address);
        size_t i = 0;
        for (; i < max_len - 1; i++) {
            uint8_t b = p[i];
            if (b == 0) break;
            out[i] = static_cast<char>(b);
        }
        out[i] = '\0';
        return i;
    }

    inline void write_cstr(uintptr_t address, const char* text, size_t max_len) {
        if (!text) text = "";
        size_t len = strlen(text);
        if (len >= max_len) len = max_len - 1;
        DWORD old = protect(address, max_len);
        uint8_t* p = reinterpret_cast<uint8_t*>(address);
        memset(p, 0, max_len);
        memcpy(p, text, len);
        p[len] = 0;
        unprotect(address, max_len, old);
    }

    inline bool compare(uintptr_t address, const uint8_t* expected, size_t size) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(address);
        return memcmp(p, expected, size) == 0;
    }

    struct PatchBackup {
        uintptr_t address;
        uint8_t   original[32];
        size_t    size;
        bool      applied;

        PatchBackup() : address(0), size(0), applied(false) { memset(original, 0, sizeof(original)); }

        void save(uintptr_t addr, size_t sz) {
            address = addr;
            size = (sz > sizeof(original)) ? sizeof(original) : sz;
            mem::read(addr, original, size);
            applied = false;
        }

        void restore() {
            if (address && size > 0) {
                mem::write(address, original, size);
                applied = false;
            }
        }
    };

}

namespace ctx {

    inline uintptr_t get() {
        return mem::read_ptr(addr::GLOBAL_CONTEXT_PTR);
    }

    inline uintptr_t ui_state() {
        uintptr_t c = get();
        if (!c) return 0;
        return mem::read_ptr(c + addr::CTX_UI_STATE);
    }

    inline uintptr_t text_container() {
        uintptr_t c = get();
        if (!c) return 0;
        return c + addr::CTX_TEXT_CONTAINER;
    }

    inline uint32_t security_cookie() {
        return mem::read_u32(addr::SECURITY_COOKIE);
    }

    inline bool is_valid() {
        uintptr_t c = get();
        return (c != 0 && c > 0x10000 && c < 0xFFFF0000);
    }

}

namespace branding {

    namespace detail {

        inline uint32_t pack4(const char* text, size_t len, size_t offset) {
            uint32_t result = 0;
            for (size_t i = 0; i < 4; i++) {
                size_t idx = offset + i;
                uint8_t c = (idx < len) ? static_cast<uint8_t>(text[idx]) : 0;
                result |= (static_cast<uint32_t>(c) << (i * 8));
            }
            return result;
        }
    }

    inline void set_main_logo(const char* text) {
        if (!text) text = "NEVERLOSE";
        size_t len = strlen(text);
        if (len > 16) len = 16;

        char padded[16] = {};
        memcpy(padded, text, len);

        const uintptr_t addrs[4] = {
            addr::MAIN_LOGO_ADDR_0, addr::MAIN_LOGO_ADDR_1,
            addr::MAIN_LOGO_ADDR_2, addr::MAIN_LOGO_ADDR_3
        };
        const uint32_t keys[4] = {
            addr::MAIN_LOGO_KEY_0, addr::MAIN_LOGO_KEY_1,
            addr::MAIN_LOGO_KEY_2, addr::MAIN_LOGO_KEY_3
        };

        for (int i = 0; i < 4; i++) {
            uint32_t plain = detail::pack4(padded, 16, i * 4);
            uint32_t encoded = plain ^ keys[i];
            mem::write_u32(addrs[i], encoded);
        }
    }

    inline void set_about_logo(const char* text) {
        if (!text) text = "NEVERLOSE.CC";
        size_t len = strlen(text);
        if (len > 12) len = 12;

        char padded[12];
        memset(padded, ' ', 12);
        memcpy(padded, text, len);

        const uintptr_t addrs[3] = {
            addr::ABOUT_LOGO_ADDR_0, addr::ABOUT_LOGO_ADDR_1,
            addr::ABOUT_LOGO_ADDR_2
        };
        const uint32_t keys[3] = {
            addr::ABOUT_LOGO_KEY_0, addr::ABOUT_LOGO_KEY_1,
            addr::ABOUT_LOGO_KEY_2
        };

        for (int i = 0; i < 3; i++) {
            uint32_t plain = detail::pack4(padded, 12, i * 4);
            uint32_t encoded = plain ^ keys[i];
            mem::write_u32(addrs[i], encoded);
        }
    }

    struct LogoBackup {
        uint32_t main_values[4];
        uint32_t about_values[3];
        bool saved;

        LogoBackup() : saved(false) {}

        void save() {
            const uintptr_t main_addrs[4] = {
                addr::MAIN_LOGO_ADDR_0, addr::MAIN_LOGO_ADDR_1,
                addr::MAIN_LOGO_ADDR_2, addr::MAIN_LOGO_ADDR_3
            };
            const uintptr_t about_addrs[3] = {
                addr::ABOUT_LOGO_ADDR_0, addr::ABOUT_LOGO_ADDR_1,
                addr::ABOUT_LOGO_ADDR_2
            };
            for (int i = 0; i < 4; i++) main_values[i]  = mem::read_u32(main_addrs[i]);
            for (int i = 0; i < 3; i++) about_values[i] = mem::read_u32(about_addrs[i]);
            saved = true;
        }

        void restore() {
            if (!saved) return;
            const uintptr_t main_addrs[4] = {
                addr::MAIN_LOGO_ADDR_0, addr::MAIN_LOGO_ADDR_1,
                addr::MAIN_LOGO_ADDR_2, addr::MAIN_LOGO_ADDR_3
            };
            const uintptr_t about_addrs[3] = {
                addr::ABOUT_LOGO_ADDR_0, addr::ABOUT_LOGO_ADDR_1,
                addr::ABOUT_LOGO_ADDR_2
            };
            for (int i = 0; i < 4; i++) mem::write_u32(main_addrs[i],  main_values[i]);
            for (int i = 0; i < 3; i++) mem::write_u32(about_addrs[i], about_values[i]);
        }
    };

}

namespace about {

    inline void hide() {
        for (size_t i = 0; i < addr::ABOUT_PATCH_COUNT; i++) {
            mem::nop(addr::ABOUT_PATCHES[i].address,
                     addr::ABOUT_PATCHES[i].size);
        }
    }

    struct AboutBackup {
        mem::PatchBackup patches[19];
        bool saved;

        AboutBackup() : saved(false) {}

        void save() {
            for (size_t i = 0; i < addr::ABOUT_PATCH_COUNT && i < 19; i++) {
                patches[i].save(addr::ABOUT_PATCHES[i].address,
                                addr::ABOUT_PATCHES[i].size);
            }
            saved = true;
        }

        void restore() {
            if (!saved) return;
            for (size_t i = 0; i < addr::ABOUT_PATCH_COUNT && i < 19; i++) {
                patches[i].restore();
            }
        }
    };

}

namespace profile {

    inline void hide() {
        for (size_t i = 0; i < addr::PROFILE_PATCH_COUNT; i++) {
            mem::nop(addr::PROFILE_PATCHES[i].address,
                     addr::PROFILE_PATCHES[i].size);
        }
    }

    inline void set_padding(float offset) {
        mem::write_float(addr::PROFILE_PADDING_0,
                         mem::read_float(addr::PROFILE_PADDING_0) + offset);
        mem::write_float(addr::PROFILE_PADDING_1,
                         mem::read_float(addr::PROFILE_PADDING_1) + offset);
    }

    struct ProfileBackup {
        mem::PatchBackup patches[6];
        float orig_padding[2];
        bool saved;

        ProfileBackup() : saved(false) {}

        void save() {
            for (size_t i = 0; i < addr::PROFILE_PATCH_COUNT && i < 6; i++) {
                patches[i].save(addr::PROFILE_PATCHES[i].address,
                                addr::PROFILE_PATCHES[i].size);
            }
            orig_padding[0] = mem::read_float(addr::PROFILE_PADDING_0);
            orig_padding[1] = mem::read_float(addr::PROFILE_PADDING_1);
            saved = true;
        }

        void restore() {
            if (!saved) return;
            for (size_t i = 0; i < addr::PROFILE_PATCH_COUNT && i < 6; i++) {
                patches[i].restore();
            }
            mem::write_float(addr::PROFILE_PADDING_0, orig_padding[0]);
            mem::write_float(addr::PROFILE_PADDING_1, orig_padding[1]);
        }
    };

}

namespace urls {

    struct URLRedirectState {
        uintptr_t block;
        bool      installed;

        URLRedirectState() : block(0), installed(false) {}
    };

    inline void build_shell_cave(uintptr_t cave_addr, uintptr_t string_addr,
                                 uintptr_t return_addr) {
        uint8_t bytes[] = {
            0x6A, 0x05,
            0x6A, 0x00,
            0x6A, 0x00,
            0x68, 0x00, 0x00, 0x00, 0x00,
            0x6A, 0x00,
            0x6A, 0x00,
            0xFF, 0x15, 0x00, 0x00, 0x00, 0x00,
            0xE9, 0x00, 0x00, 0x00, 0x00
        };

        *reinterpret_cast<uint32_t*>(&bytes[7]) = static_cast<uint32_t>(string_addr);

        *reinterpret_cast<uint32_t*>(&bytes[17]) = static_cast<uint32_t>(addr::IAT_SHELL_EXECUTE_A);

        *reinterpret_cast<int32_t*>(&bytes[22]) =
            static_cast<int32_t>(return_addr - (cave_addr + 26));

        mem::write(cave_addr, bytes, sizeof(bytes));
    }

    inline bool install(URLRedirectState& state,
                        const char* configs_url,
                        const char* scripts_url,
                        const char* docs_url)
    {

        if (state.block) {
            mem::free(state.block);
            state.block = 0;
        }

        state.block = mem::alloc(0x4000);
        if (!state.block) return false;
        mem::zero(state.block, 0x4000);

        uintptr_t caves[3]   = { state.block + 0x000,  state.block + 0x100,  state.block + 0x200 };
        uintptr_t strings[3] = { state.block + 0x1000, state.block + 0x1800, state.block + 0x2000 };

        mem::write_cstr(strings[0], configs_url, 0x700);
        mem::write_cstr(strings[1], docs_url,    0x700);
        mem::write_cstr(strings[2], scripts_url, 0x700);

        for (size_t i = 0; i < addr::URL_SITE_COUNT; i++) {
            build_shell_cave(caves[i], strings[i], addr::URL_SITES[i].return_addr);
            mem::write_jmp(addr::URL_SITES[i].address, caves[i],
                           addr::URL_SITES[i].patch_size);
        }

        state.installed = true;
        return true;
    }

    inline void restore(URLRedirectState& state) {

        const uint8_t site0_orig[] = {
            0x6A,0x05,0x6A,0x00,0x6A,0x00,0x53,0x6A,0x00,
            0x6A,0x00,0xFF,0x15,0xD8,0x8F,0x1B,0x42
        };
        mem::write(addr::URL_SITES[0].address, site0_orig, 17);

        const uint8_t site1_orig[] = {
            0x6A,0x05,0x6A,0x00,0x6A,0x00,0x8D,0x46,0x40,0x50,
            0x6A,0x00,0x6A,0x00,0xFF,0x15,0xD8,0x8F,0x1B,0x42
        };
        mem::write(addr::URL_SITES[1].address, site1_orig, 20);

        mem::write(addr::URL_SITES[2].address, site1_orig, 20);

        if (state.block) {
            mem::free(state.block);
            state.block = 0;
        }
        state.installed = false;
    }

}

namespace chat {

    inline uintptr_t backend() {
        uintptr_t b = mem::read_ptr(addr::CHAT_BACKEND_PTR);
        if (b == 0) return 0;
        return b + 4;
    }

    inline size_t read_input(char* out, size_t max_len) {
        return mem::read_ascii(addr::CHAT_INPUT_BUFFER, out, max_len);
    }

    inline void hide_widget() {

        mem::nop(addr::CHAT_WIDGET_VISIBILITY, 7);

        uint8_t ret_zero[] = { 0x31, 0xC0, 0x90, 0x90, 0x90 };
        mem::write(addr::CHAT_WIDGET_RENDER, ret_zero, 5);
    }

    inline void show_widget() {
        mem::write(addr::CHAT_WIDGET_LOAD,       addr::orig::CHAT_WIDGET_LOAD, 5);
        mem::write(addr::CHAT_WIDGET_VISIBILITY,  addr::orig::CHAT_WIDGET_VISIBILITY, 7);
        mem::write(addr::CHAT_WIDGET_RENDER,      addr::orig::CHAT_WIDGET_RENDER, 5);
        mem::write(addr::CHAT_MSG_HANDLER,        addr::orig::CHAT_MSG_HANDLER, 5);
        mem::write(addr::CHAT_UI_CALLBACK,        addr::orig::CHAT_UI_CALLBACK, 5);
    }

    inline bool write_string(uintptr_t entry_addr, const char* text) {
        if (!text) text = "";
        size_t len = strlen(text);

        mem::zero(entry_addr, 0x18);

        if (len <= 15) {

            DWORD old = mem::protect(entry_addr, 0x18);
            char* buf = reinterpret_cast<char*>(entry_addr);
            memcpy(buf, text, len);
            buf[len] = 0;
            *reinterpret_cast<uint32_t*>(entry_addr + 0x10) = static_cast<uint32_t>(len);
            *reinterpret_cast<uint32_t*>(entry_addr + 0x14) = 15;
            mem::unprotect(entry_addr, 0x18, old);
            return true;
        }

        uintptr_t heap = mem::alloc(len + 1, false);
        if (!heap) return false;
        mem::zero(heap, len + 1);
        memcpy(reinterpret_cast<void*>(heap), text, len);

        mem::write_u32(entry_addr + 0x00, static_cast<uint32_t>(heap));
        mem::write_u32(entry_addr + 0x10, static_cast<uint32_t>(len));
        mem::write_u32(entry_addr + 0x14, static_cast<uint32_t>(len));
        return true;
    }

    enum ChatColor : uint32_t {
        White = 1,
        Blue  = 2,
        Red   = 3,
        Green = 4,
    };

}

namespace clantag {

    inline bool get_frames(uintptr_t& begin_ptr, uintptr_t& end_ptr, int& count) {
        begin_ptr = mem::read_ptr(addr::CLANTAG_FRAME_BEGIN);
        end_ptr   = mem::read_ptr(addr::CLANTAG_FRAME_END);

        if (begin_ptr < 0x10000 || end_ptr < 0x10000) return false;
        if (end_ptr <= begin_ptr) return false;

        uint32_t bytes = static_cast<uint32_t>(end_ptr - begin_ptr);
        count = static_cast<int>(bytes / sizeof(NLString));

        return (count > 0 && count <= 128);
    }

    inline bool write_frame(uintptr_t begin_ptr, int index, const char* text) {
        uintptr_t frame_addr = begin_ptr + static_cast<uintptr_t>(index) * sizeof(NLString);
        NLString* str = reinterpret_cast<NLString*>(frame_addr);

        DWORD old = mem::protect(frame_addr, sizeof(NLString));
        str->write_sso(text);
        mem::unprotect(frame_addr, sizeof(NLString), old);
        return true;
    }

    inline bool set_text(const char* tag) {
        uintptr_t begin_ptr, end_ptr;
        int count;
        if (!get_frames(begin_ptr, end_ptr, count)) return false;

        if (!tag) tag = "";
        size_t tag_len = strlen(tag);
        if (tag_len > 15) tag_len = 15;

        char padded[16] = {};
        memcpy(padded, tag, tag_len);

        int frame_idx = 0;

        if (frame_idx < count) write_frame(begin_ptr, frame_idx++, "");
        if (frame_idx < count) write_frame(begin_ptr, frame_idx++, "");

        char partial[16] = {};
        for (size_t i = 1; i <= tag_len && frame_idx < count; i++) {
            memcpy(partial, padded, i);
            partial[i] = 0;
            write_frame(begin_ptr, frame_idx++, partial);
        }

        if (frame_idx < count) write_frame(begin_ptr, frame_idx++, padded);
        char with_space[16] = {};
        memcpy(with_space, padded, tag_len);
        with_space[tag_len < 15 ? tag_len : 14] = ' ';
        if (frame_idx < count) write_frame(begin_ptr, frame_idx++, with_space);

        for (int i = static_cast<int>(tag_len) - 1; i >= 1 && frame_idx < count; i--) {
            memcpy(partial, padded, i);
            partial[i] = 0;
            write_frame(begin_ptr, frame_idx++, partial);
        }

        while (frame_idx < count) {
            write_frame(begin_ptr, frame_idx++, padded);
        }

        return true;
    }

    inline bool restore_default() {
        const char* defaults[] = {
            "", "", "|", "|\\", "|\\|",
            "n", "n3", "ne", "ne\\", "ne\\/",
            "nev", "nev3", "neve", "neve|", "neve|2",
            "never", "never|", "never|_", "neverl", "neverl0",
            "neverlo", "neverlo5", "neverlos", "neverlos3",
            "neverlose", "neverlose "
        };
        constexpr int default_count = sizeof(defaults) / sizeof(defaults[0]);

        uintptr_t begin_ptr, end_ptr;
        int count;
        if (!get_frames(begin_ptr, end_ptr, count)) return false;

        for (int i = 0; i < count; i++) {
            const char* text = (i < default_count) ? defaults[i] : "neverlose";
            write_frame(begin_ptr, i, text);
        }
        return true;
    }

}

namespace inject {

    inline uintptr_t create_code_cave(size_t size) {
        uintptr_t cave = mem::alloc(size, true);
        if (cave) mem::zero(cave, size);
        return cave;
    }

    inline void make_shell_cave(uintptr_t cave, uintptr_t string_addr,
                                uintptr_t return_addr) {
        urls::build_shell_cave(cave, string_addr, return_addr);
    }

    inline void make_arg_cave(uintptr_t cave, uintptr_t string_addr,
                              uintptr_t target_fn, uint8_t arg_offset) {
        uint8_t bytes[13] = {
            0xC7, 0x44, 0x24, arg_offset,
            0x00, 0x00, 0x00, 0x00,
            0xE9, 0x00, 0x00, 0x00, 0x00
        };
        *reinterpret_cast<uint32_t*>(&bytes[4]) = static_cast<uint32_t>(string_addr);
        *reinterpret_cast<int32_t*>(&bytes[9]) =
            static_cast<int32_t>(target_fn - (cave + 13));
        mem::write(cave, bytes, sizeof(bytes));
    }

    struct JmpHook {
        uintptr_t        site;
        size_t           size;
        mem::PatchBackup backup;
        uintptr_t        cave;
        bool             installed;

        JmpHook() : site(0), size(0), cave(0), installed(false) {}

        bool install(uintptr_t hook_site, size_t patch_size,
                     const uint8_t* cave_code, size_t cave_size) {
            if (installed) return true;
            if (patch_size < 5) return false;

            site = hook_site;
            size = patch_size;

            backup.save(site, size);

            cave = create_code_cave(cave_size + 64);
            if (!cave) return false;
            mem::write(cave, cave_code, cave_size);

            mem::write_jmp(site, cave, size);
            installed = true;
            return true;
        }

        void remove() {
            if (!installed) return;
            backup.restore();
            if (cave) { mem::free(cave); cave = 0; }
            installed = false;
        }
    };

}

namespace sidebar_tabs {

    namespace fn {

        constexpr uintptr_t TAB_DRAW         = 0x41C9ADF0;

        constexpr uintptr_t TAB_DRAW_SITE    = 0x41605FE0;
        constexpr uint8_t   TAB_DRAW_ORIG[]  = { 0xE8, 0x0B, 0x4E, 0x69, 0x00 };

        constexpr uintptr_t ICON_BUTTON      = 0x41CA9440;

        constexpr uintptr_t ICON_TOOLTIP     = 0x41CAB9A0;

        constexpr uintptr_t HASH_TO_STRING   = 0x41B969A0;
        constexpr uintptr_t NOTIFICATION_FN  = 0x41B969A0;
    }

    namespace labels {
        constexpr const char* MAIN           = "Main";
        constexpr const char* RAGEBOT        = "Ragebot";
        constexpr const char* LEGITBOT       = "Legitbot";
        constexpr const char* VISUALS        = "Visuals";
        constexpr const char* MISCELLANEOUS  = "Miscellaneous";
        constexpr const char* SKINS          = "Skins";
        constexpr const char* SCRIPTS        = "Scripts";
    }

    struct TabHider {
        inject::JmpHook hook;
        uintptr_t       label_buf;
        bool            active;

        TabHider() : label_buf(0), active(false) {}

        bool install(const char* tab_name) {
            if (active) return true;
            if (!tab_name || strlen(tab_name) < 4) return false;

            label_buf = mem::alloc(64, false);
            if (!label_buf) return false;
            mem::write_cstr(label_buf, tab_name, 64);

            uint32_t word0 = 0, word1 = 0;
            size_t len = strlen(tab_name);
            for (size_t i = 0; i < 4 && i < len; i++)
                word0 |= (static_cast<uint32_t>(static_cast<uint8_t>(tab_name[i])) << (i * 8));
            for (size_t i = 0; i < 4 && (i + 4) < len; i++)
                word1 |= (static_cast<uint32_t>(static_cast<uint8_t>(tab_name[i + 4])) << (i * 8));

            uintptr_t cave = inject::create_code_cave(128);
            if (!cave) { mem::free(label_buf); return false; }

            (void)cave;
            uint8_t code[128] = {};
            size_t off = 0;

            code[off++] = 0x8B; code[off++] = 0x44; code[off++] = 0x24; code[off++] = 0x04;

            code[off++] = 0x85; code[off++] = 0xC0;

            code[off++] = 0x74; size_t je_normal = off; code[off++] = 0x00;

            code[off++] = 0x81; code[off++] = 0x38;
            *reinterpret_cast<uint32_t*>(&code[off]) = word0; off += 4;

            code[off++] = 0x75; size_t jne_normal = off; code[off++] = 0x00;

            if (len >= 8) {

                code[off++] = 0x81; code[off++] = 0x78; code[off++] = 0x04;
                *reinterpret_cast<uint32_t*>(&code[off]) = word1; off += 4;

                code[off++] = 0x75; size_t jne2 = off; code[off++] = 0x00;

                code[off++] = 0xEB; size_t je_skip = off; code[off++] = 0x00;

                size_t normal_off = off;
                code[jne2] = static_cast<uint8_t>(normal_off - jne2 - 1);

                code[off++] = 0xE8;
                *reinterpret_cast<int32_t*>(&code[off]) =
                    static_cast<int32_t>(fn::TAB_DRAW - (cave + off + 4)); off += 4;

                code[off++] = 0xE9;
                *reinterpret_cast<int32_t*>(&code[off]) =
                    static_cast<int32_t>((fn::TAB_DRAW_SITE + 5) - (cave + off + 4)); off += 4;

                size_t skip_off = off;
                code[je_skip] = static_cast<uint8_t>(skip_off - je_skip - 1);
                code[off++] = 0x31; code[off++] = 0xC0;
                code[off++] = 0xE9;
                *reinterpret_cast<int32_t*>(&code[off]) =
                    static_cast<int32_t>((fn::TAB_DRAW_SITE + 5) - (cave + off + 4)); off += 4;

                code[je_normal] = static_cast<uint8_t>(normal_off - je_normal - 1);
                code[jne_normal] = static_cast<uint8_t>(normal_off - jne_normal - 1);
            } else {

                code[off++] = 0x74; size_t je_skip = off; code[off++] = 0x00;

                size_t normal_off = off;
                code[off++] = 0xE8;
                *reinterpret_cast<int32_t*>(&code[off]) =
                    static_cast<int32_t>(fn::TAB_DRAW - (cave + off + 4)); off += 4;
                code[off++] = 0xE9;
                *reinterpret_cast<int32_t*>(&code[off]) =
                    static_cast<int32_t>((fn::TAB_DRAW_SITE + 5) - (cave + off + 4)); off += 4;

                size_t skip_off = off;
                code[je_skip] = static_cast<uint8_t>(skip_off - je_skip - 1);
                code[off++] = 0x31; code[off++] = 0xC0;
                code[off++] = 0xE9;
                *reinterpret_cast<int32_t*>(&code[off]) =
                    static_cast<int32_t>((fn::TAB_DRAW_SITE + 5) - (cave + off + 4)); off += 4;
                code[je_normal] = static_cast<uint8_t>(normal_off - je_normal - 1);
                code[jne_normal] = static_cast<uint8_t>(normal_off - jne_normal - 1);
            }

            mem::write(cave, code, off);
            mem::write_jmp(fn::TAB_DRAW_SITE, cave, 5);
            active = true;
            return true;
        }

        void remove() {
            if (!active) return;
            mem::write(fn::TAB_DRAW_SITE, fn::TAB_DRAW_ORIG, 5);

            active = false;
        }
    };

}

namespace widgets {

    namespace fn {

        constexpr uintptr_t CORE_CREATE       = 0x41C95BB0;

        constexpr uintptr_t SLIDER_CREATE     = 0x41CA8BA0;
        constexpr uint8_t   SLIDER_ORIG[]     = { 0x53, 0x57, 0x56, 0x50, 0x8B, 0x44, 0x24, 0x14 };

        constexpr uintptr_t SLIDER_TYPEDESC   = 0x42230CB8;

        constexpr uintptr_t TYPE08_CREATE     = 0x41CA3F20;
        constexpr uint8_t   TYPE08_ORIG[]     = { 0x53, 0x57, 0x56, 0x83, 0xEC, 0x24 };
    }

    enum WidgetType : uint8_t {
        TYPE_SLIDER       = 0x04,
        TYPE_FLOAT_CTRL   = 0x08,

    };

    struct SliderOverride {
        inject::JmpHook hook;
        uintptr_t       name_buf;
        int32_t         new_max;
        bool            active;

        SliderOverride() : name_buf(0), new_max(0), active(false) {}

        bool install(const char* feature_name, int32_t max_value) {
            if (active) return true;
            if (!feature_name) return false;
            new_max = max_value;

            size_t name_len = strlen(feature_name);
            if (name_len < 4 || name_len > 48) return false;

            size_t num_dwords = (name_len + 3) / 4;

            uintptr_t cave = inject::create_code_cave(512);
            if (!cave) return false;

            uint8_t code[256] = {};
            size_t off = 0;

            code[off++] = 0x8B; code[off++] = 0x44; code[off++] = 0x24; code[off++] = 0x04;

            for (size_t i = 0; i < num_dwords && i < 4; i++) {
                uint32_t word = 0;
                for (size_t j = 0; j < 4; j++) {
                    size_t idx = i * 4 + j;
                    if (idx < name_len)
                        word |= (static_cast<uint32_t>(static_cast<uint8_t>(feature_name[idx])) << (j * 8));
                }

                if (i == 0) {
                    code[off++] = 0x81; code[off++] = 0x38;
                } else {
                    code[off++] = 0x81; code[off++] = 0x78;
                    code[off++] = static_cast<uint8_t>(i * 4);
                }
                *reinterpret_cast<uint32_t*>(&code[off]) = word; off += 4;

                code[off++] = 0x75;
                size_t jne_pos = off; code[off++] = 0x00;

                code[jne_pos] = 0;
            }

            size_t end_byte_offset = name_len;

            code[off++] = 0x80; code[off++] = 0x78;
            code[off++] = static_cast<uint8_t>(end_byte_offset); code[off++] = 0x00;

            code[off++] = 0x75; size_t jne_null = off; code[off++] = 0x00;

            code[off++] = 0xC7; code[off++] = 0x44; code[off++] = 0x24; code[off++] = 0x10;
            *reinterpret_cast<int32_t*>(&code[off]) = new_max; off += 4;

            size_t normal_off = off;

            code[off++] = 0x53; code[off++] = 0x57; code[off++] = 0x56;
            code[off++] = 0x50;
            code[off++] = 0x8B; code[off++] = 0x44; code[off++] = 0x24; code[off++] = 0x14;

            code[off++] = 0xE9;
            *reinterpret_cast<int32_t*>(&code[off]) =
                static_cast<int32_t>((fn::SLIDER_CREATE + 8) - (cave + off + 4)); off += 4;

            for (size_t i = 0; i < off; i++) {

                if (code[i] == 0x75 && code[i + 1] == 0x00 && (i + 1) < normal_off) {
                    code[i + 1] = static_cast<uint8_t>(normal_off - (i + 2));
                }
            }

            if (code[jne_null] == 0x00) {
                code[jne_null] = static_cast<uint8_t>(normal_off - (jne_null + 1));
            }

            mem::write(cave, code, off);
            mem::write_jmp(fn::SLIDER_CREATE, cave, 8);
            active = true;
            return true;
        }

        void remove() {
            if (!active) return;
            mem::write(fn::SLIDER_CREATE, fn::SLIDER_ORIG, sizeof(fn::SLIDER_ORIG));
            active = false;
        }
    };

}

namespace icons {

    namespace fn {

        constexpr uintptr_t ICON_BUTTON_DRAW = 0x41CA9440;

        constexpr uintptr_t CORE_ICON_DRAW   = 0x41CC3ED0;

        constexpr uintptr_t ICON_TOOLTIP     = 0x41CAB9A0;
    }

    constexpr uintptr_t GLYPH_TABLE_START = 0x42170000;
    constexpr uintptr_t GLYPH_TABLE_END   = 0x42180000;
    constexpr size_t    GLYPH_ENTRY_SIZE  = 4;

    constexpr uintptr_t CHAT_ICON_GLYPH   = 0x42176AFA;

    constexpr uintptr_t CHAT_ICON_PUSH_SITE   = 0x41607F0C;
    constexpr uintptr_t CHAT_ICON_PUSH_OPERAND = 0x41607F0D;

    constexpr uintptr_t CHAT_ICON_CMP1_SITE   = 0x41607F48;

    inline void encode_fa_glyph(uint16_t codepoint, uint8_t out[4]) {

        out[0] = static_cast<uint8_t>(0xE0 | ((codepoint >> 12) & 0x0F));
        out[1] = static_cast<uint8_t>(0x80 | ((codepoint >> 6) & 0x3F));
        out[2] = static_cast<uint8_t>(0x80 | (codepoint & 0x3F));
        out[3] = 0x00;
    }

    inline uintptr_t find_glyph(uint16_t codepoint) {
        uint8_t target[4];
        encode_fa_glyph(codepoint, target);

        for (uintptr_t addr = GLYPH_TABLE_START; addr < GLYPH_TABLE_END - 4; addr += GLYPH_ENTRY_SIZE) {
            const uint8_t* p = reinterpret_cast<const uint8_t*>(addr);
            if (p[0] == target[0] && p[1] == target[1] &&
                p[2] == target[2] && p[3] == 0x00) {
                return addr;
            }
        }
        return 0;
    }

    inline bool set_chat_icon(uint16_t codepoint) {
        uintptr_t glyph_addr = find_glyph(codepoint);
        if (!glyph_addr) return false;

        return mem::write_u32(CHAT_ICON_PUSH_OPERAND, static_cast<uint32_t>(glyph_addr));
    }

    inline void restore_chat_icon() {
        mem::write_u32(CHAT_ICON_PUSH_OPERAND, static_cast<uint32_t>(CHAT_ICON_GLYPH));
    }

    inline uintptr_t create_custom_glyph(uint16_t codepoint) {
        uintptr_t buf = mem::alloc(4, false);
        if (!buf) return 0;
        uint8_t glyph[4];
        encode_fa_glyph(codepoint, glyph);
        mem::write(buf, glyph, 4);
        return buf;
    }

    enum FA : uint16_t {
        FA_HOME           = 0xF015,
        FA_COG            = 0xF013,
        FA_USER           = 0xF007,
        FA_STAR           = 0xF005,
        FA_HEART          = 0xF004,
        FA_SEARCH         = 0xF002,
        FA_ENVELOPE       = 0xF003,
        FA_COMMENT        = 0xF075,
        FA_COMMENT_O      = 0xF086,
        FA_COMMENTS       = 0xF086,
        FA_BOLT           = 0xF0E7,
        FA_SHIELD         = 0xF132,
        FA_CROSSHAIRS     = 0xF05B,
        FA_EYE            = 0xF06E,
        FA_EYE_SLASH      = 0xF070,
        FA_GAMEPAD        = 0xF11B,
        FA_KEYBOARD       = 0xF11C,
        FA_TROPHY         = 0xF091,
        FA_ROCKET         = 0xF135,
        FA_CODE           = 0xF121,
        FA_TERMINAL       = 0xF120,
        FA_PAINT_BRUSH    = 0xF1FC,
        FA_WRENCH         = 0xF0AD,
        FA_MAGIC          = 0xF0D0,
        FA_EXCLAMATION    = 0xF12A,
        FA_INFO_CIRCLE    = 0xF05A,
        FA_PEN            = 0xF040,
        FA_LOCK           = 0xF023,
        FA_UNLOCK         = 0xF09C,
        FA_DOWNLOAD       = 0xF019,
        FA_UPLOAD         = 0xF093,
        FA_REFRESH         = 0xF021,
        FA_POWER_OFF      = 0xF011,
        FA_BAN            = 0xF05E,
        FA_CHECK          = 0xF00C,
        FA_TIMES           = 0xF00D,
        FA_PLUS           = 0xF067,
        FA_MINUS          = 0xF068,
    };

}

namespace about_text {

    struct FieldDef {
        const char* name;
        uintptr_t   site;
        uint8_t     orig[5];
        uint8_t     arg_offset;
        uintptr_t   measure_patch;
        uint8_t     measure_orig[6];
    };

    constexpr FieldDef FIELDS[] = {
        { "username_label", 0x4151B4DE, {0xE8,0xDD,0xB2,0x78,0x00}, 0x08, 0, {} },
        { "username",       0x4151B53B, {0xE8,0x80,0xB2,0x78,0x00}, 0x08, 0, {} },
        { "branch_label",   0x4151B698, {0xE8,0x23,0xB1,0x78,0x00}, 0x08, 0, {} },
        { "branch",         0x4151B6F2, {0xE8,0xC9,0xB0,0x78,0x00}, 0x08, 0, {} },
        { "updated_label",  0x4151B8BA, {0xE8,0x01,0xAF,0x78,0x00}, 0x08, 0, {} },
        { "updated",        0x4151B915, {0xE8,0xA6,0xAE,0x78,0x00}, 0x08, 0, {} },
        { "valid_label",    0x4151BA4F, {0xE8,0x6C,0xAD,0x78,0x00}, 0x08, 0, {} },
        { "valid",          0x4151BAAC, {0xE8,0x0F,0xAD,0x78,0x00}, 0x08, 0, {} },
        { "small",          0x4151BD6F, {0xE8,0x4C,0xAA,0x78,0x00}, 0x04,
          0x4151BD26, {0x8B,0x86,0x94,0x00,0x00,0x00} },
    };
    constexpr size_t FIELD_COUNT = sizeof(FIELDS) / sizeof(FIELDS[0]);

    struct FieldOverride {
        uintptr_t buf;
        uintptr_t cave;
        bool      installed;

        FieldOverride() : buf(0), cave(0), installed(false) {}
    };

    inline bool set_field(size_t field_index, const char* text, FieldOverride& state) {
        if (field_index >= FIELD_COUNT) return false;
        const auto& f = FIELDS[field_index];

        if (!state.buf) {
            state.buf = mem::alloc(512, false);
            if (!state.buf) return false;
        }

        mem::write_cstr(state.buf, text, 512);

        if (!state.cave) {
            state.cave = mem::alloc(64, true);
            if (!state.cave) return false;
        }

        inject::make_arg_cave(state.cave, state.buf,
                              addr::FN_TEXT_LABEL_RENDER, f.arg_offset);

        mem::write_call(f.site, state.cave);

        if (f.measure_patch != 0) {

            uint8_t patch[6] = { 0xB8, 0, 0, 0, 0, 0x90 };
            *reinterpret_cast<uint32_t*>(&patch[1]) = static_cast<uint32_t>(state.buf);
            mem::write(f.measure_patch, patch, 6);
        }

        state.installed = true;
        return true;
    }

    inline void restore_field(size_t field_index, FieldOverride& state) {
        if (field_index >= FIELD_COUNT) return;
        const auto& f = FIELDS[field_index];

        mem::write(f.site, f.orig, 5);

        if (f.measure_patch != 0) {
            mem::write(f.measure_patch, f.measure_orig, 6);
        }

        state.installed = false;
    }

    struct AboutTextManager {
        FieldOverride fields[9];

        void set(size_t index, const char* text) {
            set_field(index, text, fields[index]);
        }

        void restore(size_t index) {
            restore_field(index, fields[index]);
        }

        void restore_all() {
            for (size_t i = 0; i < FIELD_COUNT; i++)
                restore(i);
        }

        void set_username_label(const char* t)  { set(0, t); }
        void set_username(const char* t)        { set(1, t); }
        void set_branch_label(const char* t)    { set(2, t); }
        void set_branch(const char* t)          { set(3, t); }
        void set_updated_label(const char* t)   { set(4, t); }
        void set_updated(const char* t)         { set(5, t); }
        void set_valid_label(const char* t)     { set(6, t); }
        void set_valid(const char* t)           { set(7, t); }
        void set_footer(const char* t)          { set(8, t); }
    };

}

namespace backtrack {

    constexpr uintptr_t PATCH_0_ADDR       = 0x414B430F;
    constexpr uint8_t   PATCH_0_ORIG[]     = { 0xF3, 0x0F, 0x5C, 0xC8 };
    constexpr size_t    PATCH_0_SIZE       = 4;

    constexpr uintptr_t PATCH_1_ADDR       = 0x414B43B3;
    constexpr uint8_t   PATCH_1_ORIG[]     = { 0xF3, 0x0F, 0x5C, 0x50, 0x20 };
    constexpr size_t    PATCH_1_SIZE       = 5;

    inline void enable_full_window() {
        mem::nop(PATCH_0_ADDR, PATCH_0_SIZE);
        mem::nop(PATCH_1_ADDR, PATCH_1_SIZE);
    }

    inline void restore() {
        mem::write(PATCH_0_ADDR, PATCH_0_ORIG, PATCH_0_SIZE);
        mem::write(PATCH_1_ADDR, PATCH_1_ORIG, PATCH_1_SIZE);
    }

    inline bool is_enabled() {
        return !mem::compare(PATCH_0_ADDR, PATCH_0_ORIG, PATCH_0_SIZE) &&
               !mem::compare(PATCH_1_ADDR, PATCH_1_ORIG, PATCH_1_SIZE);
    }

}

namespace header_icons {

    struct ChatIconPatch {

        static void hide() {

            uint8_t xor_al[] = { 0x30, 0xC0 };
            mem::write(0x41607F19, xor_al, 2);

            uint8_t ret_zero[] = { 0x31, 0xC0, 0x90, 0x90, 0x90 };
            mem::write(0x41607F72, ret_zero, 5);
        }

        static void show() {
            uint8_t test_al[] = { 0x84, 0xC0 };
            mem::write(0x41607F19, test_al, 2);
            mem::write(0x41607F72, addr::orig::CHAT_WIDGET_RENDER, 5);
        }

        static bool set_glyph(uint16_t fa_codepoint) {
            return icons::set_chat_icon(fa_codepoint);
        }

        static void restore_glyph() {
            icons::restore_chat_icon();
        }
    };

    constexpr uintptr_t NOTIFICATION_CALL_SITE  = 0x41607F4E;
    constexpr uint8_t   NOTIFICATION_CALL_ORIG[]= { 0xE8, 0x4D, 0xEA, 0x58, 0x00 };

    inline void hide_notification() {
        mem::nop(NOTIFICATION_CALL_SITE, 5);
    }

    inline void show_notification() {
        mem::write(NOTIFICATION_CALL_SITE, NOTIFICATION_CALL_ORIG, 5);
    }

}

namespace feature_ids {

    namespace paths {

        constexpr const char* RAGEBOT              = "Ragebot_8E7D5B74";
        constexpr const char* RAGEBOT_MAIN         = "Ragebot_8E7D5B74/Main_3182A7B3";
        constexpr const char* RAGEBOT_ACCURACY     = "Ragebot_8E7D5B74/Accuracy_00CDA449";
        constexpr const char* RAGEBOT_SAFETY       = "Ragebot_8E7D5B74/Safety_4CBC149B";
        constexpr const char* RAGEBOT_SELECTION    = "Ragebot_8E7D5B74/Selection_ED87AFDE";

        constexpr const char* ANTI_AIM             = "Anti Aim_0E8B7643";
        constexpr const char* ANTI_AIM_ANGLES      = "Anti Aim_0E8B7643/Angles_3292AE91";
        constexpr const char* ANTI_AIM_FAKELAG     = "Anti Aim_0E8B7643/Fake Lag_B27F6A9C";
        constexpr const char* ANTI_AIM_MISC        = "Anti Aim_0E8B7643/Misc_89BC1F97";

        constexpr const char* LEGITBOT             = "Legitbot_5E9E2857";
        constexpr const char* LEGITBOT_MAIN        = "Legitbot_5E9E2857/Main_7781FE71";
        constexpr const char* LEGITBOT_ACCURACY    = "Legitbot_5E9E2857/Accuracy_46CEFD8B";
        constexpr const char* LEGITBOT_MISC        = "Legitbot_5E9E2857/Misc_3021D01E";

        constexpr const char* WORLD                = "World_D793AD59";
        constexpr const char* WORLD_MAIN           = "World_D793AD59/Main_45A27F03";
        constexpr const char* WORLD_OTHER          = "World_D793AD59/Other_0A744B69";
        constexpr const char* WORLD_ESP            = "World_D793AD59/World ESP_A175D250";
        constexpr const char* WORLD_AMBIENT        = "World_D793AD59/Ambient_D5179993";

        constexpr const char* MAIN                 = "Main_E317F7E4";
        constexpr const char* MAIN_BUYBOT          = "Main_E317F7E4/BuyBot_6CA35BAB";
        constexpr const char* MAIN_OTHER           = "Main_E317F7E4/Other_4EAF8229";
        constexpr const char* MAIN_INGAME          = "Main_E317F7E4/In-Game_AE7718E8";
        constexpr const char* MAIN_MOVEMENT        = "Main_E317F7E4/Movement_7351F12F";

        constexpr const char* SCRIPTS              = "Scripts_AFE47FA6";
        constexpr const char* CONFIGS              = "Configs_309390AB";
    }

    namespace ragebot {

        constexpr const char* ENABLED                          = "ragebot_main_enabled";
        constexpr const char* DORMANT_AIMBOT                   = "ragebot_main_enabled_dormant_aimbot";
        constexpr const char* SILENT_AIM                       = "ragebot_main_enabled_silent_aim";
        constexpr const char* OVERRIDE_RESOLVER                = "ragebot_main_enabled_override_resolver";
        constexpr const char* PEEK_ASSIST                      = "ragebot_main_peek_assist";
        constexpr const char* PEEK_ASSIST_RETREAT_MODE         = "ragebot_main_peek_assist_retreat_mode";
        constexpr const char* PEEK_ASSIST_RETREAT_ON_SHOT      = "ragebot_main_peek_assist_retreat_mode_on_shot";
        constexpr const char* PEEK_ASSIST_AUTO_STOP            = "ragebot_main_peek_assist_auto_stop";
        constexpr const char* PEEK_ASSIST_MAX_DISTANCE         = "ragebot_main_peek_assist_max_distance";
        constexpr const char* PEEK_ASSIST_STYLE_GLOW           = "ragebot_main_peek_assist_style_glow";
        constexpr const char* PEEK_ASSIST_STYLE_GRADIENT       = "ragebot_main_peek_assist_style_gradient";
        constexpr const char* HIDE_SHOTS                       = "ragebot_main_hide_shots";
        constexpr const char* HIDE_SHOTS_OPTIONS               = "ragebot_main_hide_shots_options";
        constexpr const char* HIDE_SHOTS_FAVOR_FAKE_LAG        = "ragebot_main_hide_shots_options_favor_fake_lag";
        constexpr const char* HIDE_SHOTS_FAVOR_FIRE_RATE       = "ragebot_main_hide_shots_options_favor_fire_rate";
        constexpr const char* HIDE_SHOTS_BREAK_LC              = "ragebot_main_hide_shots_options_break_lc";
        constexpr const char* DOUBLE_TAP                       = "ragebot_main_double_tap";
        constexpr const char* DOUBLE_TAP_IMMEDIATE_TELEPORT    = "ragebot_main_double_tap_immediate_teleport";
        constexpr const char* DOUBLE_TAP_QUICK_SWITCH          = "ragebot_main_double_tap_quick_switch";
        constexpr const char* DOUBLE_TAP_FAKE_LAG_LIMIT        = "ragebot_main_double_tap_fake_lag_limit";
        constexpr const char* DOUBLE_TAP_LAG_OPTIONS           = "ragebot_main_double_tap_lag_options";
        constexpr const char* DOUBLE_TAP_LAG_ALWAYS_ON         = "ragebot_main_double_tap_lag_options_always_on";
        constexpr const char* DOUBLE_TAP_LAG_ON_PEEK           = "ragebot_main_double_tap_lag_options_on_peek";
        constexpr const char* FIELD_OF_VIEW                    = "ragebot_main_field_of_view";
        constexpr const char* EXTENDED_BACKTRACK               = "ragebot_main_extended_backtrack";

        constexpr const char* SELECTION                        = "ragebot_selection";
        constexpr const char* SELECTION_HIT_CHANCE             = "ragebot_selection_hit_chance";
        constexpr const char* SELECTION_MINIMUM_DAMAGE         = "ragebot_selection_minimum_damage";

        constexpr const char* ACCURACY                         = "ragebot_accuracy";
        constexpr const char* AUTO_SCOPE                       = "ragebot_accuracy_auto_scope";
        constexpr const char* AUTO_STOP                        = "ragebot_accuracy_auto_stop";
        constexpr const char* AUTO_STOP_OPTIONS                = "ragebot_accuracy_auto_stop_options";
        constexpr const char* AUTO_STOP_MOVE_BTW_SHOTS         = "ragebot_accuracy_auto_stop_options_move_btw_shots";
        constexpr const char* AUTO_STOP_EARLY                  = "ragebot_accuracy_auto_stop_options_early";
        constexpr const char* AUTO_STOP_FULL_STOP              = "ragebot_accuracy_auto_stop_options_full_stop";
        constexpr const char* AUTO_STOP_IN_AIR                 = "ragebot_accuracy_auto_stop_options_in_air";
        constexpr const char* AUTO_STOP_DOUBLE_TAP             = "ragebot_accuracy_auto_stop_double_tap";
        constexpr const char* AUTO_STOP_DYNAMIC_MODE           = "ragebot_accuracy_auto_stop_dynamic_mode";
        constexpr const char* AUTO_STOP_FORCE_ACCURACY         = "ragebot_accuracy_auto_stop_force_accuracy";

        constexpr const char* BODY_AIM                         = "ragebot_safety_body_aim";
        constexpr const char* BODY_AIM_PREFER                  = "ragebot_safety_body_aim_prefer";
        constexpr const char* BODY_AIM_FORCE_ON_PEEK           = "ragebot_safety_body_aim_force_on_peek";
        constexpr const char* BODY_AIM_DISABLERS               = "ragebot_safety_body_aim_disablers";
        constexpr const char* BODY_AIM_DISABLERS_LOW_DAMAGE    = "ragebot_safety_body_aim_disablers_low_damage";
        constexpr const char* BODY_AIM_DISABLERS_TARGET_SHOOT  = "ragebot_safety_body_aim_disablers_target_shooting";
        constexpr const char* BODY_AIM_DISABLERS_TARGET_RESV   = "ragebot_safety_body_aim_disablers_target_resolved";
        constexpr const char* BODY_AIM_DISABLERS_HEAD_SAFE     = "ragebot_safety_body_aim_disablers_head_safepoint";
        constexpr const char* SAFE_POINTS                      = "ragebot_safety_safe_points";
    }

    namespace anti_aim {

        constexpr const char* BODY_YAW_OPTIONS                 = "anti_aim_angles_body_yaw_options";
        constexpr const char* BODY_YAW_JITTER                  = "anti_aim_angles_body_yaw_options_jitter";
        constexpr const char* BODY_YAW_ANTI_BRUTEFORCE         = "anti_aim_angles_body_yaw_options_anti_bruteforce";
        constexpr const char* BODY_YAW_RANDOMIZE_JITTER        = "anti_aim_angles_body_yaw_options_randomize_jitter";
        constexpr const char* BODY_YAW_AVOID_OVERLAP           = "anti_aim_angles_body_yaw_options_avoid_overlap";
        constexpr const char* BODY_YAW_INVERTER                = "anti_aim_angles_body_yaw_inverter";
        constexpr const char* BODY_YAW_LEFT_LIMIT              = "anti_aim_angles_body_yaw_left_limit";
        constexpr const char* BODY_YAW_ON_SHOT                 = "anti_aim_angles_body_yaw_on_shot";
        constexpr const char* BODY_YAW_ON_SHOT_FREESTANDING    = "anti_aim_angles_body_yaw_on_shot_freestanding";
        constexpr const char* BODY_YAW_FREESTANDING            = "anti_aim_angles_body_yaw_freestanding";
        constexpr const char* BODY_YAW_FREESTANDING_PEEK_REAL  = "anti_aim_angles_body_yaw_freestanding_peek_real";
        constexpr const char* BODY_YAW_FREESTANDING_PEEK_FAKE  = "anti_aim_angles_body_yaw_freestanding_peek_fake";
        constexpr const char* FREESTANDING_DISABLE_YAW_MODS    = "anti_aim_angles_freestanding_disable_yaw_modifiers";

        constexpr const char* FAKE_LAG_LIMIT                   = "fake_lag_limit";

        constexpr const char* MISC_LEG_MOVEMENT_WALKING        = "anti_aim_misc_leg_movement_walking";
    }

    namespace legitbot {

        constexpr const char* ACTIVATION                       = "legitbot_main_activation";
        constexpr const char* ACTIVATION_AUTOAIM               = "legitbot_main_activation_autoaim";
        constexpr const char* AIMBOT_DISABLERS                 = "legitbot_main_aimbot_disablers";
        constexpr const char* AIMBOT_DISABLERS_ENEMY_IN_SMOKE  = "legitbot_main_aimbot_disablers_enemy_in_smoke";
        constexpr const char* AIMBOT_DISABLERS_IN_AIR          = "legitbot_main_aimbot_disablers_in_air";
        constexpr const char* AIMBOT_DISABLERS_FLASHED         = "legitbot_main_aimbot_disablers_flashed";
        constexpr const char* HITBOXES                         = "legitbot_hitboxes";

        constexpr const char* ACCURACY                         = "legitbot_accuracy";
        constexpr const char* FIELD_OF_VIEW                    = "legitbot_accuracy_field_of_view";
        constexpr const char* SMOOTH                           = "legitbot_accuracy_smooth";
        constexpr const char* RECOIL_CONTROL_STANDALONE        = "legitbot_accuracy_recoil_control_standalone";
        constexpr const char* RECOIL_CONTROL_PITCH             = "legitbot_accuracy_recoil_control_pitch";
        constexpr const char* RECOIL_CONTROL_YAW               = "legitbot_accuracy_recoil_control_yaw";
        constexpr const char* OVERRIDE_FIRST_BULLET_FOV        = "legitbot_accuracy_override_first_bullet_field_of_vi";
        constexpr const char* OVERRIDE_FIRST_BULLET_SMOOTH     = "legitbot_accuracy_override_first_bullet_smooth";

        constexpr const char* MISC                             = "legitbot_misc";
        constexpr const char* BACKTRACKING                     = "legitbot_misc_backtracking";
        constexpr const char* PENETRATE_WALLS                  = "legitbot_misc_penetrate_walls";
        constexpr const char* PENETRATE_WALLS_MIN_DAMAGE       = "legitbot_misc_penetrate_walls_minimum_damage";
        constexpr const char* FIRST_BULLET_DELAY               = "legitbot_misc_first_bullet_delay";
        constexpr const char* KILL_DELAY                       = "legitbot_misc_kill_delay";
        constexpr const char* VISUALIZE_FOV                    = "legitbot_misc_visualize_fov";
        constexpr const char* AUTOMATIC_FIRE                   = "legitbot_misc_automatic_fire";
        constexpr const char* AUTOMATIC_FIRE_HIT_CHANCE        = "legitbot_misc_automatic_fire_hit_chance";
    }

    namespace players {

        constexpr const char* CHAMS_VISIBLE          = "players_chams_visible";
        constexpr const char* CHAMS_BEHIND_WALLS     = "players_chams_behind_walls";
        constexpr const char* CHAMS_INVISIBLE        = "players_chams_invisible";
        constexpr const char* CHAMS_MODEL            = "players_chams_model";
        constexpr const char* CHAMS_STYLE_SOLID      = "players_chams_style_solid";
        constexpr const char* CHAMS_STYLE_GLOW       = "players_chams_style_glow";
        constexpr const char* CHAMS_STYLE_GLASS      = "players_chams_style_glass";
        constexpr const char* CHAMS_STYLE_MATERIAL   = "players_chams_style_material";
        constexpr const char* CHAMS_FILL             = "players_chams_fill";
        constexpr const char* CHAMS_OUTLINE          = "players_chams_outline";
        constexpr const char* CHAMS_BRIGHTNESS       = "players_chams_brightness";
        constexpr const char* CHAMS_SHINE            = "players_chams_shine";
        constexpr const char* CHAMS_REFLECTIVITY     = "players_chams_reflectivity";
        constexpr const char* CHAMS_RIM              = "players_chams_rim";
        constexpr const char* CHAMS_PEARLESCENT      = "players_chams_pearlescent";
        constexpr const char* CHAMS_NO_OCCLUSION     = "players_chams_no_occlusion";
        constexpr const char* CHAMS_FAKE             = "players_chams_fake";
        constexpr const char* CHAMS_ON_SHOT          = "players_chams_on_shot";
        constexpr const char* CHAMS_ON_SHOT_DURATION = "players_chams_on_shot_duration";
        constexpr const char* CHAMS_ON_SHOT_LAST     = "players_chams_on_shot_last_shot_only";
        constexpr const char* CHAMS_HISTORY          = "players_chams_history";
        constexpr const char* CHAMS_HISTORY_ANIMATE  = "players_chams_history_animate";
        constexpr const char* CHAMS_RAGDOLLS         = "players_chams_ragdolls";
        constexpr const char* CHAMS_TRANSPARENCY     = "players_chams_transparency";
        constexpr const char* CHAMS_TRANSPARENCY_SCOPE     = "players_chams_transparency_scope";
        constexpr const char* CHAMS_TRANSPARENCY_GRENADES  = "players_chams_transparency_grenades";
        constexpr const char* CHAMS_TRANSPARENCY_TEAMMATES = "players_chams_transparency_teammates";
        constexpr const char* CHAMS_WEAPON           = "players_chams_weapon";
        constexpr const char* CHAMS_WEAPON_PERSPECTIVE     = "players_chams_weapon_perspective";
        constexpr const char* CHAMS_WEAPON_FPP       = "players_chams_weapon_perspective_fpp";
        constexpr const char* CHAMS_WEAPON_TPP       = "players_chams_weapon_perspective_tpp";
        constexpr const char* CHAMS_VIEWMODEL        = "players_chams_viewmodel";

        constexpr const char* ESP_BEHIND_WALLS       = "players_esp_behind_walls";
        constexpr const char* ESP_DORMANT            = "players_esp_dormant";
        constexpr const char* ESP_IN_GAME_RADAR      = "players_esp_in-game_radar";
        constexpr const char* ESP_SOUNDS             = "players_esp_sounds";
        constexpr const char* ESP_BULLET_TRACER      = "players_esp_bullet_tracer";
        constexpr const char* ESP_BULLET_TRACER_BEAM = "players_esp_bullet_tracer_style_beam";
        constexpr const char* ESP_BULLET_TRACER_LINE = "players_esp_bullet_tracer_style_line";
        constexpr const char* ESP_SHARED             = "players_esp_shared_esp";
        constexpr const char* ESP_SHARED_WITH_ENEMY  = "players_esp_shared_esp_share_with_enemies";
        constexpr const char* ESP_OFFSCREEN          = "players_esp_offscreen_esp";
        constexpr const char* ESP_OFFSCREEN_PULSING  = "players_esp_offscreen_esp_pulsing";
        constexpr const char* ESP_OFFSCREEN_RADIUS   = "players_esp_offscreen_esp_radius";
        constexpr const char* ESP_OFFSCREEN_SIZE     = "players_esp_offscreen_esp_size";
    }

    namespace world {

        constexpr const char* REMOVALS               = "world_main_removals";
        constexpr const char* REMOVALS_FLASHBANG     = "world_main_removals_flashbang";
        constexpr const char* REMOVALS_POST_PROC     = "world_main_removals_post_processing";
        constexpr const char* REMOVALS_SAFE_MOLOTOVS = "world_main_removals_safe_molotovs";
        constexpr const char* REMOVALS_SMOKE         = "world_main_removals_smoke_rendering";
        constexpr const char* VISUAL_RECOIL          = "world_main_visual_recoil";
        constexpr const char* VISUAL_RECOIL_ALL      = "world_main_visual_recoil_remove_all";
        constexpr const char* VISUAL_RECOIL_SHAKE    = "world_main_visual_recoil_remove_shake";
        constexpr const char* THIRDPERSON            = "world_main_force_thirdperson";
        constexpr const char* THIRDPERSON_DISTANCE   = "world_main_force_thirdperson_distance";
        constexpr const char* THIRDPERSON_SPECTATORS = "world_main_force_thirdperson_force_in_spectators";
        constexpr const char* THIRDPERSON_IGNORE_PROPS = "world_main_force_thirdperson_ignore_props";
        constexpr const char* FIELD_OF_VIEW          = "world_main_field_of_view";
        constexpr const char* OVERRIDE_ZOOM          = "world_main_override_zoom";
        constexpr const char* ZOOM_FORCE_VIEWMODEL   = "world_main_override_zoom_force_viewmodel";
        constexpr const char* ZOOM_INSTANT_SCOPE     = "world_main_override_zoom_instant_scope";
        constexpr const char* ZOOM_FORCE_SECOND      = "world_main_override_zoom_force_second_zoom";
        constexpr const char* ZOOM_SCOPE_OVERLAY     = "world_main_override_zoom_scope_overlay";

        constexpr const char* ESP_WEAPONS            = "world_esp_weapons";
        constexpr const char* ESP_WEAPONS_NAME       = "world_esp_weapons_name";
        constexpr const char* ESP_WEAPONS_ICON       = "world_esp_weapons_icon";
        constexpr const char* ESP_WEAPONS_AMMO       = "world_esp_weapons_ammo";
        constexpr const char* ESP_WEAPONS_GLOW       = "world_esp_weapons_glow";
        constexpr const char* ESP_GRENADES           = "world_esp_grenades";
        constexpr const char* ESP_GRENADES_NAME      = "world_esp_grenades_name";
        constexpr const char* ESP_GRENADES_TIMER     = "world_esp_grenades_timer";
        constexpr const char* ESP_GRENADES_RENDER_DST= "world_esp_grenades_render_dst";
        constexpr const char* ESP_GRENADES_TRAJECTORY= "world_esp_grenades_trajectory";
        constexpr const char* ESP_BOMB               = "world_esp_bomb";
        constexpr const char* ESP_BOMB_NAME          = "world_esp_bomb_name";
        constexpr const char* ESP_BOMB_TIMER         = "world_esp_bomb_timer";
        constexpr const char* ESP_BOMB_DAMAGE        = "world_esp_bomb_damage";
        constexpr const char* ESP_BOMB_GLOW          = "world_esp_bomb_glow";
        constexpr const char* ESP_CROSSHAIR          = "world_esp_crosshair";
        constexpr const char* ESP_CROSSHAIR_SNIPER   = "world_esp_crosshair_sniper";
        constexpr const char* ESP_CROSSHAIR_PEN      = "world_esp_crosshair_penetration";

        constexpr const char* NIGHT_MODE             = "world_ambient_night_mode";
        constexpr const char* STATIC_PROPS           = "world_ambient_static_props";
        constexpr const char* POST_PROCESSING        = "world_ambient_post_processing";
        constexpr const char* ILLUMINATION           = "world_ambient_illumination";
        constexpr const char* ILLUMINATION_DISTANCE  = "world_ambient_illumination_distance";
        constexpr const char* ILLUMINATION_BRIGHT    = "world_ambient_illumination_bright";
        constexpr const char* ILLUMINATION_PITCH     = "world_ambient_illumination_pitch";
        constexpr const char* ILLUMINATION_YAW       = "world_ambient_illumination_yaw";
        constexpr const char* ILLUMINATION_SUNLIGHT  = "world_ambient_illumination_sunlight";
        constexpr const char* FOG_CHANGER            = "world_ambient_fog_changer";
        constexpr const char* FOG_OVERRIDE           = "world_ambient_fog_changer_override";
        constexpr const char* FOG_DISTANCE           = "world_ambient_fog_changer_distance";
        constexpr const char* FOG_START              = "world_ambient_fog_changer_start";
        constexpr const char* FOG_CLEAN              = "world_ambient_fog_changer_clean";
        constexpr const char* SKYBOX_CHANGER         = "world_ambient_skybox_changer";
    }

    namespace main {

        constexpr const char* BUYBOT_PRIMARY         = "main_buybot_primary";
        constexpr const char* BUYBOT_SECONDARY       = "main_buybot_secondary";
        constexpr const char* BUYBOT_EQUIP_KEVLAR    = "main_buybot_equipment_kevlar";
        constexpr const char* BUYBOT_EQUIP_DEFUSER   = "main_buybot_equipment_defuser";
        constexpr const char* BUYBOT_EQUIP_DECOY     = "main_buybot_equipment_decoy";
        constexpr const char* BUYBOT_EQUIP_FLASH     = "main_buybot_equipment_flashbang";

        constexpr const char* PRESERVE_KILL_FEED     = "main_in-game_preserve_kill_feed";
        constexpr const char* REVEALS                = "main_in-game_reveals";
        constexpr const char* REVEALS_OVERWATCH      = "main_in-game_reveals_overwatch_players";
        constexpr const char* REVEALS_MONEY          = "main_in-game_reveals_player_money";
        constexpr const char* REVEALS_RANKS          = "main_in-game_reveals_player_ranks";
        constexpr const char* REVEALS_ENEMY_CHAT     = "main_in-game_reveals_enemy_chat";
        constexpr const char* SHARED_FEATURES        = "main_in-game_shared_features";
        constexpr const char* CLAN_TAG               = "main_in-game_clan_tag";

        constexpr const char* FAKE_LATENCY           = "main_other_fake_latency";
        constexpr const char* ANTI_UNTRUSTED         = "main_other_anti_untrusted";
        constexpr const char* UNLOCK_HIDDEN_CVARS    = "main_other_unlock_hidden_cvars";
        constexpr const char* FILTERS                = "main_other_filters";
        constexpr const char* FILTERS_CONSOLE        = "main_other_filters_console";
        constexpr const char* FILTERS_SERVER_ADS     = "main_other_filters_server_ads";
        constexpr const char* WINDOWS                = "main_other_windows";
        constexpr const char* WINDOWS_BOMB_INFO      = "main_other_windows_bomb_info";
        constexpr const char* WINDOWS_SPECTATORS     = "main_other_windows_spectators";
        constexpr const char* WINDOWS_WATERMARK      = "main_other_windows_watermark";
        constexpr const char* WINDOWS_HOTKEYS        = "main_other_windows_hotkeys";
        constexpr const char* LOG_EVENTS             = "main_other_log_events";
        constexpr const char* LOG_AIMBOT_SHOTS       = "main_other_log_events_aimbot_shots";
        constexpr const char* LOG_DAMAGE_DEALT       = "main_other_log_events_damage_dealt";
        constexpr const char* LOG_PURCHASES          = "main_other_log_events_purchases";
        constexpr const char* WEAPON_ACTIONS         = "main_other_weapon_actions";
        constexpr const char* WEAPON_QUICK_SWITCH    = "main_other_weapon_actions_quick_switch";
        constexpr const char* WEAPON_AUTO_PISTOLS    = "main_other_weapon_actions_auto_pistols";

        constexpr const char* BUNNY_HOP              = "main_movement_bunny_hop";
        constexpr const char* STRAFE_ASSIST          = "main_movement_strafe_assist";
        constexpr const char* EDGE_JUMP              = "main_movement_edge_jump";
        constexpr const char* QUICK_STOP             = "main_movement_quick_stop";
        constexpr const char* INFINITE_DUCK          = "main_movement_infinite_duck";
        constexpr const char* AIR_DUCK               = "main_movement_air_duck";
        constexpr const char* AIR_DUCK_MODE          = "main_movement_air_duck_mode";
        constexpr const char* AIR_STRAFE             = "main_movement_air_strafe";
        constexpr const char* AIR_STRAFE_CIRCLE      = "main_movement_air_strafe_circle_strafe";
        constexpr const char* AIR_STRAFE_SMOOTHING   = "main_movement_air_strafe_smoothing";
        constexpr const char* AIR_STRAFE_WASD        = "main_movement_air_strafe_wasd_strafe";
    }

    namespace settings {
        constexpr const char* MENU_SCALE             = "settings_main_menu_scale";
        constexpr const char* ANIMATION_SPEED        = "settings_main_animation_speed";
        constexpr const char* AUTO_SAVE              = "settings_main_auto_save";
        constexpr const char* LANGUAGE               = "settings_main_language";
        constexpr const char* STYLE                  = "settings_main_style";
        constexpr const char* ESP_SCALE              = "settings_main_esp_scale";
    }

    namespace menu {
        constexpr const char* CONFIG                 = "menu_config";
        constexpr const char* CONFIG_RELOAD          = "menu_config_reload";
        constexpr const char* CREATE_BIND            = "menu_create_bind";
        constexpr const char* SHOW_IN_BINDS          = "menu_show_in_binds";
        constexpr const char* SEARCH_TOOLTIP         = "menu_search_tooltip";
        constexpr const char* SCRIPT_STOP            = "menu_script_stop";
        constexpr const char* COLLECTIONS            = "menu_collections";
        constexpr const char* INVENTORY              = "menu_inventory";
        constexpr const char* WEAPONS_CONFIGS        = "menu_weaponsc";
        constexpr const char* LANGUAGE_CREATE        = "menu_language_create";
        constexpr const char* MARKET                 = "menu_market";
    }

    namespace preview {
        constexpr const char* MANAGE                 = "preview_manage";
        constexpr const char* ESP_NAME               = "preview_esp_name";
        constexpr const char* ESP_HELP               = "preview_esp_help";
        constexpr const char* LEGIT_NAME             = "preview_legit_name";
        constexpr const char* LEGIT_HELP             = "preview_legit_help";

        constexpr const char* SKELETON_OUTLINE       = "preview_skeleton_outline";
        constexpr const char* BOX_ROUNDING           = "preview_box_rounding";
        constexpr const char* BAR_NUMBER             = "preview_bar_number";
        constexpr const char* BAR_OPTIONS            = "preview_bar_options";
        constexpr const char* TEXT_FONT              = "preview_text_font";
        constexpr const char* TEXT_FLAGSTYLE         = "preview_text_flagstyle";
        constexpr const char* TEXT_LETTERCASE        = "preview_text_lettercase";

        constexpr const char* TYPE_FLAGS             = "preview_type_flags";
        constexpr const char* TYPE_ITEM              = "preview_type_item";
        constexpr const char* TYPE_LUA               = "preview_type_lua";
        constexpr const char* TYPE_MAIN              = "preview_type_main";
        constexpr const char* TYPE_RAGEBOT           = "preview_type_ragebot";

        constexpr const char* ITEM_AMMO              = "preview_item_ammo";
        constexpr const char* ITEM_AMMOBAR           = "preview_item_ammobar";
        constexpr const char* ITEM_ARMOR             = "preview_item_armor";
        constexpr const char* ITEM_ARMORBAR          = "preview_item_armorbar";
        constexpr const char* ITEM_BLIND             = "preview_item_blind";
        constexpr const char* ITEM_BOMBNAME          = "preview_item_bombname";
        constexpr const char* ITEM_BOX               = "preview_item_box";
        constexpr const char* ITEM_DAMAGE            = "preview_item_damage";
        constexpr const char* ITEM_DEFUSE            = "preview_item_defuse";
        constexpr const char* ITEM_DISTANCE          = "preview_item_distance";
        constexpr const char* ITEM_EXPLOITING        = "preview_item_exploiting";
        constexpr const char* ITEM_FD                = "preview_item_fd";
        constexpr const char* ITEM_GRENADES          = "preview_item_grenades";
        constexpr const char* ITEM_HASBOMB           = "preview_item_hasbomb";
        constexpr const char* ITEM_HIT               = "preview_item_hit";
        constexpr const char* ITEM_HITBOXES          = "preview_item_hitboxes";
        constexpr const char* ITEM_HOSTAGE           = "preview_item_hostage";
        constexpr const char* ITEM_HP                = "preview_item_hp";
        constexpr const char* ITEM_HPBAR             = "preview_item_hpbar";
        constexpr const char* ITEM_ICON              = "preview_item_icon";
        constexpr const char* ITEM_ITEMNAME          = "preview_item_itemname";
        constexpr const char* ITEM_LETHAL            = "preview_item_lethal";
        constexpr const char* ITEM_MONEY             = "preview_item_money";
        constexpr const char* ITEM_NAME              = "preview_item_name";
        constexpr const char* ITEM_OCCLUDED          = "preview_item_occluded";
        constexpr const char* ITEM_PIN               = "preview_item_pin";
        constexpr const char* ITEM_PING              = "preview_item_ping";
        constexpr const char* ITEM_PLANTBAR          = "preview_item_plantbar";
        constexpr const char* ITEM_RELOAD            = "preview_item_reload";
        constexpr const char* ITEM_SKELETON          = "preview_item_skeleton";
        constexpr const char* ITEM_TASER             = "preview_item_taser";
        constexpr const char* ITEM_TIMER             = "preview_item_timer";
        constexpr const char* ITEM_TIMERBAR          = "preview_item_timerbar";
        constexpr const char* ITEM_ZOOM              = "preview_item_zoom";
    }

    namespace style {
        constexpr const char* EDITOR                 = "style_editor";
        constexpr const char* VALS_ACTIVE_SWITCH     = "style_editor_vals_active_switch";
        constexpr const char* VALS_BLOCK_BG          = "style_editor_vals_block_bg";
        constexpr const char* VALS_BORDER            = "style_editor_vals_border";
        constexpr const char* VALS_BUTTON            = "style_editor_vals_button";
        constexpr const char* VALS_BUTTON_ACTIVE     = "style_editor_vals_button_active";
        constexpr const char* VALS_FRAME_BG          = "style_editor_vals_frame_background";
        constexpr const char* VALS_LINK              = "style_editor_vals_link";
        constexpr const char* VALS_MAIN_WINDOW_BG    = "style_editor_vals_main_window_background";
        constexpr const char* VALS_POPUP_BG          = "style_editor_vals_popup_background";
        constexpr const char* VALS_PREVIEW_BG        = "style_editor_vals_preview_background";
        constexpr const char* VALS_SCROLLBAR_BG      = "style_editor_vals_scrollbar_bg";
        constexpr const char* VALS_SELECTION         = "style_editor_vals_selection";
        constexpr const char* VALS_SEPARATOR         = "style_editor_vals_separator";
        constexpr const char* VALS_SHADOWS           = "style_editor_vals_shadows";
        constexpr const char* VALS_SIDEBAR_BG        = "style_editor_vals_sidebar_background";
        constexpr const char* VALS_SLIDER_BG         = "style_editor_vals_slider_bg";
        constexpr const char* VALS_SPINNER           = "style_editor_vals_spinner";
        constexpr const char* VALS_TAB               = "style_editor_vals_tab";
        constexpr const char* VALS_TEXT              = "style_editor_vals_text";
    }

    namespace watermark {
        constexpr const char* SETTINGS_BUILD         = "watermark_settings_build";
        constexpr const char* SETTINGS_CONFIG        = "watermark_settings_config";
        constexpr const char* SETTINGS_TIME          = "watermark_settings_current_time";
        constexpr const char* SETTINGS_FRAMERATE     = "watermark_settings_framerate";
        constexpr const char* SETTINGS_LATENCY       = "watermark_settings_latency";
        constexpr const char* SETTINGS_NICKNAME      = "watermark_settings_nickname";
        constexpr const char* SETTINGS_SERVER_IP     = "watermark_settings_server_ip";
    }

    namespace spectators {
        constexpr const char* SHOW_ENEMIES           = "spectators_settings_show_enemies";
        constexpr const char* SHOW_TEAMMATES         = "spectators_settings_show_teammates";
    }

    namespace hitboxes {
        constexpr const char* HEAD                   = "hitboxes_head";
        constexpr const char* NECK                   = "hitboxes_neck";
        constexpr const char* UPPER_CHEST            = "hitboxes_upper_chest";
        constexpr const char* CHEST                  = "hitboxes_chest";
        constexpr const char* LOWER_CHEST            = "hitboxes_lower_chest";
        constexpr const char* STOMACH                = "hitboxes_stomach";
        constexpr const char* PELVIS                 = "hitboxes_pelvis";
        constexpr const char* ARMS                   = "hitboxes_arms";
        constexpr const char* LEGS                   = "hitboxes_legs";
    }

}

namespace widgets_live {

    namespace fn {

        constexpr uintptr_t WIDGET_DRAW       = 0x41CABA30;

        constexpr uintptr_t RENDER_ROW        = 0x41BA4D70;

        constexpr uintptr_t RENDER_CHILD      = 0x412AE780;

        constexpr uintptr_t HASH_TO_STRING    = 0x41B969A0;

        constexpr uintptr_t BUILD_LABEL       = 0x41BA3FF0;

        constexpr uintptr_t SLIDER_INT        = 0x41CA8BA0;
        constexpr uintptr_t FLOAT_CTRL        = 0x41CA3F20;
        constexpr uintptr_t ICON_BUTTON       = 0x41CA9440;
        constexpr uintptr_t TAB_DRAW          = 0x41C9ADF0;
    }

    namespace vslot {
        constexpr uint32_t RENDER_ROW = 0xAC;
        constexpr uint32_t GROUP_RENDER = 0x4C;
    }

    namespace ctor {

        constexpr uintptr_t WIDGET_CONSTRUCT = 0x412E9ED0;

        constexpr uintptr_t WIDGET_SUBCTOR   = 0x41BA2D00;

        constexpr uintptr_t NL_MALLOC        = 0x41DA7B7C;

        constexpr uintptr_t INLINE_VEC_INIT  = 0x41DAA435;

        constexpr uint32_t WIDGET_SIZE = 0xF0;

        struct Descriptor {
            uint32_t hash;
            uint32_t parent;
            uint8_t  value;
            uint8_t  _v[3];
            uint32_t key2;
            uint8_t  _pad10[0x24];
            uint32_t callbackA;
            uint8_t  _pad38[0x24];
            uint32_t callbackB;
        };
        static_assert(sizeof(Descriptor) == 0x60, "ctor descriptor must be 0x60 bytes");
    }

    namespace vtbl {
        constexpr uintptr_t CHECKBOX  = 0x4206B564;
        constexpr uintptr_t GROUP     = 0x420620F4;
        constexpr uintptr_t BASE      = 0x420647A4;
        constexpr uintptr_t BASE_BASE = 0x4206C854;
    }

    constexpr uint32_t VALUE_OFFSET = 0xBC;

    constexpr uint32_t HASH_OFFSET = 0x0C;

    constexpr uint32_t SUBOPTIONS_OFFSET = 0x78;

    struct Widget {
        uintptr_t vtable;
        uint32_t  _pad04;
        uint32_t  flags;
        uint32_t  config_hash;
        uint32_t  config_hash2;
        uint32_t  config_hash_c;
        uint8_t   _mid[0xA4];

        uint8_t   value;
        uint8_t   _rest[0x43];
    };
    static_assert(offsetof(Widget, value) == 0xBC, "checkbox bool must be at +0xBC");

    inline bool  widget_get(uintptr_t widget)            { return mem::read_u32(widget + VALUE_OFFSET) & 0xFF; }
    inline void  widget_set(uintptr_t widget, bool on)   { uint8_t v = on ? 1 : 0; mem::write(widget + VALUE_OFFSET, &v, 1); }

    struct TypeHandler {
        uintptr_t vtable;
        uint8_t   _vfuncs[0x18];
        uintptr_t rtti_ptr;
        uint32_t  type_id;
        uint8_t   _rest[0x1C];
    };

    constexpr uint32_t PARENT_OFFSET = 0x5C;

    constexpr uint32_t GROUP_CHILDREN_BEGIN = 0x88;
    constexpr uint32_t GROUP_CHILDREN_END   = 0x8C;
    constexpr uint32_t GROUP_CHILDREN_CAP   = 0x90;

    constexpr uintptr_t LABEL_RESOLVER = 0x41B969A0;

    inline uint32_t widget_hash(uintptr_t widget) {
        return mem::read_u32(widget + 0x0C);
    }

    inline uintptr_t widget_type_handler(uintptr_t widget) {
        return mem::read_u32(widget + 0x18);
    }

}

namespace widget_ctor {

    constexpr uintptr_t WIDGET_CONSTRUCT  = 0x412E9ED0;
    constexpr uintptr_t NL_MALLOC         = 0x41DA7B7C;
    inline    uintptr_t LABEL_RESOLVER    = 0x41B969A0;
    constexpr uintptr_t INLINE_VEC_INIT   = 0x41DAA435;

    constexpr uintptr_t CATEGORY_CONSTRUCT = 0x412E7A80;

    inline    uintptr_t VTABLE_CHECKBOX   = 0x4206B564;
    inline    uintptr_t VTABLE_GROUP      = 0x420620F4;
    constexpr uintptr_t VTABLE_BASE       = 0x420647A4;
    constexpr uintptr_t VTABLE_BASE_BASE  = 0x4206C854;
    constexpr uintptr_t VTABLE_TAB_RAGEBOT = 0x4206BCC4;
    inline    uintptr_t VTABLE_TAB_MISC    = 0x4205FC44;
    inline    uintptr_t VTABLE_CAT_MISC    = 0x42063124;
    constexpr uintptr_t VTABLE_CAT_AIMBOT  = 0x42062DF4;
    constexpr uintptr_t VTABLE_CAT_VISUALS = 0x42068434;
    inline    uintptr_t VTABLE_SIDEBAR_CTR = 0x4206A674;
    constexpr uint32_t  HASH_CAT_MISC      = 0xC9B375F9;
    constexpr uint32_t  HASH_CAT_AIMBOT    = 0xF1CCEBA1;
    constexpr uint32_t  HASH_CAT_VISUALS   = 0x7C681DAC;

    inline    uintptr_t SIDEBAR_SPACING_SITE  = 0x4160B884;
    inline    uintptr_t SIDEBAR_SPACING_CONST = 0x4206CE24;

    inline    uintptr_t MENU_HEIGHT_GLOBAL    = 0x42508E1C;
    inline    uintptr_t MENU_HEIGHT_FINALIZE  = 0x4160D17B;

    inline    uintptr_t SIDEBAR_CONTAINER_PTR = 0x424F639C;

    inline    uintptr_t MENU_CONTEXT_PTR = 0x4252194C;
    constexpr uint32_t  MENU_LAYOUT_OFF  = 0x1528;
    constexpr uint32_t  MENU_WIDTH_OFF   = 0x694;

    constexpr uint32_t  MOUSE_X_OFF = 0x390;
    constexpr uint32_t  MOUSE_Y_OFF = 0x394;

    constexpr uint32_t  MOUSE1_OFF = 0xF8;
    constexpr uint32_t  MOUSE2_OFF = 0xF9;

    inline    uintptr_t POSCAP_SITE = 0x41C51B9D;
    inline    uintptr_t POSCAP_RET  = 0x41C51BB1;
    constexpr uint32_t  WIN_LEFT    = 0x60;
    constexpr uint32_t  WIN_TOP     = 0x64;
    constexpr uint32_t  WIN_RIGHT   = 0x68;
    constexpr uint32_t  WIN_BOTTOM  = 0x6C;

    constexpr uintptr_t MENU_POS_ROOT  = 0x42522E84;

    constexpr uint32_t  MENU_POS_X_OFF = 0x0C;
    constexpr uint32_t  MENU_POS_Y_OFF = 0x10;

    constexpr uint32_t OFF_VTABLE         = 0x00;
    constexpr uint32_t OFF_FLAGS          = 0x08;
    constexpr uint32_t OFF_HASH           = 0x0C;
    constexpr uint32_t OFF_KEY2           = 0x10;
    constexpr uint32_t OFF_HASH_COPY      = 0x14;
    constexpr uint32_t OFF_TYPE_HANDLER   = 0x18;
    constexpr uint32_t OFF_PARENT         = 0x5C;
    constexpr uint32_t OFF_SUBOPTIONS     = 0x78;
    constexpr uint32_t OFF_VALUE          = 0xBC;

    constexpr uint32_t GROUP_ANTIAIM_ANGLES = 0xD74C30C0;

    constexpr uint8_t RESOLVER_PROLOGUE[5] = { 0x57, 0x56, 0x89, 0xCE, 0x51 };

    inline bool widget_get(uintptr_t widget) {
        return *reinterpret_cast<uint8_t*>(widget + OFF_VALUE) != 0;
    }

    inline void widget_set(uintptr_t widget, bool on) {
        *reinterpret_cast<uint8_t*>(widget + OFF_VALUE) = on ? 1 : 0;
    }

    inline uintptr_t find_child_by_hash(uintptr_t group, uint32_t hash) {
        uintptr_t begin = mem::read_u32(group + widgets_live::GROUP_CHILDREN_BEGIN);
        uintptr_t end   = mem::read_u32(group + widgets_live::GROUP_CHILDREN_END);
        for (uintptr_t p = begin; p < end; p += 4) {
            uintptr_t child = mem::read_u32(p);
            if (child && mem::read_u32(child + OFF_HASH) == hash)
                return child;
        }
        return 0;
    }

}

constexpr int LAST = -1;

namespace builder_detail {

    struct LabelEntry { uint32_t hash; char text[128]; };

    struct State {
        LabelEntry labels[256];
        int        label_count;
        uint32_t   next_hash;
        uintptr_t  resolver_tramp;
        bool       resolver_hooked;
        uint8_t    resolver_orig[5];
        uintptr_t  sidebar;
        float      spacing_px;
        uintptr_t  spacing_cave;
        bool       spacing_hooked;
        uint8_t    spacing_orig[8];

        uintptr_t  height_cave;
        uintptr_t  height_force_addr;
        uintptr_t  height_desired_addr;
        uintptr_t  height_min_addr;
        uintptr_t  height_max_addr;
        bool       height_hooked;
        uint8_t    height_orig[12];

        bool       bounds_init;
        float      min_width, max_width, min_height, max_height;

        uintptr_t  poscap_cave;
        bool       poscap_hooked;
        uint8_t    poscap_orig[20];

        uintptr_t  sidebar_orig_begin;
        uintptr_t  sidebar_orig_end;
        uintptr_t  sidebar_orig_cap;
        bool       sidebar_saved;

        bool       disable_resolver;
        bool       disable_spacing;
    };

    static State g_state = {};
    inline State& S() { return g_state; }

    inline uint32_t gen_hash() { return 0xDEAD0000 + S().next_hash++; }

    static void (*g_log)(const char*) = nullptr;
    inline void blog(const char* m) { if (g_log) g_log(m); }
    inline void blogx(const char* m, uintptr_t v) {
        if (!g_log) return;
        char buf[160]; char hex[9]; const char* d = "0123456789ABCDEF";
        for (int i = 0; i < 8; ++i) hex[7 - i] = d[(v >> (i * 4)) & 0xF];
        hex[8] = 0;
        int o = 0;
        for (const char* p = m; *p && o < 140; ++p) buf[o++] = *p;
        buf[o++] = '0'; buf[o++] = 'x';
        for (int i = 0; i < 8; ++i) buf[o++] = hex[i];
        buf[o] = 0;
        g_log(buf);
    }

    inline void* nl_alloc(size_t n) {
        return HeapAlloc(GetProcessHeap(), 0, n);
    }

    inline void fill_nlstring(NLString* out, const char* text) {
        size_t len = strlen(text);
        if (len <= 15) {
            memset(out->buf, 0, 16);
            memcpy(out->buf, text, len);
            out->length   = (uint32_t)len;
            out->capacity = 15;
        } else {
            if (len > 120) len = 120;
            size_t alloc = (len + 1 + 3) & ~(size_t)3;
            char* buf = (char*)nl_alloc(alloc);
            if (!buf) { out->length = 0; out->capacity = 15; out->buf[0] = 0; return; }
            memset(buf, 0, alloc);
            memcpy(buf, text, len);
            out->heap_ptr = buf;
            out->length   = (uint32_t)len;
            out->capacity = (uint32_t)len;
        }
    }

    inline int __cdecl fill_label(NLString* out, uint32_t hash) {
        State& s = S();
        for (int i = 0; i < s.label_count; ++i) {
            if (s.labels[i].hash == hash) {
                fill_nlstring(out, s.labels[i].text);
                return 1;
            }
        }
        return 0;
    }

    inline uint32_t register_label(const char* text) {
        State& s = S();
        uint32_t hash = gen_hash();
        if (s.label_count < 256) {
            LabelEntry& e = s.labels[s.label_count++];
            e.hash = hash;
            size_t n = strlen(text);
            if (n > 127) n = 127;
            memcpy(e.text, text, n);
            e.text[n] = 0;
        }
        return hash;
    }

    inline bool install_resolver() {
        State& s = S();
        if (s.disable_resolver) { blog("[resolver] DISABLED (debug)"); return false; }
        if (s.resolver_hooked) return true;
        uintptr_t resolver = widget_ctor::LABEL_RESOLVER;
        if (*(uint8_t*)resolver == 0xE9) return false;
        if (memcmp((void*)resolver, widget_ctor::RESOLVER_PROLOGUE, 5) != 0) return false;
        memcpy(s.resolver_orig, (void*)resolver, 5);

        uint8_t* c = (uint8_t*)VirtualAlloc(nullptr, 128, MEM_COMMIT | MEM_RESERVE,
                                            PAGE_EXECUTE_READWRITE);
        if (!c) return false;
        s.resolver_tramp = (uintptr_t)c;
        size_t o = 0;

        c[o++] = 0x51;
        c[o++] = 0x8B; c[o++] = 0x44; c[o++] = 0x24; c[o++] = 0x0C;
        c[o++] = 0x8B; c[o++] = 0x54; c[o++] = 0x24; c[o++] = 0x08;
        c[o++] = 0x50;
        c[o++] = 0x52;
        c[o++] = 0xB8; *(uint32_t*)(c+o) = (uint32_t)(uintptr_t)&fill_label; o += 4;
        c[o++] = 0xFF; c[o++] = 0xD0;
        c[o++] = 0x83; c[o++] = 0xC4; c[o++] = 0x08;
        c[o++] = 0x59;
        c[o++] = 0x85; c[o++] = 0xC0;
        c[o++] = 0x74; size_t jz = o; c[o++] = 0x00;

        c[o++] = 0x8B; c[o++] = 0x44; c[o++] = 0x24; c[o++] = 0x04;
        c[o++] = 0xC2; c[o++] = 0x10; c[o++] = 0x00;
        c[jz] = (uint8_t)(o - (jz + 1));

        c[o++] = 0x57; c[o++] = 0x56; c[o++] = 0x89; c[o++] = 0xCE; c[o++] = 0x51;
        c[o++] = 0xE9;
        *(int32_t*)(c+o) = (int32_t)((resolver + 5) - ((uintptr_t)c + o + 4)); o += 4;

        blogx("[resolver] tramp=", (uintptr_t)c);
        blogx("[resolver] fill_label=", (uintptr_t)&fill_label);
        DWORD op;
        VirtualProtect((void*)resolver, 5, PAGE_EXECUTE_READWRITE, &op);
        ((uint8_t*)resolver)[0] = 0xE9;
        *(int32_t*)(resolver + 1) = (int32_t)((uintptr_t)c - (resolver + 5));
        VirtualProtect((void*)resolver, 5, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)resolver, 5);
        s.resolver_hooked = true;
        blog("[resolver] patched & live");
        return true;
    }

    inline uintptr_t g_widget_ctor_fn = 0x412E9ED0;
    inline uintptr_t g_cat_ctor_fn    = 0x412E7A80;
    inline uint32_t  g_cat_buf_size   = 0x2000;

    __declspec(naked) static uintptr_t __stdcall
    call_widget_ctor(uintptr_t , uintptr_t , uint32_t ,
                     uint32_t , uint32_t ) {
        __asm {
            push ebp
            mov  ebp, esp
            push edi
            push esi
            sub  esp, 60h
            mov  edi, esp
            xor  eax, eax
            mov  ecx, 18h
            rep  stosd
            mov  eax, [ebp+10h]
            mov  [esp], eax
            mov  eax, [ebp+0Ch]
            mov  [esp+4], eax
            mov  eax, [ebp+18h]
            mov  [esp+8], al
            mov  eax, [ebp+14h]
            mov  [esp+0Ch], eax
            mov  ecx, [ebp+8]
            mov  eax, g_widget_ctor_fn
            call eax
            pop  esi
            pop  edi
            mov  esp, ebp
            pop  ebp
            ret  14h
        }
    }

    __declspec(naked) static uintptr_t __stdcall
    call_cat_ctor(uintptr_t , uint32_t ) {
        __asm {
            push ebp
            mov  ebp, esp
            mov  ecx, [ebp+8]
            mov  eax, [ebp+0Ch]
            push eax
            mov  eax, g_cat_ctor_fn
            call eax
            mov  esp, ebp
            pop  ebp
            ret  8
        }
    }

    inline bool vector_insert(uintptr_t node, uintptr_t child, int pos) {
        using namespace widget_ctor;
        uint32_t begin = *(uint32_t*)(node + 0x88);
        uint32_t end   = *(uint32_t*)(node + 0x8C);
        uint32_t cap   = *(uint32_t*)(node + 0x90);
        uint32_t count = (end - begin) / 4;
        if (end >= cap) {
            uint32_t newcap = count + 8;
            uint32_t* nb = (uint32_t*)nl_alloc(newcap * 4);
            if (!nb) return false;
            memset(nb, 0, newcap * 4);
            if (count) memcpy(nb, (void*)begin, count * 4);
            begin = (uint32_t)nb;
            end   = begin + count * 4;
            cap   = begin + newcap * 4;
            *(uint32_t*)(node + 0x88) = begin;
            *(uint32_t*)(node + 0x90) = cap;
        }
        uint32_t idx = (pos < 0 || (uint32_t)pos > count) ? count : (uint32_t)pos;
        for (uint32_t i = count; i > idx; --i)
            *(uint32_t*)(begin + i * 4) = *(uint32_t*)(begin + (i - 1) * 4);
        *(uint32_t*)(begin + idx * 4) = (uint32_t)child;
        *(uint32_t*)(node + 0x8C) = end + 4;
        return true;
    }

    inline uintptr_t find_sidebar() {
        State& s = S();
        if (s.sidebar) return s.sidebar;
        __try {
            uint32_t cont = *(uint32_t*)widget_ctor::SIDEBAR_CONTAINER_PTR;
            if (cont < 0x40000000 || cont > 0x60000000) return 0;
            if (*(uint32_t*)cont != widget_ctor::VTABLE_SIDEBAR_CTR) return 0;

            uint32_t begin = *(uint32_t*)(cont + 0x88);
            uint32_t end   = *(uint32_t*)(cont + 0x8C);
            if (begin == 0 || end < begin) return 0;
            s.sidebar = cont;
            return cont;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    }

    inline void apply_spacing() {
        using namespace widget_ctor;
        State& s = S();
        if (s.disable_spacing) { blog("[spacing] DISABLED (debug)"); return; }
        if (s.spacing_hooked) {
            *(float*)(s.spacing_cave + 0x68) = s.spacing_px;
            return;
        }
        uintptr_t site = SIDEBAR_SPACING_SITE;

        const uint8_t opc[4] = {0xF3,0x0F,0x59,0x05};
        if (memcmp((void*)site, opc, 4) != 0) return;
        if (!s.sidebar) return;
        memcpy(s.spacing_orig, (void*)site, 8);

        uint8_t* c = (uint8_t*)VirtualAlloc(nullptr, 128, MEM_COMMIT | MEM_RESERVE,
                                            PAGE_EXECUTE_READWRITE);
        if (!c) return;
        s.spacing_cave = (uintptr_t)c;
        uintptr_t ret = site + 8;

        *(uint32_t*)(c + 0x60) = (uint32_t)s.sidebar;
        *(float*)   (c + 0x64) = *(float*)SIDEBAR_SPACING_CONST;
        *(float*)   (c + 0x68) = s.spacing_px;

        size_t o = 0;
        c[o++] = 0x50;
        c[o++] = 0x52;
        c[o++] = 0x8B; c[o++] = 0x46; c[o++] = 0x08;
        c[o++] = 0x40;
        c[o++] = 0x3B; c[o++] = 0xC7;
        c[o++] = 0x77; size_t ja = o; c[o++] = 0x00;
        c[o++] = 0x8B; c[o++] = 0x15; *(uint32_t*)(c+o) = (uint32_t)(s.spacing_cave + 0x60); o += 4;
        c[o++] = 0x8B; c[o++] = 0x92; *(uint32_t*)(c+o) = 0x88; o += 4;
        c[o++] = 0x8B; c[o++] = 0x14; c[o++] = 0x82;
        c[o++] = 0x8B; c[o++] = 0x52; c[o++] = 0x0C;
        c[o++] = 0x81; c[o++] = 0xE2; *(uint32_t*)(c+o) = 0xFFFF0000; o += 4;
        c[o++] = 0x81; c[o++] = 0xFA; *(uint32_t*)(c+o) = 0xDEAD0000; o += 4;
        c[o++] = 0x75; size_t jne = o; c[o++] = 0x00;

        c[o++] = 0x5A;
        c[o++] = 0x58;
        c[o++] = 0xF3; c[o++] = 0x0F; c[o++] = 0x59; c[o++] = 0x05;
        *(uint32_t*)(c+o) = (uint32_t)(s.spacing_cave + 0x68); o += 4;
        c[o++] = 0xE9; *(int32_t*)(c+o) = (int32_t)(ret - (s.spacing_cave + o + 4)); o += 4;
        size_t stock = o;
        c[ja]  = (uint8_t)(stock - (ja + 1));
        c[jne] = (uint8_t)(stock - (jne + 1));

        c[o++] = 0x5A;
        c[o++] = 0x58;
        c[o++] = 0xF3; c[o++] = 0x0F; c[o++] = 0x59; c[o++] = 0x05;
        *(uint32_t*)(c+o) = (uint32_t)(s.spacing_cave + 0x64); o += 4;
        c[o++] = 0xE9; *(int32_t*)(c+o) = (int32_t)(ret - (s.spacing_cave + o + 4)); o += 4;

        DWORD op;
        VirtualProtect((void*)site, 8, PAGE_EXECUTE_READWRITE, &op);
        uint8_t* p = (uint8_t*)site;
        p[0] = 0xE9;
        *(int32_t*)(p + 1) = (int32_t)(s.spacing_cave - (site + 5));
        p[5] = 0x90; p[6] = 0x90; p[7] = 0x90;
        VirtualProtect((void*)site, 8, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)site, 8);
        s.spacing_hooked = true;
        blogx("[spacing] patched, cave=", s.spacing_cave);
    }

    inline void geom_defaults();

    inline void install_height_hook() {
        using namespace widget_ctor;
        State& s = S();
        if (s.height_hooked) return;
        const uintptr_t site = MENU_HEIGHT_FINALIZE;
        const uintptr_t ret  = site + 12;

        const uint8_t op1[4] = {0xF3,0x0F,0x5F,0xC2};
        const uint8_t op2[4] = {0xF3,0x0F,0x10,0x0D};
        if (memcmp((void*)site, op1, 4) != 0 || memcmp((void*)(site + 4), op2, 4) != 0) return;
        memcpy(s.height_orig, (void*)site, 12);

        uint8_t* c = (uint8_t*)VirtualAlloc(nullptr, 128, MEM_COMMIT | MEM_RESERVE,
                                            PAGE_EXECUTE_READWRITE);
        if (!c) return;
        s.height_cave = (uintptr_t)c;
        uintptr_t force_addr   = s.height_cave + 0x60;
        uintptr_t desired_addr = s.height_cave + 0x64;
        uintptr_t min_addr     = s.height_cave + 0x68;
        uintptr_t max_addr     = s.height_cave + 0x6C;
        s.height_force_addr   = force_addr;
        s.height_desired_addr = desired_addr;
        s.height_min_addr     = min_addr;
        s.height_max_addr     = max_addr;
        geom_defaults();
        *(uint8_t*)force_addr   = 0;
        *(float*)  desired_addr = 0.0f;
        *(float*)  min_addr     = s.min_height;
        *(float*)  max_addr     = s.max_height;

        size_t o = 0;

        c[o++] = 0xF3; c[o++] = 0x0F; c[o++] = 0x5F; c[o++] = 0xC2;

        c[o++] = 0x80; c[o++] = 0x3D; *(uint32_t*)(c+o) = (uint32_t)force_addr; o += 4; c[o++] = 0x00;

        c[o++] = 0x74; c[o++] = 0x08;

        c[o++] = 0xF3; c[o++] = 0x0F; c[o++] = 0x10; c[o++] = 0x05; *(uint32_t*)(c+o) = (uint32_t)desired_addr; o += 4;

        c[o++] = 0xF3; c[o++] = 0x0F; c[o++] = 0x5F; c[o++] = 0x05; *(uint32_t*)(c+o) = (uint32_t)min_addr; o += 4;

        c[o++] = 0xF3; c[o++] = 0x0F; c[o++] = 0x5D; c[o++] = 0x05; *(uint32_t*)(c+o) = (uint32_t)max_addr; o += 4;

        c[o++] = 0x80; c[o++] = 0x3D; *(uint32_t*)(c+o) = (uint32_t)force_addr; o += 4; c[o++] = 0x00;
        c[o++] = 0x74; c[o++] = 0x08;
        c[o++] = 0xF3; c[o++] = 0x0F; c[o++] = 0x11; c[o++] = 0x05; *(uint32_t*)(c+o) = (uint32_t)MENU_HEIGHT_GLOBAL; o += 4;

        c[o++] = 0xF3; c[o++] = 0x0F; c[o++] = 0x10; c[o++] = 0x0D; *(uint32_t*)(c+o) = (uint32_t)MENU_HEIGHT_GLOBAL; o += 4;

        c[o++] = 0xE9; *(int32_t*)(c+o) = (int32_t)(ret - (s.height_cave + o + 4)); o += 4;

        DWORD op;
        VirtualProtect((void*)site, 12, PAGE_EXECUTE_READWRITE, &op);
        uint8_t* p = (uint8_t*)site;
        p[0] = 0xE9;
        *(int32_t*)(p + 1) = (int32_t)(s.height_cave - (site + 5));
        for (int i = 5; i < 12; ++i) p[i] = 0x90;
        VirtualProtect((void*)site, 12, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)site, 12);
        s.height_hooked = true;
        blogx("[height] patched, cave=", s.height_cave);
    }

    inline void geom_defaults() {
        State& s = S();
        if (s.bounds_init) return;
        s.min_width  = 0.0f;  s.max_width  = 100000.0f;
        s.min_height = 0.0f;  s.max_height = 100000.0f;
        s.bounds_init = true;
    }

    inline void height_push_bounds() {
        State& s = S();
        if (s.height_hooked) {
            *(float*)s.height_min_addr = s.min_height;
            *(float*)s.height_max_addr = s.max_height;
        }
    }

    inline float clampf(float v, float lo, float hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    inline void install_poscap_hook() {
        using namespace widget_ctor;
        State& s = S();
        if (s.poscap_hooked) return;
        const uint8_t orig[20] = {
            0xF3,0x0F,0x11,0x4E,0x60, 0xF3,0x0F,0x11,0x46,0x64,
            0xF3,0x0F,0x11,0x56,0x68, 0xF3,0x0F,0x11,0x5E,0x6C };
        if (memcmp((void*)POSCAP_SITE, orig, 20) != 0) return;
        memcpy(s.poscap_orig, (void*)POSCAP_SITE, 20);

        uint8_t* c = (uint8_t*)VirtualAlloc(nullptr, 512, MEM_COMMIT | MEM_RESERVE,
                                            PAGE_EXECUTE_READWRITE);
        if (!c) return;
        s.poscap_cave = (uintptr_t)c;
        uintptr_t left_addr = s.poscap_cave + 0x100;
        uintptr_t top_addr  = s.poscap_cave + 0x104;
        uintptr_t node_addr = s.poscap_cave + 0x108;
        uintptr_t tol_addr  = s.poscap_cave + 0x10C;
        uintptr_t one_addr  = s.poscap_cave + 0x110;
        uintptr_t act_addr  = s.poscap_cave + 0x114;
        uintptr_t ovL_addr  = s.poscap_cave + 0x118;
        uintptr_t ovT_addr  = s.poscap_cave + 0x11C;
        uintptr_t ovR_addr  = s.poscap_cave + 0x120;
        uintptr_t ovB_addr  = s.poscap_cave + 0x124;
        uintptr_t right_addr  = s.poscap_cave + 0x128;
        uintptr_t bottom_addr = s.poscap_cave + 0x12C;
        uintptr_t cb_addr     = s.poscap_cave + 0x130;
        uintptr_t minh_addr   = s.poscap_cave + 0x134;
        *(uint32_t*)left_addr = 0; *(uint32_t*)top_addr = 0; *(uint32_t*)node_addr = 0;
        *(float*)   tol_addr  = 100.0f;
        *(float*)   one_addr  = 1.0f;
        *(float*)   minh_addr = 200.0f;
        *(uint8_t*) act_addr  = 0;
        *(uint32_t*)ovL_addr = 0; *(uint32_t*)ovT_addr = 0;
        *(uint32_t*)ovR_addr = 0; *(uint32_t*)ovB_addr = 0;
        *(uint32_t*)right_addr = 0; *(uint32_t*)bottom_addr = 0;
        *(uint32_t*)cb_addr = 0;

        size_t o = 0;
        size_t fix[6]; int nf = 0;

        c[o++]=0xF3;c[o++]=0x0F;c[o++]=0x11;c[o++]=0x4E;c[o++]=0x60;
        c[o++]=0xF3;c[o++]=0x0F;c[o++]=0x11;c[o++]=0x46;c[o++]=0x64;
        c[o++]=0xF3;c[o++]=0x0F;c[o++]=0x11;c[o++]=0x56;c[o++]=0x68;
        c[o++]=0xF3;c[o++]=0x0F;c[o++]=0x11;c[o++]=0x5E;c[o++]=0x6C;

        c[o++]=0xF3;c[o++]=0x0F;c[o++]=0x5C;c[o++]=0xD1;
        c[o++]=0xF3;c[o++]=0x0F;c[o++]=0x5C;c[o++]=0xD8;

        c[o++]=0x50;
        c[o++]=0xA1;*(uint32_t*)(c+o)=(uint32_t)MENU_CONTEXT_PTR;o+=4;
        c[o++]=0x85;c[o++]=0xC0;
        c[o++]=0x0F;c[o++]=0x84;fix[nf++]=o;o+=4;

        c[o++]=0xF3;c[o++]=0x0F;c[o++]=0x10;c[o++]=0x80;*(uint32_t*)(c+o)=0x1BBC;o+=4;
        c[o++]=0xF3;c[o++]=0x0F;c[o++]=0x5C;c[o++]=0xD0;
        c[o++]=0xF3;c[o++]=0x0F;c[o++]=0x59;c[o++]=0xD2;

        c[o++]=0x0F;c[o++]=0x2F;c[o++]=0x15;*(uint32_t*)(c+o)=(uint32_t)tol_addr;o+=4;
        c[o++]=0x0F;c[o++]=0x87;fix[nf++]=o;o+=4;

        c[o++]=0x0F;c[o++]=0x2F;c[o++]=0x1D;*(uint32_t*)(c+o)=(uint32_t)minh_addr;o+=4;
        c[o++]=0x0F;c[o++]=0x82;fix[nf++]=o;o+=4;

        c[o++]=0x0F;c[o++]=0x2F;c[o++]=0x0D;*(uint32_t*)(c+o)=(uint32_t)one_addr;o+=4;
        c[o++]=0x0F;c[o++]=0x86;fix[nf++]=o;o+=4;

        c[o++]=0x8B;c[o++]=0x46;c[o++]=0x60; c[o++]=0xA3;*(uint32_t*)(c+o)=(uint32_t)left_addr;o+=4;
        c[o++]=0x8B;c[o++]=0x46;c[o++]=0x64; c[o++]=0xA3;*(uint32_t*)(c+o)=(uint32_t)top_addr;o+=4;
        c[o++]=0x8B;c[o++]=0x46;c[o++]=0x68; c[o++]=0xA3;*(uint32_t*)(c+o)=(uint32_t)right_addr;o+=4;
        c[o++]=0x8B;c[o++]=0x46;c[o++]=0x6C; c[o++]=0xA3;*(uint32_t*)(c+o)=(uint32_t)bottom_addr;o+=4;
        c[o++]=0x89;c[o++]=0x35;*(uint32_t*)(c+o)=(uint32_t)node_addr;o+=4;

        c[o++]=0xA1;*(uint32_t*)(c+o)=(uint32_t)cb_addr;o+=4;
        c[o++]=0x85;c[o++]=0xC0;
        c[o++]=0x74;c[o++]=0x02;
        c[o++]=0xFF;c[o++]=0xD0;

        c[o++]=0x80;c[o++]=0x3D;*(uint32_t*)(c+o)=(uint32_t)act_addr;o+=4;c[o++]=0x00;
        c[o++]=0x0F;c[o++]=0x84;fix[nf++]=o;o+=4;
        c[o++]=0xA1;*(uint32_t*)(c+o)=(uint32_t)ovL_addr;o+=4; c[o++]=0x89;c[o++]=0x46;c[o++]=0x60;
        c[o++]=0xA1;*(uint32_t*)(c+o)=(uint32_t)ovT_addr;o+=4; c[o++]=0x89;c[o++]=0x46;c[o++]=0x64;
        c[o++]=0xA1;*(uint32_t*)(c+o)=(uint32_t)ovR_addr;o+=4; c[o++]=0x89;c[o++]=0x46;c[o++]=0x68;
        c[o++]=0xA1;*(uint32_t*)(c+o)=(uint32_t)ovB_addr;o+=4; c[o++]=0x89;c[o++]=0x46;c[o++]=0x6C;

        size_t nocap = o;
        c[o++]=0x58;
        c[o++]=0xE9;*(int32_t*)(c+o)=(int32_t)(POSCAP_RET-(s.poscap_cave+o+4));o+=4;

        for (int i = 0; i < nf; ++i)
            *(int32_t*)(c + fix[i]) = (int32_t)(nocap - (fix[i] + 4));

        DWORD op;
        VirtualProtect((void*)POSCAP_SITE, 20, PAGE_EXECUTE_READWRITE, &op);
        uint8_t* p = (uint8_t*)POSCAP_SITE;
        p[0] = 0xE9;
        *(int32_t*)(p + 1) = (int32_t)(s.poscap_cave - (POSCAP_SITE + 5));
        for (int i = 5; i < 20; ++i) p[i] = 0x90;
        VirtualProtect((void*)POSCAP_SITE, 20, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)POSCAP_SITE, 20);
        s.poscap_hooked = true;
        blogx("[poscap] patched, cave=", s.poscap_cave);
    }

    inline float poscap_left()   { State& s=S(); return s.poscap_cave ? *(float*)(s.poscap_cave+0x100) : 0.0f; }
    inline float poscap_top()    { State& s=S(); return s.poscap_cave ? *(float*)(s.poscap_cave+0x104) : 0.0f; }
    inline float poscap_right()  { State& s=S(); return s.poscap_cave ? *(float*)(s.poscap_cave+0x128) : 0.0f; }
    inline float poscap_bottom() { State& s=S(); return s.poscap_cave ? *(float*)(s.poscap_cave+0x12C) : 0.0f; }
    inline uintptr_t window_node() {
        State& s = S();
        if (!s.poscap_cave) return 0;
        uint32_t n = *(uint32_t*)(s.poscap_cave + 0x108);
        return (n >= 0x10000 && n < 0x80000000) ? n : 0;
    }

    inline void set_pin(bool active, float l, float t, float r, float b) {
        State& s = S();
        if (!s.poscap_cave) return;
        *(float*)  (s.poscap_cave + 0x118) = l;
        *(float*)  (s.poscap_cave + 0x11C) = t;
        *(float*)  (s.poscap_cave + 0x120) = r;
        *(float*)  (s.poscap_cave + 0x124) = b;
        *(uint8_t*)(s.poscap_cave + 0x114) = active ? 1 : 0;
    }

    inline uintptr_t create_category(uintptr_t sidebar, uint32_t hash) {

        uint32_t bufsz = g_cat_buf_size + 0x1000;
        if (bufsz < 0x2000) bufsz = 0x2000;
        void* buf = nl_alloc(bufsz);
        if (!buf) return 0;
        memset(buf, 0, bufsz);
        uintptr_t cat = call_cat_ctor((uintptr_t)buf, 0);
        if (!cat) return 0;
        *(uint32_t*)(cat + 0x00) = widget_ctor::VTABLE_CAT_MISC;
        *(uint32_t*)(cat + 0x08) = 1;
        *(uint32_t*)(cat + 0x0C) = hash;
        *(uint32_t*)(cat + 0x14) = hash;
        *(float*)   (cat + 0x54) = 1.0f;
        *(uint32_t*)(cat + 0x5C) = (uint32_t)sidebar;
        void* tabvec = nl_alloc(0x20);
        if (!tabvec) return 0;
        memset(tabvec, 0, 0x20);
        *(uint32_t*)(cat + 0x88) = (uint32_t)tabvec;
        *(uint32_t*)(cat + 0x8C) = (uint32_t)tabvec;
        *(uint32_t*)(cat + 0x90) = (uint32_t)tabvec + 0x20;
        return cat;
    }

    inline uintptr_t create_tab(uintptr_t category, uint32_t hash, const char* icon) {
        void* buf = nl_alloc(0x200);
        if (!buf) return 0;
        memset(buf, 0, 0x200);
        uintptr_t tab = (uintptr_t)buf;
        *(uint32_t*)(tab + 0x00) = widget_ctor::VTABLE_TAB_MISC;
        *(uint32_t*)(tab + 0x08) = 1;
        *(uint32_t*)(tab + 0x0C) = hash;
        *(uint32_t*)(tab + 0x14) = hash;
        *(float*)   (tab + 0x54) = 1.0f;
        *(float*)   (tab + 0x58) = 1.0f;
        *(uint32_t*)(tab + 0x5C) = (uint32_t)category;
        void* gvec = nl_alloc(0x20);
        if (!gvec) return 0;
        memset(gvec, 0, 0x20);
        *(uint32_t*)(tab + 0x88) = (uint32_t)gvec;
        *(uint32_t*)(tab + 0x8C) = (uint32_t)gvec;
        *(uint32_t*)(tab + 0x90) = (uint32_t)gvec + 0x20;
        if (icon && icon[0]) fill_nlstring((NLString*)(tab + 0xA8), icon);
        return tab;
    }

    inline uintptr_t create_group(uintptr_t tab, uint32_t hash) {
        void* buf = nl_alloc(0x200);
        if (!buf) return 0;
        memset(buf, 0, 0x200);
        uintptr_t group = (uintptr_t)buf;
        *(uint32_t*)(group + 0x00) = widget_ctor::VTABLE_GROUP;
        *(uint32_t*)(group + 0x08) = 1;
        *(uint32_t*)(group + 0x0C) = hash;
        *(uint32_t*)(group + 0x14) = hash;
        *(float*)   (group + 0x54) = 1.0f;
        *(float*)   (group + 0x58) = 1.0f;
        *(uint32_t*)(group + 0x5C) = (uint32_t)tab;
        void* cvec = nl_alloc(0x40);
        if (!cvec) return 0;
        memset(cvec, 0, 0x40);
        *(uint32_t*)(group + 0x88) = (uint32_t)cvec;
        *(uint32_t*)(group + 0x8C) = (uint32_t)cvec;
        *(uint32_t*)(group + 0x90) = (uint32_t)cvec + 0x40;
        return group;
    }

}

namespace sig {

    inline uint32_t rd32(uintptr_t a) {
        if (!a) return 0;
        uint32_t v = 0;
        __try { v = *(volatile uint32_t*)a; }
        __except (EXCEPTION_EXECUTE_HANDLER) { v = 0; }
        return v;
    }

    constexpr DWORD kExecMask = PAGE_EXECUTE | PAGE_EXECUTE_READ |
                                PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;

    constexpr uintptr_t kScanLo = 0x41000000;
    constexpr uintptr_t kScanHi = 0x43000000;

    inline int parse(const char* pat, uint8_t* bytes, bool* mask, int cap) {
        int n = 0;
        auto hx = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            return 0;
        };
        for (const char* p = pat; *p && n < cap; ) {
            if (*p == ' ') { ++p; continue; }
            if (p[0] == '?') { mask[n] = false; bytes[n] = 0; ++n; p += (p[1] == '?') ? 2 : 1; continue; }
            bytes[n] = (uint8_t)((hx(p[0]) << 4) | hx(p[1])); mask[n] = true; ++n; p += 2;
        }
        return n;
    }

    inline bool match_at(const uint8_t* p, const uint8_t* bytes, const bool* mask, int n) {
        for (int j = 0; j < n; ++j) if (mask[j] && p[j] != bytes[j]) return false;
        return true;
    }

    inline int scan_all(const char* pat, uintptr_t* out, int cap) {
        uint8_t bytes[64]; bool mask[64];
        int n = parse(pat, bytes, mask, 64);
        if (n == 0) return 0;
        int found = 0;
        MEMORY_BASIC_INFORMATION mbi;
        uintptr_t addr = kScanLo;
        while (addr < kScanHi && VirtualQuery((void*)addr, &mbi, sizeof(mbi))) {
            if (mbi.State == MEM_COMMIT && (mbi.Protect & kExecMask) && !(mbi.Protect & PAGE_GUARD)) {
                uint8_t* base = (uint8_t*)mbi.BaseAddress;
                size_t   sz   = mbi.RegionSize;
                if (sz >= (size_t)n)
                    for (size_t i = 0, last = sz - n; i <= last; ++i)
                        if (match_at(base + i, bytes, mask, n)) {
                            if (found < cap) out[found] = (uintptr_t)(base + i);
                            ++found;
                            if (found >= cap) return found;
                        }
            }
            addr = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        }
        return found;
    }

    inline uintptr_t scan(const char* pat) {
        uintptr_t a = 0;
        return scan_all(pat, &a, 1) ? a : 0;
    }

    inline uintptr_t scan_in(uintptr_t start, size_t len, const char* pat) {
        uint8_t bytes[64]; bool mask[64];
        int n = parse(pat, bytes, mask, 64);
        if (n == 0 || len < (size_t)n) return 0;
        for (size_t i = 0, last = len - n; i <= last; ++i)
            if (match_at((const uint8_t*)(start + i), bytes, mask, n)) return start + i;
        return 0;
    }

    inline int count_callers(uintptr_t target) {
        int count = 0;
        MEMORY_BASIC_INFORMATION mbi;
        uintptr_t addr = kScanLo;
        while (addr < kScanHi && VirtualQuery((void*)addr, &mbi, sizeof(mbi))) {
            if (mbi.State == MEM_COMMIT && (mbi.Protect & kExecMask) && !(mbi.Protect & PAGE_GUARD)) {
                uint8_t* base = (uint8_t*)mbi.BaseAddress;
                size_t   sz   = mbi.RegionSize;
                if (sz >= 5)
                    for (size_t i = 0, last = sz - 5; i <= last; ++i)
                        if (base[i] == 0xE8) {
                            int32_t rel = *(int32_t*)(base + i + 1);
                            if ((uintptr_t)(base + i) + 5 + rel == target) ++count;
                        }
            }
            addr = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        }
        return count;
    }

    inline uint32_t est_obj_size(uintptr_t fn) {
        if (fn < kScanLo || fn >= kScanHi) return 0;
        uint32_t maxoff = 0;
        __try {
            const uint8_t* p = (const uint8_t*)fn;
            for (int i = 0; i < 0x600; ++i) {
                uint32_t v = 0; bool hit = false;
                if (p[i] == 0x81 && p[i+1] == 0xC1) { v = *(uint32_t*)(p+i+2); hit = true; }
                else if (p[i] == 0x8D && (p[i+1] & 0xC7) == 0x86) { v = *(uint32_t*)(p+i+2); hit = true; }
                else if (p[i] == 0xC7 && (p[i+1] & 0xC7) == 0x86) { v = *(uint32_t*)(p+i+2); hit = true; }
                if (hit && v < 0x100000 && v > maxoff) maxoff = v;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { return maxoff; }
        return maxoff;
    }

}

struct ResolvedAddrs {

    uintptr_t ctx_ptr        = 0;
    uintptr_t container_ptr  = 0;
    uintptr_t spacing_site   = 0;
    uintptr_t spacing_const  = 0;
    uintptr_t height_site    = 0;
    uintptr_t height_global  = 0;
    uintptr_t poscap_site    = 0;
    uintptr_t resolver       = 0;
    uintptr_t widget_ctor    = 0;

    uintptr_t vt_cat         = 0;
    uintptr_t cat_ctor       = 0;
    uint32_t  cat_obj_size   = 0;
    uintptr_t vt_tab         = 0;
    uintptr_t vt_group       = 0;
    uintptr_t vt_checkbox    = 0;
};

inline ResolvedAddrs resolve_all() {
    using namespace sig;
    ResolvedAddrs r;
    uintptr_t m;

    if ((m = scan("A1 ?? ?? ?? ?? 83 C0 08 C3 CC CC CC CC"))) r.ctx_ptr = rd32(m + 1);

    if ((m = scan("A1 ?? ?? ?? ?? 8B 88 88 00 00 00 8B 90 8C 00 00 00 29 CA"))) {
        r.container_ptr = rd32(m + 1);

        uintptr_t mm = scan_in(m, 0x40, "F3 0F 10 83 A4 06 00 00 F3 0F 59 05");
        if (mm) { r.spacing_site = mm + 8; r.spacing_const = rd32(mm + 12); }
    }

    if ((m = scan("F3 0F 5F C2 F3 0F 10 0D ?? ?? ?? ?? F3 0F 5F C8"))) {
        r.height_site   = m;
        r.height_global = rd32(m + 8);
    }

    if ((m = scan("F3 0F 11 4E 60 F3 0F 11 46 64 F3 0F 11 56 68 F3 0F 11 5E 6C"))) r.poscap_site = m;

    if ((m = scan("57 56 89 CE 51 E8 ?? ?? ?? ?? 83 C4 04 85 C0 75"))) r.resolver = m;

    {
        uintptr_t cand[8];
        int nc = scan_all("55 89 E5 53 57 56 83 EC 20 89 CE 89 65 D4 8D 55 08 89 65 E4 C7 45 F0 FF FF FF FF", cand, 8);
        int bestCnt = -1;
        for (int i = 0; i < nc; ++i) {
            int c = count_callers(cand[i]);
            if (c > bestCnt) { bestCnt = c; r.widget_ctor = cand[i]; }
        }
    }

    __try {
        if (r.container_ptr) {
            uintptr_t cont = rd32(r.container_ptr);
            uintptr_t cb = rd32(cont + 0x88), ce = rd32(cont + 0x8C);

            uintptr_t bestCat = 0; uint32_t bestSize = 0xFFFFFFFF;
            for (uintptr_t cp = cb; cp && cp + 4 <= ce && (cp - cb) < 0x400; cp += 4) {
                uintptr_t cat = rd32(cp); if (!cat) continue;
                uintptr_t vt  = rd32(cat); if (vt < 0x41000000 || vt > 0x43000000) continue;
                uintptr_t ct  = rd32(vt);
                uint32_t  sz  = est_obj_size(ct);
                if (sz > 0 && sz < bestSize) { bestSize = sz; bestCat = cat; }
            }
            if (bestCat) {
                r.vt_cat       = rd32(bestCat);
                r.cat_ctor     = rd32(r.vt_cat);
                r.cat_obj_size = bestSize;
                uintptr_t tab0 = rd32(rd32(bestCat + 0x88));
                r.vt_tab   = rd32(tab0);
                uintptr_t grp0 = rd32(rd32(tab0 + 0x88));
                r.vt_group = rd32(grp0);
            }

            uintptr_t vts[64]; int cnt[64]; int nv = 0;
            for (uintptr_t cp = cb; cp && cp + 4 <= ce && (cp - cb) < 0x400; cp += 4) {
                uintptr_t cat = rd32(cp); if (!cat) continue;
                uintptr_t tb = rd32(cat + 0x88), te = rd32(cat + 0x8C);
                for (uintptr_t tp = tb; tp && tp + 4 <= te && (tp - tb) < 0x400; tp += 4) {
                    uintptr_t tab = rd32(tp); if (!tab) continue;
                    uintptr_t gb = rd32(tab + 0x88), ge = rd32(tab + 0x8C);
                    for (uintptr_t gp = gb; gp && gp + 4 <= ge && (gp - gb) < 0x400; gp += 4) {
                        uintptr_t grp = rd32(gp); if (!grp) continue;
                        uintptr_t wb = rd32(grp + 0x88), we = rd32(grp + 0x8C);
                        for (uintptr_t wp = wb; wp && wp + 4 <= we && (wp - wb) < 0x400; wp += 4) {
                            uintptr_t w = rd32(wp); if (!w) continue;
                            uintptr_t vt = rd32(w);
                            if (vt < 0x41000000 || vt > 0x43000000) continue;
                            int k = 0; for (; k < nv; ++k) if (vts[k] == vt) break;
                            if (k == nv && nv < 64) { vts[nv] = vt; cnt[nv] = 0; ++nv; }
                            if (k < 64) ++cnt[k];
                        }
                    }
                }
            }
            int best = -1;
            for (int k = 0; k < nv; ++k) if (best < 0 || cnt[k] > cnt[best]) best = k;
            if (best >= 0) r.vt_checkbox = vts[best];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}

    return r;
}

inline void resolve_verify(void (*log)(const char*)) {
    if (!log) return;
    ResolvedAddrs r = resolve_all();

    auto hex32 = [](char* out, uint32_t v) {
        const char* H = "0123456789ABCDEF";
        out[0] = '0'; out[1] = 'x';
        for (int i = 0; i < 8; ++i) out[2 + i] = H[(v >> ((7 - i) * 4)) & 0xF];
        out[10] = 0;
    };
    auto line = [&](const char* name, uint32_t got, uint32_t known, bool exact) {
        char hg[12], hk[12], buf[160];
        hex32(hg, got); hex32(hk, known);
        const char* tag = got == 0 ? "*** NOT FOUND ***"
                        : !exact   ? "(derived)"
                        : (got == known ? "MATCH" : "*** DIFF ***");
        int o = 0;
        for (const char* s = name; *s && o < 28; ++s) buf[o++] = *s;
        while (o < 28) buf[o++] = ' ';
        const char* parts[] = { "resolved=", hg, "  known=", hk, "  ", tag };
        for (auto pp : parts) for (const char* s = pp; *s; ++s) if (o < 158) buf[o++] = *s;
        buf[o] = 0;
        log(buf);
    };

    using namespace widget_ctor;
    log("=== NL signature resolver (Stage 1 verify) ===");
    line("ctx_ptr",          r.ctx_ptr,       MENU_CONTEXT_PTR,      true);
    line("container_ptr",    r.container_ptr, SIDEBAR_CONTAINER_PTR, true);
    line("spacing_site",     r.spacing_site,  SIDEBAR_SPACING_SITE,  true);
    line("spacing_const",    r.spacing_const, SIDEBAR_SPACING_CONST, true);
    line("height_site",      r.height_site,   MENU_HEIGHT_FINALIZE,  true);
    line("height_global",    r.height_global, MENU_HEIGHT_GLOBAL,    true);
    line("poscap_site",      r.poscap_site,   POSCAP_SITE,           true);
    line("resolver",         r.resolver,      LABEL_RESOLVER,        true);
    line("widget_ctor",      r.widget_ctor,   WIDGET_CONSTRUCT,      true);
    log("--- tree-derived (paired ctor+vtable; no exact match expected) ---");
    line("cat_ctor",         r.cat_ctor,      CATEGORY_CONSTRUCT,    false);
    line("cat_obj_size",     r.cat_obj_size,  0,                     false);
    line("vt_cat",           r.vt_cat,        0,                     false);
    line("vt_tab",           r.vt_tab,        0,                     false);
    line("vt_group",         r.vt_group,      VTABLE_GROUP,          false);
    line("vt_checkbox",      r.vt_checkbox,   VTABLE_CHECKBOX,       false);
    log("=== end resolver report ===");
}

inline bool resolve_init() {
    static bool done = false, ok = false;
    if (done) return ok;
    done = true;

    ResolvedAddrs r = resolve_all();
    if (!r.ctx_ptr || !r.container_ptr || !r.spacing_site || !r.spacing_const ||
        !r.height_site || !r.height_global || !r.poscap_site || !r.resolver ||
        !r.widget_ctor || !r.vt_cat || !r.cat_ctor || !r.vt_tab || !r.vt_group ||
        !r.vt_checkbox)
        return false;

    using namespace widget_ctor;
    MENU_CONTEXT_PTR      = r.ctx_ptr;
    SIDEBAR_CONTAINER_PTR = r.container_ptr;
    SIDEBAR_SPACING_SITE  = r.spacing_site;
    SIDEBAR_SPACING_CONST = r.spacing_const;
    MENU_HEIGHT_FINALIZE  = r.height_site;
    MENU_HEIGHT_GLOBAL    = r.height_global;
    POSCAP_SITE           = r.poscap_site;
    POSCAP_RET            = r.poscap_site + 0x14;
    LABEL_RESOLVER        = r.resolver;
    VTABLE_CAT_MISC       = r.vt_cat;
    VTABLE_TAB_MISC       = r.vt_tab;
    VTABLE_GROUP          = r.vt_group;
    VTABLE_CHECKBOX       = r.vt_checkbox;
    builder_detail::g_widget_ctor_fn = r.widget_ctor;
    builder_detail::g_cat_ctor_fn    = r.cat_ctor;
    builder_detail::g_cat_buf_size   = r.cat_obj_size;

    uintptr_t cont = sig::rd32(r.container_ptr);
    if (cont) VTABLE_SIDEBAR_CTR = sig::rd32(cont);

    ok = true;
    return ok;
}

inline void set_log(void (*fn)(const char*)) { builder_detail::g_log = fn; }

inline void debug_disable_resolver(bool off) { builder_detail::S().disable_resolver = off; }
inline void debug_disable_spacing(bool off)  { builder_detail::S().disable_spacing  = off; }

inline uintptr_t add_category(const char* label, int position = LAST) {
    using namespace builder_detail;
    blog("[add_category] enter");

    if (!resolve_init()) { blog("[add_category] resolve FAILED — aborting"); return 0; }
    uintptr_t sidebar = find_sidebar();
    blogx("[add_category] sidebar=", sidebar);
    if (!sidebar) return 0;
    blog("[add_category] install_resolver...");
    if (!install_resolver()) { blog("[add_category] resolver install FAILED (continuing)"); }
    blog("[add_category] resolver ok; register_label...");
    uint32_t hash = register_label(label);
    blog("[add_category] create_category...");
    uintptr_t cat = create_category(sidebar, hash);
    blogx("[add_category] cat=", cat);
    if (!cat) return 0;

    if (!S().sidebar_saved) {
        S().sidebar_orig_begin = *(uint32_t*)(sidebar + 0x88);
        S().sidebar_orig_end   = *(uint32_t*)(sidebar + 0x8C);
        S().sidebar_orig_cap   = *(uint32_t*)(sidebar + 0x90);
        S().sidebar_saved = true;
    }
    blog("[add_category] vector_insert...");
    if (!vector_insert(sidebar, cat, position)) return 0;
    blog("[add_category] apply_spacing...");
    apply_spacing();
    install_poscap_hook();
    blog("[add_category] done");
    return cat;
}

inline uintptr_t add_tab(uintptr_t category, const char* icon, const char* label,
                         int position = LAST) {
    using namespace builder_detail;
    if (!category) return 0;
    install_resolver();
    uint32_t hash = register_label(label);
    uintptr_t tab = create_tab(category, hash, icon);
    if (!tab) return 0;
    if (!vector_insert(category, tab, position)) return 0;
    return tab;
}

inline uintptr_t add_group(uintptr_t tab, const char* label) {
    using namespace builder_detail;
    if (!tab) return 0;
    install_resolver();
    uint32_t hash = register_label(label);
    uintptr_t group = create_group(tab, hash);
    if (!group) return 0;
    if (!vector_insert(tab, group, LAST)) return 0;
    return group;
}

inline uintptr_t add_checkbox(uintptr_t group, const char* label, bool default_on = false) {
    using namespace builder_detail;
    if (!group) return 0;
    install_resolver();
    uint32_t hash = register_label(label);
    uint32_t key2 = builder_detail::gen_hash();
    void* buf = nl_alloc(0x100);
    if (!buf) return 0;
    memset(buf, 0, 0x100);
    uintptr_t w = call_widget_ctor((uintptr_t)buf, group, hash, key2, default_on ? 1 : 0);
    if (!w) return 0;
    *(uint32_t*)w = widget_ctor::VTABLE_CHECKBOX;
    return w;
}

inline void set_sidebar_spacing(float px) {
    using namespace builder_detail;
    S().spacing_px = px;
    if (S().spacing_hooked) *(float*)(S().spacing_cave + 0x68) = px;
}

inline uintptr_t menu_layout() {
    uint32_t ctx = *(uint32_t*)widget_ctor::MENU_CONTEXT_PTR;
    return (ctx >= 0x40000000 && ctx < 0x60000000)
               ? ctx + widget_ctor::MENU_LAYOUT_OFF : 0;
}

inline void set_min_width(float v);
inline void set_max_width(float v);

inline float get_width() {
    float r = builder_detail::poscap_right(), l = builder_detail::poscap_left();
    if (r > l) return r - l;
    uintptr_t lay = menu_layout();
    return lay ? *(float*)(lay + widget_ctor::MENU_WIDTH_OFF) : 0.0f;
}

inline void set_width(float w) {
    using namespace builder_detail;
    geom_defaults();
    uintptr_t l = menu_layout();
    if (l) *(float*)(l + widget_ctor::MENU_WIDTH_OFF) = clampf(w, S().min_width, S().max_width);
}
inline void set_min_width(float v) {
    using namespace builder_detail;
    geom_defaults(); S().min_width = v;
    set_width(get_width());
}
inline void set_max_width(float v) {
    using namespace builder_detail;
    geom_defaults(); S().max_width = v;
    set_width(get_width());
}

inline float get_height() {
    float b = builder_detail::poscap_bottom(), t = builder_detail::poscap_top();
    if (b > t) return b - t;
    return *(float*)widget_ctor::MENU_HEIGHT_GLOBAL;
}

inline void set_height(float h) {
    using namespace builder_detail;
    geom_defaults();
    install_height_hook();
    if (S().height_hooked) {
        *(float*)S().height_desired_addr = h;
        *(uint8_t*)S().height_force_addr = 1;
    }
}

inline void set_min_height(float v) {
    using namespace builder_detail;
    geom_defaults(); install_height_hook();
    S().min_height = v; height_push_bounds();
}

inline void set_max_height(float v) {
    using namespace builder_detail;
    geom_defaults(); install_height_hook();
    S().max_height = v; height_push_bounds();
}

inline void max_height(float px) { set_max_height(px); }

inline void auto_height() {
    using namespace builder_detail;
    if (S().height_hooked) *(uint8_t*)S().height_force_addr = 0;
}

inline uintptr_t menu_pos_node() {
    static const uint32_t offs[5] = {0x00, 0x00, 0x54, 0x2E4, 0xB0};
    __try {
        uint32_t v = widget_ctor::MENU_POS_ROOT;
        for (int i = 0; i < 5; ++i) {
            if (v < 0x10000 || v >= 0x80000000) return 0;
            v = *(uint32_t*)(v + offs[i]);
        }
        return (v >= 0x10000 && v < 0x80000000) ? v : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

inline float get_mouse_x() {
    uint32_t ctx = *(uint32_t*)widget_ctor::MENU_CONTEXT_PTR;
    return (ctx >= 0x40000000) ? *(float*)(ctx + widget_ctor::MOUSE_X_OFF) : 0.0f;
}
inline float get_mouse_y() {
    uint32_t ctx = *(uint32_t*)widget_ctor::MENU_CONTEXT_PTR;
    return (ctx >= 0x40000000) ? *(float*)(ctx + widget_ctor::MOUSE_Y_OFF) : 0.0f;
}

inline bool get_mouse1() {
    uint32_t ctx = *(uint32_t*)widget_ctor::MENU_CONTEXT_PTR;
    return (ctx >= 0x40000000) && *(uint8_t*)(ctx + widget_ctor::MOUSE1_OFF) != 0;
}
inline bool get_mouse2() {
    uint32_t ctx = *(uint32_t*)widget_ctor::MENU_CONTEXT_PTR;
    return (ctx >= 0x40000000) && *(uint8_t*)(ctx + widget_ctor::MOUSE2_OFF) != 0;
}

inline float get_x() { return builder_detail::poscap_left(); }
inline float get_y() { return builder_detail::poscap_top(); }

inline void pin_menu(bool active, float left, float top, float right, float bottom) {
    builder_detail::set_pin(active, left, top, right, bottom);
}
inline void unpin_menu() { builder_detail::set_pin(false, 0, 0, 0, 0); }

inline void set_frame_callback(void (*fn)()) {
    using namespace builder_detail;
    if (S().poscap_cave) *(uint32_t*)(S().poscap_cave + 0x130) = (uint32_t)(uintptr_t)fn;
}

inline void block_nl_mouse1() {
    uint32_t ctx = *(uint32_t*)widget_ctor::MENU_CONTEXT_PTR;
    if (ctx >= 0x40000000) *(uint8_t*)(ctx + widget_ctor::MOUSE1_OFF) = 0;
}

inline void set_x(float x) {
    uintptr_t n = builder_detail::window_node();
    if (!n) return;
    float w = *(float*)(n + widget_ctor::WIN_RIGHT) - *(float*)(n + widget_ctor::WIN_LEFT);
    *(float*)(n + widget_ctor::WIN_LEFT)  = x;
    *(float*)(n + widget_ctor::WIN_RIGHT) = x + w;
}
inline void set_y(float y) {
    uintptr_t n = builder_detail::window_node();
    if (!n) return;
    float h = *(float*)(n + widget_ctor::WIN_BOTTOM) - *(float*)(n + widget_ctor::WIN_TOP);
    *(float*)(n + widget_ctor::WIN_TOP)    = y;
    *(float*)(n + widget_ctor::WIN_BOTTOM) = y + h;
}

namespace resize_detail {
    inline uintptr_t lock_cb = 0;
    inline float min_w = 835.f, max_w = 9999.f;
    inline float min_h = 584.f, max_h = 9999.f;
    inline float zone  = 20.f;
    inline bool  enabled = false;

    inline bool checkbox_on(uintptr_t cb) {
        return cb && *(uint8_t*)(cb + widget_ctor::OFF_VALUE) != 0;
    }

    inline void tick() {
        if (!enabled) return;
        static bool  prevM1 = false, resizing = false, prevLocked = false;
        static float lockX = 0.f, lockY = 0.f, offX = 0.f, offY = 0.f, defaultW = 0.f;

        if (defaultW <= 1.f) { float w0 = get_width(); if (w0 > 1.f) defaultW = w0; }

        if (checkbox_on(lock_cb)) {
            if (!prevLocked) { auto_height(); if (defaultW > 1.f) set_width(defaultW); }
            prevLocked = true; resizing = false; prevM1 = false;
            return;
        }
        prevLocked = false;

        const float mx = get_mouse_x(), my = get_mouse_y();
        const float x  = get_x(),       y  = get_y();
        const float w  = get_width(),   h  = get_height();
        const float cx = x + w, cy = y + h;
        const bool  m1 = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        const bool  inZone = (mx >= cx - zone && mx <= cx && my >= cy - zone && my <= cy);

        if (m1 && !prevM1 && inZone) {
            resizing = true; lockX = x; lockY = y; offX = cx - mx; offY = cy - my;
        }
        if (!m1) resizing = false;
        prevM1 = m1;

        if (resizing) {
            block_nl_mouse1();
            float newW = (mx + offX) - lockX;
            float newH = (my + offY) - lockY;
            if (newW < min_w) newW = min_w; else if (newW > max_w) newW = max_w;
            if (newH < min_h) newH = min_h; else if (newH > max_h) newH = max_h;
            set_width(newW); set_height(newH);
        }
    }
}

inline void enable_menu_resize(uintptr_t lock_checkbox,
                               float min_w = 835.f, float max_w = 9999.f,
                               float min_h = 584.f, float max_h = 9999.f,
                               float grab_zone = 20.f) {
    resize_detail::lock_cb = lock_checkbox;
    resize_detail::min_w = min_w; resize_detail::max_w = max_w;
    resize_detail::min_h = min_h; resize_detail::max_h = max_h;
    resize_detail::zone  = grab_zone;
    resize_detail::enabled = true;
    set_min_width(min_w);  set_max_width(max_w);
    set_min_height(min_h); set_max_height(max_h);
    set_frame_callback(&resize_detail::tick);
}

inline void disable_menu_resize() {
    resize_detail::enabled = false;
    set_frame_callback(nullptr);
}

namespace exit_guard_detail {

    inline WNDPROC orig = nullptr;
    inline HWND    wnd  = nullptr;

    struct Patch { uintptr_t loc; uint32_t orig; };
    inline Patch patches[4];
    inline int   patch_count = 0;
    inline bool  quit_hooked = false;

    inline void __cdecl quit_cb(void*) { TerminateProcess(GetCurrentProcess(), 0); }

    inline LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_CLOSE || m == WM_DESTROY ||
            (m == WM_SYSCOMMAND && (w & 0xFFF0) == SC_CLOSE)) {
            TerminateProcess(GetCurrentProcess(), 0);
        }
        return CallWindowProcA(orig, h, m, w, l);
    }

    inline BOOL CALLBACK enum_cb(HWND h, LPARAM lp) {
        DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
        if (pid == GetCurrentProcessId() && GetWindow(h, GW_OWNER) == nullptr &&
            IsWindowVisible(h)) { *(HWND*)lp = h; return FALSE; }
        return TRUE;
    }

    inline bool is_exec(uintptr_t a) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) return false;
        return mbi.State == MEM_COMMIT && (mbi.Protect &
            (PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY));
    }

    inline int scan_data(uintptr_t lo, uintptr_t hi, const uint8_t* n, int len,
                         uintptr_t* out, int cap) {
        const DWORD ro = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY;
        int found = 0; MEMORY_BASIC_INFORMATION mbi; uintptr_t a = lo;
        while (a < hi && VirtualQuery((void*)a, &mbi, sizeof(mbi))) {
            uintptr_t rs = (uintptr_t)mbi.BaseAddress, re = rs + mbi.RegionSize;
            if (re > hi) re = hi;
            if (mbi.State == MEM_COMMIT && (mbi.Protect & ro) && !(mbi.Protect & PAGE_GUARD)) {
                for (uintptr_t p = (rs < lo ? lo : rs); p + len <= re; ++p) {
                    int j = 0; for (; j < len; ++j) if (*(uint8_t*)(p + j) != n[j]) break;
                    if (j == len) { if (found < cap) out[found] = p; ++found; if (found >= cap) return found; }
                }
            }
            a = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        }
        return found;
    }

    inline void hook_command(const char* name, uintptr_t lo, uintptr_t hi) {
        uint8_t needle[20]; int nl = 0;
        for (const char* c = name; *c && nl < 18; ++c) needle[nl++] = (uint8_t)*c;
        needle[nl++] = 0;
        uintptr_t strs[8];
        int ns = scan_data(lo, hi, needle, nl, strs, 8);
        for (int i = 0; i < ns && patch_count < 4; ++i) {
            uint8_t pb[4] = { (uint8_t)strs[i], (uint8_t)(strs[i] >> 8),
                              (uint8_t)(strs[i] >> 16), (uint8_t)(strs[i] >> 24) };
            uintptr_t ptrs[16];
            int np = scan_data(lo, hi, pb, 4, ptrs, 16);
            for (int k = 0; k < np; ++k) {
                uintptr_t P = ptrs[k];
                if (P < lo + 0x10 || P + 0x10 >= hi) continue;
                bool ok = false; uint32_t cb = 0;
                __try {
                    uint32_t reg = *(uint32_t*)(P - 0x4);
                    uint32_t vt  = *(uint32_t*)(P - 0xC);
                    cb           = *(uint32_t*)(P + 0xC);
                    ok = (reg == 1 && vt >= lo && vt < hi && cb >= lo && cb < hi);
                } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
                if (!ok || !is_exec(cb)) continue;
                uintptr_t loc = P + 0xC;
                DWORD op; VirtualProtect((void*)loc, 4, PAGE_READWRITE, &op);
                patches[patch_count].loc  = loc;
                patches[patch_count].orig = *(uint32_t*)loc;
                *(uint32_t*)loc = (uint32_t)(uintptr_t)&quit_cb;
                VirtualProtect((void*)loc, 4, op, &op);
                ++patch_count;
                return;
            }
        }
    }
}

inline void install_exit_guard() {
    using namespace exit_guard_detail;

    if (!wnd) {
        HWND h = nullptr;
        EnumWindows(enum_cb, (LPARAM)&h);
        if (h) { wnd = h; orig = (WNDPROC)SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)proc); }
    }

    if (!quit_hooked) {
        HMODULE eng = GetModuleHandleA("engine.dll");
        if (eng) {
            IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)eng;
            if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
                IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((uint8_t*)eng + dos->e_lfanew);
                uintptr_t lo = (uintptr_t)eng;
                uintptr_t hi = lo + nt->OptionalHeader.SizeOfImage;
                hook_command("quit", lo, hi);
                hook_command("exit", lo, hi);
                quit_hooked = patch_count > 0;
            }
        }
    }
}

inline void remove_exit_guard() {
    using namespace exit_guard_detail;
    if (wnd && orig) {
        SetWindowLongPtrA(wnd, GWLP_WNDPROC, (LONG_PTR)orig);
        wnd = nullptr; orig = nullptr;
    }
    for (int i = 0; i < patch_count; ++i) {
        DWORD op; VirtualProtect((void*)patches[i].loc, 4, PAGE_READWRITE, &op);
        *(uint32_t*)patches[i].loc = patches[i].orig;
        VirtualProtect((void*)patches[i].loc, 4, op, &op);
    }
    patch_count = 0; quit_hooked = false;
}

namespace pdu_fix_detail {
    inline uint8_t*        cave        = nullptr;
    inline uintptr_t       patch_site  = 0;
    inline uint8_t         orig[5]     = {0};
    inline bool            installed   = false;
    inline volatile bool   stop_logger = false;

    inline DWORD WINAPI logger(LPVOID) {
        HANDLE con = nullptr;
        uint32_t last = 0;
        while (!stop_logger) {
            Sleep(200);
            if (!cave) continue;
            uint32_t c = *(volatile uint32_t*)(cave + 0);
            if (c == last) continue;
            if (!con) {
                AllocConsole();
                con = CreateFileA("CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE,
                                  nullptr, OPEN_EXISTING, 0, nullptr);
                const char* h = "[skinfix] Neverlose skinchanger entity desync caught -- "
                                "skipping missing entities instead of crashing.\r\n";
                if (con) { DWORD w; WriteFile(con, h, (DWORD)strlen(h), &w, nullptr); }
            }
            while (last < c) {
                uint32_t idx = ((uint32_t*)(cave + 0x40))[last & 63];
                char buf[160];
                int n = wsprintfA(buf, "[skinfix] skipped missing entity %u (player) -- "
                                       "crash prevented (total %u)\r\n", idx, last + 1);
                if (con) { DWORD w; WriteFile(con, buf, n, &w, nullptr); }
                ++last;
            }
        }
        return 0;
    }
}

inline bool install_postdataupdate_fix() {
    using namespace pdu_fix_detail;
    if (installed) return true;
    HMODULE eng = GetModuleHandleA("engine.dll");
    if (!eng) return false;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)eng;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((uint8_t*)eng + dos->e_lfanew);
    uintptr_t lo = (uintptr_t)eng, hi = lo + nt->OptionalHeader.SizeOfImage;

    const char* s = "CL_CallPostDataUpdates: missing ent";
    uint8_t ndl[48]; int nl = 0; for (const char* c = s; *c; ++c) ndl[nl++] = (uint8_t)*c;
    uintptr_t strs[4];
    if (exit_guard_detail::scan_data(lo, hi, ndl, nl, strs, 4) == 0) return false;
    uintptr_t S = strs[0];

    uint8_t pb[4] = { (uint8_t)S, (uint8_t)(S >> 8), (uint8_t)(S >> 16), (uint8_t)(S >> 24) };
    const DWORD ex = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    MEMORY_BASIC_INFORMATION mbi; uintptr_t a = lo;
    while (a < hi && VirtualQuery((void*)a, &mbi, sizeof(mbi))) {
        uintptr_t rs = (uintptr_t)mbi.BaseAddress, re = rs + mbi.RegionSize; if (re > hi) re = hi;
        if (mbi.State == MEM_COMMIT && (mbi.Protect & ex) && !(mbi.Protect & PAGE_GUARD)) {
            for (uintptr_t p = (rs < lo ? lo : rs); p + 4 <= re; ++p) {
                if (*(uint8_t*)p != pb[0] || *(uint8_t*)(p+1) != pb[1] ||
                    *(uint8_t*)(p+2) != pb[2] || *(uint8_t*)(p+3) != pb[3]) continue;
                uintptr_t push_str = p - 1;
                uintptr_t site     = push_str - 2;
                bool ok = false; uintptr_t jne_t = 0;
                __try {
                    if (*(uint8_t*)push_str == 0x68 &&
                        *(uint8_t*)site == 0xFF && *(uint8_t*)(site+1) == 0x37 &&
                        *(uint8_t*)(site-2) == 0x75 &&
                        *(uint8_t*)(site-4) == 0x85 && *(uint8_t*)(site-3) == 0xDB) {
                        jne_t = site + *(int8_t*)(site - 1);
                        ok = true;
                    }
                } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
                if (!ok) continue;

                uintptr_t cont = 0;
                for (uintptr_t q = jne_t; q < jne_t + 0x40; ++q)
                    if (*(uint8_t*)q == 0xFF && *(uint8_t*)(q+1) == 0x50 && *(uint8_t*)(q+2) == 0x1C) { cont = q + 3; break; }
                if (!cont) continue;

                uint8_t* c = (uint8_t*)VirtualAlloc(nullptr, 0x400, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
                if (!c) return false;
                cave = c; *(uint32_t*)(c + 0) = 0;
                uintptr_t counter = (uintptr_t)(c + 0), ring = (uintptr_t)(c + 0x40), code = (uintptr_t)(c + 0x140);
                size_t o = 0x140;
                c[o++] = 0x50;
                c[o++] = 0x51;
                c[o++] = 0x8B; c[o++] = 0x07;
                c[o++] = 0x8B; c[o++] = 0x0D; *(uint32_t*)(c+o)=(uint32_t)counter; o+=4;
                c[o++] = 0x83; c[o++] = 0xE1; c[o++] = 0x3F;
                c[o++] = 0x89; c[o++] = 0x04; c[o++] = 0x8D; *(uint32_t*)(c+o)=(uint32_t)ring; o+=4;
                c[o++] = 0xFF; c[o++] = 0x05; *(uint32_t*)(c+o)=(uint32_t)counter; o+=4;
                c[o++] = 0x59;
                c[o++] = 0x58;
                c[o++] = 0xE9; { int32_t r=(int32_t)(cont-((uintptr_t)c+o+4)); *(int32_t*)(c+o)=r; o+=4; }

                DWORD op; VirtualProtect((void*)site, 5, PAGE_EXECUTE_READWRITE, &op);
                for (int k = 0; k < 5; ++k) orig[k] = *(uint8_t*)(site + k);
                patch_site = site;
                *(uint8_t*)site = 0xE9;
                *(int32_t*)(site + 1) = (int32_t)(code - (site + 5));
                VirtualProtect((void*)site, 5, op, &op);
                FlushInstructionCache(GetCurrentProcess(), (void*)site, 5);
                installed = true;
                CreateThread(nullptr, 0, logger, nullptr, 0, nullptr);
                return true;
            }
        }
        a = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    }
    return false;
}

inline void remove_postdataupdate_fix() {
    using namespace pdu_fix_detail;
    stop_logger = true;
    if (installed && patch_site) {
        DWORD op; VirtualProtect((void*)patch_site, 5, PAGE_EXECUTE_READWRITE, &op);
        for (int k = 0; k < 5; ++k) *(uint8_t*)(patch_site + k) = orig[k];
        VirtualProtect((void*)patch_site, 5, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)patch_site, 5);
        installed = false;
    }
    Sleep(250);
}

namespace lostentity_fix_detail {
    inline uint8_t*      cave        = nullptr;
    inline uintptr_t     patch_site  = 0;
    inline uint8_t       orig[16]    = {0};
    inline bool          installed   = false;
    inline volatile bool stop_logger = false;

    inline DWORD WINAPI logger(LPVOID) {
        HANDLE con = nullptr; uint32_t last = 0;
        while (!stop_logger) {
            Sleep(200);
            if (!cave) continue;
            uint32_t c = *(volatile uint32_t*)(cave + 0);
            if (c == last) continue;
            if (!con) {
                AllocConsole();
                con = CreateFileA("CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE,
                                  nullptr, OPEN_EXISTING, 0, nullptr);
                const char* h = "[lostentity] Neverlose skinchanger dropped the local player -- "
                                "recovering instead of disconnecting (Host_Error suppressed).\r\n";
                if (con) { DWORD w; WriteFile(con, h, (DWORD)strlen(h), &w, nullptr); }
            }
            while (last < c) {
                uint32_t idx = ((uint32_t*)(cave + 0x40))[last & 63];
                char buf[160];
                int n = wsprintfA(buf, "[lostentity] missing entity %u recovered -- "
                                       "disconnect prevented (total %u)\r\n", idx, last + 1);
                if (con) { DWORD w; WriteFile(con, buf, n, &w, nullptr); }
                ++last;
            }
        }
        return 0;
    }
}

inline bool install_lostentity_fix() {
    using namespace lostentity_fix_detail;
    if (installed) return true;
    HMODULE eng = GetModuleHandleA("engine.dll");
    if (!eng) return false;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)eng;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((uint8_t*)eng + dos->e_lfanew);
    uintptr_t lo = (uintptr_t)eng, hi = lo + nt->OptionalHeader.SizeOfImage;

    const char* s = "CL_CopyExistingEntity: missing client entity";
    uint8_t ndl[64]; int nl = 0; for (const char* c = s; *c; ++c) ndl[nl++] = (uint8_t)*c;
    uintptr_t strs[4];
    if (exit_guard_detail::scan_data(lo, hi, ndl, nl, strs, 4) == 0) return false;
    uintptr_t S = strs[0];

    uint8_t pb[4] = { (uint8_t)S, (uint8_t)(S >> 8), (uint8_t)(S >> 16), (uint8_t)(S >> 24) };
    const DWORD ex = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    MEMORY_BASIC_INFORMATION mbi; uintptr_t a = lo;
    while (a < hi && VirtualQuery((void*)a, &mbi, sizeof(mbi))) {
        uintptr_t rs = (uintptr_t)mbi.BaseAddress, re = rs + mbi.RegionSize; if (re > hi) re = hi;
        if (mbi.State == MEM_COMMIT && (mbi.Protect & ex) && !(mbi.Protect & PAGE_GUARD)) {
            for (uintptr_t p = (rs < lo ? lo : rs); p + 4 <= re; ++p) {
                if (*(uint8_t*)p != pb[0] || *(uint8_t*)(p+1) != pb[1] ||
                    *(uint8_t*)(p+2) != pb[2] || *(uint8_t*)(p+3) != pb[3]) continue;
                uintptr_t push_str = p - 1;
                uintptr_t site     = push_str - 3;
                bool ok = false;
                __try {
                    ok = *(uint8_t*)push_str == 0x68 &&
                         *(uint8_t*)site == 0xFF && *(uint8_t*)(site+1) == 0x76 && *(uint8_t*)(site+2) == 0x10 &&
                         *(uint8_t*)(push_str+5)  == 0xE8 &&
                         *(uint8_t*)(push_str+10) == 0x83 && *(uint8_t*)(push_str+11) == 0xC4 &&
                         *(uint8_t*)(push_str+12) == 0x08;
                } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
                if (!ok) continue;
                uintptr_t epilogue = push_str + 13;

                uint8_t* c = (uint8_t*)VirtualAlloc(nullptr, 0x400, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
                if (!c) return false;
                cave = c; *(uint32_t*)(c + 0) = 0;
                uintptr_t counter = (uintptr_t)(c + 0), ring = (uintptr_t)(c + 0x40), code = (uintptr_t)(c + 0x140);
                size_t o = 0x140;
                c[o++] = 0x50;
                c[o++] = 0x51;
                c[o++] = 0x8B; c[o++] = 0x46; c[o++] = 0x10;
                c[o++] = 0x8B; c[o++] = 0x0D; *(uint32_t*)(c+o)=(uint32_t)counter; o+=4;
                c[o++] = 0x83; c[o++] = 0xE1; c[o++] = 0x3F;
                c[o++] = 0x89; c[o++] = 0x04; c[o++] = 0x8D; *(uint32_t*)(c+o)=(uint32_t)ring; o+=4;
                c[o++] = 0xFF; c[o++] = 0x05; *(uint32_t*)(c+o)=(uint32_t)counter; o+=4;
                c[o++] = 0x59;
                c[o++] = 0x58;
                c[o++] = 0xC7; c[o++] = 0x46; c[o++] = 0x04; *(uint32_t*)(c+o)=0; o+=4;
                c[o++] = 0xC7; c[o++] = 0x46; c[o++] = 0x18; *(uint32_t*)(c+o)=0; o+=4;
                c[o++] = 0xE9; { int32_t r=(int32_t)(epilogue-((uintptr_t)c+o+4)); *(int32_t*)(c+o)=r; o+=4; }

                DWORD op; VirtualProtect((void*)site, 16, PAGE_EXECUTE_READWRITE, &op);
                for (int k = 0; k < 16; ++k) orig[k] = *(uint8_t*)(site + k);
                patch_site = site;
                *(uint8_t*)site = 0xE9;
                *(int32_t*)(site + 1) = (int32_t)(code - (site + 5));
                for (int k = 5; k < 16; ++k) *(uint8_t*)(site + k) = 0x90;
                VirtualProtect((void*)site, 16, op, &op);
                FlushInstructionCache(GetCurrentProcess(), (void*)site, 16);
                installed = true;
                CreateThread(nullptr, 0, logger, nullptr, 0, nullptr);
                return true;
            }
        }
        a = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    }
    return false;
}

inline void remove_lostentity_fix() {
    using namespace lostentity_fix_detail;
    stop_logger = true;
    if (installed && patch_site) {
        DWORD op; VirtualProtect((void*)patch_site, 16, PAGE_EXECUTE_READWRITE, &op);
        for (int k = 0; k < 16; ++k) *(uint8_t*)(patch_site + k) = orig[k];
        VirtualProtect((void*)patch_site, 16, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)patch_site, 16);
        installed = false;
    }
    Sleep(250);
}

namespace keepalive_fix_detail {
    inline uint8_t*      cave        = nullptr;
    inline uintptr_t     patch_site  = 0;
    inline uint8_t       orig[5]     = {0};
    inline bool          installed   = false;
    inline volatile bool stop_logger = false;

    inline DWORD WINAPI logger(LPVOID) {
        HANDLE con = nullptr; uint32_t last = 0;
        while (!stop_logger) {
            Sleep(200);
            if (!cave) continue;
            uint32_t c = *(volatile uint32_t*)(cave + 0);
            if (c == last) continue;
            if (!con) {
                AllocConsole();
                con = CreateFileA("CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
                const char* h = "[keepalive] blocking removal of your local-player entity "
                                "(skinchanger desync) -- keeping it alive instead of letting it vanish.\r\n";
                if (con) { DWORD w; WriteFile(con, h, (DWORD)strlen(h), &w, nullptr); }
            }
            char buf[128]; int n = wsprintfA(buf, "[keepalive] blocked local-player removal (total %u)\r\n", c);
            if (con) { DWORD w; WriteFile(con, buf, n, &w, nullptr); }
            last = c;
        }
        return 0;
    }
}

inline bool install_keepalive_fix() {
    using namespace keepalive_fix_detail;
    if (installed) return true;
    HMODULE clm = GetModuleHandleA("client.dll");
    HMODULE eng = GetModuleHandleA("engine.dll");
    if (!clm || !eng) return false;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)clm;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((uint8_t*)clm + dos->e_lfanew);
    uintptr_t lo = (uintptr_t)clm, hi = lo + nt->OptionalHeader.SizeOfImage;
    uintptr_t cl_slot = (uintptr_t)eng + 0x59F19C;

    const uint8_t sig[] = {0x8D,0x8B,0x3C,0x00,0x02,0x00, 0x8D,0x0C,0xC1, 0x89,0x4D,0xFC, 0x3D,0x00,0x08,0x00,0x00};
    const int SN = (int)sizeof(sig);
    const DWORD ex = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    MEMORY_BASIC_INFORMATION mbi; uintptr_t a = lo;
    while (a < hi && VirtualQuery((void*)a, &mbi, sizeof(mbi))) {
        uintptr_t rs = (uintptr_t)mbi.BaseAddress, re = rs + mbi.RegionSize; if (re > hi) re = hi;
        if (mbi.State == MEM_COMMIT && (mbi.Protect & ex) && !(mbi.Protect & PAGE_GUARD)) {
            for (uintptr_t p = (rs < lo ? lo : rs); p + SN <= re; ++p) {
                int j = 0; for (; j < SN; ++j) if (*(uint8_t*)(p + j) != sig[j]) break;
                if (j != SN) continue;
                uintptr_t entry = p - 0x1B;
                uintptr_t nlh = 0; bool ok = false;
                __try {
                    if (*(uint8_t*)entry == 0xE9) { nlh = entry + 5 + *(int32_t*)(entry + 1); ok = true; }
                } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
                if (!ok) continue;

                uint8_t* c = (uint8_t*)VirtualAlloc(nullptr, 0x400, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
                if (!c) return false;
                cave = c; *(uint32_t*)(c + 0) = 0;
                uintptr_t counter = (uintptr_t)(c + 0);
                size_t o = 0x40; uintptr_t code = (uintptr_t)(c + o);
                c[o++]=0x8B; c[o++]=0x44; c[o++]=0x24; c[o++]=0x08;
                c[o++]=0x25; *(uint32_t*)(c+o)=0xFFFF; o+=4;
                c[o++]=0x8B; c[o++]=0x15; *(uint32_t*)(c+o)=(uint32_t)cl_slot; o+=4;
                c[o++]=0x85; c[o++]=0xD2;
                c[o++]=0x74; c[o++]=0x14;
                c[o++]=0x8B; c[o++]=0x92; *(uint32_t*)(c+o)=0x180; o+=4;
                c[o++]=0x42;
                c[o++]=0x3B; c[o++]=0xC2;
                c[o++]=0x75; c[o++]=0x09;
                c[o++]=0xFF; c[o++]=0x05; *(uint32_t*)(c+o)=(uint32_t)counter; o+=4;
                c[o++]=0xC2; c[o++]=0x08; c[o++]=0x00;
                c[o++]=0xE9; *(int32_t*)(c+o)=(int32_t)(nlh-((uintptr_t)c+o+4)); o+=4;

                DWORD op; VirtualProtect((void*)entry, 5, PAGE_EXECUTE_READWRITE, &op);
                for (int k = 0; k < 5; ++k) orig[k] = *(uint8_t*)(entry + k);
                patch_site = entry;
                *(uint8_t*)entry = 0xE9;
                *(int32_t*)(entry + 1) = (int32_t)(code - (entry + 5));
                VirtualProtect((void*)entry, 5, op, &op);
                FlushInstructionCache(GetCurrentProcess(), (void*)entry, 5);
                installed = true;
                CreateThread(nullptr, 0, logger, nullptr, 0, nullptr);
                return true;
            }
        }
        a = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    }
    return false;
}

inline void remove_keepalive_fix() {
    using namespace keepalive_fix_detail;
    stop_logger = true;
    if (installed && patch_site) {
        DWORD op; VirtualProtect((void*)patch_site, 5, PAGE_EXECUTE_READWRITE, &op);
        for (int k = 0; k < 5; ++k) *(uint8_t*)(patch_site + k) = orig[k];
        VirtualProtect((void*)patch_site, 5, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)patch_site, 5);
        installed = false;
    }
    Sleep(250);
}

inline void builder_shutdown() {
    using namespace builder_detail;
    State& s = S();
    DWORD op;
    if (s.resolver_hooked) {
        uintptr_t r = widget_ctor::LABEL_RESOLVER;
        VirtualProtect((void*)r, 5, PAGE_EXECUTE_READWRITE, &op);
        memcpy((void*)r, s.resolver_orig, 5);
        VirtualProtect((void*)r, 5, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)r, 5);
        s.resolver_hooked = false;
    }
    if (s.spacing_hooked) {
        uintptr_t site = widget_ctor::SIDEBAR_SPACING_SITE;
        VirtualProtect((void*)site, 8, PAGE_EXECUTE_READWRITE, &op);
        memcpy((void*)site, s.spacing_orig, 8);
        VirtualProtect((void*)site, 8, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)site, 8);
        s.spacing_hooked = false;
    }
    if (s.height_hooked) {
        uintptr_t site = widget_ctor::MENU_HEIGHT_FINALIZE;
        VirtualProtect((void*)site, 12, PAGE_EXECUTE_READWRITE, &op);
        memcpy((void*)site, s.height_orig, 12);
        VirtualProtect((void*)site, 12, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)site, 12);
        s.height_hooked = false;
    }
    if (s.poscap_hooked) {
        uintptr_t site = widget_ctor::POSCAP_SITE;
        VirtualProtect((void*)site, 20, PAGE_EXECUTE_READWRITE, &op);
        memcpy((void*)site, s.poscap_orig, 20);
        VirtualProtect((void*)site, 20, op, &op);
        FlushInstructionCache(GetCurrentProcess(), (void*)site, 20);
        s.poscap_hooked = false;
    }

    if (s.sidebar_saved && s.sidebar) {
        *(uint32_t*)(s.sidebar + 0x88) = (uint32_t)s.sidebar_orig_begin;
        *(uint32_t*)(s.sidebar + 0x8C) = (uint32_t)s.sidebar_orig_end;
        *(uint32_t*)(s.sidebar + 0x90) = (uint32_t)s.sidebar_orig_cap;
        s.sidebar_saved = false;
    }

    Sleep(60);
}

}

#endif
