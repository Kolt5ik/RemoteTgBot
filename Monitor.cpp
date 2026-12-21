#define NOMINMAX
#define UNICODE
#include <windows.h>
#include <wincred.h>
#include <winhttp.h>
#include <shellapi.h>
#include <psapi.h>
#include <winrt/Windows.Data.Json.h>
#include <iostream>
#include <string>
#include <thread>
#include <cassert>
#include <regex>
#include <ctime>
#include <atomic>
#include <functional>
#include <fcntl.h>
#include <conio.h>
#include <io.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <gdiplus.h>
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")

using namespace winrt::Windows::Data::Json;
using std::wstring;
using std::to_wstring;
constexpr wchar_t target[] = L"RemoteTgBot";
constexpr wchar_t prefsKey[] = L"Software\\RemoteTgBot";
struct Visibility {
    bool gpt = true;
    bool claude = true;
    bool rolimons = true;
};

Visibility visibility() {
    DWORD hidden = 0, size = sizeof hidden;
    if (RegGetValueW(HKEY_CURRENT_USER, prefsKey, L"HiddenButtons", RRF_RT_REG_DWORD,
                     nullptr, &hidden, &size) != ERROR_SUCCESS) return {};
    return {!(hidden & 1), !(hidden & 2), !(hidden & 4)};
}

bool saveVisibility(Visibility prefs) {
    DWORD hidden = (prefs.gpt ? 0 : 1) | (prefs.claude ? 0 : 2) | (prefs.rolimons ? 0 : 4);
    return RegSetKeyValueW(HKEY_CURRENT_USER, prefsKey, L"HiddenButtons", REG_DWORD,
                           &hidden, sizeof hidden) == ERROR_SUCCESS;
}

ULONGLONG playerId() {
    ULONGLONG id = 0;
    DWORD size = sizeof id;
    return RegGetValueW(HKEY_CURRENT_USER, prefsKey, L"RobloxId", RRF_RT_REG_QWORD,
                        nullptr, &id, &size) == ERROR_SUCCESS ? id : 0;
}

wstring mainMenu(Visibility prefs = visibility()) {
    wstring rows = LR"({"inline_keyboard":[
 [{"text":"📊 Статус ПК","callback_data":"status"},{"text":"❔ Помощь","callback_data":"help"}],
 [{"text":"📸 Скриншот экрана","callback_data":"shot"}],
 [{"text":"🖥 Экран и приложения ↗","url":"https://remotedesktop.google.com/access/"}],)";
    if (prefs.gpt) rows += LR"([{"text":"⚪ ChatGPT","callback_data":"chatgpt"}],)";
    if (prefs.claude) rows += LR"([{"text":"🟠 Claude Code","callback_data":"claude"}],)";
    if (prefs.rolimons) rows += playerId() ? LR"([{"text":"💎 Rolimon’s","callback_data":"rolimons"}],)"
                                        : LR"([{"text":"💎 Подключить Rolimon’s","callback_data":"rolimons"}],)";
    return rows + LR"([{"text":"⚙️ Настройки","callback_data":"settings"}],
 [{"text":"⏻ Выключить ПК","style":"danger","callback_data":"power"}]]})";
}

wstring settingsMenu(Visibility prefs) {
    wstring rows = LR"({"inline_keyboard":[)";
    rows += prefs.gpt ? LR"([{"text":"✅ ChatGPT · показана","callback_data":"hide_gpt"}],)"
                      : LR"([{"text":"❌ ChatGPT · скрыта","callback_data":"show_gpt"}],)";
    rows += prefs.claude ? LR"([{"text":"✅ Claude Code · показана","callback_data":"hide_claude"}],)"
                         : LR"([{"text":"❌ Claude Code · скрыта","callback_data":"show_claude"}],)";
    rows += prefs.rolimons ? LR"([{"text":"✅ Rolimon’s · показана","callback_data":"hide_roli"}],)"
                           : LR"([{"text":"❌ Rolimon’s · скрыта","callback_data":"show_roli"}],)";
    return rows + LR"([{"text":"‹ Главное меню","callback_data":"status"}]]})";
}
constexpr wchar_t claudeMenu[] = LR"({"inline_keyboard":[
 [{"text":"🔄 Обновить","callback_data":"claude"},{"text":"‹ Назад","callback_data":"status"}],
 [{"text":"Лимиты на Claude.ai ↗","url":"https://claude.ai/settings/usage"}]]})";

struct ShutdownRequest {
    long long message = 0;
    ULONGLONG expires = 0;
    wstring code;
    wstring begin(long long id, ULONGLONG now) {
        GUID guid;
        winrt::check_hresult(CoCreateGuid(&guid));
        message = id;
        expires = now + 30000;
        code = L"off:" + wstring(winrt::to_hstring(winrt::guid(guid)));
        return code;
    }
    bool consume(long long id, const wstring& action, ULONGLONG now) {
        if (code.empty() || message != id || code != action || now >= expires) return false;
        code.clear();
        return true;
    }
};

bool shutdownPC() {
    wchar_t dir[MAX_PATH];
    auto len = GetSystemDirectoryW(dir, MAX_PATH);
    if (!len || len >= MAX_PATH) return false;
    auto path = wstring(dir) + L"\\shutdown.exe";
    wchar_t args[] = L"shutdown.exe /s /t 0";
    STARTUPINFOW info{};
    info.cb = sizeof info;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(path.c_str(), args, nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &info, &process)) return false;
    CloseHandle(process.hThread);
    DWORD result = 1;
    WaitForSingleObject(process.hProcess, 5000);
    GetExitCodeProcess(process.hProcess, &result);
    CloseHandle(process.hProcess);
    return result == 0;
}

long long parseOwner(const wstring& value) {
    if (value.empty() || value.size() > 16 || value.find_first_not_of(L"0123456789") != wstring::npos)
        return 0;
    auto id = std::stoll(value);
    return id < (1LL << 52) ? id : 0;
}

long long loadOwner(wstring* key = nullptr) {
    PCREDENTIALW cred;
    if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &cred)) return 0;
    auto owner = cred->UserName ? parseOwner(cred->UserName) : 0;
    if (owner && key && cred->CredentialBlobSize)
        key->assign(reinterpret_cast<wchar_t*>(cred->CredentialBlob), cred->CredentialBlobSize / sizeof(wchar_t));
    CredFree(cred);
    return owner;
}

bool allowed(JsonObject event, JsonObject message, long long owner) {
    auto chat = message.GetNamedObject(L"chat");
    return owner > 0 && chat.GetNamedString(L"type") == L"private"
        && chat.GetNamedNumber(L"id") == owner
        && event.GetNamedObject(L"from").GetNamedNumber(L"id") == owner;
}

struct Times {
    FILETIME idle{}, kernel{}, user{};
    Times() { winrt::check_bool(GetSystemTimes(&idle, &kernel, &user)); }
    static double ticks(FILETIME t) { return t.dwHighDateTime * 4294967296.0 + t.dwLowDateTime; }
    double total() const { return ticks(kernel) + ticks(user); }
};

