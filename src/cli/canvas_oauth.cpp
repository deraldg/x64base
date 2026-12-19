// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: cli::canvas::oauth
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: experimental
//
// AIF-198 C4: CANVAS CLIENT / LOGIN / LOGOUT and the access-token refresh the
// read verbs use. See canvas_oauth.hpp and
// docs/maintenance/CANVAS_COMMAND_SCOPING_V1.md section 18.
//
// Canvas facts this relies on (read in canvas-lms source, release
// 2026-05-20.143 = 2e2b4a46, 2026-12-18 PT):
//   - GET login/oauth2/auth takes client_id, response_type=code,
//     redirect_uri, state, scope, purpose, code_challenge and
//     code_challenge_method (S256 only; PKCE since 2024). The redirect must
//     match the developer key's redirect URI (same scheme and host).
//   - POST login/oauth2/token: grant_type authorization_code (+ code,
//     code_verifier) or refresh_token (+ refresh_token). A "public" key may
//     leave client_secret out when PKCE was used, and on refresh; Canvas then
//     rotates the refresh token on every refresh and ends the sign-in after
//     two idle hours. A "confidential" key always sends its secret.
//   - Access tokens last an hour (expires_in); the answer carries user.id and
//     user.name. DELETE login/oauth2/token revokes the caller's token.
//   - Older Canvas (the 2019 sandbox image) ignores the PKCE parameters, so
//     it works only with a confidential key.

#include "cli/canvas_oauth.hpp"

#include "cli/console_secret.hpp"
#include "cli/external_process_policy.hpp"
#include "cli/lms/lms_oauth.hpp"
#include "cli/net/http_client.hpp"
#include "cli/web_launch.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using nlohmann::json;
using cli::lms::Provider;
using cli::lms::Site;
using cli::lms::TokenKind;

