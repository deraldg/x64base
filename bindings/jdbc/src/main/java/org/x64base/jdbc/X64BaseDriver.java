// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.net.*;
import java.nio.charset.StandardCharsets;
import java.sql.*;
import java.util.*;
import java.util.logging.Logger;

/** JDBC 4 service provider for the local, read-only XWP endpoint. */
public final class X64BaseDriver implements Driver {
    private static final String PREFIX = "jdbc:x64base:";
    private static final List<String> KEYS = List.of("user", "password", "readOnly",
            "blankAsNull", "fetchSize", "connectTimeout", "socketTimeout", "ssl");

    static {
        try {
            DriverManager.registerDriver(new X64BaseDriver());
        } catch (SQLException e) {
            throw new ExceptionInInitializerError(e);
        }
    }

    public boolean acceptsURL(String url) throws SQLException {
        if (url == null) throw badUrl();
        return url.startsWith(PREFIX);
    }

    private static SQLException badUrl() {
        return new SQLNonTransientConnectionException("Invalid local x64base URL or property", "08001");
    }

    private static boolean flag(Properties p, String key, boolean fallback) throws SQLException {
        String value = p.getProperty(key, Boolean.toString(fallback));
        if ("true".equalsIgnoreCase(value)) return true;
        if ("false".equalsIgnoreCase(value)) return false;
        throw badUrl();
    }

    private static int number(Properties p, String key, int fallback, int min, int max) throws SQLException {
        String value = p.getProperty(key, Integer.toString(fallback));
        try {
            int n = Integer.parseInt(value);
            if (n >= min && n <= max) return n;
        } catch (NumberFormatException ignored) {
            // Never include the input URL or credential in a diagnostic.
        }
        throw badUrl();
    }

    public Connection connect(String url, Properties info) throws SQLException {
        if (!acceptsURL(url)) return null;
        URI uri;
        Properties properties = new Properties(info);
        try {
            uri = new URI(url.substring(5));
            if (uri.getRawQuery() != null) {
                for (String pair : uri.getRawQuery().split("&", -1)) {
                    int split = pair.indexOf('=');
                    if (split < 1) throw badUrl();
                    String key = pair.substring(0, split);
                    if (!KEYS.contains(key) || properties.containsKey(key)) throw badUrl();
                    properties.setProperty(key, URLDecoder.decode(pair.substring(split + 1), StandardCharsets.UTF_8));
                }
            }
        } catch (URISyntaxException | IllegalArgumentException e) {
            throw badUrl();
        }
        String host = uri.getHost();
        String path = uri.getPath();
        int port = uri.getPort() == -1 ? 8766 : uri.getPort();
        if (host == null || uri.getRawUserInfo() != null || uri.getFragment() != null
                || uri.getRawAuthority().endsWith(":") || port < 1 || port > 65535
                || path == null || !path.matches("/[a-zA-Z0-9_-][a-zA-Z0-9_.-]*")) throw badUrl();
        // Never resolve an arbitrary name or let a SOCKS proxy forward AUTH.
        boolean ipv6 = "[::1]".equals(host);
        if (!ipv6 && !"127.0.0.1".equals(host) && !"localhost".equalsIgnoreCase(host)) throw badUrl();
        if (flag(properties, "ssl", false) || !flag(properties, "readOnly", true))
            throw new SQLFeatureNotSupportedException("Only read-only loopback XWP is available", "0A000");
        String user = properties.getProperty("user");
        String token = properties.getProperty("password");
        if (user == null || user.isBlank() || token == null || token.isBlank())
            throw new SQLInvalidAuthorizationSpecException("Member and token required", "28000");
        int connect = number(properties, "connectTimeout", 10, 0, 2147483) * 1000;
        int login = DriverManager.getLoginTimeout();
        if (login > 0) connect = (int) Math.min(login * 1000L, connect == 0 ? Integer.MAX_VALUE : connect);
        return XwpConnection.open(new InetSocketAddress(ipv6 ? "::1" : "127.0.0.1", port),
                path.substring(1), user, token, flag(properties, "blankAsNull", false),
                number(properties, "fetchSize", 500, 1, 5000), connect,
                number(properties, "socketTimeout", 0, 0, 2147483) * 1000);
    }

    public DriverPropertyInfo[] getPropertyInfo(String url, Properties info) {
        return KEYS.stream().map(key -> {
            DriverPropertyInfo property = new DriverPropertyInfo(key, null);
            property.required = key.equals("user") || key.equals("password");
            return property;
        }).toArray(DriverPropertyInfo[]::new);
    }

    public int getMajorVersion() { return 0; }
    public int getMinorVersion() { return 1; }
    public boolean jdbcCompliant() { return false; }
    public Logger getParentLogger() { return Logger.getLogger("org.x64base.jdbc"); }
}
