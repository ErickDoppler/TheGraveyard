// The dedicated server: the game's own server and its computer pilots, with a window of plain Windows to look after them. It draws nothing of the graveyard and
// needs no graphics card.
//
//   GraveyardServer [--start] [--settings file] [--no-router]
//
// Beside the program it keeps server.txt (the settings), bans.txt and server.log; with --settings somewhere/other.txt these are other.txt, other-bans.txt and
// other.log there, so several servers can run on one computer.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <objbase.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "game/bots.hpp"
#include "game/match.hpp"
#include "net/identity.hpp"
#include "net/net.hpp"
#include "net/router.hpp"
#include "saver/world.hpp"

namespace {

std::wstring wide(const std::string& s) {
    std::wstring w(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}
std::string narrow(const std::wstring& w) {
    std::string s(static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr);
    return s;
}
std::wstring textOf(HWND h) {
    std::wstring w(static_cast<std::size_t>(GetWindowTextLengthW(h)) + 1, L'\0');
    w.resize(static_cast<std::size_t>(GetWindowTextW(h, w.data(), static_cast<int>(w.size()))));
    return w;
}
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::wstring when(std::int64_t t, const wchar_t* how) {
    const std::time_t at = static_cast<std::time_t>(t);
    std::tm is{};
    localtime_s(&is, &at);
    wchar_t s[64];
    return {s, std::wcsftime(s, 64, how, &is)};
}
std::wstring longFor(double seconds) {
    const int m = static_cast<int>(seconds) / 60;
    wchar_t s[32];
    std::swprintf(s, 32, L"%d:%02d", m / 60, m % 60);
    return s;
}

// ==== the settings ====
struct Settings {
    std::string name = "The Graveyard", greeting, password;
    int port = match::kPort, kills = 20, most = match::kPlayers, bots = 4, skill = game::kNormal;
    bool room = true, router = true, moves = true, talk = true, flood = true, gifts = true, mysteries = true, quips = true, start = false, headsets = false;
    int hour = 8, between = 30, perComputer = 0, kicks = 10, slowest = 0, idle = 0;
    int turnMost = 165, forceMost = 0;             // without headsets: degrees a second at the fastest, and G (0: no limit)
};
struct Row {                                       // a line of the settings page
    const char* key;
    const wchar_t* label;
    enum Is { Text, Secret, Number, Tick, Choice } is;
    void* at;
    int low, high;                                 // of a text: high letters at most
    const wchar_t* after;
    HWND edit = nullptr;
};
Settings set;
Row rows[] = {
    {"name", L"Server's name", Row::Text, &set.name, 0, 24, L""},
    {"greeting", L"What everybody is told who comes", Row::Text, &set.greeting, 0, 120, L""},
    {"password", L"Password", Row::Secret, &set.password, 0, 48, L"empty: open to all"},
    {"vr", L"VR players only (at the next start)", Row::Tick, &set.headsets, 0, 1, L""},
    {"port", L"Port (UDP)", Row::Number, &set.port, 1024, 65535, L"counts at the next start"},
    {"router", L"Ask the router to open the port", Row::Tick, &set.router, 0, 1, L""},
    {"start", L"Start the server with the program", Row::Tick, &set.start, 0, 1, L""},
    {"kills", L"Kills to win the match", Row::Number, &set.kills, 1, 999, L""},
    {"most", L"People at most", Row::Number, &set.most, 1, match::kPlayers, L"1 .. 32"},
    {"bots", L"Computer pilots", Row::Number, &set.bots, 0, match::kPlayers - 1, L"0 .. 31, from the start"},
    {"skill", L"How good they are", Row::Choice, &set.skill, 0, 3, L"Easy|Normal|Hard|Insane"},
    {"room", L"One less for every person who comes", Row::Tick, &set.room, 0, 1, L""},
    {"quips", L"Computer pilots talk", Row::Tick, &set.quips, 0, 1, L""},
    {"hour", L"Hour of the day it begins at", Row::Number, &set.hour, 0, 23, L"0 .. 23, at the next start"},
    {"moves", L"The day goes on (two hours a minute)", Row::Tick, &set.moves, 0, 1, L""},
    {"gifts", L"Health, toolboxes and shields", Row::Tick, &set.gifts, 0, 1, L""},
    {"mysteries", L"Random Powerups", Row::Tick, &set.mysteries, 0, 1, L""},
    {"between", L"Seconds from one to the next", Row::Number, &set.between, 5, 600, L""},
    {"talk", L"Players may write to each other", Row::Tick, &set.talk, 0, 1, L""},
    {"flood", L"Who writes too much is muted for a minute", Row::Tick, &set.flood, 0, 1, L""},
    {"kicks", L"Kicked so often: banned for good", Row::Number, &set.kicks, 0, 50, L"0: never"},
    {"percomputer", L"Players from one computer (one ID)", Row::Number, &set.perComputer, 0, match::kPlayers, L"0: any number"},
    {"slowest", L"Longest delay, milliseconds", Row::Number, &set.slowest, 0, 1000, L"0: any"},
    {"idle", L"Minutes of doing nothing until kicked", Row::Number, &set.idle, 0, 120, L"0: never"},
    {"turnmost", L"Max rotation, degrees a second", Row::Number, &set.turnMost, 30, 180, L"165: as before"},
    {"gmost", L"Max G (without headsets)", Row::Number, &set.forceMost, 0, 15, L"0: no limit"},
};
void load(const std::filesystem::path& file) {
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t e = line.find('=');
        if (e == std::string::npos) continue;
        for (Row& r : rows) if (line.compare(0, e, r.key) == 0 && std::string(r.key).size() == e) {
            const std::string is = line.substr(e + 1);
            if (r.is == Row::Text || r.is == Row::Secret) *static_cast<std::string*>(r.at) = is.substr(0, static_cast<std::size_t>(r.high));
            else if (r.is == Row::Tick) *static_cast<bool*>(r.at) = is == "1";
            else *static_cast<int*>(r.at) = std::clamp(std::atoi(is.c_str()), r.low, r.high);
        }
    }
}
bool save(const std::filesystem::path& file) {
    std::ofstream out(file, std::ios::trunc);
    for (const Row& r : rows) {
        out << r.key << '=';
        if (r.is == Row::Text || r.is == Row::Secret) out << *static_cast<std::string*>(r.at);
        else if (r.is == Row::Tick) out << (*static_cast<bool*>(r.at) ? 1 : 0);
        else out << *static_cast<int*>(r.at);
        out << '\n';
    }
    return static_cast<bool>(out);
}

// ==== what runs ====
graveyard::World* world = nullptr;                 // (never taken down: the pilots and the server look at it to the last)
std::atomic<bool> built{false};
std::uint64_t land = 1;                            // what lies round the graveyard: the players' games lay out the same
match::Server server;
game::Bots bots;
net::Router router;
std::filesystem::path file, bansFile, logFile;
bool noRouter = false, wanted = false;             // wanted: as soon as the graveyard stands
double startedAt = 0.0, botsAt = 0.0;
int portNow = 0;
bool headsetsNow = false;                          // the same: whom it runs for
std::string passwordNow;                           // (the pilots come with it like anybody else)

match::Rules rulesOf() {
    match::Rules r;
    r.seed = land;
    r.password = set.password, r.port = static_cast<std::uint16_t>(set.port), r.kills = set.kills, r.giftEvery = set.between, r.hour = static_cast<float>(set.hour), r.hourStays = set.moves ? 60.0 : 0.0;
    r.headsets = set.headsets;
    r.turnMost = set.turnMost, r.forceMost = set.forceMost;
    r.name = set.name, r.greeting = set.greeting, r.most = set.most, r.perComputer = set.perComputer, r.kicksToBan = set.kicks, r.slowest = set.slowest, r.idle = set.idle * 60;
    r.talk = set.talk, r.flood = set.flood, r.gifts = set.gifts, r.mysteries = set.mysteries;
    r.bans = narrow(bansFile.wstring()), r.log = narrow(logFile.wstring());
    r.open = [](mc::Vec3 p) { return world->air().open(p); };
    return r;
}

// ==== the window ====
enum Id { kGo = 100, kAnew, kTabs, kPlayers, kKick, kBan, kCopy, kMoreBots, kLessBots, kBans, kLift, kBy, kWhom, kLong, kBar, kBook, kSay, kSend, kSave, kFirstRow = 200 };
enum Page { Players, Bans, Book, Rules_, kPages };
const wchar_t* const kLongs[] = {L"60 seconds", L"1 hour", L"1 day", L"Permanent"};
constexpr std::int64_t kSeconds[] = {60, 3600, 86400, 0};
constexpr COLORREF kDark = RGB(13, 17, 18), kBrass = RGB(222, 176, 98), kIvory = RGB(236, 226, 200), kTeal = RGB(94, 226, 214);

HINSTANCE here;
HWND window, tabs, go, anew, players, bansList, book, sayLine, by, whom, howLong, note_;
HFONT font, strong, big, mono;
int dpi = 96, page = 0;
bool filling = false, hidden = false;
std::uint64_t lineSeen = 0;
std::wstring status, addresses, rulesNote;
std::vector<HWND> ofPage[kPages];
std::vector<match::Seat> seats;                    // as the list shows them
std::vector<match::Ban> bans;

int d(int v) { return MulDiv(v, dpi, 96); }
HWND make(int p, const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, int id = 0, DWORD ex = 0, HFONT f = nullptr) {
    HWND c = CreateWindowExW(ex, cls, text.c_str(), WS_CHILD | (p < 0 || p == page ? WS_VISIBLE : 0) | style, d(x), d(y), d(w), d(h), window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), here, nullptr);
    SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(f ? f : font), TRUE);
    if (p >= 0) ofPage[p].push_back(c);
    return c;
}
void column(HWND list, int k, const wchar_t* s, int w, bool right = false) {
    LVCOLUMNW c{};
    c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT, c.fmt = right ? LVCFMT_RIGHT : LVCFMT_LEFT, c.cx = d(w), c.pszText = const_cast<wchar_t*>(s);
    ListView_InsertColumn(list, k, &c);
}
void cell(HWND list, int row, int col, const std::wstring& s) {   // (only what is new: nothing flickers)
    wchar_t was[256] = L"";
    ListView_GetItemText(list, row, col, was, 256);
    if (s != was) ListView_SetItemText(list, row, col, const_cast<wchar_t*>(s.c_str()));
}
void count(HWND list, int n) {
    for (int k = ListView_GetItemCount(list); k > n; --k) ListView_DeleteItem(list, k - 1);
    for (int k = ListView_GetItemCount(list); k < n; ++k) { LVITEMW i{}; i.mask = LVIF_TEXT, i.iItem = k, i.pszText = const_cast<wchar_t*>(L""), ListView_InsertItem(list, &i); }
}
HWND drop(int p, int x, int y, int w, int id, std::initializer_list<const wchar_t*> all, int chosen) {
    HWND c = make(p, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x, y, w, 240, id);
    for (const wchar_t* s : all) ComboBox_AddString(c, s);
    ComboBox_SetCurSel(c, chosen);
    return c;
}
void show(int p) {
    page = p;
    for (int k = 0; k < kPages; ++k) for (HWND c : ofPage[k]) ShowWindow(c, k == p ? SW_SHOWNA : SW_HIDE);
}
void toRows() {                                    // the settings as they are, into their fields
    for (Row& r : rows) switch (r.is) {
        case Row::Text: case Row::Secret: SetWindowTextW(r.edit, wide(*static_cast<std::string*>(r.at)).c_str()); break;
        case Row::Number: SetWindowTextW(r.edit, std::to_wstring(*static_cast<int*>(r.at)).c_str()); break;
        case Row::Tick: Button_SetCheck(r.edit, *static_cast<bool*>(r.at) ? BST_CHECKED : BST_UNCHECKED); break;
        case Row::Choice: ComboBox_SetCurSel(r.edit, *static_cast<int*>(r.at)); break;
    }
}
void fromRows() {
    for (Row& r : rows) switch (r.is) {
        case Row::Text: case Row::Secret: *static_cast<std::string*>(r.at) = net::tidy(narrow(textOf(r.edit)), static_cast<std::size_t>(r.high)); break;
        case Row::Number: { const std::wstring s = textOf(r.edit); if (!s.empty()) *static_cast<int*>(r.at) = std::clamp(static_cast<int>(std::wcstol(s.c_str(), nullptr, 10)), r.low, r.high); break; }
        case Row::Tick: *static_cast<bool*>(r.at) = Button_GetCheck(r.edit) == BST_CHECKED; break;
        case Row::Choice: *static_cast<int*>(r.at) = std::max(ComboBox_GetCurSel(r.edit), 0); break;
    }
}
int ask(const std::wstring& s, UINT how) { return hidden ? IDYES : MessageBoxW(window, s.c_str(), L"The Graveyard Server", how); }

