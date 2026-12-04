/*
 * RadioPS5 - audio engine implementation.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * MP3 decoding: minimp3 by lieff (CC0). FLAC decoding: dr_flac by David Reid
 * (public domain / MIT-0).
 */
#include "audio.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <fcntl.h>
#include <unistd.h>

#include "core.hpp"
#include "http.hpp"
#include "mathx.hpp"

#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "third_party/minimp3.h"

#define DRFLAC_ASSERT(expression) ((void)0)
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_WCHAR
#define DR_FLAC_NO_OGG
#define DR_FLAC_NO_SIMD
#include "third_party/dr_flac.h"

namespace rps
{
namespace
{
constexpr std::size_t kRingFrames = kAudioRate * 6; // 6 s
constexpr int kPrebufferStream = kAudioRate * 3 / 2; // 1.5 s before playback
constexpr int kRebuffer = kAudioRate;                // 1 s after an underrun
constexpr int kPrebufferFile = kAudioRate / 4;

bool ends_with_ci(const char *s, const char *suffix) noexcept
{
    std::size_t n = std::strlen(s), m = std::strlen(suffix);
    if (m > n)
        return false;
    return strncasecmp(s + n - m, suffix, m) == 0;
}

bool contains_ci(const char *s, const char *needle) noexcept
{
    std::size_t m = std::strlen(needle);
    for (; *s; ++s)
        if (strncasecmp(s, needle, m) == 0)
            return true;
    return false;
}

// Converts possibly-Latin-1 text to UTF-8 (ICY titles are often Latin-1).
void to_utf8(const char *in, int len, char *out, int cap) noexcept
{
    // Already valid UTF-8?
    bool valid = true;
    for (int i = 0; i < len && valid;)
    {
        auto c = static_cast<unsigned char>(in[i]);
        int extra = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
        if (extra < 0)
        {
            valid = false;
            break;
        }
        for (int k = 1; k <= extra; ++k)
            if (i + k >= len || (static_cast<unsigned char>(in[i + k]) & 0xc0) != 0x80)
                valid = false;
        i += extra + 1;
    }
    int n = 0;
    for (int i = 0; i < len && n < cap - 3; ++i)
    {
        auto c = static_cast<unsigned char>(in[i]);
        if (valid || c < 0x80)
            out[n++] = static_cast<char>(c);
        else
        {
            out[n++] = static_cast<char>(0xc0 | (c >> 6));
            out[n++] = static_cast<char>(0x80 | (c & 0x3f));
        }
    }
    out[n] = '\0';
}

// dr_flac IO over a POSIX fd.
size_t flac_read(void *user, void *buf, size_t bytes) noexcept
{
    int fd = static_cast<int>(reinterpret_cast<std::intptr_t>(user));
    long n = read(fd, buf, bytes);
    return n > 0 ? static_cast<size_t>(n) : 0;
}
drflac_bool32 flac_seek(void *user, int offset, drflac_seek_origin origin) noexcept
{
    int fd = static_cast<int>(reinterpret_cast<std::intptr_t>(user));
    int whence = origin == DRFLAC_SEEK_SET ? SEEK_SET : (origin == DRFLAC_SEEK_END ? SEEK_END : SEEK_CUR);
    return lseek(fd, offset, whence) >= 0 ? DRFLAC_TRUE : DRFLAC_FALSE;
}
drflac_bool32 flac_tell(void *user, drflac_int64 *cursor) noexcept
{
    int fd = static_cast<int>(reinterpret_cast<std::intptr_t>(user));
    off_t at = lseek(fd, 0, SEEK_CUR);
    if (at < 0)
        return DRFLAC_FALSE;
    *cursor = at;
    return DRFLAC_TRUE;
}
} // namespace

Player::Player() noexcept
{
    ring_cap_ = kRingFrames;
    ring_ = new std::int16_t[ring_cap_ * 2];
    std::memset(ring_, 0, ring_cap_ * 2 * sizeof(std::int16_t));
}

void Player::start() noexcept
{
    thread_start(&Player::decode_main, this, "rps_decode");
    thread_start(&Player::audio_main, this, "rps_audio");
}

void *Player::decode_main(void *self) noexcept
{
    static_cast<Player *>(self)->decode_loop();
    return nullptr;
}

void *Player::audio_main(void *self) noexcept
{
    static_cast<Player *>(self)->audio_loop();
    return nullptr;
}

void Player::set_error(const char *text) noexcept
{
    Lock l(mutex_);
    copy_str(error_, sizeof(error_), text);
}

void Player::set_title(const char *text) noexcept
{
    Lock l(mutex_);
    copy_str(title_, sizeof(title_), text);
}

void Player::info(char *station, int scap, char *title, int tcap, char *err, int ecap) noexcept
{
    Lock l(mutex_);
    if (station)
        copy_str(station, scap, station_);
    if (title)
        copy_str(title, tcap, title_);
    if (err)
        copy_str(err, ecap, error_);
}

void Player::play_stream(const char *url, const char *station) noexcept
{
    {
        Lock l(mutex_);
        copy_str(url_, sizeof(url_), url);
        copy_str(station_, sizeof(station_), station);
        title_[0] = '\0';
        error_[0] = '\0';
    }
    is_file_ = 0;
    paused_ = 0;
    played_frames_ = 0;
    duration_ms_ = 0;
    abort_ = 1;
    state_ = static_cast<int>(PlayState::Connecting);
    flush_req_ = flush_req_ + 1;
    gen_ = gen_ + 1;
    cmd_gen_ = gen_;
}

void Player::play_file(const char *path, const char *title) noexcept
{
    {
        Lock l(mutex_);
        copy_str(url_, sizeof(url_), path);
        copy_str(station_, sizeof(station_), "Local library");
        copy_str(title_, sizeof(title_), title);
        error_[0] = '\0';
    }
    is_file_ = 1;
    paused_ = 0;
    played_frames_ = 0;
    duration_ms_ = 0;
    abort_ = 1;
    state_ = static_cast<int>(PlayState::Buffering);
    flush_req_ = flush_req_ + 1;
    gen_ = gen_ + 1;
    cmd_gen_ = gen_;
}

void Player::stop() noexcept
{
    abort_ = 1;
    paused_ = 0;
    state_ = static_cast<int>(PlayState::Stopped);
    flush_req_ = flush_req_ + 1;
    gen_ = gen_ + 1;
    cmd_gen_ = 0;
}

void Player::toggle_pause() noexcept
{
    PlayState s = state();
    if (s == PlayState::Paused)
    {
        paused_ = 0;
        if (!is_file_)
        {
            // Live radio can't be paused on the wire: reconnect for "now".
            char url[1600], st[160];
            {
                Lock l(mutex_);
                copy_str(url, sizeof(url), url_);
                copy_str(st, sizeof(st), station_);
            }
            play_stream(url, st);
        }
        else
            state_ = static_cast<int>(PlayState::Playing);
    }
    else if (s == PlayState::Playing || s == PlayState::Buffering)
    {
        paused_ = 1;
        state_ = static_cast<int>(PlayState::Paused);
        if (!is_file_)
        {
            abort_ = 1;
            cmd_gen_ = 0;
            flush_req_ = flush_req_ + 1;
        }
    }
}

void Player::set_volume(int percent) noexcept
{
    volume_ = clampi(percent, 0, 100);
}

std::size_t Player::ring_fill() const noexcept
{
    std::size_t w = ring_w_, r = ring_r_;
    return w >= r ? w - r : 0;
}

int Player::buffer_percent() const noexcept
{
    int target = is_file_ ? kPrebufferFile : kPrebufferStream;
    std::size_t f = ring_fill();
    int pct = static_cast<int>(f * 100 / static_cast<std::size_t>(target));
    return pct > 100 ? 100 : pct;
}

void Player::vis_snapshot(std::int16_t *out) const noexcept
{
    std::memcpy(out, vis_, sizeof(vis_));
}

bool Player::push_pcm(const std::int16_t *pcm, int frames, int channels, int rate, int gen) noexcept
{
    if (rate <= 0 || frames <= 0)
        return true;
    if (rate != rs_rate_)
    {
        rs_rate_ = rate;
        rs_pos_ = 0.0;
        rs_last_[0] = rs_last_[1] = 0;
        src_rate_ = rate;
    }
    // Resample to 48 kHz stereo into a local buffer, then copy into the ring.
    static std::int16_t out[8192 * 2];
    int on = 0;
    auto sample = [&](int i, int ch) -> int {
        if (i < 0)
            return rs_last_[ch];
        const std::int16_t *f = pcm + i * channels;
        return channels == 1 ? f[0] : f[ch];
    };
    if (rate == kAudioRate)
    {
        for (int i = 0; i < frames && on < 8192; ++i)
        {
            out[on * 2] = static_cast<std::int16_t>(sample(i, 0));
            out[on * 2 + 1] = static_cast<std::int16_t>(sample(i, 1));
            ++on;
        }
    }
    else
    {
        double step = static_cast<double>(rate) / kAudioRate;
        double p = rs_pos_;
        while (p < frames - 1 && on < 8192)
        {
            int i = static_cast<int>(p < 0 ? -1 : p);
            double frac = p - i;
            for (int ch = 0; ch < 2; ++ch)
            {
                int a = sample(i, ch), b = sample(i + 1, ch);
                out[on * 2 + ch] = static_cast<std::int16_t>(a + (b - a) * frac);
            }
            ++on;
            p += step;
        }
        rs_pos_ = p - frames;
    }
    rs_last_[0] = static_cast<std::int16_t>(sample(frames - 1, 0));
    rs_last_[1] = static_cast<std::int16_t>(sample(frames - 1, 1));

    int written = 0;
    while (written < on)
    {
        if (gen != gen_ || abort_)
            return false;
        std::size_t space = ring_cap_ - ring_fill();
        if (space < 64 || paused_)
        {
            sleep_ms(5);
            continue;
        }
        std::size_t n = static_cast<std::size_t>(on - written);
        if (n > space)
            n = space;
        std::size_t w = ring_w_;
        for (std::size_t k = 0; k < n; ++k)
        {
            std::size_t idx = ((w + k) % ring_cap_) * 2;
            ring_[idx] = out[(written + k) * 2];
            ring_[idx + 1] = out[(written + k) * 2 + 1];
        }
        __atomic_store_n(&ring_w_, w + n, __ATOMIC_RELEASE);
        written += static_cast<int>(n);
    }
    return true;
}

void Player::parse_icy(const char *meta, int len) noexcept
{
    // StreamTitle='Artist - Song';StreamUrl='';
    const char *key = "StreamTitle='";
    int klen = 13;
    for (int i = 0; i + klen <= len; ++i)
    {
        if (std::memcmp(meta + i, key, klen) == 0)
        {
            int start = i + klen;
            int end = start;
            while (end < len && meta[end])
            {
                if (meta[end] == '\'' && (end + 1 >= len || meta[end + 1] == ';'))
                    break;
                ++end;
            }
            char title[256];
            to_utf8(meta + start, end - start, title, sizeof(title));
            set_title(title);
            return;
        }
    }
}

void Player::run_stream(int gen) noexcept
{
    char url[1600];
    {
        Lock l(mutex_);
        copy_str(url, sizeof(url), url_);
    }
    abort_ = 0;
    prebuffer_ = kPrebufferStream;
    HttpStream hs;
    for (int playlist_hops = 0; playlist_hops < 3; ++playlist_hops)
    {
        state_ = static_cast<int>(PlayState::Connecting);
        if (!hs.open(url, true, &abort_))
        {
            if (gen == gen_)
            {
                char e[160];
                std::snprintf(e, sizeof(e), "Can't connect: %s", hs.error);
                set_error(e);
                state_ = static_cast<int>(PlayState::Error);
            }
            return;
        }
        bool playlist = contains_ci(hs.content_type, "mpegurl") || contains_ci(hs.content_type, "scpls") ||
                        ends_with_ci(url, ".pls") || ends_with_ci(url, ".m3u") || ends_with_ci(url, ".m3u8");
        if (!playlist)
            break;
        if (contains_ci(hs.content_type, "vnd.apple") || ends_with_ci(url, ".m3u8"))
        {
            set_error("HLS (.m3u8) streams aren't supported yet");
            state_ = static_cast<int>(PlayState::Error);
            return;
        }
        // Read the playlist and take the first stream URL.
        char body[8192];
        int bl = 0;
        for (;;)
        {
            int n = hs.read(body + bl, static_cast<int>(sizeof(body)) - 1 - bl);
            if (n <= 0)
                break;
            bl += n;
            if (bl >= static_cast<int>(sizeof(body)) - 1)
                break;
        }
        body[bl] = '\0';
        hs.close();
        char *found = std::strstr(body, "http");
        if (!found)
        {
            set_error("Empty playlist");
            state_ = static_cast<int>(PlayState::Error);
            return;
        }
        int n = 0;
        while (found[n] && found[n] != '\r' && found[n] != '\n' && n < 1599)
            ++n;
        std::memcpy(url, found, static_cast<std::size_t>(n));
        url[n] = '\0';
    }
    if (contains_ci(hs.content_type, "aac") || contains_ci(hs.content_type, "mp4"))
    {
        set_error("This station streams AAC - not supported yet (try an MP3 station)");
        state_ = static_cast<int>(PlayState::Error);
        return;
    }
    if (contains_ci(hs.content_type, "ogg") || contains_ci(hs.content_type, "opus") ||
        contains_ci(hs.content_type, "flac"))
    {
        set_error("This station streams Ogg/Opus/FLAC - not supported yet");
        state_ = static_cast<int>(PlayState::Error);
        return;
    }
    if (hs.icy_name[0])
    {
        Lock l(mutex_);
        if (!station_[0])
            to_utf8(hs.icy_name, static_cast<int>(std::strlen(hs.icy_name)), station_, sizeof(station_));
    }
    state_ = static_cast<int>(PlayState::Buffering);

    static mp3dec_t dec;
    mp3dec_init(&dec);
    static std::uint8_t mbuf[64 * 1024];
    static std::int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    int mfill = 0;
    int metaint = hs.icy_metaint;
    int audio_left = metaint;
    int meta_need = -1; // -1 = audio, 0 = expecting length byte, >0 = bytes to read
    char meta[4096];
    int meta_len = 0;
    std::uint8_t net[16384];
    rs_rate_ = 0;
    std::uint64_t last_data = now_ms();

    while (gen == gen_ && !abort_)
    {
        int n = hs.read(net, sizeof(net));
        if (n <= 0)
        {
            if (gen != gen_ || abort_)
                return;
            // Play out what is buffered, then let the caller reconnect.
            while (gen == gen_ && !abort_ && ring_fill() > static_cast<std::size_t>(kAudioGrain))
                sleep_ms(20);
            if (gen == gen_ && !abort_)
                set_error(n == 0 ? "Stream ended" : "Stream connection lost");
            return;
        }
        last_data = now_ms();
        (void)last_data;
        // Demux ICY metadata from audio bytes.
        int i = 0;
        while (i < n)
        {
            if (metaint > 0 && meta_need == 0)
            {
                meta_need = net[i++] * 16;
                meta_len = 0;
                if (meta_need == 0)
                {
                    meta_need = -1;
                    audio_left = metaint;
                }
                continue;
            }
            if (metaint > 0 && meta_need > 0)
            {
                int take = n - i < meta_need ? n - i : meta_need;
                for (int k = 0; k < take; ++k)
                    if (meta_len < static_cast<int>(sizeof(meta)) - 1)
                        meta[meta_len++] = static_cast<char>(net[i + k]);
                i += take;
                meta_need -= take;
                if (meta_need == 0)
                {
                    meta[meta_len] = '\0';
                    parse_icy(meta, meta_len);
                    meta_need = -1;
                    audio_left = metaint;
                }
                continue;
            }
            int take = n - i;
            if (metaint > 0 && take > audio_left)
                take = audio_left;
            if (take > static_cast<int>(sizeof(mbuf)) - mfill)
                take = static_cast<int>(sizeof(mbuf)) - mfill;
            std::memcpy(mbuf + mfill, net + i, static_cast<std::size_t>(take));
            mfill += take;
            i += take;
            if (metaint > 0)
            {
                audio_left -= take;
                if (audio_left == 0)
                    meta_need = 0;
            }
            // Decode whole frames.
            int pos = 0;
            while (mfill - pos > 0)
            {
                mp3dec_frame_info_t info;
                int samples = mp3dec_decode_frame(&dec, mbuf + pos, mfill - pos, pcm, &info);
                if (info.frame_bytes == 0)
                    break;
                pos += info.frame_bytes;
                if (samples > 0)
                {
                    if (info.bitrate_kbps)
                        bitrate_ = info.bitrate_kbps;
                    if (!push_pcm(pcm, samples, info.channels, info.hz, gen))
                        return;
                }
            }
            if (pos > 0)
            {
                std::memmove(mbuf, mbuf + pos, static_cast<std::size_t>(mfill - pos));
                mfill -= pos;
            }
            if (mfill >= static_cast<int>(sizeof(mbuf)))
                mfill = 0; // garbage: resync
        }
    }
}

void Player::run_file(int gen) noexcept
{
    char path[1600];
    {
        Lock l(mutex_);
        copy_str(path, sizeof(path), url_);
    }
    abort_ = 0;
    prebuffer_ = kPrebufferFile;
    rs_rate_ = 0;
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0)
    {
        set_error("Can't open file");
        state_ = static_cast<int>(PlayState::Error);
        return;
    }
    if (ends_with_ci(path, ".flac"))
    {
        drflac *fl = drflac_open(flac_read, flac_seek, flac_tell,
                                 reinterpret_cast<void *>(static_cast<std::intptr_t>(fd)), nullptr);
        if (!fl)
        {
            close(fd);
            set_error("Unsupported FLAC file");
            state_ = static_cast<int>(PlayState::Error);
            return;
        }
        if (fl->sampleRate)
            duration_ms_ = fl->totalPCMFrameCount * 1000ull / fl->sampleRate;
        bitrate_ = 0;
        static std::int16_t buf[4096 * 8];
        int ch = fl->channels;
        while (gen == gen_ && !abort_)
        {
            drflac_uint64 got = drflac_read_pcm_frames_s16(fl, 1024, buf);
            if (got == 0)
                break;
            if (ch > 2)
            {
                // Down-mix to the first two channels.
                for (drflac_uint64 k = 0; k < got; ++k)
                {
                    buf[k * 2] = buf[k * ch];
                    buf[k * 2 + 1] = buf[k * ch + 1];
                }
                if (!push_pcm(buf, static_cast<int>(got), 2, static_cast<int>(fl->sampleRate), gen))
                    break;
            }
            else if (!push_pcm(buf, static_cast<int>(got), ch, static_cast<int>(fl->sampleRate), gen))
                break;
        }
        drflac_close(fl);
        close(fd);
        return;
    }
    // MP3
    off_t total = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);
    static mp3dec_t dec;
    mp3dec_init(&dec);
    static std::uint8_t mbuf[64 * 1024];
    static std::int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    int mfill = 0;
    bool eof = false;
    bool estimated = false;
    while (gen == gen_ && !abort_)
    {
        if (!eof && mfill < static_cast<int>(sizeof(mbuf)))
        {
            long n = read(fd, mbuf + mfill, sizeof(mbuf) - static_cast<std::size_t>(mfill));
            if (n <= 0)
                eof = true;
            else
                mfill += static_cast<int>(n);
        }
        int pos = 0;
        bool any = false;
        while (mfill - pos > 0)
        {
            mp3dec_frame_info_t info;
            int samples = mp3dec_decode_frame(&dec, mbuf + pos, mfill - pos, pcm, &info);
            if (info.frame_bytes == 0)
                break;
            any = true;
            pos += info.frame_bytes;
            if (samples > 0)
            {
                if (info.bitrate_kbps)
                {
                    bitrate_ = info.bitrate_kbps;
                    if (!estimated && total > 0)
                    {
                        duration_ms_ = static_cast<std::uint64_t>(total) * 8ull / static_cast<std::uint64_t>(info.bitrate_kbps);
                        estimated = true;
                    }
                }
                if (!push_pcm(pcm, samples, info.channels, info.hz, gen))
                {
                    close(fd);
                    return;
                }
            }
        }
        if (pos > 0)
        {
            std::memmove(mbuf, mbuf + pos, static_cast<std::size_t>(mfill - pos));
            mfill -= pos;
        }
        if (eof && (!any || mfill == 0))
            break;
        if (!any && mfill >= static_cast<int>(sizeof(mbuf)))
            mfill = 0;
    }
    close(fd);
}