wstring gpuTemperature(HMODULE nvml) {
    if (!nvml) return L"нет данных";
    using Lifecycle = int (*)();
    using Device = int (*)(unsigned, void**);
    using Temperature = int (*)(void*, int, unsigned*);
    auto init = reinterpret_cast<Lifecycle>(GetProcAddress(nvml, "nvmlInit_v2"));
    auto shutdown = reinterpret_cast<Lifecycle>(GetProcAddress(nvml, "nvmlShutdown"));
    auto device = reinterpret_cast<Device>(GetProcAddress(nvml, "nvmlDeviceGetHandleByIndex_v2"));
    auto temperature = reinterpret_cast<Temperature>(GetProcAddress(nvml, "nvmlDeviceGetTemperature"));
    if (!init || !shutdown || !device || !temperature || init() != 0) return L"нет данных";
    void* gpu = nullptr;
    unsigned degrees = 0;
    constexpr int gpuSensor = 0; // NVML_TEMPERATURE_GPU
    bool ok = device(0, &gpu) == 0 && temperature(gpu, gpuSensor, &degrees) == 0;
    shutdown();
    return ok ? to_wstring(degrees) + L" °C" : L"нет данных";
}

wstring status() {
    Times before;
    Sleep(400);
    Times after;
    double cpu = 100 * (1 - (Times::ticks(after.idle) - Times::ticks(before.idle))
                              / std::max(1.0, after.total() - before.total()));
    MEMORYSTATUSEX ram{};
    ram.dwLength = sizeof ram;
    winrt::check_bool(GlobalMemoryStatusEx(&ram));
    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t text[200];
    swprintf_s(text, L"🟢 ПК на связи · %02u:%02u:%02u\n\n⚙️ Процессор: %.0f%%\n💾 ОЗУ: %.1f из %.1f ГБ",
        now.wHour, now.wMinute, now.wSecond, cpu,
        (ram.ullTotalPhys - ram.ullAvailPhys)/1073741824., ram.ullTotalPhys/1073741824.);
    auto nvml = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto temperature = gpuTemperature(nvml);
    if (nvml) FreeLibrary(nvml);
    return wstring(text) + L"\n🌡️ Температура видеокарты: " + temperature;
}

struct Internet {
    HINTERNET h;
    explicit Internet(HINTERNET value) : h(value) { winrt::check_bool(h != nullptr); }
    ~Internet() { WinHttpCloseHandle(h); }
    Internet(const Internet&) = delete;
};

struct JsonServer {
    Internet session{WinHttpOpen(L"PersonalMonitor/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 nullptr, nullptr, 0)};
    Internet connection;
    explicit JsonServer(const wchar_t* host, int timeout = 7000):
        connection(WinHttpConnect(session.h, host, 443, 0)) {
        WinHttpSetTimeouts(session.h, 7000, 7000, 7000, timeout);
    }
    JsonObject requestJson(const wstring& path, std::string data = {},
                           const wchar_t* header = L"Content-Type: application/json\r\n") {
        Internet request(WinHttpOpenRequest(connection.h, data.empty() ? L"GET" : L"POST", path.c_str(), nullptr,
                                            nullptr, nullptr, WINHTTP_FLAG_SECURE));
        DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        winrt::check_bool(WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY,
                                         &redirects, sizeof redirects));
        DWORD size = static_cast<DWORD>(data.size());
        winrt::check_bool(WinHttpSendRequest(request.h, header,
            DWORD(-1), data.data(), size, size, 0));
        winrt::check_bool(WinHttpReceiveResponse(request.h, nullptr));
        std::string response;
        char buffer[8192];
        DWORD received;
        do {
            winrt::check_bool(WinHttpReadData(request.h, buffer, sizeof buffer, &received));
            response.append(buffer, received);
            if (response.size() > 4000000) throw std::runtime_error("response size");
        } while (received);
        return JsonObject::Parse(winrt::to_hstring(response));
    }
};

struct Telegram {
    wstring token;
    JsonServer server{L"api.telegram.org", 45000};
    explicit Telegram(wstring key): token(key) {}
    JsonObject call(wstring method, wstring body = L"{}") {
        return post(method, L"Content-Type: application/json\r\n", winrt::to_string(body));
    }
    JsonObject post(wstring method, const wchar_t* header, std::string data) {
        auto json = server.requestJson(L"/bot" + token + L"/" + method, std::move(data), header);
        if (!json.GetNamedBoolean(L"ok")) throw int(json.GetNamedNumber(L"error_code"));
        return json;
    }
    JsonArray updates(long long offset) {
        return call(L"getUpdates", L"{\"offset\":" + to_wstring(offset) +
            LR"(,"limit":10,"timeout":30,"allowed_updates":["message","callback_query"]})")
            .GetNamedArray(L"result");
    }
};

wstring robloxName(const wstring& input) {
    static const std::wregex pattern(L"\\s*@?([A-Za-z0-9_]{1,20})\\s*");
    std::wsmatch match;
    return std::regex_match(input, match, pattern) ? match[1].str() : wstring{};
}

ULONGLONG findPlayer(const wstring& name) {
    auto body = LR"({"usernames":[")" + name + LR"("],"excludeBannedUsers":false})";
    auto result = JsonServer(L"users.roblox.com").requestJson(L"/v1/usernames/users", winrt::to_string(body));
    auto users = result.GetNamedArray(L"data");
    return users.Size() ? static_cast<ULONGLONG>(users.GetObjectAt(0).GetNamedNumber(L"id")) : 0;
}

wstring playerText(JsonObject player) {
    if (!player.GetNamedBoolean(L"success", false))
        return L"Rolimon’s пока не вернул данные игрока. Открой профиль и попробуй обновить позже.";
    wstring text = L"💎 Rolimon’s · @" + wstring(player.GetNamedString(L"name")) + L"\n\n";
    if (player.GetNamedBoolean(L"privacy_enabled", false)) return text + L"Инвентарь скрыт. Актуальные Value и RAP недоступны.";
    if (player.GetNamedBoolean(L"terminated", false)) return text + L"Аккаунт заблокирован.";
    auto amount = [&](const wchar_t* field) -> wstring {
        if (!player.HasKey(field) || player.GetNamedValue(field).ValueType() != JsonValueType::Number)
            return L"нет данных";
        auto n = player.GetNamedNumber(field);
        if (n < 0 || n > 9007199254740991.) return L"нет данных";
        auto digits = to_wstring(static_cast<ULONGLONG>(n));
        for (size_t i = digits.size(); i > 3; i -= 3) digits.insert(i-3, L" ");
        return digits;
    };
    text += L"💰 Value: " + amount(L"value") + L"\n📈 RAP: " + amount(L"rap");
    if (!player.HasKey(L"stats_updated") || player.GetNamedValue(L"stats_updated").ValueType() != JsonValueType::Number)
        return text;
    auto updated = time_t(player.GetNamedNumber(L"stats_updated"));
    tm local{};
    wchar_t date[40]{};
    if (updated > 0 && !localtime_s(&local, &updated) && wcsftime(date, 40, L"%d.%m.%Y в %H:%M", &local))
        text += L"\n\nДанные Rolimon’s на " + wstring(date);
    return text;
}

wstring playerMenu(ULONGLONG id) {
    return LR"({"inline_keyboard":[[{"text":"🔄 Обновить","callback_data":"rolimons"},{"text":"✏️ Сменить ник","callback_data":"roli_name"}],[{"text":"Профиль на Rolimon’s ↗","url":"https://www.rolimons.com/player/)"
        + to_wstring(id) + LR"("}],[{"text":"‹ Главное меню","callback_data":"status"}]]})";
}

wstring fetchPlayer(ULONGLONG id) {
    auto player = JsonServer(L"api.rolimons.com").requestJson(L"/players/v1/playerinfo/" + to_wstring(id));
    return playerText(player);
}