void begin() {
    if (server.running()) return;
    if (!built) { wanted = true; return; }
    wanted = false;
    std::string why;
    if (!server.start(rulesOf(), &why)) { ask(wide(why) + L".\nPerhaps another server runs on this port: another one can be set under Settings.", MB_ICONWARNING | MB_OK); return; }
    startedAt = clockNow(), lineSeen = 0, portNow = set.port, headsetsNow = set.headsets, passwordNow = set.password;
    SetWindowTextW(book, L"");
    bots.open(world->air(), server, static_cast<std::uint16_t>(set.port), set.password, set.skill, set.headsets, set.turnMost, set.forceMost), bots.talks(set.quips), botsAt = 0.0;
    if (set.router && !noRouter) router.open(static_cast<std::uint16_t>(set.port));
}
void end() { wanted = false, bots.close(), router.close(), server.stop(); }

// ---- "BAN": by what, and for how long ----
struct Asked { bool ip = false, id = true, name = false; int how = 1; bool yes = false, over = false; std::wstring whom; HWND w = nullptr, tick[3] = {}, how_ = nullptr; } asked;
LRESULT CALLBACK askProc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
        case WM_COMMAND:
            if (LOWORD(a) == IDOK) {
                asked.ip = Button_GetCheck(asked.tick[0]) == BST_CHECKED, asked.id = Button_GetCheck(asked.tick[1]) == BST_CHECKED, asked.name = Button_GetCheck(asked.tick[2]) == BST_CHECKED, asked.how = std::max(ComboBox_GetCurSel(asked.how_), 0);
                if (!asked.ip && !asked.id && !asked.name) { MessageBeep(MB_ICONWARNING); return 0; }
                asked.yes = asked.over = true;
            } else if (LOWORD(a) == IDCANCEL) asked.over = true;
            return 0;
        case WM_CLOSE: asked.over = true; return 0;
        case WM_CTLCOLORSTATIC: SetBkMode(reinterpret_cast<HDC>(a), TRANSPARENT); return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
    }
    return DefWindowProcW(w, m, a, b);
}
void askOpen(const std::wstring& who) {
    asked = {}, asked.whom = who;
    static bool known = false;
    if (!known) { WNDCLASSW c{}; c.lpfnWndProc = askProc, c.hInstance = here, c.lpszClassName = L"GraveyardBan", c.hbrBackground = GetSysColorBrush(COLOR_BTNFACE), c.hCursor = LoadCursorW(nullptr, IDC_ARROW), RegisterClassW(&c), known = true; }
    RECT in, r{0, 0, d(400), d(250)};
    AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU | WS_POPUP, FALSE), GetWindowRect(window, &in);
    const int ww = r.right - r.left, hh = r.bottom - r.top;
    asked.w = CreateWindowExW(WS_EX_DLGMODALFRAME | (hidden ? WS_EX_NOACTIVATE : 0), L"GraveyardBan", (L"Ban " + who).c_str(), WS_CAPTION | WS_SYSMENU | WS_POPUP, (in.left + in.right - ww) / 2, (in.top + in.bottom - hh) / 2, ww, hh, window, nullptr, here, nullptr);
    const auto put = [&](const wchar_t* cls, const wchar_t* s, DWORD style, int x, int y, int w, int h, int id) { HWND c = CreateWindowExW(0, cls, s, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, d(x), d(y), d(w), d(h), asked.w, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), here, nullptr); SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE); return c; };
    asked.tick[0] = put(WC_BUTTONW, L"By IP address", BS_AUTOCHECKBOX, 24, 20, 350, 24, 10);
    asked.tick[1] = put(WC_BUTTONW, L"By ID: this computer, whatever the name", BS_AUTOCHECKBOX, 24, 50, 350, 24, 11);
    asked.tick[2] = put(WC_BUTTONW, L"By the player's name", BS_AUTOCHECKBOX, 24, 80, 350, 24, 12);
    Button_SetCheck(asked.tick[1], BST_CHECKED);
    put(WC_STATICW, L"For how long", 0, 24, 127, 100, 22, 0);
    asked.how_ = put(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST, 130, 123, 200, 200, 13);
    for (const wchar_t* s : kLongs) ComboBox_AddString(asked.how_, s);
    ComboBox_SetCurSel(asked.how_, 1);
    put(WC_BUTTONW, L"BAN!", BS_DEFPUSHBUTTON, 24, 190, 165, 38, IDOK), put(WC_BUTTONW, L"CANCEL", 0, 210, 190, 165, 38, IDCANCEL);
    ShowWindow(asked.w, hidden ? SW_SHOWNOACTIVATE : SW_SHOW);
}
void askToBan(const match::Seat& s) {
    askOpen(wide(s.name));
    EnableWindow(window, FALSE), SetFocus(asked.tick[1]);
    for (MSG m; !asked.over && GetMessageW(&m, nullptr, 0, 0) > 0;) if (!IsDialogMessageW(asked.w, &m)) TranslateMessage(&m), DispatchMessageW(&m);
    EnableWindow(window, TRUE), DestroyWindow(asked.w), SetForegroundWindow(window);
    if (asked.yes) server.ban(s.own, asked.ip, asked.id, asked.name, kSeconds[asked.how]);
}
const match::Seat* chosen() {
    const int k = ListView_GetNextItem(players, -1, LVNI_SELECTED);
    return k >= 0 && k < static_cast<int>(seats.size()) ? &seats[static_cast<std::size_t>(k)] : nullptr;
}

