// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|WEB
// command: WEB
// category: network
// status: supported
// noargs: usage
// effect: network-or-file
// mutates: optional-filesystem
// usage-access: WEB USAGE
// summary:
//   Open, fetch, or inspect web URLs using the default handler or WinHTTP.
//
// usage:
//   WEB USAGE
//   WEB DEFAULT
//   WEB RETRO
//   WEB OPEN <url|DEFAULT|RETRO>
//   WEB LAUNCH <url|DEFAULT|RETRO>
//   WEB GET <url|DEFAULT|RETRO>
//   WEB HEAD <url|DEFAULT|RETRO>
//   WEB FETCH <url|DEFAULT|RETRO> TO <file>
//
// examples:
//   WEB DEFAULT
//   WEB RETRO
//   WEB OPEN https://example.com
//   WEB OPEN DEFAULT
//   WEB HEAD https://example.com
//   WEB GET https://example.com
//   WEB FETCH https://example.com/data.csv TO tmp\data.csv
//
// notes:
//   WEB USAGE prints usage and does not launch a browser, make a network request, or write files.
//   WEB DEFAULT opens x64base.com.
//   WEB RETRO opens the Flying Toasters page.
//   DEFAULT and RETRO are accepted anywhere a URL operand is accepted.
//   WEB OPEN/LAUNCH use the OS default URL handler.
//   WEB GET/HEAD/FETCH need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1; without both they refuse with "network is off" (changed after 1.3.0-beta).
//   WEB GET/HEAD/FETCH use the shared HTTP client: WinHTTP on Windows, libcurl elsewhere when the build has it.
//   WEB GET prints the body; an HTTP error prints its status and the error body.
//   WEB HEAD prints the status line and the response headers.
//   WEB FETCH writes the response body to the requested file, and writes nothing on a non-2xx status.
//   Loopback hosts (localhost, 127.0.0.1, ::1) bypass any proxy; https certificate errors are fatal.
//
// risk:
//   network_access: WEB GET/HEAD/FETCH
//   launches_external_app: WEB DEFAULT/RETRO/OPEN/LAUNCH
//   writes_filesystem: WEB FETCH
//   mutates_table_data: no
//
// related:
//   SFTP
//   PSHELL
//

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "xbase.hpp"
#include "cli/external_process_policy.hpp"  // network gate (M365 ruling M-k, amended)
#include "cli/net/http_client.hpp"          // AIF-197 S0: shared HTTP client

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

using xbase::DbArea;
namespace fs = std::filesystem;