void Player::decode_loop() noexcept
{
    for (;;)
    {
        int gen = cmd_gen_;
        if (gen == 0 || gen != gen_)
        {
            sleep_ms(10);
            continue;
        }
        cmd_gen_ = 0;
        // Wait for the audio thread to drop the previous track's samples before
        // decoding, or a fast decode (short file) could be flushed away.
        for (int i = 0; i < 100 && flush_ack_ != flush_req_ && gen == gen_; ++i)
            sleep_ms(2);
        if (is_file_)
        {
            run_file(gen);
            // Let the ring drain, then mark stopped (the UI auto-advances).
            // (the audio thread consumes whole grains, so a sub-grain tail is dropped)
            while (gen == gen_ && ring_fill() >= static_cast<std::size_t>(kAudioGrain) && !abort_)
                sleep_ms(20);
            if (gen == gen_ && state() != PlayState::Error)
                state_ = static_cast<int>(PlayState::Stopped);
        }
        else
        {
            // Live radio drops happen; reconnect a few times before giving up.
            for (int attempt = 0; attempt < 4 && gen == gen_; ++attempt)
            {
                run_stream(gen);
                if (gen != gen_ || state() == PlayState::Error)
                    break;
                char e[160];
                info(nullptr, 0, nullptr, 0, e, sizeof(e));
                if (!e[0])
                    break;
                if (attempt == 3)
                {
                    state_ = static_cast<int>(PlayState::Error);
                    break;
                }
                set_error("");
                state_ = static_cast<int>(PlayState::Connecting);
                sleep_ms(500 + attempt * 1000);
            }
        }
    }
}