// ---- four times a second ----
void refresh() {
    const bool on = server.running();
    const double now = clockNow();
    if (world && built) world->tides(now);
    if (wanted && built) begin();
    std::vector<match::Seat> all = on ? server.seats() : std::vector<match::Seat>{};
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.bot != b.bot ? b.bot : a.kills > b.kills; });
    int people = 0;
    for (const match::Seat& s : all) people += !s.bot;
    // so many computer pilots as there should be, one by one
    if (on && now - botsAt > 0.4) {
        const int want = std::clamp(set.room ? set.bots - people : set.bots, 0, match::kPlayers - 1), many = bots.many();
        if (many < want && many + people < match::kPlayers) bots.add(), botsAt = now; else if (many > want) bots.remove(), botsAt = now;
    }
    // whoever is chosen stays so, whatever becomes of the order
    std::uint64_t was = 0;
    if (const match::Seat* s = chosen()) was = s->own;
    filling = true;
    count(players, static_cast<int>(all.size()));
    for (std::size_t k = 0; k < all.size(); ++k) {
        const match::Seat& s = all[k];
        const int row = static_cast<int>(k);
        net::Id id;
        cell(players, row, 1, wide(s.name)), cell(players, row, 2, s.bot ? L"computer pilot" : net::idFrom(s.id, id) ? wide(net::briefly(id)) : wide(s.id)), cell(players, row, 3, s.bot ? L"" : wide(s.address));
        cell(players, row, 4, std::to_wstring(s.kills)), cell(players, row, 5, std::to_wstring(s.deaths)), cell(players, row, 6, std::to_wstring(s.trip)), cell(players, row, 7, s.bot ? L"" : std::to_wstring(s.kicks)), cell(players, row, 8, s.bot ? L"" : std::to_wstring(s.odd));
        cell(players, row, 9, longFor(s.since)), cell(players, row, 10, s.lobby ? L"in the lobby" : s.alive ? L"in the air" : L"lost");
        if ((ListView_GetCheckState(players, row) != 0) != s.muted) ListView_SetCheckState(players, row, s.muted);
        const UINT is = s.own == was ? LVIS_SELECTED : 0;
        if ((ListView_GetItemState(players, row, LVIS_SELECTED)) != is) ListView_SetItemState(players, row, is, LVIS_SELECTED);
    }
    seats = std::move(all);
    std::vector<match::Ban> b = on ? server.bans() : std::vector<match::Ban>{};
    std::reverse(b.begin(), b.end());
    count(bansList, static_cast<int>(b.size()));
    for (std::size_t k = 0; k < b.size(); ++k) {
        const int row = static_cast<int>(k);
        cell(bansList, row, 0, b[k].by == match::By::Ip ? L"Address" : b[k].by == match::By::Id ? L"ID" : L"Name"), cell(bansList, row, 1, wide(b[k].what)), cell(bansList, row, 2, wide(b[k].name));
        cell(bansList, row, 3, when(b[k].made, L"%d.%m.%Y %H:%M")), cell(bansList, row, 4, b[k].until ? when(b[k].until, L"%d.%m.%Y %H:%M") : L"for good");
    }
    bans = std::move(b);
    filling = false;
    if (on) {
        std::wstring add;
        for (const match::Line& l : server.lines(lineSeen)) lineSeen = l.n, add += when(l.at, L"%H:%M:%S   ") + wide(l.text) + L"\r\n";
        if (!add.empty()) {
            int n = GetWindowTextLengthW(book);
            if (n > 400000) SendMessageW(book, EM_SETSEL, 0, n / 2), SendMessageW(book, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(L"")), n = GetWindowTextLengthW(book);
            SendMessageW(book, EM_SETSEL, static_cast<WPARAM>(n), n), SendMessageW(book, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(add.c_str())), SendMessageW(book, WM_VSCROLL, SB_BOTTOM, 0);
        }
    }
    // the strip at the top
    std::wstring s, a;
    if (!built) s = L"The graveyard is laid out: " + std::to_wstring(static_cast<int>(world->ready() * 100.0f)) + L" %";
    else if (!on) s = L"Stopped";
    else s = (headsetsNow ? L"VR players only:  " : L"") + std::to_wstring(people) + (people == 1 ? L" person, " : L" people, ") + std::to_wstring(bots.many()) + L" computer pilots      up " + longFor(now - startedAt);
    if (on) {
        a = L"Players join:";
        for (const std::string& o : net::ownAddresses()) a += L"  " + wide(o) + L":" + std::to_wstring(portNow);
        switch (router.is()) {
            case net::Router::Is::Off: break;
            case net::Router::Is::Asking: a += L"      asking the router ..."; break;
            case net::Router::Is::Open: a += L"      from the Internet  " + wide(router.outside()) + L":" + std::to_wstring(portNow); break;
            case net::Router::Is::Refused: a += L"      the router did not open the port: forward UDP " + std::to_wstring(portNow) + L" by hand"; break;
        }
    } else a = L"Version " + wide(match::version()) + L".  Players need the same one.";
    if (s != status || a != addresses) { status = s, addresses = a; RECT r{0, 0, d(1100), d(76)}; InvalidateRect(window, &r, FALSE); }
    SetWindowTextW(go, on || wanted ? L"STOP" : L"START"), EnableWindow(anew, on);
}