namespace cli::canvas::oauth {

using cli::lms::say;

namespace {

constexpr int kDefaultWait = 300;   // seconds LOGIN waits for the browser
constexpr int kRefreshMargin = 60;  // refresh when the access token has less left than this
constexpr const char* kCallbackPath = "/callback";
constexpr const char* kTokenPath = "/login/oauth2/token";

std::string V(const Provider& p) { return p.verb; }

fs::path client_file(const Provider& p, const Site& s) { return cli::lms::state_dir(p) / (s.slug + ".client"); }
fs::path secret_file(const Provider& p, const Site& s) { return cli::lms::state_dir(p) / (s.slug + ".secret"); }
fs::path oauth_file(const Provider& p, const Site& s) { return cli::lms::state_dir(p) / (s.slug + ".oauth"); }

void wipe(std::string& s) { std::fill(s.begin(), s.end(), '\0'); s.clear(); }

const char* stored_how()
{
#ifdef _WIN32
    return "DPAPI, current user";
#else
    return "mode 0600";
#endif
}

struct Client {
    std::string id;
    unsigned port = 0;
};

bool client_id_ok(const std::string& id)
{
    if (id.empty() || id.size() > 128) return false;
    for (unsigned char c : id)
        if (!std::isalnum(c) && c != '.' && c != '_' && c != '-' && c != '~') return false;
    return true;
}

bool load_client(const Provider& p, const Site& s, Client& c, std::string& err)
{
    std::ifstream in(client_file(p, s), std::ios::binary);
    if (!in) { err = "no OAuth2 client for " + s.slug + " -- run " + V(p) + " CLIENT SET <client_id>"; return false; }
    try {
        json j = json::parse(in);
        c.id = j.value("client_id", std::string());
        c.port = j.value("port", 0u);
    } catch (const std::exception&) {
        err = client_file(p, s).filename().string() + " is not readable JSON -- run " + V(p) + " CLIENT SET again";
        return false;
    }
    if (!client_id_ok(c.id)) { err = "the stored client id is not valid -- run " + V(p) + " CLIENT SET again"; return false; }
    if (c.port > 65535) c.port = 0;
    return true;
}

// The client secret, when one is on file. False only when one is on file and
// cannot be used.
bool load_secret(const Provider& p, const Site& s, std::string& secret, std::string& err)
{
    const TokenKind k = cli::lms::load_protected(p, secret_file(p, s), secret, err, V(p) + " CLIENT SET");
    if (k == TokenKind::None) return err.empty();
#ifdef _WIN32
    if (k == TokenKind::Plain && !s.loopback) {
        wipe(secret);
        err = "the client secret for " + s.slug + " is not encrypted; plain files are accepted only for a "
              "loopback site -- run " + V(p) + " CLIENT SET";
        return false;
    }
#endif
    return true;
}

struct SignIn {
    std::string client_id;
    std::string redirect_uri;
    std::string access_token;
    long long access_expires = 0;   // Unix seconds; 0 = Canvas gave no expiry
    std::string refresh_token;
    std::string user_id;
    std::string user_name;
    std::string scope;
    std::string signed_in_at;       // stamp
    bool public_client = false;     // no secret was sent
    ~SignIn() { wipe(access_token); wipe(refresh_token); }
};

bool load_signin(const Provider& p, const Site& s, SignIn& o, std::string& err)
{
    std::string text;
    const TokenKind k = cli::lms::load_protected(p, oauth_file(p, s), text, err, V(p) + " LOGIN");
    if (k == TokenKind::None) {
        if (err.empty()) err = "not signed in to " + s.slug + " -- run " + V(p) + " LOGIN";
        return false;
    }
#ifdef _WIN32
    if (k == TokenKind::Plain && !s.loopback) {
        wipe(text);
        err = "the sign-in file for " + s.slug + " is not encrypted; plain files are accepted only for a "
              "loopback site -- run " + V(p) + " LOGIN";
        return false;
    }
#endif
    try {
        const json j = json::parse(text);
        o.client_id = j.value("client_id", std::string());
        o.redirect_uri = j.value("redirect_uri", std::string());
        o.access_token = j.value("access_token", std::string());
        o.access_expires = j.value("access_expires", 0LL);
        o.refresh_token = j.value("refresh_token", std::string());
        o.user_id = j.value("user_id", std::string());
        o.user_name = j.value("user_name", std::string());
        o.scope = j.value("scope", std::string());
        o.signed_in_at = j.value("signed_in_at", std::string());
        o.public_client = j.value("public_client", false);
    } catch (const std::exception&) {
        wipe(text);
        err = "the sign-in file for " + s.slug + " is not readable -- run " + V(p) + " LOGIN";
        return false;
    }
    wipe(text);
    return true;
}

bool save_signin(const Provider& p, const Site& s, const SignIn& o, std::string& err)
{
    json j{{"client_id", o.client_id},       {"redirect_uri", o.redirect_uri},
           {"access_token", o.access_token}, {"access_expires", o.access_expires},
           {"refresh_token", o.refresh_token}, {"user_id", o.user_id},
           {"user_name", o.user_name},       {"scope", o.scope},
           {"signed_in_at", o.signed_in_at}, {"public_client", o.public_client}};
    std::string text = j.dump();
    const bool ok = cli::lms::save_protected(p, oauth_file(p, s), text, err);
    wipe(text);
    j.clear();
    return ok;
}

std::string form(const std::string& k, const std::string& v)
{
    return cli::net::form_encode(k) + "=" + cli::net::form_encode(v);
}

// Canvas's {"error": ..., "error_description": ...} in words, redacted.
std::string oauth_error(const cli::net::HttpResponse& r)
{
    std::string out = "HTTP " + std::to_string(r.status);
    try {
        const json j = json::parse(r.body);
        if (j.is_object()) {
            const std::string e = j.contains("error") && j["error"].is_string() ? j["error"].get<std::string>() : "";
            const std::string d = j.contains("error_description") && j["error_description"].is_string()
                                      ? j["error_description"].get<std::string>() : "";
            if (!e.empty()) out += ": " + e;
            if (!d.empty()) out += " (" + d + ")";
            if (e.empty() && d.empty() && j.contains("errors")) out += ": " + j["errors"].dump();
            return cli::net::redact(out.substr(0, 400));
        }
    } catch (const std::exception&) {
    }
    if (r.status >= 300 && r.status < 400) out += " (redirect to " + r.header("Location") + ")";
    return cli::net::redact(out);
}

// POST the token endpoint. `body` already holds the form; Accept JSON; never
// follows a redirect.
bool post_token(const Site& s, const std::string& body, cli::net::HttpResponse& r, std::string& err)
{
    cli::net::HttpRequest q;
    q.method = "POST";
    q.url = s.url + kTokenPath;
    q.body = body;
    q.content_type = "application/x-www-form-urlencoded";
    q.headers.push_back({"Accept", "application/json"});
    q.follow_redirects = false;
    return cli::net::http_request(q, r, err);
}

// Fills access token, expiry and (when Canvas sends one) refresh token and
// user from a 2xx token answer.
bool take_token_answer(const cli::net::HttpResponse& r, SignIn& o, std::string& err)
{
    json j;
    try { j = json::parse(r.body); } catch (const std::exception&) { err = "the token answer is not JSON"; return false; }
    if (!j.is_object() || !j.contains("access_token") || !j["access_token"].is_string()) {
        err = "the token answer has no access_token";
        return false;
    }
    o.access_token = j["access_token"].get<std::string>();
    o.access_expires = 0;
    if (j.contains("expires_in") && j["expires_in"].is_number())
        o.access_expires = static_cast<long long>(std::time(nullptr)) + j["expires_in"].get<long long>();
    if (j.contains("refresh_token") && j["refresh_token"].is_string())
        o.refresh_token = j["refresh_token"].get<std::string>();
    if (j.contains("user") && j["user"].is_object()) {
        o.user_id = cli::lms::jtext(j["user"], "id");
        o.user_name = cli::lms::jtext(j["user"], "name");
    }
    std::string body_copy = j.dump();
    wipe(body_copy);
    return true;
}

std::string minutes_left(long long expires)
{
    if (expires <= 0) return "no expiry given by Canvas";
    const long long left = expires - static_cast<long long>(std::time(nullptr));
    if (left <= 0) return "expired (refreshed on the next read)";
    return std::to_string((left + 59) / 60) + " min left";
}

// The refresh-token grant. Updates `o` and the file.
bool refresh(const Provider& p, const std::string& what, const Site& s, SignIn& o)
{
    if (o.refresh_token.empty()) {
        say(p, what + ": the access token has expired and Canvas gave no refresh token -- run " + V(p) + " LOGIN");
        return false;
    }
    std::string err, secret;
    if (!load_secret(p, s, secret, err)) { say(p, what + ": " + err); return false; }
    std::string body = form("grant_type", "refresh_token") + "&" + form("client_id", o.client_id) + "&" +
                       form("refresh_token", o.refresh_token);
    if (!o.redirect_uri.empty()) body += "&" + form("redirect_uri", o.redirect_uri);
    if (!secret.empty()) body += "&" + form("client_secret", secret);
    wipe(secret);
    cli::net::HttpResponse r;
    const bool sent = post_token(s, body, r, err);
    wipe(body);
    cli::lms::record(p, s, "REFRESH", "endpoint", kTokenPath, sent ? r.status : 0, 0,
                     sent && r.ok() ? "ok" : "error");
    if (!sent) { say(p, what + ": could not refresh the sign-in: " + cli::net::redact(err)); return false; }
    if (!r.ok()) {
        say(p, what + ": the sign-in has ended (" + oauth_error(r) + ")" +
            (o.public_client ? "; a key with no secret lapses after about 2 hours without use" : "") +
            " -- run " + V(p) + " LOGIN");
        wipe(r.body);
        return false;
    }
    if (!take_token_answer(r, o, err)) { wipe(r.body); say(p, what + ": " + err); return false; }
    wipe(r.body);
    if (!save_signin(p, s, o, err)) { say(p, what + ": " + err); return false; }
    return true;
}

std::string html_page()
{
    return "<!doctype html><html><head><meta charset=\"utf-8\"><title>x64base CANVAS</title></head>"
           "<body style=\"font-family:sans-serif;max-width:40em;margin:3em auto\">"
           "<h1>x64base CANVAS</h1>"
           "<p>The answer from Canvas reached the console. You can close this tab.</p>"
           "<p>The console says whether the sign-in worked.</p></body></html>";
}

} // namespace

bool present(const Provider& p, const Site& s)
{
    std::error_code ec;
    return fs::exists(oauth_file(p, s), ec);
}

void do_client(const Provider& p, std::istringstream& S)
{
    std::string sub;
    S >> sub;
    sub = cli::lms::upper(sub);
    if (sub != "SET" && sub != "SHOW" && sub != "CLEAR") {
        say(p, "CLIENT: expected CLIENT SET <client_id> [PORT <n>], CLIENT SHOW or CLIENT CLEAR");
        return;
    }
    Site s; std::string err;
    if (!cli::lms::load_site(p, s, err)) { say(p, "CLIENT: " + err); return; }
    if (sub == "SHOW") { status_lines(p, s); return; }
    if (!cli::lms::identity_ok(p, "CLIENT")) return;
    if (sub == "CLEAR") {
        std::error_code ec;
        const bool had = fs::remove(client_file(p, s), ec);
        fs::remove(secret_file(p, s), ec);
        say(p, std::string("CLIENT CLEAR: ") + (had ? "removed the OAuth2 client for " : "no OAuth2 client stored for ") +
            s.slug + (present(p, s) ? " (the sign-in stays until " + V(p) + " LOGOUT)" : ""));
        return;
    }
    Client c;
    if (!(S >> c.id) || !client_id_ok(c.id)) {
        say(p, "CLIENT SET: expected the developer key's client id (letters, digits, . _ - ~)");
        return;
    }
    std::string word;
    while (S >> word) {
        if (cli::lms::upper(word) == "PORT") {
            std::string n;
            if (!(S >> n) || !cli::lms::all_digits(n) || n.size() > 5 || std::stoul(n) < 1024 || std::stoul(n) > 65535) {
                say(p, "CLIENT SET: PORT expects 1024..65535 (the port in the key's redirect URI)");
                return;
            }
            c.port = static_cast<unsigned>(std::stoul(n));
            continue;
        }
        say(p, "CLIENT SET: refused '" + word + "' -- a secret typed on the command line lands in scrollback; "
               "CLIENT SET asks for it at a hidden prompt");
        return;
    }
    std::error_code ec;
    fs::create_directories(cli::lms::state_dir(p), ec);
    {
        std::ofstream out(client_file(p, s), std::ios::trunc);
        out << json{{"client_id", c.id}, {"port", c.port}}.dump(2) << "\n";
        if (!out) { say(p, "CLIENT SET: cannot write " + client_file(p, s).string()); return; }
    }
    say(p, "CLIENT SET: client " + c.id + " stored for " + s.slug +
        (c.port ? " (redirect port " + std::to_string(c.port) + ")" : " (any free redirect port)"));
    if (!cli::console::can_prompt_for_secret()) {
        say(p, "CLIENT SET: no console to ask for the client secret; any secret already on file is kept");
        return;
    }
    std::string secret;
    if (!cli::console::read_secret_no_echo("Client secret (input hidden; Enter if the key is public and has none): ",
                                           secret)) {
        say(p, "CLIENT SET: could not read the secret without echo; secret unchanged");
        return;
    }
    secret = cli::lms::trim(secret);
    if (secret.empty()) {
        fs::remove(secret_file(p, s), ec);
        say(p, "CLIENT SET: no secret -- LOGIN will use PKCE alone (a Canvas \"public\" key)");
        return;
    }
    if (secret.size() > 512 || secret.find_first_of(" \t\r\n") != std::string::npos) {
        wipe(secret);
        say(p, "CLIENT SET: that does not look like a client secret (no spaces, 512 characters at most); secret unchanged");
        return;
    }
    const bool ok = cli::lms::save_protected(p, secret_file(p, s), secret, err);
    wipe(secret);
    if (!ok) { say(p, "CLIENT SET: " + err); return; }
    say(p, "CLIENT SET: client secret stored in " + secret_file(p, s).string() + " (" + stored_how() + ")");
}

void do_login(const Provider& p, std::istringstream& S)
{
    unsigned port_override = 0;
    int wait_s = kDefaultWait;
    bool browser = true;
    std::string scopes, word;
    while (S >> word) {
        const std::string w = cli::lms::upper(word);
        if (w == "NOBROWSER") { browser = false; continue; }
        if (w == "PORT" || w == "WAIT") {
            std::string n;
            if (!(S >> n) || !cli::lms::all_digits(n) || n.size() > 5) { say(p, "LOGIN: " + w + " expects a number"); return; }
            const unsigned long v = std::stoul(n);
            if (w == "PORT") {
                if (v < 1024 || v > 65535) { say(p, "LOGIN: PORT expects 1024..65535"); return; }
                port_override = static_cast<unsigned>(v);
            } else {
                if (v < 10 || v > 900) { say(p, "LOGIN: WAIT expects 10..900 seconds"); return; }
                wait_s = static_cast<int>(v);
            }
            continue;
        }
        if (w == "SCOPES") {
            std::string sc;
            while (S >> sc) scopes += (scopes.empty() ? "" : " ") + sc;
            if (scopes.empty()) { say(p, "LOGIN: SCOPES expects at least one scope"); return; }
            break;
        }
        say(p, "LOGIN: unexpected '" + word + "' -- LOGIN [PORT <n>] [WAIT <seconds>] [NOBROWSER] [SCOPES <scope> ...]");
        return;
    }

    if (!cli::lms::network_ok(p, "LOGIN")) return;
    Site s; std::string err;
    if (!cli::lms::load_site(p, s, err)) { say(p, "LOGIN: " + err); return; }
    Client c;
    if (!load_client(p, s, c, err)) { say(p, "LOGIN: " + err); return; }
    std::string secret;
    if (!load_secret(p, s, secret, err)) { say(p, "LOGIN: " + err); return; }

    cli::lms::oauth::LoopbackListener listener;
    if (!listener.open(port_override ? port_override : c.port, err)) { wipe(secret); say(p, "LOGIN: " + err); return; }
    const std::string redirect = "http://127.0.0.1:" + std::to_string(listener.port()) + kCallbackPath;
    std::string verifier = cli::lms::oauth::pkce_verifier();
    const std::string state = cli::lms::oauth::random_b64url(24);

    std::string url = s.url + "/login/oauth2/auth?" + form("client_id", c.id) + "&" + form("response_type", "code") +
                      "&" + form("redirect_uri", redirect) + "&" + form("state", state) + "&" +
                      form("code_challenge", cli::lms::oauth::pkce_challenge_s256(verifier)) + "&" +
                      form("code_challenge_method", "S256") + "&" + form("purpose", "x64base CANVAS");
    if (!scopes.empty()) url += "&" + form("scope", scopes);

    say(p, "LOGIN: sign in to " + s.url + " in your browser (waiting up to " + std::to_string(wait_s) +
        " s on 127.0.0.1:" + std::to_string(listener.port()) + "):");
    std::cout << "  " << url << "\n" << std::flush;
    if (browser) {
        std::string berr;
        if (cli::web::launch_url(url, berr)) say(p, "LOGIN: opened your browser");
        else say(p, "LOGIN: could not open a browser (" + berr + "); open the address above yourself");
    }
    std::cout << std::flush;

    std::map<std::string, std::string> answer;
    if (!listener.wait(kCallbackPath, wait_s, answer, html_page(), err)) {
        wipe(secret); wipe(verifier);
        say(p, "LOGIN: " + err + "; nothing changed");
        return;
    }
    if (!cli::lms::oauth::same_secret(answer["state"], state)) {
        wipe(secret); wipe(verifier);
        say(p, "LOGIN: refused -- the answer's state does not match this sign-in (an old tab, or not from Canvas); nothing changed");
        return;
    }
    if (!answer["error"].empty()) {
        wipe(secret); wipe(verifier);
        const std::string e = answer["error"];
        say(p, "LOGIN: Canvas said " + cli::net::redact(e.substr(0, 80)) +
            (answer["error_description"].empty() ? "" : " (" + cli::net::redact(answer["error_description"].substr(0, 300)) + ")") +
            (e == "access_denied" ? " -- you chose Cancel, or the key is off for this account" : "") + "; nothing changed");
        return;
    }
    std::string code = answer["code"];
    wipe(answer["code"]);
    if (code.empty()) { wipe(secret); wipe(verifier); say(p, "LOGIN: the answer carried no code; nothing changed"); return; }

    std::string body = form("grant_type", "authorization_code") + "&" + form("client_id", c.id) + "&" +
                       form("redirect_uri", redirect) + "&" + form("code", code) + "&" + form("code_verifier", verifier);
    if (!secret.empty()) body += "&" + form("client_secret", secret);
    const bool public_client = secret.empty();
    wipe(secret); wipe(verifier); wipe(code);
    cli::net::HttpResponse r;
    const bool sent = post_token(s, body, r, err);
    wipe(body);
    cli::lms::record(p, s, "LOGIN", "endpoint", kTokenPath, sent ? r.status : 0, 0, sent && r.ok() ? "ok" : "error");
    if (!sent) { say(p, "LOGIN: " + cli::net::redact(err) + "; nothing changed"); return; }
    if (!r.ok()) {
        std::string why = oauth_error(r);
        if (public_client && why.find("invalid_client") != std::string::npos)
            why += " -- this key may need its secret: run " + V(p) + " CLIENT SET at a console";
        say(p, "LOGIN: Canvas refused the code: " + why + "; nothing changed");
        wipe(r.body);
        return;
    }
    SignIn o;
    if (!take_token_answer(r, o, err)) { wipe(r.body); say(p, "LOGIN: " + err + "; nothing changed"); return; }
    wipe(r.body);
    o.client_id = c.id;
    o.redirect_uri = redirect;
    o.scope = scopes;
    o.signed_in_at = cli::lms::now_stamp();
    o.public_client = public_client;
    if (!save_signin(p, s, o, err)) { say(p, "LOGIN: " + err); return; }
    say(p, "LOGIN: signed in as " + (o.user_name.empty() ? std::string("(name not given)") : o.user_name) +
        (o.user_id.empty() ? "" : " (user id " + o.user_id + ")") + " on " + s.url);
    say(p, "LOGIN: access token " + minutes_left(o.access_expires) + "; " +
        (o.refresh_token.empty() ? "no refresh token given" : "refresh token stored") + " in " +
        oauth_file(p, s).string() + " (" + stored_how() + ")");
    if (public_client)
        say(p, "LOGIN: note -- no client secret, so Canvas ends this sign-in after about 2 hours without use");
    std::string tok;
    std::string terr;
    if (cli::lms::load_token(p, s, tok, terr) != TokenKind::None)
        say(p, "LOGIN: note -- a personal token is also stored for " + s.slug + "; the read verbs now use this sign-in");
    wipe(tok);
}

void do_logout(const Provider& p)
{
    if (!cli::lms::identity_ok(p, "LOGOUT")) return;
    Site s; std::string err;
    if (!cli::lms::load_site(p, s, err)) { say(p, "LOGOUT: " + err); return; }
    if (!present(p, s)) { say(p, "LOGOUT: not signed in to " + s.slug); return; }
    SignIn o;
    std::string revoked = "not revoked at Canvas";
    const bool net = cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS") &&
                     cli::security::env_truthy("DOTTALK_ALLOW_NETWORK");
    if (!net) {
        revoked = "not revoked at Canvas (network is off); it stops working when it expires, or remove it in "
                  "Canvas under Account > Settings > Approved Integrations";
    } else if (cli::lms::network_ok(p, "LOGOUT") && load_signin(p, s, o, err)) {
        bool usable = true;
        if (o.access_expires > 0 && o.access_expires - kRefreshMargin <= static_cast<long long>(std::time(nullptr)))
            usable = refresh(p, "LOGOUT", s, o);
        if (usable) {
            cli::net::HttpRequest q;
            q.method = "DELETE";
            q.url = s.url + kTokenPath;
            q.headers.push_back({"Authorization", "Bearer " + o.access_token});
            q.headers.push_back({"Accept", "application/json"});
            q.follow_redirects = false;
            cli::net::HttpResponse r;
            const bool sent = cli::net::http_request(q, r, err);
            wipe(q.headers.front().value);
            cli::lms::record(p, s, "LOGOUT", "endpoint", kTokenPath, sent ? r.status : 0, 0,
                             sent && r.ok() ? "ok" : "error");
            if (sent && r.ok()) revoked = "revoked at Canvas";
            else revoked = "Canvas did not confirm the revoke (" + (sent ? oauth_error(r) : cli::net::redact(err)) +
                           "); check Account > Settings > Approved Integrations";
        }
    } else if (!err.empty()) {
        revoked = "not revoked at Canvas (" + err + ")";
    }
    std::error_code ec;
    fs::remove(oauth_file(p, s), ec);
    say(p, "LOGOUT: sign-in for " + s.slug + " removed here; " + revoked);
}

void status_lines(const Provider& p, const Site& s)
{
    Client c; std::string err;
    if (load_client(p, s, c, err)) {
        std::string secret, serr;
        std::error_code ec;
        const bool has_secret = fs::exists(secret_file(p, s), ec);
        std::cout << "  oauth client: " << c.id << (c.port ? " (redirect port " + std::to_string(c.port) + ")" : "")
                  << (has_secret ? "; secret on file" : "; no secret (public key, PKCE only)") << "\n";
    } else {
        std::cout << "  oauth client: none -- " << V(p) << " CLIENT SET <client_id> (needs a developer key from the school)\n";
    }
    if (!present(p, s)) {
        std::cout << "  sign-in     : none (personal token in use, if any) -- " << V(p) << " LOGIN\n";
        return;
    }
    SignIn o;
    if (!load_signin(p, s, o, err)) {
        std::cout << "  sign-in     : " << err << "\n";
        return;
    }
    std::cout << "  sign-in     : OAuth2 as " << (o.user_name.empty() ? std::string("?") : o.user_name)
              << (o.user_id.empty() ? "" : " (user id " + o.user_id + ")") << ", since "
              << cli::lms::show_stamp(o.signed_in_at) << "; used by the read verbs\n";
    std::cout << "  access token: " << minutes_left(o.access_expires) << "; refresh token "
              << (o.refresh_token.empty() ? "none" : "stored")
              << (o.public_client ? " (public key: ends after about 2 idle hours)" : "") << "\n";
    std::cout << "  sign-in file: " << oauth_file(p, s).string() << "\n";
}

bool access_token(const Provider& p, const std::string& what, const Site& s, std::string& token)
{
    SignIn o;
    std::string err;
    if (!load_signin(p, s, o, err)) { say(p, what + ": " + err); return false; }
    if (o.access_expires > 0 &&
        o.access_expires - kRefreshMargin <= static_cast<long long>(std::time(nullptr))) {
        if (!refresh(p, what, s, o)) return false;
    }
    if (o.access_token.empty()) { say(p, what + ": the sign-in holds no access token -- run " + V(p) + " LOGIN"); return false; }
    token = o.access_token;
    return true;
}

} // namespace cli::canvas::oauth