void Player::audio_loop() noexcept
{
    audio_ok_ = audio_open() ? 1 : 0;
    std::int16_t grain[kAudioGrain * 2];
    std::int16_t visg[kAudioGrain * 2];
    int flush_seen = flush_req_;
    flush_ack_ = flush_seen;
    int vis_pos = 0;
    Rng rng;
    float hiss_l = 0.f, hiss_r = 0.f;
    int crackle = 0;
    for (;;)
    {
        if (flush_req_ != flush_seen)
        {
            flush_seen = flush_req_;
            __atomic_store_n(&ring_r_, ring_w_, __ATOMIC_RELEASE);
            flush_ack_ = flush_seen;
        }
        PlayState st = state();
        std::size_t fill = ring_fill();
        if (st == PlayState::Buffering || st == PlayState::Connecting)
        {
            if (fill >= static_cast<std::size_t>(prebuffer_) && prebuffer_ > 0)
                state_ = static_cast<int>(PlayState::Playing);
        }
        bool music = false;
        if (state() == PlayState::Playing && !paused_)
        {
            if (fill >= static_cast<std::size_t>(kAudioGrain))
            {
                std::size_t r = ring_r_;
                for (int k = 0; k < kAudioGrain; ++k)
                {
                    std::size_t idx = ((r + static_cast<std::size_t>(k)) % ring_cap_) * 2;
                    grain[k * 2] = ring_[idx];
                    grain[k * 2 + 1] = ring_[idx + 1];
                }
                __atomic_store_n(&ring_r_, r + kAudioGrain, __ATOMIC_RELEASE);
                played_frames_ = played_frames_ + kAudioGrain;
                music = true;
            }
            else if (!is_file_)
            {
                prebuffer_ = kRebuffer;
                state_ = static_cast<int>(PlayState::Buffering);
            }
        }
        if (!music)
            std::memset(grain, 0, sizeof(grain));

        // Volume (perceptual curve) and FM static.
        int vol = muted_ ? 0 : volume_;
        int gain = vol * vol * 32768 / 10000; // 0..32768
        int noise = fm_enabled_ ? clampi(fm_noise_, 0, 256) : 0;
        int pl = 0, pr = 0;
        for (int k = 0; k < kAudioGrain; ++k)
        {
            int l = grain[k * 2], r = grain[k * 2 + 1];
            if (noise)
            {
                float wl = static_cast<float>(static_cast<std::int32_t>(rng.next()) >> 16);
                float wr = static_cast<float>(static_cast<std::int32_t>(rng.next()) >> 16);
                hiss_l += (wl - hiss_l) * 0.45f;
                hiss_r += (wr - hiss_r) * 0.45f;
                int hl = static_cast<int>(hiss_l * 0.55f), hr = static_cast<int>(hiss_r * 0.55f);
                if (crackle > 0)
                {
                    --crackle;
                    hl += (rng.next() & 1) ? 9000 : -9000;
                    hr += (rng.next() & 1) ? 9000 : -9000;
                }
                else if ((rng.next() & 0x3fff) == 0)
                    crackle = 3 + static_cast<int>(rng.next() % 12);
                l = (l * (256 - noise) + hl * noise) >> 8;
                r = (r * (256 - noise) + hr * noise) >> 8;
            }
            {
                int vl = clampi(l, -32768, 32767), vr = clampi(r, -32768, 32767);
                visg[k * 2] = static_cast<std::int16_t>(vl);
                visg[k * 2 + 1] = static_cast<std::int16_t>(vr);
                int al = vl < 0 ? -vl : vl, ar = vr < 0 ? -vr : vr;
                if (al > pl)
                    pl = al;
                if (ar > pr)
                    pr = ar;
            }
            l = (l * gain) >> 15;
            r = (r * gain) >> 15;
            l = clampi(l, -32768, 32767);
            r = clampi(r, -32768, 32767);
            grain[k * 2] = static_cast<std::int16_t>(l);
            grain[k * 2 + 1] = static_cast<std::int16_t>(r);
        }
        peak_l_ = pl;
        peak_r_ = pr;
        // Visualizer history (shift-in newest grain).
        std::memmove(vis_, vis_ + kAudioGrain * 2, (kVisFrames - kAudioGrain) * 2 * sizeof(std::int16_t));
        std::memcpy(vis_ + (kVisFrames - kAudioGrain) * 2, visg, kAudioGrain * 2 * sizeof(std::int16_t));
        (void)vis_pos;
        audio_output(grain);
    }
}

} // namespace rps
