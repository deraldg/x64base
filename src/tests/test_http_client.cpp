// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: dottalkpp_http_client_test
// project: project.x64base.runtime
// lane: moodle_command
// owner: member.derald
// status: experimental
//
// AIF-197 S0: the portable half of cli::net (URL cracking, loopback test,
// redaction, form encoding). No network. Optional live check: set
// DOTTALK_HTTP_TEST_URL to a loopback URL and the test GETs it.

#include "cli/net/http_client.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

int g_fail = 0;

void check(bool cond, const std::string& what)
{
    if (!cond) { ++g_fail; std::cout << "FAIL " << what << "\n"; }
    else { std::cout << "ok   " << what << "\n"; }
}

void test_parse()
{
    using cli::net::UrlParts;
    std::string err;
    UrlParts u;

    check(cli::net::parse_url("https://example.com", u, err) && u.host == "example.com" &&
          u.port == 443 && u.secure && u.path_and_query == "/", "https default port and path");

    // M365 ask (4): the query string survives cracking, $ and %20 untouched.
    const std::string graph =
        "https://graph.microsoft.com/v1.0/me/messages?$top=5&$select=subject,from&$orderby=receivedDateTime%20desc";
    check(cli::net::parse_url(graph, u, err) &&
          u.path_and_query == "/v1.0/me/messages?$top=5&$select=subject,from&$orderby=receivedDateTime%20desc",
          "query string kept through cracking");

    check(cli::net::parse_url("http://127.0.0.1:8000/webservice/rest/server.php?x=1#frag", u, err) &&
          u.port == 8000 && !u.secure && u.path_and_query == "/webservice/rest/server.php?x=1",
          "explicit port, fragment dropped");

    check(cli::net::parse_url("http://[::1]:8000/", u, err) && u.host == "::1" && u.port == 8000,
          "IPv6 loopback in brackets");

    check(cli::net::parse_url("HTTPS://Example.com?a=b", u, err) && u.scheme == "https" &&
          u.path_and_query == "/?a=b", "upper-case scheme, query with no path");

    check(!cli::net::parse_url("ftp://example.com/", u, err), "ftp refused");
    check(!cli::net::parse_url("https://user:s3cret@example.com/", u, err) &&
          err.find("s3cret") == std::string::npos, "userinfo refused, password not echoed");
    check(!cli::net::parse_url("https://example.com:99999/", u, err), "port out of range refused");
    check(!cli::net::parse_url("https:///path", u, err), "empty host refused");
    check(!cli::net::parse_url("https://example.com/a b", u, err), "unencoded space refused");
    check(!cli::net::parse_url("example.com", u, err), "missing scheme refused");
}

void test_loopback()
{
    check(cli::net::is_loopback_host("localhost"), "localhost is loopback");
    check(cli::net::is_loopback_host("LOCALHOST"), "LOCALHOST is loopback");
    check(cli::net::is_loopback_host("127.0.0.1"), "127.0.0.1 is loopback");
    check(cli::net::is_loopback_host("127.4.5.6"), "127/8 is loopback");
    check(cli::net::is_loopback_host("::1"), "::1 is loopback");
    check(cli::net::is_loopback_host("[::1]"), "[::1] is loopback");
    check(!cli::net::is_loopback_host("127.0.0.1.evil.example"), "127.0.0.1.evil.example is not");
    check(!cli::net::is_loopback_host("localhost.example"), "localhost.example is not");
    check(!cli::net::is_loopback_host("10.0.0.1"), "10.0.0.1 is not");
}

void test_redact()
{
    const std::string a = cli::net::redact("POST wstoken=abc123def&wsfunction=core_webservice_get_site_info");
    check(a.find("abc123def") == std::string::npos && a.find("wsfunction=core_webservice_get_site_info") != std::string::npos,
          "wstoken masked, other params kept");

    const std::string b = cli::net::redact("Authorization: Bearer eyJhbGciOi.secret.sig\r\nPrefer: x");
    check(b.find("eyJ") == std::string::npos && b.find("Prefer: x") != std::string::npos,
          "Authorization header value masked");

    const std::string c = cli::net::redact("got 401 for bearer TOKENVALUE here");
    check(c.find("TOKENVALUE") == std::string::npos && c.find("here") != std::string::npos,
          "loose Bearer token masked");

    const std::string d = cli::net::redact("?access_token=AAA&token=BBB&refresh_token=CCC&mytoken=keep");
    check(d.find("AAA") == std::string::npos && d.find("BBB") == std::string::npos &&
          d.find("CCC") == std::string::npos && d.find("mytoken=keep") != std::string::npos,
          "access_token, token, refresh_token masked; mytoken= left alone");

    check(cli::net::redact("nothing secret") == "nothing secret", "plain text unchanged");
}

void test_form_encode()
{
    check(cli::net::form_encode("a b&c=d/\xC3\xA9") == "a+b%26c%3Dd%2F%C3%A9", "form encoding");
    check(cli::net::form_encode("courseids[0]") == "courseids%5B0%5D", "brackets encoded");
}

void test_live()
{
    const char* url = std::getenv("DOTTALK_HTTP_TEST_URL");
    if (!url || !*url) { std::cout << "SKIPPED live GET (set DOTTALK_HTTP_TEST_URL)\n"; return; }
    if (!cli::net::available()) { std::cout << "SKIPPED live GET (no HTTP backend in this build)\n"; return; }
    cli::net::HttpRequest req;
    req.url = url;
    req.timeout_ms = 10000;
    cli::net::HttpResponse resp;
    std::string err;
    const bool ok = cli::net::http_request(req, resp, err);
    check(ok && resp.status > 0, std::string("live GET via ") + cli::net::backend_name() +
          " status=" + std::to_string(resp.status) + (ok ? "" : " err=" + err));
    check(!resp.headers.empty(), "live GET returned response headers");
}

} // namespace

int main()
{
    test_parse();
    test_loopback();
    test_redact();
    test_form_encode();
    std::cout << "backend: " << cli::net::backend_name() << "\n";
    test_live();
    std::cout << (g_fail ? "FAILED " : "PASSED ") << g_fail << " failure(s)\n";
    return g_fail ? 1 : 0;
}