wstring parseToken(const wchar_t* input) {
    static const std::wregex pattern(L"\\s*([0-9]{1,20}:[A-Za-z0-9_-]{20,100})\\s*");
    std::wcmatch match;
    return std::regex_match(input, match, pattern) ? match[1].str() : wstring{};
}

wstring readToken() {
    DWORD mode;
    winrt::check_bool(GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode));
    std::wcout << L"Вставить токен от @BotFather: Ctrl+V или правый клик, затем Enter.\n"
                  L"Esc — отменить настройку.\nТокен: " << std::flush;
    wstring input;
    while (true) {
        int ch = _getwch();
        if (ch == WEOF || ch == 3 || ch == 27) ExitProcess(2);
        if (ch == 0 || ch == 224) { _getwch(); continue; }
        if (ch == 13) {
            auto key = parseToken(input.c_str());
            SecureZeroMemory(input.data(), input.size() * sizeof(wchar_t));
            input.clear();
            std::wcout << std::endl;
            if (!key.empty()) return key;
            std::wcout << L"Нужен токен целиком. Повтори ввод.\nТокен: " << std::flush;
        } else if (ch == 22) {
            std::wcout << L"\nДля вставки нажми правую кнопку мыши.\nТокен: "
                       << wstring(input.size(), L'*') << std::flush;
        } else if (ch == 8 && !input.empty()) {
            input.pop_back();
            std::wcout << L"\b \b" << std::flush;
        } else if (ch >= 32 && input.size() < 255) {
            input += static_cast<wchar_t>(ch);
            std::wcout << L'*' << std::flush;
        }
    }
}

void setup() {
    auto key = readToken();
    std::wcout << L"Символов: " << key.size() << L". Проверяю подключение к Telegram…" << std::endl;
    Telegram api(key);
    auto name = api.call(L"getMe").GetNamedObject(L"result").GetNamedString(L"username");
    GUID id;
    winrt::check_hresult(CoCreateGuid(&id));
    wstring code = L"/start " + wstring(winrt::to_hstring(winrt::guid(id))).substr(1, 36);
    std::wcout << L"\nОткрой https://t.me/" << name.c_str()
               << L" и отправь в личный чат за 5 минут:\n" << code << std::endl;
    long long offset = 0;
    auto deadline = GetTickCount64() + 300000;
    while (GetTickCount64() < deadline) {
        for (auto item : api.updates(offset)) {
            auto update = item.GetObject();
            offset = static_cast<long long>(update.GetNamedNumber(L"update_id")) + 1;
            if (!update.HasKey(L"message")) continue;
            auto msg = update.GetNamedObject(L"message");
            if (msg.GetNamedString(L"text", L"") != code || !msg.HasKey(L"from")) continue;
            auto owner = static_cast<long long>(msg.GetNamedObject(L"from").GetNamedNumber(L"id"));
            if (!allowed(msg, msg, owner)) continue;
            auto user = to_wstring(owner);
            if (GetTickCount64() >= deadline) break;
            std::wcout << L"Привязать Telegram ID " << user
                       << L" к этому ПК? Проверь, что команду отправил ты. Введи YES и нажми Enter: " << std::flush;
            wchar_t answer[16]{};
            DWORD count = 0;
            if (!ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE), answer, 15, &count, nullptr)
                || wstring(answer, count) != L"YES\r\n" || GetTickCount64() >= deadline) {
                std::wcout << L"Привязка отменена." << std::endl;
                ExitProcess(2);
            }
            CREDENTIALW cred{};
            cred.Type = CRED_TYPE_GENERIC;
            cred.TargetName = const_cast<wchar_t*>(target);
            cred.UserName = user.data();
            cred.CredentialBlob = reinterpret_cast<BYTE*>(key.data());
            cred.CredentialBlobSize = DWORD(key.size()*sizeof(wchar_t));
            cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
            winrt::check_bool(CredWriteW(&cred, 0));
            std::wcout << L"Подключён ID " << user << std::endl;
            return;
        }
    }
    std::wcout << L"Время истекло. Запусти Setup.cmd ещё раз." << std::endl;
    ExitProcess(1);
}

bool shotApproved(const wstring& answer) {
    return _wcsicmp(answer.c_str(), L"yes\r\n") == 0 ||
           answer == L"да\r\n" || answer == L"Да\r\n" || answer == L"ДА\r\n";
}

bool askForShot() {
    auto owner = loadOwner();
    if (!owner) return false;
    SetConsoleTitleW(L"RemoteTgBot — разрешение на снимок экрана");
    auto prompt = L"RemoteTgBot: отправить один снимок основного экрана в Telegram аккаунту ID "
        + to_wstring(owner) + L"?\r\nБудут видны открытые сообщения и документы.\r\n"
        L"Для отправки введи ДА или YES и нажми Enter. Иначе запрос отменится через 25 секунд.\r\n> ";
    DWORD count = 0;
    wchar_t answer[32]{};
    return WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), prompt.data(), DWORD(prompt.size()), &count, nullptr)
        && count == prompt.size()
        && ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE), answer, 31, &count, nullptr)
        && shotApproved(wstring(answer, count));
}

bool confirmShot() {
    // Closing this separate console cancels only the request, not the tray process.
    wchar_t exe[MAX_PATH], args[] = L"Monitor.exe --confirm-shot";
    DWORD len = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!len || len >= MAX_PATH) return false;
    STARTUPINFOW info{};
    info.cb = sizeof info;
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(exe, args, nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE,
                        nullptr, nullptr, &info, &child)) return false;
    CloseHandle(child.hThread);
    DWORD result = 0;
    bool done = WaitForSingleObject(child.hProcess, 25000) == WAIT_OBJECT_0;
    if (!done) TerminateProcess(child.hProcess, 1);
    bool approved = done && GetExitCodeProcess(child.hProcess, &result) && result == IDYES;
    CloseHandle(child.hProcess);
    return approved;
}