void apply() {
    fromRows(), toRows();
    const bool kept = save(file);
    if (server.running()) {
        match::Rules r = rulesOf();
        server.rules(r), bots.skill(set.skill), bots.talks(set.quips), bots.limits(set.turnMost, set.forceMost);
        if (set.password != passwordNow) { passwordNow = set.password; bots.open(world->air(), server, static_cast<std::uint16_t>(portNow), set.password, set.skill, headsetsNow, set.turnMost, set.forceMost); }   // (they come anew, with the new one)
    }
    rulesNote = !kept ? L"They could not be written beside the program" : server.running() ? (set.headsets != headsetsNow ? L"Kept, and in use. \"VR players only\" counts when the server is stopped and started" : set.port != portNow ? L"Kept, and in use. The port counts at the next start" : L"Kept, and in use at once") : L"Kept";
    SetWindowTextW(note_, rulesNote.c_str());
}
void sends() {
    const std::string s = net::tidy(narrow(textOf(sayLine)), match::kLineMost);
    if (!s.empty() && server.running()) server.say(s), SetWindowTextW(sayLine, L"");
}
LRESULT CALLBACK sayProc(HWND w, UINT m, WPARAM a, LPARAM b, UINT_PTR, DWORD_PTR) {
    if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS | DefSubclassProc(w, m, a, b);
    if (m == WM_CHAR && a == VK_RETURN) { sends(); return 0; }
    if (m == WM_KEYDOWN && a == VK_TAB) { SetFocus(GetNextDlgTabItem(window, w, GetKeyState(VK_SHIFT) < 0)); return 0; }
    if (m == WM_CHAR && a == VK_TAB) return 0;
    return DefSubclassProc(w, m, a, b);
}

