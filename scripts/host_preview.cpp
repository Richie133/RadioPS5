// RadioPS5 - host-only UI preview harness (not part of the PS5 build).
// Renders every theme/page to PPM files so the layout can be checked off-device.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>

#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

#include "audio.hpp"
#include "platform.hpp"
#include "radiobrowser.hpp"
#include "slsk.hpp"
#include "ui.hpp"
#include "ui_ids.hpp"

namespace rps
{
static std::uint32_t g_fb[kScreenW * kScreenH];
static int g_hour = 14, g_min = 33;
static std::uint64_t g_ms = 100000;
std::uint32_t *back_buffer() noexcept
{
    return g_fb;
}
bool platform_init() noexcept
{
    return true;
}
void platform_present() noexcept
{
}
void pad_poll(PadState &s) noexcept
{
    s = PadState{};
}
std::uint64_t now_ms() noexcept
{
    return g_ms;
}
void sleep_ms(std::uint32_t) noexcept
{
}
void notify(std::string_view) noexcept
{
}
LocalTime local_time() noexcept
{
    LocalTime t{};
    t.year = 2026;
    t.month = 12;
    t.day = 4;
    t.hour = g_hour;
    t.minute = g_min;
    t.second = 7;
    return t;
}
bool audio_open() noexcept
{
    return false;
}
void audio_output(const std::int16_t *) noexcept
{
}
bool thread_start(ThreadFn, void *, const char *) noexcept
{
    return true;
}
Mutex::Mutex() noexcept
{
    pthread_mutex_init(reinterpret_cast<pthread_mutex_t *>(storage_), nullptr);
}
Mutex::~Mutex()
{
}
void Mutex::lock() noexcept
{
    pthread_mutex_lock(reinterpret_cast<pthread_mutex_t *>(storage_));
}
void Mutex::unlock() noexcept
{
    pthread_mutex_unlock(reinterpret_cast<pthread_mutex_t *>(storage_));
}
const char *data_dir() noexcept
{
    mkdir("/tmp/rps", 0777);
    return "/tmp/rps";
}
const char *download_dir() noexcept
{
    mkdir("/tmp/rps/Downloads", 0777);
    return "/tmp/rps/Downloads";
}
bool file_read_all(const char *, char *&out, std::size_t &size) noexcept
{
    out = nullptr;
    size = 0;
    return false;
}
bool file_write_all(const char *, const void *, std::size_t) noexcept
{
    return true;
}
void make_dir(const char *) noexcept
{
}

void log_line(const char *, ...) noexcept
{
}
bool list_dir(const char *, DirFn, void *) noexcept
{
    return false;
}
} // namespace rps

using namespace rps;

static void save_ppm(const char *name)
{
    FILE *f = std::fopen(name, "wb");
    std::fprintf(f, "P6\n%d %d\n255\n", kScreenW, kScreenH);
    for (int i = 0; i < kScreenW * kScreenH; ++i)
    {
        std::uint32_t p = g_fb[i];
        unsigned char c[3] = {static_cast<unsigned char>(p & 0xff), static_cast<unsigned char>((p >> 8) & 0xff),
                              static_cast<unsigned char>((p >> 16) & 0xff)};
        std::fwrite(c, 1, 3, f);
    }
    std::fclose(f);
}

static void fill_stations(RadioBrowser &b)
{
    const char *names[][3] = {
        {"Radio Paradise - Main Mix", "United States", "eclectic,rock,indie"},
        {"SomaFM Groove Salad", "United States", "ambient,chillout,downtempo"},
        {"Nightride FM", "Australia", "synthwave,retrowave,80s"},
        {"BBC Radio 6 Music", "United Kingdom", "alternative,indie"},
        {"Jazz24", "United States", "jazz,smooth jazz"},
        {"FIP", "France", "eclectic,jazz,world"},
        {"Lofi Hip Hop Radio 24/7", "Japan", "lofi,hiphop,chill"},
        {"KEXP 90.3 Seattle", "United States", "indie,alternative"},
        {"Classic Rock Florida", "United States", "classic rock,70s,80s"},
        {"Radio Swiss Classic", "Switzerland", "classical"},
        {"Deep House Lounge", "Germany", "house,deep house,lounge"},
        {"1.FM - Absolute 90s", "Switzerland", "90s,pop,dance"},
        {"Eurodance 90", "Netherlands", "eurodance,90s"},
        {"WNYC 93.9 FM", "United States", "news,talk"},
        {"Radio Caroline", "United Kingdom", "rock,classic"},
        {"Anime Nexus Radio", "Canada", "anime,jpop"},
        {"Metal Detector", "Finland", "metal,heavy metal"},
        {"Venice Classic Radio", "Italy", "classical,baroque"},
        {"Chillsky", "United States", "lofi,chill"},
        {"Reggae 141", "Jamaica", "reggae,dub"},
        {"KPop Way Radio", "South Korea", "kpop"},
    };
    for (auto &n : names)
        b.debug_add(n[0], n[1], n[2], 128 + (static_cast<int>(std::strlen(n[0])) % 3) * 64);
}