void requestScreenshot(Telegram& api, long long owner) {
    if (!confirmShot()) {
        api.call(L"sendMessage", L"{\"chat_id\":" + to_wstring(owner) +
            LR"(,"text":"Снимок отменён: нет подтверждения на ПК."})");
        return;
    }
    Sleep(300);
    Gdiplus::GdiplusStartupInput init;
    ULONG_PTR gdip;
    if (Gdiplus::GdiplusStartup(&gdip, &init, nullptr) != Gdiplus::Ok) throw std::runtime_error("GDI+");
    struct Cleanup {
        ULONG_PTR handle;
        ~Cleanup() { Gdiplus::GdiplusShutdown(handle); }
    } cleanup{gdip};
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    Gdiplus::Bitmap image(w, h, PixelFormat24bppRGB);
    {
        Gdiplus::Graphics graphics(&image);
        HDC dest = graphics.GetHDC(), src = GetDC(nullptr);
        bool ok = dest && src && BitBlt(dest, 0, 0, w, h, src, 0, 0, SRCCOPY);
        if (src) ReleaseDC(nullptr, src);
        if (dest) graphics.ReleaseHDC(dest);
        winrt::check_bool(ok);
    }
    winrt::com_ptr<IStream> stream;
    winrt::check_hresult(CreateStreamOnHGlobal(nullptr, TRUE, stream.put()));
    const CLSID jpeg = {0x557cf401,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    if (image.Save(stream.get(), &jpeg) != Gdiplus::Ok) throw std::runtime_error("JPEG");
    STATSTG info{};
    winrt::check_hresult(stream->Stat(&info, STATFLAG_NONAME));
    if (info.cbSize.QuadPart > 10000000) throw std::runtime_error("size");
    std::string data = "--RemoteTgBotForm\r\nContent-Disposition: form-data; name=\"chat_id\"\r\n\r\n"
        + std::to_string(owner) + "\r\n--RemoteTgBotForm\r\nContent-Disposition: form-data; name=\"photo\";"
        " filename=\"screen.jpg\"\r\nContent-Type: image/jpeg\r\n\r\n";
    auto start = data.size();
    data.resize(start + info.cbSize.LowPart);
    winrt::check_hresult(stream->Seek({}, STREAM_SEEK_SET, nullptr));
    ULONG read;
    winrt::check_hresult(stream->Read(data.data()+start, info.cbSize.LowPart, &read));
    if (read != info.cbSize.LowPart) throw std::runtime_error("JPEG read");
    data += "\r\n--RemoteTgBotForm--\r\n";
    api.post(L"sendPhoto", L"Content-Type: multipart/form-data; boundary=RemoteTgBotForm\r\n", std::move(data));
}

JsonObject subObject(JsonObject obj, const wchar_t* field) {
    if (!obj.HasKey(field)) return nullptr;
    auto value = obj.GetNamedValue(field);
    return value.ValueType() == JsonValueType::Object ? value.GetObject() : JsonObject(nullptr);
}

wstring optionalText(JsonObject obj, const wchar_t* field) {
    if (!obj.HasKey(field)) return {};
    auto value = obj.GetNamedValue(field);
    return value.ValueType() == JsonValueType::String ? wstring(value.GetString()) : wstring{};
}

wstring remaining(double used, time_t reset) {
    if (used < 0 || used > 100) return L"нет данных";
    auto line = to_wstring(int(100 - used)) + L"% осталось";
    tm local{};
    wchar_t date[32]{};
    if (reset > time(nullptr) && !localtime_s(&local, &reset)
            && wcsftime(date, 32, L"%d.%m в %H:%M", &local))
        line += L"\nОбновление: " + wstring(date);
    return line;
}

wstring claudeText(JsonObject result) {
    auto plan = optionalText(result, L"subscription_type");
    if (!plan.empty()) plan[0] = towupper(plan[0]);
    auto limits = subObject(result, L"rate_limits");
    auto window = [&](const wchar_t* name) -> wstring {
        if (!limits) return L"нет данных";
        auto item = subObject(limits, name);
        if (!item || !item.HasKey(L"utilization") ||
            item.GetNamedValue(L"utilization").ValueType() != JsonValueType::Number) return L"нет данных";
        auto stamp = optionalText(item, L"resets_at");
        tm utc{};
        time_t reset = 0;
        if (stamp.size() >= 20 && (stamp.back() == L'Z' || stamp.compare(stamp.size()-6, 6, L"+00:00") == 0) &&
            swscanf_s(stamp.c_str(), L"%d-%d-%dT%d:%d:%d", &utc.tm_year, &utc.tm_mon, &utc.tm_mday,
                      &utc.tm_hour, &utc.tm_min, &utc.tm_sec) == 6) {
            utc.tm_year -= 1900;
            utc.tm_mon--;
            reset = _mkgmtime(&utc);
        }
        return remaining(item.GetNamedNumber(L"utilization"), reset);
    };
    wstring text = L"🟠 Claude\nПодписка: " + (plan.empty() ? L"нет данных" : plan);
    auto hours = window(L"five_hour"), week = window(L"seven_day");
    if (hours == L"нет данных" && week == L"нет данных")
        return text + L"\n\nClaude Code не вернул лимиты. Проверь их на Claude.ai. Для подключения подписки запусти ConnectClaude.cmd на ПК, затем нажми «Обновить».";
    return text + L"\n\n⏳ 5 часов: " + hours + L"\n\n📅 Неделя: " + week + L"\n\nВремя указано по часам ПК.";
}

wstring usageText(JsonObject limits) {
    auto plan = optionalText(limits, L"planType");
    if (!plan.empty()) plan[0] = towupper(plan[0]);
    else plan = L"нет данных";
    wstring hours = L"нет данных", week = hours, balance = hours;
    for (auto field : {L"primary", L"secondary"}) {
        auto window = subObject(limits, field);
        if (!window) continue;
        auto minutes = window.GetNamedNumber(L"windowDurationMins", 0);
        auto used = window.GetNamedNumber(L"usedPercent", -1);
        if ((minutes != 300 && minutes != 10080) || used < 0 || used > 100) continue;
        auto& line = minutes == 300 ? hours : week;
        line = remaining(used, time_t(window.GetNamedNumber(L"resetsAt", 0)));
    }
    auto credits = subObject(limits, L"credits");
    if (credits) {
        if (credits.GetNamedBoolean(L"unlimited", false)) balance = L"без ограничений";
        else if (auto amount = optionalText(credits, L"balance"); !amount.empty()) balance = amount;
    }
    return L"⚪ ChatGPT · Codex\nПодписка: " + plan + L"\n\n⏳ 5 часов: " + hours
        + L"\n\n📅 Неделя: " + week + L"\n\n💳 Кредиты: " + balance + L"\nВремя указано по часам ПК.";
}

constexpr wchar_t loginText[] = L"⚪ ChatGPT · Codex\nНажми «Получить код входа». Бот пришлёт код и ссылку отдельным сообщением. Введи код на сайте OpenAI и подтверди подключение этого ПК, даже если уже вошёл в браузере.";
constexpr wchar_t loginMenu[] = LR"({"inline_keyboard":[[{"text":"Получить код входа","callback_data":"login","style":"primary"}],[{"text":"‹ Назад","callback_data":"status"}]]})";
constexpr wchar_t deviceMenu[] = LR"({"inline_keyboard":[[{"text":"Открыть OpenAI ↗","url":"https://auth.openai.com/codex/device"}]]})";

wstring deviceCode(JsonObject result) {
    wstring code(result.GetNamedString(L"userCode"));
    if (result.GetNamedString(L"verificationUrl") != L"https://auth.openai.com/codex/device"
        || !std::regex_match(code, std::wregex(L"[A-Za-z0-9-]{6,20}")))
        throw std::runtime_error("Unexpected device login");
    return code;
}

enum class Provider { Codex, Claude };

wstring readUsage(Provider provider, std::function<void(wstring)> showCode = {}) {
    bool claude = provider == Provider::Claude;
    wchar_t exe[MAX_PATH];
    auto size = ExpandEnvironmentStringsW(claude ? LR"(%USERPROFILE%\.local\bin\claude.exe)" :
        LR"(%LOCALAPPDATA%\RemoteTgBot\node_modules\@openai\codex\vendor\x86_64-pc-windows-msvc\bin\codex.exe)", exe, MAX_PATH);
    if (!size || size > MAX_PATH || GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES)
        throw std::runtime_error("Missing CLI");
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    winrt::handle input, output, send, receive;
    winrt::check_bool(CreatePipe(input.put(), send.put(), &inherit, 0));
    winrt::check_bool(CreatePipe(receive.put(), output.put(), &inherit, 0));
    winrt::check_bool(SetHandleInformation(send.get(), HANDLE_FLAG_INHERIT, 0));
    winrt::check_bool(SetHandleInformation(receive.get(), HANDLE_FLAG_INHERIT, 0));
    winrt::handle errors(CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &inherit,
                                    OPEN_EXISTING, 0, nullptr));
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = input.get();
    si.hStdOutput = output.get();
    si.hStdError = errors.get();
    PROCESS_INFORMATION child{};
    wstring args = claude ? LR"(claude.exe -p --input-format stream-json --output-format stream-json --verbose --no-session-persistence --tools "" --strict-mcp-config --setting-sources user)"
                          : L"codex.exe app-server";
    winrt::check_bool(CreateProcessW(exe, args.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                    nullptr, nullptr, &si, &child));
    CloseHandle(child.hThread);
    winrt::handle process(child.hProcess);
    input.close();
    output.close();
    std::string requests;
    if (claude) {
        requests = R"({"type":"control_request","request_id":"init","request":{"subtype":"initialize"}})" "\n"
                   R"({"type":"control_request","request_id":"usage","request":{"subtype":"get_usage","skip_behaviors":true}})" "\n";
    } else {
        requests = R"({"id":1,"method":"initialize","params":{"clientInfo":{"name":"remotetgbot","version":"1.0"}}})" "\n"
                   R"({"method":"initialized"})" "\n";
        requests += showCode ? R"({"id":2,"method":"account/login/start","params":{"type":"chatgptDeviceCode"}})" "\n"
                             : R"({"id":2,"method":"account/rateLimits/read"})" "\n";
    }
    DWORD written;
    winrt::check_bool(WriteFile(send.get(), requests.data(), DWORD(requests.size()), &written, nullptr));
    std::string buffer;
    wstring loginId;
    auto deadline = GetTickCount64() + 15000;
    while (GetTickCount64() < deadline && buffer.size() < 1024*1024) {
        DWORD count;
        winrt::check_bool(PeekNamedPipe(receive.get(), nullptr, 0, nullptr, &count, nullptr));
        if (!count) { Sleep(loginId.empty() ? 50 : 500); continue; }
        char chunk[4096];
        winrt::check_bool(ReadFile(receive.get(), chunk, sizeof chunk, &count, nullptr));
        buffer.append(chunk, count);
        size_t end;
        while ((end = buffer.find('\n')) != std::string::npos) {
            auto reply = JsonObject::Parse(winrt::to_hstring(buffer.substr(0, end)));
            buffer.erase(0, end+1);
            if (claude) {
                if (optionalText(reply, L"type") != L"control_response") continue;
                auto response = reply.GetNamedObject(L"response");
                if (optionalText(response, L"request_id") != L"usage") continue;
                return claudeText(response.GetNamedObject(L"response"));
            }
            if (!loginId.empty() && reply.GetNamedString(L"method", L"") == L"account/login/completed") {
                auto params = reply.GetNamedObject(L"params");
                if (params.GetNamedString(L"loginId", L"") != loginId) continue;
                if (!params.GetNamedBoolean(L"success")) throw std::runtime_error("Login failed");
                return L"✅ ChatGPT подключён. Нажми «⚪ ChatGPT», чтобы увидеть лимиты.";
            }
            if (reply.GetNamedNumber(L"id", -1) != 2) continue;
            if (reply.HasKey(L"error")) {
                wstring reason(reply.GetNamedObject(L"error").GetNamedString(L"message"));
                if (!showCode && reason.find(L"authentication required") != wstring::npos) return loginText;
                throw std::runtime_error("Codex usage unavailable");
            }
            auto result = reply.GetNamedObject(L"result");
            if (showCode) {
                loginId = result.GetNamedString(L"loginId");
                showCode(deviceCode(result));
                deadline = GetTickCount64() + 300000;
                continue;
            }
            auto buckets = subObject(result, L"rateLimitsByLimitId");
            auto limits = buckets && buckets.HasKey(L"codex") ? buckets.GetNamedObject(L"codex")
                                                               : result.GetNamedObject(L"rateLimits");
            auto bucket = optionalText(limits, L"limitId");
            if (!bucket.empty() && bucket != L"codex")
                throw std::runtime_error("Missing Codex limits");
            return usageText(limits);
        }
    }
    TerminateProcess(process.get(), 1);
    throw std::runtime_error("Usage timeout");
}