void build() {
    LOGFONTW f{};
    f.lfHeight = -d(15), f.lfWeight = FW_NORMAL, f.lfQuality = CLEARTYPE_QUALITY, f.lfCharSet = DEFAULT_CHARSET, std::wcscpy(f.lfFaceName, L"Segoe UI");
    font = CreateFontIndirectW(&f), f.lfWeight = FW_SEMIBOLD, strong = CreateFontIndirectW(&f), f.lfHeight = -d(24), big = CreateFontIndirectW(&f), f.lfHeight = -d(14), f.lfWeight = FW_NORMAL, std::wcscpy(f.lfFaceName, L"Consolas"), mono = CreateFontIndirectW(&f);
    anew = make(-1, WC_BUTTONW, L"New match", WS_TABSTOP, 836, 20, 110, 36, kAnew), go = make(-1, WC_BUTTONW, L"START", WS_TABSTOP, 956, 20, 124, 36, kGo, 0, strong);
    tabs = make(-1, WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS, 12, 86, 1076, 602, kTabs);
    const wchar_t* const names[] = {L"  Players  ", L"  Bans  ", L"  Chat and log  ", L"  Settings  "};
    for (int k = 0; k < kPages; ++k) { TCITEMW i{}; i.mask = TCIF_TEXT, i.pszText = const_cast<wchar_t*>(names[k]), TabCtrl_InsertItem(tabs, k, &i); }
    constexpr DWORD kList = LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP;
    players = make(Players, WC_LISTVIEWW, L"", kList, 26, 126, 1048, 490, kPlayers, WS_EX_CLIENTEDGE);
    ListView_SetExtendedListViewStyle(players, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES | LVS_EX_GRIDLINES);
    const std::pair<const wchar_t*, int> heads[] = {{L"Mute", 48}, {L"Player", 190}, {L"ID", 135}, {L"Address", 125}, {L"Kills", 54}, {L"Lost", 54}, {L"Delay, ms", 78}, {L"Kicked", 62}, {L"Odd", 52}, {L"Here for", 78}, {L"", 120}};
    for (int k = 0; k < static_cast<int>(std::size(heads)); ++k) column(players, k, heads[k].first, heads[k].second, k >= 4 && k <= 9);
    make(Players, WC_BUTTONW, L"Kick", WS_TABSTOP, 26, 630, 110, 36, kKick), make(Players, WC_BUTTONW, L"Ban ...", WS_TABSTOP, 146, 630, 110, 36, kBan), make(Players, WC_BUTTONW, L"Copy ID", WS_TABSTOP, 266, 630, 110, 36, kCopy);
    make(Players, WC_STATICW, L"Odd: so often their game said what an honest one does not", SS_LEFT, 396, 640, 446, 22);
    make(Players, WC_BUTTONW, L"Pilot +", WS_TABSTOP, 854, 630, 105, 36, kMoreBots), make(Players, WC_BUTTONW, L"Pilot \x2212", WS_TABSTOP, 969, 630, 105, 36, kLessBots);
    bansList = make(Bans, WC_LISTVIEWW, L"", kList, 26, 126, 1048, 490, kBans, WS_EX_CLIENTEDGE);
    ListView_SetExtendedListViewStyle(bansList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    column(bansList, 0, L"By", 90), column(bansList, 1, L"Whom", 330), column(bansList, 2, L"Name then", 210), column(bansList, 3, L"Since", 170), column(bansList, 4, L"Until", 170);
    make(Bans, WC_BUTTONW, L"Lift", WS_TABSTOP, 26, 630, 110, 36, kLift);
    make(Bans, WC_STATICW, L"Ban somebody by", 0, 190, 640, 120, 22);
    by = drop(Bans, 316, 634, 110, kBy, {L"Address", L"ID", L"Name"}, 0), whom = make(Bans, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, 436, 634, 330, 27, kWhom, WS_EX_CLIENTEDGE), howLong = drop(Bans, 776, 634, 130, kLong, {kLongs[0], kLongs[1], kLongs[2], kLongs[3]}, 3);
    make(Bans, WC_BUTTONW, L"BAN!", WS_TABSTOP, 924, 630, 150, 36, kBar, 0, strong);
    book = make(Book, WC_EDITW, L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, 26, 126, 1048, 490, kBook, WS_EX_CLIENTEDGE, mono);
    SendMessageW(book, EM_SETLIMITTEXT, 0, 0);
    sayLine = make(Book, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, 26, 634, 908, 28, kSay, WS_EX_CLIENTEDGE), SetWindowSubclass(sayLine, sayProc, 1, 0), SendMessageW(sayLine, EM_SETLIMITTEXT, match::kLineMost, 0);
    SendMessageW(sayLine, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Write to everybody as the server"));
    make(Book, WC_BUTTONW, L"Send", WS_TABSTOP, 944, 630, 130, 36, kSend);
    int k = 0;
    for (Row& r : rows) {
        const int col = k / 13, x = 44 + col * 520, y = 136 + (k % 13) * 36, id = kFirstRow + k;
        ++k;
        if (r.is == Row::Tick) { r.edit = make(Rules_, WC_BUTTONW, r.label, BS_AUTOCHECKBOX | WS_TABSTOP, x, y, 460, 26, id); continue; }
        make(Rules_, WC_STATICW, r.label, 0, x, y + 4, 250, 22);
        const bool text = r.is == Row::Text || r.is == Row::Secret;
        if (r.is == Row::Choice) { r.edit = drop(Rules_, x + 256, y, 120, id, {}, 0); std::wstring s = r.after; for (std::size_t e; !s.empty(); s.erase(0, e == std::wstring::npos ? e : e + 1)) e = s.find(L'|'), ComboBox_AddString(r.edit, s.substr(0, e).c_str()); continue; }
        r.edit = make(Rules_, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP | (text ? 0 : ES_NUMBER) | (r.is == Row::Secret ? ES_PASSWORD : 0), x + 256, y, r.is == Row::Text ? 224 : r.is == Row::Secret ? 90 : 70, 27, id, WS_EX_CLIENTEDGE);
        SendMessageW(r.edit, EM_SETLIMITTEXT, text ? static_cast<WPARAM>(r.high) : 5, 0);
        if (r.is != Row::Text) make(Rules_, WC_STATICW, r.after, 0, x + (r.is == Row::Secret ? 354 : 334), y + 4, 160, 22);
    }
    make(Rules_, WC_BUTTONW, L"Keep and use", WS_TABSTOP, 44, 630, 150, 36, kSave, 0, strong), note_ = make(Rules_, WC_STATICW, L"", 0, 210, 640, 600, 22);
    toRows();
}

LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
        case WM_TIMER: refresh(); return 0;
        case WM_ERASEBKGND: {
            RECT r;
            GetClientRect(w, &r), r.top = d(76), FillRect(reinterpret_cast<HDC>(a), &r, GetSysColorBrush(COLOR_BTNFACE));
            r = {d(16), d(116), d(1082), d(684)}, FillRect(reinterpret_cast<HDC>(a), &r, GetSysColorBrush(COLOR_WINDOW));   // (the tab's page, which shows under the tick boxes)
            return 1;
        }
        case WM_PAINT: case WM_PRINTCLIENT: {
            PAINTSTRUCT p;
            HDC to = m == WM_PAINT ? BeginPaint(w, &p) : reinterpret_cast<HDC>(a);
            RECT r;
            GetClientRect(w, &r), r.bottom = d(76);
            HDC dc = CreateCompatibleDC(to);
            HBITMAP map = CreateCompatibleBitmap(to, r.right, r.bottom);
            HGDIOBJ old = SelectObject(dc, map);
            HBRUSH dark = CreateSolidBrush(kDark), brass = CreateSolidBrush(kBrass);
            FillRect(dc, &r, dark);
            RECT line{0, r.bottom - d(2), r.right, r.bottom};
            FillRect(dc, &line, brass), DeleteObject(dark), DeleteObject(brass), SetBkMode(dc, TRANSPARENT);
            SelectObject(dc, big), SetTextColor(dc, kIvory);
            const std::wstring name = wide(set.name.empty() ? std::string("The Graveyard") : set.name);
            TextOutW(dc, d(22), d(8), name.c_str(), static_cast<int>(name.size()));
            SIZE size;
            GetTextExtentPoint32W(dc, name.c_str(), static_cast<int>(name.size()), &size);
            SelectObject(dc, strong), SetTextColor(dc, server.running() ? kTeal : kBrass), TextOutW(dc, d(22) + size.cx + d(20), d(17), status.c_str(), static_cast<int>(status.size()));
            RECT in{d(22), d(44), d(820), d(68)};
            SelectObject(dc, font), SetTextColor(dc, RGB(168, 160, 138)), DrawTextW(dc, addresses.c_str(), static_cast<int>(addresses.size()), &in, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            BitBlt(to, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY), SelectObject(dc, old), DeleteObject(map), DeleteDC(dc);
            if (m == WM_PAINT) EndPaint(w, &p);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            if (reinterpret_cast<HWND>(b) == book) { SetBkColor(reinterpret_cast<HDC>(a), GetSysColor(COLOR_WINDOW)); return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW)); }
            SetBkColor(reinterpret_cast<HDC>(a), GetSysColor(COLOR_WINDOW));   // (the tab's page is white)
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
        case WM_NOTIFY: {
            const NMHDR& n = *reinterpret_cast<NMHDR*>(b);
            if (n.idFrom == kTabs && n.code == TCN_SELCHANGE) show(TabCtrl_GetCurSel(tabs));
            if (n.idFrom == kPlayers && n.code == LVN_ITEMCHANGED && !filling) {
                const NMLISTVIEW& l = *reinterpret_cast<NMLISTVIEW*>(b);
                if ((l.uChanged & LVIF_STATE) && ((l.uNewState ^ l.uOldState) & LVIS_STATEIMAGEMASK) && (l.uOldState & LVIS_STATEIMAGEMASK) && l.iItem >= 0 && l.iItem < static_cast<int>(seats.size())) {
                    match::Seat& s = seats[static_cast<std::size_t>(l.iItem)];
                    if (!s.bot) s.muted = ListView_GetCheckState(players, l.iItem) != 0, server.mute(s.own, s.muted);
                }
            }
            if (n.idFrom == kPlayers && n.code == NM_DBLCLK) if (const match::Seat* s = chosen(); s && !s->bot) { const match::Seat is = *s; askToBan(is); }
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(a)) {
                case kGo:
                    if (server.running() || wanted) {
                        const bool some = std::any_of(seats.begin(), seats.end(), [](const auto& s) { return !s.bot; });
                        if (!some || ask(L"People are playing here. Stop the server?", MB_ICONQUESTION | MB_YESNO) == IDYES) end();
                    } else begin();
                    refresh();
                    break;
                case kAnew: server.anew(); break;
                case kKick: if (const match::Seat* s = chosen()) server.kick(s->own); break;
                case kBan: if (const match::Seat* s = chosen(); s && !s->bot) { const match::Seat is = *s; askToBan(is); } break;
                case kCopy:
                    if (const match::Seat* s = chosen(); s && !s->bot && OpenClipboard(w)) {
                        const std::wstring t = wide(s->id);
                        if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (t.size() + 1) * 2)) { std::copy_n(t.c_str(), t.size() + 1, static_cast<wchar_t*>(GlobalLock(g))), GlobalUnlock(g), EmptyClipboard(); if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g); }
                        CloseClipboard();
                    }
                    break;
                case kMoreBots: case kLessBots:
                    set.bots = std::clamp(set.bots + (LOWORD(a) == kMoreBots ? 1 : -1), 0, match::kPlayers - 1), save(file);
                    for (Row& r : rows) if (r.at == &set.bots) SetWindowTextW(r.edit, std::to_wstring(set.bots).c_str());
                    break;
                case kLift: if (const int k = ListView_GetNextItem(bansList, -1, LVNI_SELECTED); k >= 0 && k < static_cast<int>(bans.size())) server.lift(bans[static_cast<std::size_t>(k)]); break;
                case kBar: {
                    match::Ban n;
                    n.by = static_cast<match::By>(std::max(ComboBox_GetCurSel(by), 0)), n.what = net::tidy(narrow(textOf(whom)), 64);
                    net::Id id;
                    if (!server.running()) { ask(L"The server does not run yet.", MB_ICONINFORMATION | MB_OK); break; }
                    if (n.by == match::By::Id) { if (!net::idFrom(n.what, id)) { ask(L"An ID has 32 digits, 0 to 9 and A to F. \"Copy ID\" on the players' page has it whole.", MB_ICONINFORMATION | MB_OK); break; } n.what = net::textOf(id); }
                    if (n.by == match::By::Ip) { IN_ADDR ip; if (inet_pton(AF_INET, n.what.c_str(), &ip) != 1) { ask(L"An address is written like 203.0.113.7", MB_ICONINFORMATION | MB_OK); break; } }
                    if (n.what.empty()) break;
                    if (n.by == match::By::Name) n.name = n.what;
                    if (const std::int64_t s = kSeconds[std::max(ComboBox_GetCurSel(howLong), 0)]) n.until = static_cast<std::int64_t>(std::time(nullptr)) + s;
                    server.ban(n), SetWindowTextW(whom, L"");
                    break;
                }
                case kSend: sends(); break;
                case kSave: apply(); break;
            }
            return 0;
        case WM_CLOSE:
            if (server.running() && std::any_of(seats.begin(), seats.end(), [](const auto& s) { return !s.bot; }) && ask(L"People are playing here. Stop the server?", MB_ICONQUESTION | MB_YESNO) != IDYES) return 0;
            end(), DestroyWindow(w);
            return 0;
        case WM_ENDSESSION: if (a) end(); return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, a, b);
}