struct Scene
{
    const char *file;
    int theme;
    int page;
    int hour;
    bool playing;
    bool online;
    int extra; // 1 keyboard, 2 menu, 3 vis full, 4 screen off, 5 background player active
};

int main()
{
    PadState pad{};
    const Scene scenes[] = {
        {"01_aero_radio_day.ppm", TH_AERO, PG_RADIO, 14, true, false, 0},
        {"02_radio_fm_night.ppm", TH_RADIO, PG_FM, 22, true, false, 0},
        {"03_msn_radio.ppm", TH_MSN, PG_RADIO, 16, true, true, 0},
        {"04_yahoo_chat.ppm", TH_YAHOO, PG_CHAT, 20, true, true, 0},
        {"05_xfire_chat.ppm", TH_XFIRE, PG_CHAT, 23, true, true, 0},
        {"06_winamp_vis.ppm", TH_WINAMP, PG_VIS, 1, true, false, 0},
        {"07_limewire_music.ppm", TH_LIME, PG_MUSIC, 11, false, true, 0},
        {"08_itunes_library.ppm", TH_ITUNES, PG_LIBRARY, 9, true, true, 0},
        {"09_zune_radio.ppm", TH_ZUNE, PG_RADIO, 19, true, false, 0},
        {"10_aero_settings_night.ppm", TH_AERO, PG_SETTINGS, 2, false, false, 0},
        {"11_msn_keyboard.ppm", TH_MSN, PG_RADIO, 13, true, false, 1},
        {"12_aero_menu_sunset.ppm", TH_AERO, PG_RADIO, 18, true, false, 2},
        {"13_vis_full.ppm", TH_AERO, PG_VIS, 21, true, false, 3},
        {"14_aero_login.ppm", TH_AERO, PG_MUSIC, 7, false, false, 0},
        {"15_aero_vis.ppm", TH_AERO, PG_VIS, 15, true, false, 0},
        {"16_aero_chat.ppm", TH_AERO, PG_CHAT, 12, true, true, 0},
        {"17_radio_radio_day.ppm", TH_RADIO, PG_RADIO, 10, true, false, 0},
        {"18_aero_fm_day.ppm", TH_AERO, PG_FM, 13, true, false, 0},
        {"19_msn_chat.ppm", TH_MSN, PG_CHAT, 15, true, true, 0},
        {"20_yahoo_radio.ppm", TH_YAHOO, PG_RADIO, 17, true, false, 0},
        {"21_aero_radio_background.ppm", TH_AERO, PG_RADIO, 15, false, false, 5},
        {"22_aero_settings_background.ppm", TH_AERO, PG_SETTINGS, 15, false, false, 5},
    };
    for (const Scene &s : scenes)
    {
        g_hour = s.hour;
        static Player *player = nullptr;
        player = new Player();
        RadioBrowser *browser = new RadioBrowser();
        SlskClient *slsk = new SlskClient();
        fill_stations(*browser);
        if (s.online)
        {
            slsk->debug_force_online("richie133");
            slsk->debug_set_motd("Welcome to Soulseek.");
            const char *rooms[] = {"nicotine", "metal", "jazz", "ambient", "synthwave", "hip-hop", "indie", "classical",
                                   "electronic", "radio-heads", "ps5-homebrew", "vinyl"};
            for (int i = 0; i < 12; ++i)
                slsk->debug_add_room(rooms[i], 420 - i * 31);
            const char *users[] = {"vinyljunkie", "dj_kat", "metalhead99", "the_archivist", "lofi_lad", "synth_sam",
                                   "napster_ghost", "slskfan", "xx_raver_xx", "moonchild"};
            for (auto *u : users)
                slsk->debug_add_room_user(u);
            slsk->debug_chat("*", "Joined nicotine");
            slsk->debug_chat("dj_kat", "anyone got the new Justice record in FLAC?");
            slsk->debug_chat("vinyljunkie", "check my shares, ripped it last night");
            slsk->debug_chat("richie133", "listening to Nightride FM on my PS5 right now lol");
            slsk->debug_chat("lofi_lad", "wait you can do that?? radio + soulseek on a ps5?");
            slsk->debug_chat("synth_sam", "the visualizer is literally VLC's spectrum, love it");
            slsk->debug_add_search_tab("daft punk discovery", 1001);
            const char *files[] = {"01 - One More Time.mp3", "02 - Aerodynamic.mp3", "03 - Digital Love.flac",
                                   "04 - Harder Better Faster Stronger.mp3", "05 - Crescendolls.mp3",
                                   "06 - Nightvision.flac", "07 - Superheroes.mp3", "08 - High Life.mp3"};
            const char *up[] = {"vinyljunkie", "the_archivist", "dj_kat", "slskfan"};
            for (int i = 0; i < 26; ++i)
            {
                char path[256];
                std::snprintf(path, sizeof(path), "@@music\\Daft Punk\\Discovery (2001)\\%s", files[i % 8]);
                slsk->debug_add_result(up[i % 4], path, 7200000ull + i * 310000, (i % 3) ? 320 : 256,
                                       (i * 53 % 900) * 1024, i % 3, (i % 2) == 0, 1001);
            }
            slsk->debug_add_transfer("vinyljunkie", "@@m\\Daft Punk\\03 - Digital Love.flac", 32000000, 32000000, Xfer::Finished);
            slsk->debug_add_transfer("dj_kat", "@@m\\Daft Punk\\04 - Harder Better.mp3", 9400000, 4100000, Xfer::Transferring);
            slsk->debug_add_transfer("slskfan", "@@m\\Justice\\Genesis.mp3", 7600000, 0, Xfer::Queued);
        }
        BgPlayer *bg = new BgPlayer();
        App *app = new App(*player, *bg, *browser, *slsk);
        app->debug_setup(s.theme, s.page, static_cast<float>(s.hour));
        app->debug_fake_audio(0x1234u + static_cast<unsigned>(s.hour));
        app->frame(pad); // pull station snapshot
        if (s.playing)
            app->debug_station_now("Nightride FM", "The Midnight - Days of Thunder");
        if (s.page == PG_LIBRARY)
        {
            const char *loc[] = {"Daft Punk - Digital Love.flac", "Daft Punk - One More Time.mp3", "Justice - Genesis.mp3",
                                 "Kavinsky - Nightcall.mp3", "M83 - Midnight City.mp3", "The Midnight - Sunset.flac",
                                 "Com Truise - Brokendate.mp3"};
            for (auto *l : loc)
                app->debug_add_local(l);
        }
        if (s.extra == 5)
        {
            BgStatus bs;
            bs.reachable = true;
            bs.state = PlayState::Playing;
            bs.kbps = 128;
            std::snprintf(bs.ip, sizeof(bs.ip), "192.168.1.42");
            std::snprintf(bs.station, sizeof(bs.station), "Nightride FM");
            std::snprintf(bs.title, sizeof(bs.title), "Gunship - Tech Noir");
            bg->debug_set_status(bs);
        }
        if (s.extra == 2)
            app->debug_open_menu();
        if (s.extra == 3)
            app->debug_vis_full();
        // Run several frames so peaks/needles animate into place.
        for (int f = 0; f < 6; ++f)
        {
            g_ms += 33;
            app->frame(pad);
        }
        if (s.extra == 1)
        {
            app->debug_keyboard().open("Find a station", "nightride", 120, false);
            app->frame(pad);
        }
        save_ppm(s.file);
        std::printf("wrote %s\n", s.file);
    }
    return 0;
}