std::atomic_bool loginPending{false};

wstring loginNotice(bool pending) {
    return pending ? L"Вход уже начат. Найди последнее сообщение «🔐 Вход в Codex» с кодом. Если код ещё загружается, подожди несколько секунд."
                   : L"Запрашиваю код входа у OpenAI…";
}

void loginFromChat(wstring key, wstring chat, wstring original) {
    loginPending = true;
    try {
    std::thread([key, chat, original] {
        try {
            winrt::init_apartment();
            Telegram api(key);
            wstring targetChat = chat, text, markup;
            try {
                text = readUsage(Provider::Codex);
                if (text == loginText) {
                    text = readUsage(Provider::Codex, [&](wstring code) {
                    auto prompt = L"🔐 Вход в Codex на твоём ПК\n\nКод: " + code
                        + L"\n\n1. Нажми «Открыть OpenAI».\n2. Введи этот код на сайте и подтверди подключение ПК.\n3. Вернись сюда — сообщение обновится.\n\nЕсть 5 минут. Не пересылай код и не отправляй его в чат.";
                    auto sent = api.call(L"sendMessage", chat + LR"(,"protect_content":true,"disable_notification":true,"text":)"
                        + wstring(JsonValue::CreateStringValue(prompt).Stringify()) + L",\"reply_markup\":" + deviceMenu + L"}");
                    targetChat += L",\"message_id\":" + wstring(sent.GetNamedObject(L"result").GetNamedValue(L"message_id").Stringify());
                    try {
                        api.call(L"editMessageText", original + LR"(,"text":"🔐 Код отправлен отдельным сообщением. Открой последнее сообщение «Вход в Codex» и подтверди вход на сайте OpenAI.","reply_markup":)" + mainMenu() + L"}");
                    } catch (...) { /* The code was delivered; keep waiting for OpenAI. */ }
                    });
                    try {
                        auto limits = readUsage(Provider::Codex);
                        if (limits != loginText) text = L"✅ Аккаунт подключён\n\n" + limits;
                    } catch (...) { /* Login succeeded even if limits are temporarily unavailable. */ }
                }
            } catch (...) {
                markup = loginMenu;
                text = targetChat == chat ? L"Не удалось запросить код у OpenAI. Проверь подключение и повтори попытку."
                    : L"Подтверждение от OpenAI не получено. Запроси новый код и введи его на странице входа по коду устройства.";
            }
            if (markup.empty() || !visibility().gpt) markup = mainMenu();
            auto body = L",\"text\":" + wstring(JsonValue::CreateStringValue(text).Stringify()) + L",\"reply_markup\":" + markup + L"}";
            try { api.call(L"editMessageText", (targetChat == chat ? original : targetChat) + body); }
            catch (...) { api.call(L"sendMessage", chat + body); }
        } catch (...) { /* Allow a fresh attempt after a Telegram outage. */ }
        loginPending = false;
    }).detach();
    } catch (...) {
        loginPending = false;
        throw;
    }
}