namespace {

struct NamedWebTarget final {
    const char* name;
    const char* url;
};

constexpr NamedWebTarget kNamedWebTargets[] = {
    {"DEFAULT", "https://x64base.com/"},
    {"RETRO", "https://www.bryanbraun.com/after-dark-css/all/flying-toasters.html"},
};

static void web_usage()
{
    std::cout
        << "Usage:\n"
        << "  WEB USAGE\n"
        << "  WEB DEFAULT\n"
        << "  WEB RETRO\n"
        << "  WEB OPEN <url|DEFAULT|RETRO>\n"
        << "  WEB LAUNCH <url|DEFAULT|RETRO>\n"
        << "  WEB GET <url|DEFAULT|RETRO>\n"
        << "  WEB HEAD <url|DEFAULT|RETRO>\n"
        << "  WEB FETCH <url|DEFAULT|RETRO> TO <file>\n"
        << "Examples:\n"
        << "  WEB DEFAULT\n"
        << "  WEB RETRO\n"
        << "  WEB OPEN https://example.com\n"
        << "  WEB OPEN DEFAULT\n"
        << "  WEB HEAD https://example.com\n"
        << "  WEB GET https://example.com\n"
        << "  WEB FETCH https://example.com/data.csv TO tmp\\data.csv\n"
        << "Notes:\n"
        << "  - WEB USAGE does not launch a browser, make a network request, or write files.\n"
        << "  - WEB GET/HEAD/FETCH need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1.\n"
        << "  - WEB FETCH writes/truncates the requested output file, and writes nothing on an HTTP error.\n";
}

static std::string uppercase_copy(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

static std::string resolve_web_target(const std::string& operand)
{
    const std::string name = uppercase_copy(operand);

    for (const NamedWebTarget& target : kNamedWebTargets) {
        if (name == target.name) {
            return target.url;
        }
    }

    return operand;
}

static bool ensure_parent_dir(const std::string& path)
{
    std::error_code ec;
    fs::path parent = fs::path(path).parent_path();
    if (parent.empty()) {
        return true;
    }
    fs::create_directories(parent, ec);
    return !ec;
}

static bool save_bytes(const std::string& path,
                       const std::string& bytes,
                       std::string& err)
{
    if (!ensure_parent_dir(path)) {
        err = "unable to create parent directory";
        return false;
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        err = "unable to open output file";
        return false;
    }
    if (!bytes.empty()) {
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    if (!out) {
        err = "write failed";
        return false;
    }
    return true;
}

// M365 ruling M-k (amended), adopted by AIF-197 S0: GET/HEAD/FETCH reach the
// network, so they are off unless the host and network switches are both on.
// No warn-then-allow. OPEN/LAUNCH hand the URL to the OS and are unchanged.
static bool web_network_allowed(const std::string& verb)
{
    if (!cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS") ||
        !cli::security::env_truthy("DOTTALK_ALLOW_NETWORK")) {
        std::cout << "WEB " << verb << ": network is off -- set DOTTALK_ALLOW_HOST_COMMANDS=1 and "
                     "DOTTALK_ALLOW_NETWORK=1 (changed after 1.3.0-beta; see release notes)\n";
        return false;
    }
    return cli::security::authorize_external_process(("WEB " + verb).c_str(), true);
}

static bool web_request(const std::string& verb,
                        const std::string& method,
                        const std::string& url,
                        cli::net::HttpResponse& resp)
{
    cli::net::HttpRequest req;
    req.method = method;
    req.url = url;
    std::string err;
    if (!cli::net::http_request(req, resp, err)) {
        std::cout << "WEB " << verb << ": " << err << "\n";
        return false;
    }
    return true;
}

// An HTTP error keeps its body (finding F2): servers explain the error there.
static void print_http_error(const std::string& verb, const cli::net::HttpResponse& resp)
{
    std::cout << "WEB " << verb << ": HTTP " << resp.status << "\n";
    if (!resp.body.empty()) {
        constexpr std::size_t kMax = 4000;
        std::cout << cli::net::redact(resp.body.substr(0, kMax));
        if (resp.body.size() > kMax) std::cout << "\n... (" << resp.body.size() << " bytes)";
        std::cout << "\n";
    }
}

#ifdef _WIN32

static std::wstring widen_utf8_or_ansi(const std::string& s)
{
    if (s.empty()) {
        return std::wstring();
    }

    int needed = MultiByteToWideChar(
        CP_UTF8,
        0,
        s.c_str(),
        -1,
        nullptr,
        0);

    if (needed <= 0) {
        needed = MultiByteToWideChar(
            CP_ACP,
            0,
            s.c_str(),
            -1,
            nullptr,
            0);

        if (needed <= 0) {
            return std::wstring(s.begin(), s.end());
        }

        std::wstring out(static_cast<size_t>(needed - 1), L'\0');

        MultiByteToWideChar(
            CP_ACP,
            0,
            s.c_str(),
            -1,
            out.data(),
            needed);

        return out;
    }

    std::wstring out(static_cast<size_t>(needed - 1), L'\0');

    MultiByteToWideChar(
        CP_UTF8,
        0,
        s.c_str(),
        -1,
        out.data(),
        needed);

    return out;
}

static bool launch_url_default_handler(const std::string& url, std::string& err)
{
    if (url.empty()) {
        err = "missing URL";
        return false;
    }

    const std::wstring wurl = widen_utf8_or_ansi(url);

    HINSTANCE rc = ShellExecuteW(
        nullptr,
        L"open",
        wurl.c_str(),
        nullptr,
        nullptr,
        SW_SHOWNORMAL);

    if (reinterpret_cast<INT_PTR>(rc) <= 32) {
        err = "ShellExecuteW failed";
        return false;
    }

    return true;
}

#else

static bool run_url_launcher_1(const char* launcher, const std::string& url)
{
    pid_t pid = fork();

    if (pid < 0) {
        return false;
    }

    if (pid == 0) {
        execlp(launcher, launcher, url.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }

    int status = 0;

    if (waitpid(pid, &status, 0) < 0) {
        return false;
    }

    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool run_url_launcher_2(const char* launcher,
                               const char* arg1,
                               const std::string& url)
{
    pid_t pid = fork();

    if (pid < 0) {
        return false;
    }

    if (pid == 0) {
        execlp(launcher, launcher, arg1, url.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }

    int status = 0;

    if (waitpid(pid, &status, 0) < 0) {
        return false;
    }

    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool launch_url_default_handler(const std::string& url, std::string& err)
{
    if (url.empty()) {
        err = "missing URL";
        return false;
    }

#if defined(__APPLE__)
    if (run_url_launcher_1("open", url)) {
        return true;
    }

    err = "unable to launch URL with open";
    return false;
#else
    if (run_url_launcher_1("xdg-open", url)) {
        return true;
    }

    if (run_url_launcher_2("gio", "open", url)) {
        return true;
    }

    err = "unable to launch URL; tried xdg-open and gio open";
    return false;
#endif
}

#endif // _WIN32

} // namespace

void cmd_WEB(DbArea&, std::istringstream& S)
{
    std::string sub;

    if (!(S >> sub)) {
        web_usage();
        return;
    }

    sub = uppercase_copy(sub);


    if (sub == "USAGE" || sub == "HELP" || sub == "?") {
        web_usage();
        return;
    }

    if (sub == "DEFAULT" || sub == "RETRO") {
        const std::string url = resolve_web_target(sub);
        std::string err;

        if (!launch_url_default_handler(url, err)) {
            std::cout << "WEB " << sub << ": " << err << "\n";
            return;
        }

        std::cout << "WEB " << sub << ": launched " << url << "\n";
        return;
    }

    if (sub == "OPEN" || sub == "LAUNCH") {
        std::string url;

        if (!(S >> url) || url.empty()) {
            web_usage();
            return;
        }

        url = resolve_web_target(url);

        std::string err;

        if (!launch_url_default_handler(url, err)) {
            std::cout << "WEB " << sub << ": " << err << "\n";
            return;
        }

        std::cout << "WEB " << sub << ": launched " << url << "\n";
        return;
    }

    if (sub == "GET" || sub == "HEAD") {
        std::string url;

        if (!(S >> url) || url.empty()) {
            web_usage();
            return;
        }

        url = resolve_web_target(url);

        if (!web_network_allowed(sub)) {
            return;
        }

        cli::net::HttpResponse resp;
        if (!web_request(sub, sub, url, resp)) {
            return;
        }

        if (sub == "HEAD") {
            std::cout << "HTTP " << resp.status << "\n";
            for (const auto& h : resp.headers) {
                std::cout << h.name << ": " << cli::net::redact(h.value) << "\n";
            }
            return;
        }

        if (resp.status >= 400) {
            print_http_error(sub, resp);
            return;
        }

        std::cout << resp.body << "\n";
        return;
    }

    if (sub == "FETCH") {
        std::string url;

        if (!(S >> url) || url.empty()) {
            web_usage();
            return;
        }

        url = resolve_web_target(url);

        std::string toKw;

        if (!(S >> toKw)) {
            std::cout << "WEB FETCH: expected TO <file>\n";
            return;
        }

        toKw = uppercase_copy(toKw);

        if (toKw != "TO") {
            std::cout << "WEB FETCH: expected TO <file>\n";
            return;
        }

        std::string outFile;

        if (!(S >> outFile) || outFile.empty()) {
            std::cout << "WEB FETCH: expected output file\n";
            return;
        }

        if (!web_network_allowed("FETCH")) {
            return;
        }

        cli::net::HttpResponse resp;
        if (!web_request("FETCH", "GET", url, resp)) {
            return;
        }

        if (!resp.ok()) {
            print_http_error("FETCH", resp);
            std::cout << "WEB FETCH: nothing written to " << outFile << "\n";
            return;
        }

        std::string err;
        if (!save_bytes(outFile, resp.body, err)) {
            std::cout << "WEB FETCH: " << err << "\n";
            return;
        }

        std::cout << "WEB FETCH: wrote " << resp.body.size()
                  << " byte(s) to " << outFile << "\n";

        return;
    }

    web_usage();
}

// AIF-198 C4: the browser launch WEB OPEN uses, shared through
// cli/web_launch.hpp (first caller: CANVAS LOGIN).
namespace cli::web {
bool launch_url(const std::string& url, std::string& err)
{
    return launch_url_default_handler(url, err);
}
} // namespace cli::web