// (development) what a window shows, into a file, wherever it stands
void picture(HWND w, const std::wstring& to) {
    RECT r;
    GetWindowRect(w, &r);
    const int ww = r.right - r.left, hh = r.bottom - r.top;
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO i{};
    i.bmiHeader.biSize = sizeof i.bmiHeader, i.bmiHeader.biWidth = ww, i.bmiHeader.biHeight = hh, i.bmiHeader.biPlanes = 1, i.bmiHeader.biBitCount = 32;
    void* px = nullptr;
    HBITMAP map = CreateDIBSection(dc, &i, DIB_RGB_COLORS, &px, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, map);
    PrintWindow(w, dc, 0), GdiFlush();
    BITMAPFILEHEADER h{};
    h.bfType = 0x4D42, h.bfOffBits = sizeof h + sizeof i.bmiHeader, h.bfSize = h.bfOffBits + static_cast<DWORD>(ww * hh * 4);
    std::ofstream out(std::filesystem::path(to), std::ios::binary);
    out.write(reinterpret_cast<const char*>(&h), sizeof h), out.write(reinterpret_cast<const char*>(&i.bmiHeader), sizeof i.bmiHeader), out.write(static_cast<const char*>(px), static_cast<std::streamsize>(ww) * hh * 4);
    SelectObject(dc, old), DeleteObject(map), DeleteDC(dc), ReleaseDC(nullptr, screen);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE h, HINSTANCE, PWSTR, int) {
    here = h;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    wchar_t me[MAX_PATH * 4];
    GetModuleFileNameW(nullptr, me, MAX_PATH * 4);
    file = std::filesystem::path(me).parent_path() / L"server.txt";
    bool start = false, other = false;
    std::wstring look;                             // (development) pictures of every page after so many seconds, then the end
    double after = 0.0;
    for (int k = 1; k < argc; ++k) {
        const std::wstring s = argv[k];
        if (s == L"--start") start = true;
        else if (s == L"--no-router") noRouter = true;
        else if (s == L"--hidden") hidden = true;
        else if (s == L"--settings" && k + 1 < argc) file = std::filesystem::absolute(argv[++k]), other = true;
        else if (s == L"--look" && k + 2 < argc) look = argv[k + 1], after = std::wcstod(argv[k + 2], nullptr), k += 2;
    }
    const std::wstring stem = file.stem().wstring();
    bansFile = file.parent_path() / (other ? stem + L"-bans.txt" : L"bans.txt"), logFile = file.parent_path() / (stem + L".log");
    load(file);
    wanted = start || set.start;

    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    timeBeginPeriod(1);                            // (the pilots fly sixty steps a second)
    INITCOMMONCONTROLSEX c{sizeof c, ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&c);
    { HDC dc = GetDC(nullptr); dpi = GetDeviceCaps(dc, LOGPIXELSX), ReleaseDC(nullptr, dc); }

    WNDCLASSEXW w{};
    w.cbSize = sizeof w, w.lpfnWndProc = proc, w.hInstance = h, w.lpszClassName = L"GraveyardServer", w.hCursor = LoadCursorW(nullptr, IDC_ARROW), w.hIcon = LoadIconW(h, MAKEINTRESOURCEW(1)), w.hIconSm = w.hIcon;
    RegisterClassExW(&w);
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT r{0, 0, d(1100), d(700)};
    AdjustWindowRect(&r, style, FALSE);
    window = CreateWindowExW(hidden ? WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW : 0, L"GraveyardServer", L"The Graveyard \x2013 Server", style, hidden ? -4000 : CW_USEDEFAULT, hidden ? 0 : CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr, h, nullptr);
    if (!window) return 1;
    world = new graveyard::World;
    build();
    std::thread([] {
        world->prepare(true);
        net::random(&land, sizeof land);
        world->landIs(land);
        built = true;
    }).detach();
    refresh(), ShowWindow(window, hidden ? SW_SHOWNOACTIVATE : SW_SHOW), SetTimer(window, 1, 250, nullptr);
    const double from = clockNow();
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;) {
        if (!look.empty() && clockNow() - from > after) {
            for (int k = 0; k < kPages; ++k) TabCtrl_SetCurSel(tabs, k), show(k), UpdateWindow(window), picture(window, look + L"." + std::to_wstring(k) + L".bmp");
            askOpen(L"somebody"), UpdateWindow(asked.w), picture(asked.w, look + L".4.bmp"), DestroyWindow(asked.w), look.clear(), PostMessageW(window, WM_CLOSE, 0, 0);
        }
        if (!IsDialogMessageW(window, &m)) TranslateMessage(&m), DispatchMessageW(&m);
    }
    timeEndPeriod(1);
    TerminateProcess(GetCurrentProcess(), 0);      // (all is written and closed; the world has nothing to say to a graphics card)
    return 0;
}