void monitor(wstring key, long long owner) {
    winrt::init_apartment();
    long long offset = 0;
    bool announce = true;
    const auto chat = L"{\"chat_id\":" + to_wstring(owner);
    Telegram api(key);
    ShutdownRequest pending;
    ULONGLONG nameDeadline = 0;
    constexpr wchar_t cancelName[] = LR"({"inline_keyboard":[[{"text":"Отмена","callback_data":"status"}]]})";
    bool commands = false;
    while (true) {
        try {
            if (!commands) {
                try {
                    api.call(L"setMyCommands", LR"({"scope":{"type":"chat","chat_id":)" + to_wstring(owner)
                        + LR"(},"commands":[{"command":"start","description":"Открыть меню RemoteTgBot"},{"command":"status","description":"Статус ПК"},{"command":"access","description":"🔐 Кто может пользоваться ботом"}]})");
                    api.call(L"setChatMenuButton", chat + LR"(,"menu_button":{"type":"commands"}})");
                    commands = true;
                } catch (int) { /* Keep /start available even if menu setup fails. */ }
            }
            if (announce) {
                api.call(L"sendMessage", chat +
                    LR"(,"text":"🟢 ПК подключён","disable_notification":true,"reply_markup":)" + mainMenu() + L"}");
                announce = false;
            }
            for (auto item : api.updates(offset)) {
                auto update = item.GetObject();
                offset = static_cast<long long>(update.GetNamedNumber(L"update_id")) + 1;
                bool button = update.HasKey(L"callback_query");
                if (!button && !update.HasKey(L"message")) continue;
                auto event = update.GetNamedObject(button ? L"callback_query" : L"message");
                if (button && !event.HasKey(L"message")) continue;
                auto msg = button ? event.GetNamedObject(L"message") : event;
                if (!event.HasKey(L"from") || !allowed(event, msg, owner)) continue;
                auto action = event.GetNamedString(button ? L"data" : L"text", L"");
                if (button || (!action.empty() && action[0] == L'/')) nameDeadline = 0;
                wstring payload = chat;
                auto prefs = visibility();
                wstring markup = mainMenu(prefs);
                wstring text;
                if (button) {
                    auto id = static_cast<long long>(msg.GetNamedNumber(L"message_id"));
                    JsonObject ack;
                    ack.SetNamedValue(L"callback_query_id", event.GetNamedValue(L"id"));
                    if ((!prefs.gpt && (action == L"chatgpt" || action == L"login")) ||
                        (!prefs.claude && action == L"claude") ||
                        (!prefs.rolimons && (action == L"rolimons" || action == L"roli_name"))) {
                        ack.SetNamedValue(L"text", JsonValue::CreateStringValue(L"Кнопка скрыта. Открой /start → Настройки."));
                        api.call(L"answerCallbackQuery", wstring(ack.Stringify()));
                        continue;
                    }
                    bool waiting = loginPending.load();
                    if (action == L"login" || action == L"chatgpt") {
                        ack.SetNamedValue(L"text", JsonValue::CreateStringValue(
                            action == L"login" || waiting ? loginNotice(waiting) : L"Проверяю лимиты Codex…"));
                        if (waiting) ack.SetNamedValue(L"show_alert", JsonValue::CreateBooleanValue(true));
                    }
                    if (action == L"claude") ack.SetNamedValue(L"text",
                        JsonValue::CreateStringValue(L"Проверяю лимиты Claude…"));
                    if (action == L"rolimons" && playerId()) ack.SetNamedValue(L"text",
                        JsonValue::CreateStringValue(L"Проверяю Value и RAP на Rolimon’s…"));
                    if (action == L"shot") ack.SetNamedValue(L"text",
                        JsonValue::CreateStringValue(L"На ПК введи ДА и нажми Enter в течение 25 секунд."));
                    api.call(L"answerCallbackQuery", wstring(ack.Stringify()));
                    if (waiting && (action == L"login" || action == L"chatgpt")) continue;
                    payload += L",\"message_id\":" + to_wstring(id);
                    if (action == L"login") {
                        loginFromChat(key, chat, payload);
                        continue;
                    }
                    if (action == L"shot") {
                        try { requestScreenshot(api, owner); }
                        catch (...) {
                            api.call(L"sendMessage", chat + LR"(,"text":"Не удалось сделать или отправить снимок."})");
                        }
                        continue;
                    }
                    if (action == L"rolimons" || action == L"roli_name") {
                        auto saved = playerId();
                        if (!saved || action == L"roli_name") {
                            nameDeadline = GetTickCount64() + 120000;
                            text = L"💎 Rolimon’s\n\nОтправь ник Roblox в течение двух минут, например @builderman. Нужен username, а не отображаемое имя. Пароль не нужен.";
                            markup = cancelName;
                        } else {
                            markup = playerMenu(saved);
                            try { text = fetchPlayer(saved); }
                            catch (...) { text = L"Не удалось обновить данные Rolimon’s. Попробуй позже."; }
                            if (optionalText(msg, L"text") == text) continue;
                        }
                    } else if (action == L"settings" || action == L"hide_gpt" || action == L"show_gpt" ||
                        action == L"hide_claude" || action == L"show_claude" ||
                        action == L"hide_roli" || action == L"show_roli") {
                        if (action == L"hide_gpt" || action == L"show_gpt") prefs.gpt = action == L"show_gpt";
                        if (action == L"hide_claude" || action == L"show_claude") prefs.claude = action == L"show_claude";
                        if (action == L"hide_roli" || action == L"show_roli") prefs.rolimons = action == L"show_roli";
                        text = L"⚙️ Настройки · Кнопки главного меню\n\nНажми на название, чтобы показать или скрыть кнопку. Изменения сохраняются сразу.";
                        if (action != L"settings" && !saveVisibility(prefs)) {
                            prefs = visibility();
                            text = L"Не удалось сохранить выбор на ПК. Попробуй ещё раз.";
                        }
                        markup = settingsMenu(prefs);
                    } else if (action == L"claude") {
                        markup = claudeMenu;
                        try { text = readUsage(Provider::Claude); }
                        catch (...) { text = L"🟠 Claude\nНе удалось получить лимиты. Проверь вход в Claude Code или открой Claude.ai."; }
                        if (optionalText(msg, L"text") == text) continue;
                    } else if (action == L"chatgpt") {
                        try {
                            text = readUsage(Provider::Codex);
                            if (text == loginText) markup = loginMenu;
                        }
                        catch (...) { text = L"Не удалось получить лимиты Codex. Проверь подключение и повтори запрос."; }
                    } else if (action == L"power") {
                        auto code = pending.begin(id, GetTickCount64());
                        text = L"Выключить ПК сейчас?\nСохрани документы. Подтверждение действует 30 секунд.";
                        markup = LR"({"inline_keyboard":[[{"text":"Отмена","callback_data":"cancel"},{"text":"Да, выключить","style":"danger","callback_data":")"
                            + code + LR"("}]]})";
                    } else if (action == L"cancel") {
                        pending = {};
                        text = L"Выключение отменено.";
                    } else if (wstring(action).find(L"off:") == 0) {
                        if (!pending.consume(id, wstring(action), GetTickCount64())) {
                            text = L"Подтверждение истекло. ПК не выключен.";
                        } else {
                            api.call(L"editMessageText", payload + LR"(,"text":"Отправляю Windows команду выключения…","reply_markup":{"inline_keyboard":[]}})");
                            if (shutdownPC()) continue;
                            text = L"Windows не удалось запустить выключение.";
                        }
                    } else if (action == L"help") {
                        text = L"📸 Снимок требует подтверждения на ПК. Пока окно открыто, бот ждёт до 25 секунд.\n⏻ Выключение нужно подтвердить в чате за 30 секунд.\n🖥 Для приложений настрой Chrome Remote Desktop.";
                    } else if (action != L"status") continue;
                } else if (nameDeadline && prefs.rolimons && !action.empty()) {
                    auto name = robloxName(wstring(action));
                    if (GetTickCount64() >= nameDeadline) {
                        nameDeadline = 0;
                        text = L"Время ввода истекло. Нажми Rolimon’s ещё раз.";
                    } else if (name.empty()) {
                        text = L"Отправь только ник Roblox: латинские буквы, цифры и подчёркивание.";
                        markup = cancelName;
                    } else {
                        markup = cancelName;
                        try {
                            auto id = findPlayer(name);
                            if (!id) text = L"Roblox не нашёл игрока. Проверь ник и отправь его ещё раз.";
                            else {
                                text = fetchPlayer(id);
                                if (RegSetKeyValueW(HKEY_CURRENT_USER, prefsKey, L"RobloxId", REG_QWORD,
                                                    &id, sizeof id) == ERROR_SUCCESS) markup = playerMenu(id);
                                else {
                                    text += L"\n\nНе удалось сохранить профиль на ПК.";
                                    markup = mainMenu();
                                }
                                nameDeadline = 0;
                            }
                        } catch (...) { text = L"Не удалось получить данные Roblox или Rolimon’s. Попробуй отправить ник ещё раз."; }
                    }
                } else if (action == L"/access") {
                    auto username = event.GetNamedObject(L"from").GetNamedString(L"username", L"");
                    text = L"🔐 Доступ к RemoteTgBot · 1 аккаунт\n\n👤 ";
                    text += username.empty() ? L"Без имени пользователя" : L"@" + wstring(username);
                    text += L"\n🆔 " + to_wstring(owner) + L"\n\nТолько личный чат. Доступ проверяется по ID.";
                } else if (action != L"/start" && action != L"/status") continue;
                if (text.empty()) text = status();
                api.call(button ? L"editMessageText" : L"sendMessage",
                    payload + L",\"text\":" + wstring(JsonValue::CreateStringValue(text).Stringify())
                    + L",\"reply_markup\":" + markup + L"}");
            }
        } catch (int error) {
            if (error == 401 || error == 403 || error == 409) throw;
            Sleep(error == 400 && !announce ? 1000 : 30000);
        } catch (...) { Sleep(10000); }
    }
}

