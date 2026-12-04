/*
 * RadioPS5 background player (radiops5d) - a small payload process that keeps
 * radio (or your downloaded music) playing while you play games.
 *
 * The RadioPS5 app sends this ELF to the payload loader (elfldr, port 9021)
 * and controls it over HTTP on port 9037. The same port serves a tiny web
 * remote, so you can change station from a phone while a game has the
 * controller.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "audio.hpp"
#include "core.hpp"
#include "platform.hpp"
#include "settings.hpp"

using namespace rps;

namespace
{
constexpr std::uint16_t kPort = 9037;
constexpr const char *kVersion = "1.1.0";

Player g_player;
Mutex g_lock;
char g_ip[32] = "0.0.0.0";
volatile int g_notify = 1;
volatile int g_quit = 0;
int g_fav_index = -1;
char g_url[600] = {};
char g_name[160] = {};

// ---------------------------------------------------------------- helpers

int hexv(char c) noexcept
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

// Finds key=value in a query string and URL-decodes it into out.
bool query_get(const char *query, const char *key, char *out, int cap) noexcept
{
    out[0] = '\0';
    if (!query)
        return false;
    std::size_t kl = std::strlen(key);
    const char *p = query;
    while (*p)
    {
        if (!std::strncmp(p, key, kl) && p[kl] == '=')
        {
            p += kl + 1;
            int n = 0;
            while (*p && *p != '&' && n < cap - 1)
            {
                if (*p == '+')
                    out[n++] = ' ';
                else if (*p == '%' && hexv(p[1]) >= 0 && hexv(p[2]) >= 0)
                {
                    out[n++] = static_cast<char>(hexv(p[1]) * 16 + hexv(p[2]));
                    p += 2;
                }
                else
                    out[n++] = *p;
                ++p;
            }
            out[n] = '\0';
            return true;
        }
        while (*p && *p != '&')
            ++p;
        if (*p == '&')
            ++p;
    }
    return false;
}

void json_str(ByteBuf &b, const char *s) noexcept
{
    b.u8('"');
    for (const char *p = s; p && *p; ++p)
    {
        auto c = static_cast<unsigned char>(*p);
        if (c == '"' || c == '\\')
        {
            b.u8('\\');
            b.u8(c);
        }
        else if (c < 0x20)
        {
            char esc[8];
            std::snprintf(esc, sizeof(esc), "\\u%04x", c);
            b.raw(esc, 6);
        }
        else
            b.u8(c);
    }
    b.u8('"');
}

void append(ByteBuf &b, const char *s) noexcept
{
    b.raw(s, std::strlen(s));
}

void send_all(int fd, const void *data, std::size_t n) noexcept
{
    const auto *p = static_cast<const std::uint8_t *>(data);
    while (n)
    {
        ssize_t w = send(fd, p, n, 0);
        if (w <= 0)
            return;
        p += w;
        n -= static_cast<std::size_t>(w);
    }
}

void respond(int fd, int code, const char *type, const void *body, std::size_t len) noexcept
{
    char hdr[256];
    int n = std::snprintf(hdr, sizeof(hdr),
                          "HTTP/1.0 %d %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
                          "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                          code, code == 200 ? "OK" : "Not Found", type, static_cast<unsigned>(len));
    send_all(fd, hdr, static_cast<std::size_t>(n));
    send_all(fd, body, len);
}

bool audio_name(const char *n) noexcept
{
    std::size_t l = std::strlen(n);
    return (l > 4 && !strcasecmp(n + l - 4, ".mp3")) || (l > 5 && !strcasecmp(n + l - 5, ".flac"));
}

void find_ip() noexcept
{
    // A connected UDP socket reveals the LAN address without sending anything.
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(53);
    a.sin_addr.s_addr = htonl(0x01010101);
    if (connect(s, reinterpret_cast<sockaddr *>(&a), sizeof(a)) == 0)
    {
        sockaddr_in me{};
        socklen_t ml = sizeof(me);
        if (getsockname(s, reinterpret_cast<sockaddr *>(&me), &ml) == 0)
            inet_ntop(AF_INET, &me.sin_addr, g_ip, sizeof(g_ip));
    }
    close(s);
}

void play_url(const char *url, const char *name) noexcept
{
    Lock l(g_lock);
    copy_str(g_url, sizeof(g_url), url);
    copy_str(g_name, sizeof(g_name), name);
    g_player.play_stream(url, name);
}

void play_fav(int delta, int absolute) noexcept
{
    Vec<Station> favs;
    stations_load("favorites.tsv", favs);
    if (!favs.size())
        stations_load("recent.tsv", favs);
    if (!favs.size())
        return;
    int n = static_cast<int>(favs.size());
    int i = absolute >= 0 ? absolute : (g_fav_index < 0 ? 0 : (g_fav_index + delta + n) % n);
    if (i < 0 || i >= n)
        return;
    g_fav_index = i;
    play_url(favs[i].url, favs[i].name);
}

// ---------------------------------------------------------------- pages

void status_json(ByteBuf &b) noexcept
{
    char st[160], title[256], err[160];
    g_player.info(st, sizeof(st), title, sizeof(title), err, sizeof(err));
    char num[256];
    std::snprintf(num, sizeof(num),
                  "[{\"version\":\"%s\",\"state\":%d,\"volume\":%d,\"notify\":%d,\"kbps\":%d,\"file\":%d,\"audio\":%d,"
                  "\"played\":%u,\"duration\":%u,\"ip\":\"%s\",\"station\":",
                  kVersion, static_cast<int>(g_player.state()), g_player.volume(), g_notify ? 1 : 0,
                  g_player.bitrate_kbps(), g_player.is_file() ? 1 : 0, g_player.audio_ok() ? 1 : 0,
                  static_cast<unsigned>(g_player.played_ms() / 1000), static_cast<unsigned>(g_player.duration_ms() / 1000),
                  g_ip);
    append(b, num);
    json_str(b, st);
    append(b, ",\"title\":");
    json_str(b, title);
    append(b, ",\"error\":");
    json_str(b, err);
    append(b, ",\"url\":");
    {
        Lock l(g_lock);
        json_str(b, g_url);
    }
    append(b, "}]");
}

void list_json(ByteBuf &b) noexcept
{
    append(b, "[");
    bool first = true;
    auto add = [&](const char *kind, int i, const char *name, const char *sub) {
        if (!first)
            append(b, ",");
        first = false;
        char head[64];
        std::snprintf(head, sizeof(head), "{\"kind\":\"%s\",\"i\":%d,\"name\":", kind, i);
        append(b, head);
        json_str(b, name);
        append(b, ",\"sub\":");
        json_str(b, sub);
        append(b, "}");
    };
    Vec<Station> favs, recent;
    stations_load("favorites.tsv", favs);
    stations_load("recent.tsv", recent);
    for (std::size_t i = 0; i < favs.size(); ++i)
        add("fav", static_cast<int>(i), favs[i].name, favs[i].tags);
    for (std::size_t i = 0; i < recent.size() && i < 15; ++i)
        add("recent", static_cast<int>(i), recent[i].name, recent[i].tags);
    if (DIR *dp = opendir(download_dir()))
    {
        int i = 0;
        while (dirent *e = readdir(dp))
        {
            if (e->d_name[0] == '.' || !audio_name(e->d_name))
                continue;
            add("file", i++, e->d_name, "");
            if (i >= 300)
                break;
        }
        closedir(dp);
    }
    append(b, "]");
}

const char kRemoteHtml[] = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>RadioPS5 Remote</title><style>
body{margin:0;font:15px Verdana,Tahoma,sans-serif;background:linear-gradient(#2c7bd4,#0b2142) fixed;color:#13243a}
.win{max-width:560px;margin:14px auto;background:rgba(170,205,240,.85);border:1px solid #2b5c94;border-radius:9px;
box-shadow:0 8px 30px rgba(0,0,0,.5);overflow:hidden}
.title{padding:9px 14px;font-weight:bold;background:linear-gradient(#cfe3f7,#8fb6e0);border-bottom:1px solid #6d9bd1}
.body{background:#f0f4f9;margin:0 7px 7px;border:1px solid #9bb5d4;padding:12px}
.lcd{background:linear-gradient(#26364a,#121c28);color:#cfe7ff;border-radius:7px;padding:12px;margin-bottom:12px}
.lcd .st{font-size:19px;font-weight:bold;margin:4px 0}.lcd small{color:#8fb0d0}
button{font:bold 15px Verdana,sans-serif;padding:11px 0;width:23%;margin:1%;border:1px solid #5a7fae;border-radius:6px;
background:linear-gradient(#fdfeff 0,#e3edf8 50%,#cfdff2 51%,#e6eff9 100%);color:#13243a}
button.p{background:linear-gradient(#9fd0ff 0,#3a7bd5 50%,#2463c0 51%,#4d8ee0 100%);color:#fff}
.row{display:flex;justify-content:space-between;align-items:center;padding:9px 6px;border-bottom:1px solid #dbe5f1;cursor:pointer}
.row:hover{background:#cde6fc}.row small{color:#65748a}h3{margin:14px 0 4px;color:#1e395b}
input[type=range]{width:100%}
</style></head><body><div class="win"><div class="title">RadioPS5 &mdash; Background Player Remote</div><div class="body">
<div class="lcd"><small id="state">...</small><div class="st" id="st">Nothing playing</div><div id="ti"></div></div>
<button onclick="cmd('prev')">&#9664;&#9664;</button><button class="p" onclick="cmd('pause')">&#9654;/&#10074;&#10074;</button>
<button onclick="cmd('stop')">&#9632;</button><button onclick="cmd('next')">&#9654;&#9654;</button>
<div style="margin:10px 4px">Volume <span id="vv"></span><input type="range" min="0" max="100" id="vol" onchange="cmd('vol?v='+this.value)"></div>
<label style="margin:4px"><input type="checkbox" id="nt" onchange="cmd('notify?on='+(this.checked?1:0))"> Song notifications on the PS5</label>
<div id="list"></div><p style="color:#65748a;font-size:12px">Keep this page open on your phone while you play. Unofficial PS5 homebrew.</p>
</div></div><script>
const S=['Stopped','Connecting','Buffering','Playing','Paused','Error'];
function cmd(c){fetch('/api/'+c).then(()=>setTimeout(st,300))}
function esc(s){return s.replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
function st(){fetch('/api/status').then(r=>r.json()).then(a=>{let s=a[0];
document.getElementById('state').textContent=S[s.state]+(s.kbps?' - '+s.kbps+' kbps':'')+(s.audio?'':' - no audio output');
document.getElementById('st').textContent=s.station||'Nothing playing';
document.getElementById('ti').textContent=s.state==5?s.error:s.title;
document.getElementById('vv').textContent=s.volume+'%';let v=document.getElementById('vol');if(document.activeElement!=v)v.value=s.volume;
document.getElementById('nt').checked=!!s.notify;})}
function list(){fetch('/api/list').then(r=>r.json()).then(a=>{let h='',last='';
const T={fav:'Favorites',recent:'Recently played',file:'Library'};
for(const x of a){if(x.kind!=last){h+='<h3>'+T[x.kind]+'</h3>';last=x.kind}
h+='<div class="row" onclick="cmd(\''+(x.kind=='file'?'file':x.kind)+'?i='+x.i+'\')"><span>'+esc(x.name)+'</span><small>'+esc(x.sub)+'</small></div>'}
document.getElementById('list').innerHTML=h||'<p>Add favorites in RadioPS5 to see them here.</p>'})}
st();list();setInterval(st,2000);
</script></body></html>)HTML";

// ---------------------------------------------------------------- requests

void handle(int fd) noexcept
{
    timeval tv{3, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    char req[4096];
    int len = 0;
    while (len < static_cast<int>(sizeof(req)) - 1)
    {
        ssize_t n = recv(fd, req + len, sizeof(req) - 1 - static_cast<std::size_t>(len), 0);
        if (n <= 0)
            break;
        len += static_cast<int>(n);
        req[len] = '\0';
        if (std::strstr(req, "\r\n\r\n") || std::strstr(req, "\n\n"))
            break;
    }
    req[len] = '\0';
    if (std::strncmp(req, "GET ", 4) != 0)
    {
        respond(fd, 404, "text/plain", "no", 2);
        return;
    }
    char *path = req + 4;
    char *sp = std::strchr(path, ' ');
    if (sp)
        *sp = '\0';
    char *query = std::strchr(path, '?');
    if (query)
        *query++ = '\0';
    char a[700], b[200];
    ByteBuf out;
    if (!std::strcmp(path, "/") || !std::strcmp(path, "/index.html"))
    {
        respond(fd, 200, "text/html; charset=utf-8", kRemoteHtml, sizeof(kRemoteHtml) - 1);
        return;
    }
    if (!std::strcmp(path, "/api/ping"))
    {
        respond(fd, 200, "text/plain", "radiops5d", 9);
        return;
    }
    if (!std::strcmp(path, "/api/play") && query_get(query, "url", a, sizeof(a)))
    {
        query_get(query, "name", b, sizeof(b));
        g_fav_index = -1;
        play_url(a, b);
    }
    else if (!std::strcmp(path, "/api/playfile") && query_get(query, "path", a, sizeof(a)))
    {
        // Only files inside RadioPS5's download folder.
        const char *dl = download_dir();
        std::size_t dll = std::strlen(dl);
        if (!std::strncmp(a, dl, dll) && !std::strstr(a, "..") && audio_name(a))
        {
            query_get(query, "name", b, sizeof(b));
            Lock l(g_lock);
            copy_str(g_url, sizeof(g_url), a);
            g_player.play_file(a, b[0] ? b : a + dll + 1);
        }
    }
    else if (!std::strcmp(path, "/api/file") && query_get(query, "i", a, sizeof(a)))
    {
        int want = std::atoi(a), i = 0;
        if (DIR *dp = opendir(download_dir()))
        {
            while (dirent *e = readdir(dp))
            {
                if (e->d_name[0] == '.' || !audio_name(e->d_name))
                    continue;
                if (i++ == want)
                {
                    char full[700];
                    std::snprintf(full, sizeof(full), "%s/%s", download_dir(), e->d_name);
                    Lock l(g_lock);
                    copy_str(g_url, sizeof(g_url), full);
                    g_player.play_file(full, e->d_name);
                    break;
                }
            }
            closedir(dp);
        }
    }
    else if (!std::strcmp(path, "/api/fav") && query_get(query, "i", a, sizeof(a)))
        play_fav(0, std::atoi(a));
    else if (!std::strcmp(path, "/api/recent") && query_get(query, "i", a, sizeof(a)))
    {
        Vec<Station> recent;
        stations_load("recent.tsv", recent);
        int i = std::atoi(a);
        if (i >= 0 && i < static_cast<int>(recent.size()))
            play_url(recent[i].url, recent[i].name);
    }
    else if (!std::strcmp(path, "/api/next"))
        play_fav(1, -1);
    else if (!std::strcmp(path, "/api/prev"))
        play_fav(-1, -1);
    else if (!std::strcmp(path, "/api/stop"))
        g_player.stop();
    else if (!std::strcmp(path, "/api/pause"))
    {
        if (g_player.state() == PlayState::Stopped || g_player.state() == PlayState::Error)
        {
            if (g_url[0] && std::strstr(g_url, "://"))
                play_url(g_url, g_name);
            else
                play_fav(0, g_fav_index < 0 ? 0 : g_fav_index);
        }
        else
            g_player.toggle_pause();
    }
    else if (!std::strcmp(path, "/api/vol") && query_get(query, "v", a, sizeof(a)))
        g_player.set_volume(std::atoi(a));
    else if (!std::strcmp(path, "/api/notify") && query_get(query, "on", a, sizeof(a)))
        g_notify = std::atoi(a) ? 1 : 0;
    else if (!std::strcmp(path, "/api/quit"))
    {
        g_player.stop();
        g_quit = 1;
    }
    else if (!std::strcmp(path, "/api/list"))
    {
        list_json(out);
        respond(fd, 200, "application/json", out.data(), out.size());
        return;
    }
    else if (std::strcmp(path, "/api/status") != 0)
    {
        respond(fd, 404, "text/plain", "not found", 9);
        return;
    }
    status_json(out);
    respond(fd, 200, "application/json", out.data(), out.size());
}

// Shows a PS5 notification when the song changes (useful in-game).
void *watch_titles(void *) noexcept
{
    char last[256] = {};
    for (;;)
    {
        sleep_ms(1000);
        char st[160], title[256];
        g_player.info(st, sizeof(st), title, sizeof(title), nullptr, 0);
        if (title[0] && std::strcmp(title, last) != 0 && g_player.state() == PlayState::Playing)
        {
            copy_str(last, sizeof(last), title);
            if (g_notify)
            {
                char msg[480];
                std::snprintf(msg, sizeof(msg), "Now playing: %s\n%s", title, st);
                notify(msg);
            }
        }
    }
    return nullptr;
}
} // namespace

int main()
{
    signal(SIGPIPE, SIG_IGN);
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0)
        return 1;
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(kPort);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(srv, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0 || listen(srv, 8) != 0)
    {
        // Already running (or the port is taken): one instance only.
        close(srv);
        return 0;
    }
    find_ip();
    g_player.start();
    thread_start(&watch_titles, nullptr, "rps_titles");
    char hello[160];
    std::snprintf(hello, sizeof(hello), "RadioPS5 background player is running.\nPhone remote: http://%s:%u", g_ip, kPort);
    notify(hello);
    while (!g_quit)
    {
        int c = accept(srv, nullptr, nullptr);
        if (c < 0)
        {
            sleep_ms(50);
            continue;
        }
        handle(c);
        close(c);
    }
    close(srv);
    sleep_ms(300);
    return 0;
}