LRESULT CALLBACK trayProc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_APP + 1 && (lp == WM_RBUTTONUP || lp == WM_LBUTTONUP)) {
        HMENU options = CreatePopupMenu();
        AppendMenuW(options, MF_STRING, 1, L"Остановить RemoteTgBot");
        POINT cursor{};
        GetCursorPos(&cursor);
        SetForegroundWindow(window);
        if (TrackPopupMenu(options, TPM_RETURNCMD | TPM_RIGHTBUTTON, cursor.x, cursor.y,
                           0, window, nullptr) == 1) PostQuitMessage(0);
        DestroyMenu(options);
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

void tray(bool checkMenu = false) {
    wstring key;
    long long owner = loadOwner(&key);
    if (!owner || key.empty()) throw std::runtime_error("Run Setup.cmd first");
    if (checkMenu) {
        Telegram api(key);
        auto commands = api.call(L"getMyCommands", LR"({"scope":{"type":"chat","chat_id":)"
            + to_wstring(owner) + L"}}").GetNamedArray(L"result");
        auto button = api.call(L"getChatMenuButton", L"{\"chat_id\":" + to_wstring(owner) + L"}")
            .GetNamedObject(L"result");
        if (commands.Size() != 3 || commands.GetObjectAt(0).GetNamedString(L"command") != L"start"
            || commands.GetObjectAt(2).GetNamedString(L"command") != L"access"
            || button.GetNamedString(L"type") != L"commands") throw std::runtime_error("menu");
        std::cout << "Telegram: owner verified, /start and /access registered\n";
        return;
    }
    WNDCLASSW wc{};
    wc.lpszClassName = target;
    wc.lpfnWndProc = trayProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    winrt::check_bool(RegisterClassW(&wc));
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof icon;
    icon.hWnd = CreateWindowW(target, target, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = WM_APP + 1;
    icon.hIcon = LoadIconW(nullptr, IDI_INFORMATION);
    wcscpy_s(icon.szTip, L"Telegram • Монитор ПК — нажми для остановки");
    winrt::check_bool(Shell_NotifyIconW(NIM_ADD, &icon));
    FreeConsole();
    std::thread([key, owner, hwnd=icon.hWnd] {
        try { monitor(key, owner); }
        catch (...) {
            if (AllocConsole()) {
                DWORD written;
                constexpr wchar_t error[] = L"RemoteTgBot остановлен. Проверь токен, блокировку бота и другие копии.";
                WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), error, DWORD(std::size(error)-1), &written, nullptr);
                Sleep(6000);
            }
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
    }).detach();
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0 && msg.message != WM_CLOSE) DispatchMessageW(&msg);
    Shell_NotifyIconW(NIM_DELETE, &icon);
    ExitProcess(0);
}

void test() {
    auto dummyToken = wstring(L"1:") + wstring(24, L'x');
    assert(parseToken(dummyToken.c_str()) == dummyToken);
    assert(parseToken(L"\x16\r\n").empty());
    assert(parseToken(L"текст сообщения").empty());
    assert(parseToken(L"").empty());
    assert(shotApproved(L"ДА\r\n"));
    assert(shotApproved(L"yes\r\n"));
    assert(!shotApproved(L"\r\n"));
    assert(!shotApproved(L"нет\r\n"));
    assert(!shotApproved(L"yes please\r\n"));
    constexpr long long id = 7;
    auto msg = JsonObject::Parse(LR"({"from":{"id":7},"chat":{"id":7,"type":"private"}})");
    auto other = JsonObject::Parse(LR"({"from":{"id":8},"chat":{"id":8,"type":"private"}})");
    auto button = JsonObject::Parse(LR"({"from":{"id":7},"data":"status"})");
    assert(parseOwner(L"") == 0);
    assert(parseOwner(L"-1") == 0);
    assert(parseOwner(L"7x") == 0);
    assert(parseOwner(L"7") == id);
    assert(parseOwner(to_wstring(1LL << 34)) == (1LL << 34));
    assert(allowed(msg, msg, id));
    assert(allowed(button, msg, id));
    assert(!allowed(other, msg, id));
    assert(!allowed(button, other, id));
    assert(!allowed(other, other, id));
    assert(allowed(other, other, 8));
    msg.GetNamedObject(L"chat").SetNamedValue(L"type", JsonValue::CreateStringValue(L"group"));
    assert(!allowed(msg, msg, id));
    auto pc = status();
    assert(pc.find(L"ОЗУ") != wstring::npos);
    assert(pc.find(L"Температура видеокарты: ") != wstring::npos);
    assert(gpuTemperature(nullptr) == L"нет данных");
    for (bool gpt : {false, true}) for (bool claudeVisible : {false, true}) {
        Visibility prefs{gpt, claudeVisible};
        auto keyboard = mainMenu(prefs);
        assert((keyboard.find(L"\"chatgpt\"") != wstring::npos) == gpt);
        assert((keyboard.find(L"\"claude\"") != wstring::npos) == claudeVisible);
        assert(keyboard.find(L"\"settings\"") != wstring::npos);
        assert(JsonObject::Parse(keyboard).GetNamedArray(L"inline_keyboard").Size() == 6u + gpt + claudeVisible);
        auto toggles = JsonObject::Parse(settingsMenu(prefs)).GetNamedArray(L"inline_keyboard");
        assert(toggles.GetArrayAt(0).GetObjectAt(0).GetNamedString(L"callback_data") == (gpt ? L"hide_gpt" : L"show_gpt"));
        assert(toggles.GetArrayAt(1).GetObjectAt(0).GetNamedString(L"callback_data") == (claudeVisible ? L"hide_claude" : L"show_claude"));
    }
    auto rows = JsonObject::Parse(mainMenu({})).GetNamedArray(L"inline_keyboard");
    assert(rows.Size() == 8);
    assert(rows.GetArrayAt(1).GetObjectAt(0).GetNamedString(L"callback_data") == L"shot");
    assert(rows.GetArrayAt(3).GetObjectAt(0).GetNamedString(L"callback_data") == L"chatgpt");
    assert(rows.GetArrayAt(4).GetObjectAt(0).GetNamedString(L"callback_data") == L"claude");
    assert(rows.GetArrayAt(5).GetObjectAt(0).GetNamedString(L"callback_data") == L"rolimons");
    assert(rows.GetArrayAt(7).GetObjectAt(0).GetNamedString(L"style") == L"danger");
    assert(robloxName(L" @Builder_123 ") == L"Builder_123");
    assert(robloxName(L"Display Name").empty());
    assert(robloxName(L"../test").empty());
    auto player = JsonObject::Parse(LR"({"success":true,"name":"Player","value":1234567,"rap":0})");
    auto summary = playerText(player);
    assert(summary.find(L"Value: 1 234 567") != wstring::npos);
    assert(summary.find(L"RAP: 0") != wstring::npos);
    player.SetNamedValue(L"privacy_enabled", JsonValue::CreateBooleanValue(true));
    assert(playerText(player).find(L"1 234 567") == wstring::npos);
    assert(JsonObject::Parse(playerMenu(156)).GetNamedArray(L"inline_keyboard").Size() == 3);
    assert(mainMenu({true,true,false}).find(L"rolimons") == wstring::npos);
    auto claude = claudeText(JsonObject::Parse(LR"({"subscription_type":"max","rate_limits":{"five_hour":{"utilization":35,"resets_at":"2099-01-01T03:00:00.000000+00:00"},"seven_day":{"utilization":100}}})"));
    assert(claude.find(L"Max") != wstring::npos);
    assert(claude.find(L"5 часов: 65%") != wstring::npos);
    assert(claude.find(L"Неделя: 0%") != wstring::npos);
    assert(claude.find(L"Обновление:") != wstring::npos);
    assert(claudeText(JsonObject::Parse(LR"({"subscription_type":null,"rate_limits":null})")).find(L'%') == wstring::npos);
    assert(claudeText(JsonObject::Parse(LR"({"rate_limits":{"five_hour":{"utilization":null}}})")).find(L'%') == wstring::npos);
    assert(JsonObject::Parse(loginMenu).GetNamedArray(L"inline_keyboard").Size() == 2);
    assert(loginNotice(false).find(L"Запрашиваю") != wstring::npos);
    assert(loginNotice(true).find(L"код") != wstring::npos);
    assert(loginNotice(true) != loginNotice(false));
    auto sample = JsonObject::Parse(LR"({"userCode":"ABCD-1234","verificationUrl":"https://auth.openai.com/codex/device"})");
    assert(deviceCode(sample) == L"ABCD-1234");
    sample.SetNamedValue(L"verificationUrl", JsonValue::CreateStringValue(L"https://example.org"));
    bool rejected = false;
    try { deviceCode(sample); } catch (const std::runtime_error&) { rejected = true; }
    assert(rejected);
    auto quotas = usageText(JsonObject::Parse(LR"({"planType":"plus","secondary":{"windowDurationMins":300,"usedPercent":25},"primary":{"windowDurationMins":10080,"usedPercent":30},"credits":{"balance":"0"}})"));
    assert(quotas.find(L"Plus") != wstring::npos);
    assert(quotas.find(L"5 часов: 75%") != wstring::npos);
    assert(quotas.find(L"Неделя: 70%") != wstring::npos);
    assert(quotas.find(L"Кредиты: 0") != wstring::npos);
    auto partial = usageText(JsonObject::Parse(LR"({"planType":null,"primary":{"windowDurationMins":300,"usedPercent":100},"secondary":null,"credits":{"balance":null}})"));
    assert(partial.find(L"Кредиты: нет данных") != wstring::npos);
    assert(partial.find(L"5 часов: 0%") != wstring::npos);
    assert(partial.find(L"Неделя: нет данных") != wstring::npos);
    ShutdownRequest pending;
    auto confirm = pending.begin(42, 1000);
    assert(!pending.consume(41, confirm, 1100));
    assert(!pending.consume(42, L"off:fake", 1100));
    assert(pending.consume(42, confirm, 1100));
    assert(!pending.consume(42, confirm, 1101));
    confirm = pending.begin(42, 2000);
    assert(!pending.consume(42, confirm, 32001));
    PROCESS_MEMORY_COUNTERS_EX memory{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&memory, sizeof memory))
        std::cout << "PASS. Working set KiB: " << memory.WorkingSetSize/1024
                  << ", private KiB: " << memory.PrivateUsage/1024 << "\n";
}

int wmain(int argc, wchar_t** argv) {
    winrt::init_apartment();
    wstring mode = argc == 2 ? argv[1] : L"";
    if (mode == L"--confirm-shot") return askForShot() ? IDYES : IDNO;
    if (mode == L"--test") { test(); return 0; }
    if (mode == L"--check-rolimons") {
        try {
            auto id = findPlayer(L"builderman");
            if (id != 156) return 1;
            std::cout << winrt::to_string(fetchPlayer(id)) << "\n";
            return 0;
        } catch (...) { return 1; }
    }
    if (mode == L"--usage" || mode == L"--claude-usage") {
        try { std::cout << winrt::to_string(readUsage(mode == L"--usage" ? Provider::Codex : Provider::Claude)) << "\n"; return 0; }
        catch (...) { std::cerr << "Usage unavailable\n"; return 1; }
    }
    if (mode == L"--check-menu") {
        try { tray(true); return 0; }
        catch (...) { std::cerr << "Menu not verified\n"; return 1; }
    }
    _setmode(_fileno(stderr), _O_U16TEXT);
    CreateMutexW(nullptr, FALSE, L"Local\\RemoteTgBot");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        std::wcerr << L"Сначала останови RemoteTgBot через значок в трее." << std::endl;
        return 1;
    }
    try {
        if (mode == L"--setup") {
            _setmode(_fileno(stdout), _O_U16TEXT);
            setup();
        } else if (mode == L"--remove") {
            if (!CredDeleteW(target, CRED_TYPE_GENERIC, 0) && GetLastError() != ERROR_NOT_FOUND) return 1;
            RegDeleteKeyValueW(HKEY_CURRENT_USER, prefsKey, L"HiddenButtons");
            RegDeleteKeyValueW(HKEY_CURRENT_USER, prefsKey, L"RobloxId");
        } else tray();
    } catch (...) {
        std::wcerr << L"Проверь интернет и токен. Для настройки запусти Setup.cmd." << std::endl;
        return 1;
    }
}
